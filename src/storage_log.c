/**
 * @file storage_log.c
 * @brief Append-only текстовый лог в корне FAT16 на W25Q (8.3 имя), 1 файл/протокол.
 */
#include "storage_msc.h"
#include "storage_log_queue.h"
#include "storage_owner.h"
#include "w25q128.h"
#include "watchdog.h"
#include "snf_crypto.h"
#include "main.h"
#include <string.h>
#include <stdio.h>

#define PART_START_LBA  64u
#define LOG_SYNC_BYTES  8192u

typedef struct {
    uint32_t boot_lba;
    uint16_t reserved;
    uint8_t  nfats;
    uint16_t root_ent;
    uint8_t  spc;
    uint16_t fat_sec;
    uint16_t root_sec;
    uint32_t fat1;
    uint32_t fat2;
    uint32_t root_lba;
    uint32_t data_lba;
    uint16_t max_cl;

    char     name11[11];
    uint16_t dir_idx;
    uint32_t file_size;
    uint16_t first_cl;
    uint16_t cur_cl;
    uint32_t pos_in_file;
    uint32_t committed_size;
    uint8_t  open;
} fat_log_t;

static fat_log_t s_log;
static const char *s_begin_err = "";

/* Кэш сектора FAT16 — seek по МБ-логам иначе O(clusters) чтений flash */
static uint8_t  s_fat_cache[STORAGE_MSC_BLOCK_SIZE];
static uint32_t s_fat_cache_sec = 0xFFFFFFFFu;
static uint8_t  s_fat_cache_valid;

/* Курсор RO-seek: продолжать от прошлого кластера при листании на LCD */
static char     s_ro_seek_name[11];
static uint16_t s_ro_seek_first;
static uint16_t s_ro_seek_cl;
static uint32_t s_ro_seek_off; /* смещение файла в начале s_ro_seek_cl */
static uint8_t  s_ro_seek_valid;

static uint8_t  s_ro_secbuf[STORAGE_MSC_BLOCK_SIZE];

/* Стемы логов/карт — seed только .SNF */
static const char *const s_log_stems[] = {
    "MB",
    "UART",
    "I2C",
    "CAN",
    "OBD",
    "OBDMAP",
    "I2CMAP",
    "MBMAP",
};

/* Состояние AES-CTR для открытого .SNF */
static uint8_t     s_snf_active;
static snf_header_t s_snf_hdr;
static uint8_t     s_snf_key[SNF_KEY_SIZE];
static uint32_t    s_snf_plain; /* байт plaintext уже записано */
static char        s_open_name[13]; /* текущее 8.3 имя открытого лога */

static bool log_ensure_cluster(void);
static bool log_truncate_open(void);
static bool log_finalize_chain(void);
static bool write_raw_direct(const void *data, uint16_t len);
static void snf_fill_iv(uint8_t iv[SNF_IV_SIZE]);
static bool snf_flush_header(bool restore_pos);
static bool snf_load_existing_header(void);
static bool log_do_rollover(void);

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint16_t get_u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool log_load_bpb(void)
{
    uint8_t m[STORAGE_MSC_BLOCK_SIZE];
    uint8_t b[STORAGE_MSC_BLOCK_SIZE];
    if (!storage_msc_read(0, m, 1) || m[510] != 0x55 || m[511] != 0xAA) {
        return false;
    }
    uint32_t boot = get_u32(&m[454]);
    if (boot == 0) {
        boot = PART_START_LBA;
    }
    if (!storage_msc_read(boot, b, 1)) {
        return false;
    }
    if (get_u16(&b[11]) != 512) {
        return false;
    }
    s_log.boot_lba = boot;
    s_log.spc = b[13];
    s_log.reserved = get_u16(&b[14]);
    s_log.nfats = b[16];
    s_log.root_ent = get_u16(&b[17]);
    s_log.fat_sec = get_u16(&b[22]);
    if (s_log.spc == 0 || s_log.fat_sec == 0 || s_log.nfats == 0) {
        return false;
    }
    s_log.root_sec = (uint16_t)(((uint32_t)s_log.root_ent * 32u + 511u) / 512u);
    s_log.fat1 = boot + s_log.reserved;
    s_log.fat2 = s_log.fat1 + s_log.fat_sec;
    s_log.root_lba = s_log.fat2 + s_log.fat_sec;
    s_log.data_lba = s_log.root_lba + s_log.root_sec;

    uint16_t tot16 = get_u16(&b[19]);
    uint32_t tot32 = get_u32(&b[32]);
    uint32_t vol = tot16 ? tot16 : tot32;
    if (vol <= (s_log.data_lba - boot)) {
        return false;
    }
    uint32_t clusters = (vol - (s_log.data_lba - boot)) / s_log.spc;
    s_log.max_cl = (uint16_t)(clusters + 1u);
    return true;
}

static bool fat16_get(uint16_t cl, uint16_t *out)
{
    if (cl < 2 || cl > s_log.max_cl || !out) {
        return false;
    }
    uint32_t off = (uint32_t)cl * 2u;
    uint32_t sec = off / 512u;
    uint32_t idx = off % 512u;

    /* Кэш сектора FAT — без него seek по большому файлу бьёт flash на каждый кластер */
    if (!s_fat_cache_valid || s_fat_cache_sec != sec) {
        if (!storage_msc_read(s_log.fat1 + sec, s_fat_cache, 1)) {
            s_fat_cache_valid = 0;
            return false;
        }
        s_fat_cache_sec = sec;
        s_fat_cache_valid = 1;
    }
    *out = get_u16(&s_fat_cache[idx]);
    return true;
}

static void fat16_cache_invalidate(void)
{
    s_fat_cache_valid = 0;
    s_ro_seek_valid = 0;
}

static bool fat16_set(uint16_t cl, uint16_t val)
{
    if (cl < 2 || cl > s_log.max_cl) {
        return false;
    }
    uint32_t off = (uint32_t)cl * 2u;
    uint32_t sec = off / 512u;
    uint32_t idx = off % 512u;
    uint8_t fs[STORAGE_MSC_BLOCK_SIZE];
    if (!storage_msc_read(s_log.fat1 + sec, fs, 1)) {
        return false;
    }
    put_u16(&fs[idx], val);
    fat16_cache_invalidate();
    if (!storage_msc_write_cached(s_log.fat1 + sec, fs, 1)) {
        return false;
    }
    if (s_log.nfats >= 2) {
        if (!storage_msc_write_cached(s_log.fat2 + sec, fs, 1)) {
            return false;
        }
    }
    return true;
}

static bool fat16_free_chain(uint16_t first)
{
    uint16_t cl = first;
    uint16_t guard = 0;
    while (cl >= 2u && cl < 0xFFF8u && guard++ < 8192u) {
        uint16_t next = 0;
        if (!fat16_get(cl, &next)) {
            return false;
        }
        if (!fat16_set(cl, 0)) {
            return false;
        }
        if (next >= 0xFFF8u || next < 2u) {
            break;
        }
        cl = next;
    }
    return true;
}

static uint16_t fat16_alloc(void)
{
    uint8_t fs[STORAGE_MSC_BLOCK_SIZE];
    uint16_t cl = 2;
    while (cl <= s_log.max_cl) {
        uint32_t off = (uint32_t)cl * 2u;
        uint32_t sec = off / 512u;
        uint32_t idx = off % 512u;
        if (!storage_msc_read(s_log.fat1 + sec, fs, 1)) {
            return 0;
        }
        /* Сканируем весь сектор FAT (до 256 записей) */
        while (idx < 512u && cl <= s_log.max_cl) {
            uint16_t e = get_u16(&fs[idx]);
            if (e == 0) {
                put_u16(&fs[idx], 0xFFFF);
                fat16_cache_invalidate();
                if (!storage_msc_write_cached(s_log.fat1 + sec, fs, 1)) {
                    return 0;
                }
                if (s_log.nfats >= 2) {
                    if (!storage_msc_write_cached(s_log.fat2 + sec, fs, 1)) {
                        return 0;
                    }
                }
                return cl;
            }
            cl++;
            idx += 2u;
        }
    }
    return 0;
}

static uint32_t cluster_lba(uint16_t cl)
{
    return s_log.data_lba + (uint32_t)(cl - 2u) * (uint32_t)s_log.spc;
}

static bool parse_name_83(const char *name, char out11[11])
{
    memset(out11, ' ', 11);
    if (!name) {
        return false;
    }
    uint8_t ni = 0;
    while (name[0] && name[0] != '.' && ni < 8) {
        char c = name[0];
        if (c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        }
        out11[ni++] = c;
        name++;
    }
    if (name[0] == '.') {
        name++;
    }
    uint8_t ei = 0;
    while (name[0] && ei < 3) {
        char c = name[0];
        if (c >= 'a' && c <= 'z') {
            c = (char)(c - 'a' + 'A');
        }
        out11[8 + ei++] = c;
        name++;
    }
    return true;
}

static bool dir_read_entry(uint16_t idx, uint8_t ent[32])
{
    uint32_t off = (uint32_t)idx * 32u;
    uint32_t sec = off / 512u;
    uint32_t pos = off % 512u;
    uint8_t secbuf[STORAGE_MSC_BLOCK_SIZE];
    if (sec >= s_log.root_sec) {
        return false;
    }
    if (!storage_msc_read(s_log.root_lba + sec, secbuf, 1)) {
        return false;
    }
    memcpy(ent, &secbuf[pos], 32);
    return true;
}

static bool dir_write_entry(uint16_t idx, const uint8_t ent[32])
{
    uint32_t off = (uint32_t)idx * 32u;
    uint32_t sec = off / 512u;
    uint32_t pos = off % 512u;
    uint8_t secbuf[STORAGE_MSC_BLOCK_SIZE];
    if (sec >= s_log.root_sec) {
        return false;
    }
    if (!storage_msc_read(s_log.root_lba + sec, secbuf, 1)) {
        return false;
    }
    memcpy(&secbuf[pos], ent, 32);
    return storage_msc_write_cached(s_log.root_lba + sec, secbuf, 1);
}

static int dir_find(const char name11[11], int *free_slot)
{
    uint8_t ent[32];
    int found = -1;
    int free_i = -1;
    for (uint16_t i = 0; i < s_log.root_ent; i++) {
        if (!dir_read_entry(i, ent)) {
            return -1;
        }
        if (ent[0] == 0x00) {
            if (free_i < 0) {
                free_i = (int)i;
            }
            break;
        }
        if (ent[0] == 0xE5) {
            if (free_i < 0) {
                free_i = (int)i;
            }
            continue;
        }
        if ((ent[11] & 0x08) || (ent[11] & 0x10)) {
            continue;
        }
        if (memcmp(ent, name11, 11) == 0) {
            found = (int)i;
            break;
        }
    }
    if (free_slot) {
        *free_slot = free_i;
    }
    return found;
}

static bool dir_update_size(void)
{
    uint8_t ent[32];
    if (!dir_read_entry(s_log.dir_idx, ent)) {
        return false;
    }
    put_u16(&ent[26], s_log.first_cl);
    put_u32(&ent[28], s_log.file_size);
    return dir_write_entry(s_log.dir_idx, ent);
}

static bool log_seek_end(void)
{
    if (s_log.file_size == 0 || s_log.first_cl < 2) {
        s_log.cur_cl = 0;
        s_log.pos_in_file = 0;
        return true;
    }
    uint16_t cl = s_log.first_cl;
    uint32_t left = s_log.file_size;
    uint32_t csize = (uint32_t)s_log.spc * 512u;
    for (;;) {
        uint16_t next = 0;
        if (!fat16_get(cl, &next)) {
            return false;
        }
        if (left <= csize) {
            s_log.cur_cl = cl;
            s_log.pos_in_file = s_log.file_size;
            return true;
        }
        left -= csize;
        if (next >= 0xFFF8u) {
            s_log.cur_cl = cl;
            s_log.pos_in_file = s_log.file_size;
            return true;
        }
        cl = next;
    }
}

/*
 * Согласовать file_size и цепочку FAT: EOF на последнем кластере,
 * лишние кластеры освободить, при битой/короткой цепочке усечь size.
 */
static bool log_finalize_chain(void)
{
    uint32_t csize = (uint32_t)s_log.spc * 512u;

    if (s_log.file_size == 0u) {
        if (s_log.first_cl >= 2u) {
            if (!fat16_free_chain(s_log.first_cl)) {
                return false;
            }
            s_log.first_cl = 0;
        }
        s_log.cur_cl = 0;
        s_log.pos_in_file = 0;
        return true;
    }

    if (s_log.first_cl < 2u) {
        s_log.file_size = 0;
        return true;
    }

    uint32_t need = (s_log.file_size + csize - 1u) / csize;
    uint16_t cl = s_log.first_cl;
    uint32_t count = 0;
    uint16_t guard = 0;

    while (cl >= 2u && cl < 0xFFF8u && guard++ <= s_log.max_cl) {
        count++;
        uint16_t next = 0;
        if (!fat16_get(cl, &next)) {
            return false;
        }

        if (count >= need) {
            if (next < 0xFFF8u) {
                if (next >= 2u) {
                    if (!fat16_set(cl, 0xFFFF)) {
                        return false;
                    }
                    if (!fat16_free_chain(next)) {
                        return false;
                    }
                } else if (next != 0u) {
                    if (!fat16_set(cl, 0xFFFF)) {
                        return false;
                    }
                }
            }
            s_log.cur_cl = cl;
            return true;
        }

        if (next >= 0xFFF8u) {
            s_log.file_size = count * csize;
            s_log.cur_cl = cl;
            return true;
        }
        if (next < 2u) {
            s_log.file_size = count * csize;
            if (!fat16_set(cl, 0xFFFF)) {
                return false;
            }
            s_log.cur_cl = cl;
            return true;
        }
        cl = next;
    }
    return false;
}

static bool log_recover_allocated_size(void)
{
    uint16_t saved_first = s_log.first_cl;
    uint32_t saved_size = s_log.file_size;

    if (!log_finalize_chain()) {
        return false;
    }
    if (s_log.first_cl != saved_first || s_log.file_size != saved_size) {
        if (!dir_update_size() || !storage_msc_sync()) {
            return false;
        }
    }
    return true;
}

static bool log_checkpoint(void)
{
    if (!dir_update_size() || !storage_msc_sync()) {
        return false;
    }
    s_log.committed_size = s_log.file_size;
    return true;
}

static bool clear_cluster(uint16_t cl)
{
    uint8_t z[STORAGE_MSC_BLOCK_SIZE];
    memset(z, 0, sizeof(z));
    uint32_t base = cluster_lba(cl);
    for (uint8_t s = 0; s < s_log.spc; s++) {
        if (!storage_msc_write_cached(base + s, z, 1)) {
            return false;
        }
    }
    return true;
}

static bool delete_by_name11(const char name11[11])
{
    int free_slot = -1;
    int found = dir_find(name11, &free_slot);
    (void)free_slot;
    if (found < 0) {
        return true; /* уже нет */
    }
    uint8_t ent[32];
    if (!dir_read_entry((uint16_t)found, ent)) {
        return false;
    }
    uint16_t first = get_u16(&ent[26]);
    if (first >= 2u) {
        if (!fat16_free_chain(first)) {
            return false;
        }
    }
    ent[0] = 0xE5;
    return dir_write_entry((uint16_t)found, ent);
}

bool storage_log_is_open(void)
{
    return s_log.open != 0;
}

const char *storage_log_last_error(void)
{
    return s_begin_err ? s_begin_err : "";
}

uint32_t storage_log_size(void)
{
    if (!s_log.open) {
        return 0u;
    }
    return s_snf_active ? s_snf_plain : s_log.file_size;
}

bool storage_log_delete(const char *name_8_3)
{
    char name11[11];
    if (!parse_name_83(name_8_3, name11)) {
        return false;
    }
    if (s_log.open && memcmp(s_log.name11, name11, 11) == 0) {
        (void)storage_log_end();
    }
    if (!storage_msc_ensure_fat16() || !log_load_bpb()) {
        return false;
    }
    if (!delete_by_name11(name11)) {
        return false;
    }
    return storage_msc_sync();
}

bool storage_log_clear_all(void)
{
    if (s_log.open) {
        (void)storage_log_end();
    }
    if (!storage_msc_ensure_fat16() || !log_load_bpb()) {
        return false;
    }
    for (unsigned i = 0; i < sizeof(s_log_stems) / sizeof(s_log_stems[0]); i++) {
        char name[13];
        char name11[11];
        snf_build_name(name, s_log_stems[i], false);
        parse_name_83(name, name11);
        if (!delete_by_name11(name11)) {
            return false;
        }
        /* старые .TXT (если остались) */
        snf_build_name(name, s_log_stems[i], true);
        parse_name_83(name, name11);
        (void)delete_by_name11(name11);
        /* архивы *2 (MB2 / UART2 / …) */
        {
            char stem2[9];
            size_t n = strlen(s_log_stems[i]);
            if (n >= 8u) {
                memcpy(stem2, s_log_stems[i], 7u);
                stem2[7] = '2';
                stem2[8] = 0;
            } else {
                snprintf(stem2, sizeof(stem2), "%s2", s_log_stems[i]);
            }
            snf_build_name(name, stem2, false);
            parse_name_83(name, name11);
            (void)delete_by_name11(name11);
            snf_build_name(name, stem2, true);
            parse_name_83(name, name11);
            (void)delete_by_name11(name11);
        }
    }
    /* Старые архивы ротации (до отключения) — подчистить, если есть */
    {
        static const char *const legacy[] = {
            "MBLOG.TXT", "MBLOG.SNF", "MBLOG2.SNF", "MBLOG2.TXT",
            "UARTLOG.TXT", "UARTLOG.SNF", "UARTLOG2.TXT", "UARTLOG2.SNF",
            "I2CLOG.TXT", "I2CLOG.SNF", "I2CLOG2.TXT", "I2CLOG2.SNF",
            "CANLOG.TXT", "CANLOG.SNF", "CANLOG2.TXT", "CANLOG2.SNF",
            "OBDLOG.TXT", "OBDLOG.SNF", "OBDLOG2.TXT", "OBDLOG2.SNF",
            "OBDSCA.TXT", "OBDSCA.SNF", "OBDSCA2.TXT", "OBDSCA2.SNF",
            "ODBMAP.TXT", "ODBMAP.SNF", "ODBMAP2.TXT", "ODBMAP2.SNF",
            "MB.TXT", "UART.TXT", "I2C.TXT", "CAN.TXT", "OBD.TXT",
            "OBDMAP.TXT", "I2CMAP.TXT", "MBMAP.TXT",
        };
        for (unsigned i = 0; i < sizeof(legacy) / sizeof(legacy[0]); i++) {
            char name11[11];
            if (parse_name_83(legacy[i], name11)) {
                (void)delete_by_name11(name11);
            }
        }
    }
    return storage_msc_sync();
}

bool storage_log_seed_empty(void)
{
    if (s_log.open) {
        (void)storage_log_end();
    }
    for (unsigned i = 0; i < sizeof(s_log_stems) / sizeof(s_log_stems[0]); i++) {
        char name[13];
        watchdog_kick();
        snf_build_name(name, s_log_stems[i], false);
        if (!storage_log_begin(name) || !storage_log_end()) {
            return false;
        }
    }
    return true;
}

bool storage_log_repair_fat(void)
{
    fat_log_t saved = s_log;
    bool changed = false;

    if (!storage_msc_ensure_fat16() || !log_load_bpb()) {
        s_log = saved;
        return false;
    }

    for (uint16_t i = 0; i < s_log.root_ent; i++) {
        uint8_t ent[32];
        uint16_t orig_first;
        uint32_t orig_size;

        watchdog_kick();
        if (!dir_read_entry(i, ent)) {
            continue;
        }
        if (ent[0] == 0x00) {
            break;
        }
        if (ent[0] == 0xE5) {
            continue;
        }
        if ((ent[11] & 0x08) || (ent[11] & 0x10)) {
            continue;
        }

        orig_first = get_u16(&ent[26]);
        orig_size = get_u32(&ent[28]);
        if (orig_first < 2u && orig_size == 0u) {
            continue;
        }

        s_log.first_cl = orig_first;
        s_log.file_size = orig_size;
        s_log.cur_cl = 0;
        s_log.pos_in_file = 0;

        if (!log_finalize_chain()) {
            s_log = saved;
            return false;
        }
        if (s_log.first_cl != orig_first || s_log.file_size != orig_size) {
            put_u16(&ent[26], s_log.first_cl);
            put_u32(&ent[28], s_log.file_size);
            if (!dir_write_entry(i, ent)) {
                s_log = saved;
                return false;
            }
            changed = true;
        }
    }

    s_log = saved;
    if (changed) {
        return storage_msc_sync();
    }
    return true;
}

bool storage_log_begin(const char *name_8_3)
{
    char name11[11];
    uint8_t ent[32];

    s_begin_err = "";

    if (s_log.open) {
        (void)storage_log_end();
    }
    /* Owner залип после сбоя пути (open=0, owner=LOGGING) */
    if (storage_owner_current() == STORAGE_OWNER_LOGGING) {
        storage_owner_release(STORAGE_OWNER_LOGGING);
    }
    if (storage_owner_current() == STORAGE_OWNER_USB) {
        s_begin_err = "USB";
        return false;
    }
    if (storage_owner_current() == STORAGE_OWNER_FORMAT) {
        s_begin_err = "fmt";
        return false;
    }
    if (!storage_owner_acquire(STORAGE_OWNER_LOGGING)) {
        s_begin_err = "busy";
        return false;
    }

    storage_log_q_reset_error();
    s_log.open = 0;

    if (!w25q_is_present()) {
        (void)w25q_init();
    }
    if (!w25q_is_present()) {
        s_begin_err = "NoW25Q";
        storage_owner_release(STORAGE_OWNER_LOGGING);
        return false;
    }
    if (!storage_msc_ensure_fat16()) {
        s_begin_err = "FAT";
        storage_owner_release(STORAGE_OWNER_LOGGING);
        return false;
    }
    if (!log_load_bpb()) {
        s_begin_err = "BPB";
        storage_owner_release(STORAGE_OWNER_LOGGING);
        return false;
    }
    if (!parse_name_83(name_8_3, name11)) {
        s_begin_err = "name";
        storage_owner_release(STORAGE_OWNER_LOGGING);
        return false;
    }
    memcpy(s_log.name11, name11, 11);

    int free_slot = -1;
    int found = dir_find(name11, &free_slot);

    if (found >= 0) {
        s_log.dir_idx = (uint16_t)found;
        if (!dir_read_entry(s_log.dir_idx, ent)) {
            s_begin_err = "dirRd";
            storage_owner_release(STORAGE_OWNER_LOGGING);
            return false;
        }
        s_log.first_cl = get_u16(&ent[26]);
        s_log.file_size = get_u32(&ent[28]);
        if (!log_recover_allocated_size() || !log_seek_end()) {
            /* битый лог — обнулить и продолжить сессию */
            if (s_log.first_cl >= 2u) {
                (void)fat16_free_chain(s_log.first_cl);
            }
            s_log.first_cl = 0;
            s_log.file_size = 0;
            s_log.committed_size = 0;
            s_log.cur_cl = 0;
            s_log.pos_in_file = 0;
            if (!dir_update_size() || !storage_msc_sync()) {
                s_begin_err = "chain";
                storage_owner_release(STORAGE_OWNER_LOGGING);
                return false;
            }
        }
    } else {
        if (free_slot < 0) {
            s_begin_err = "dirFull";
            storage_owner_release(STORAGE_OWNER_LOGGING);
            return false;
        }
        s_log.dir_idx = (uint16_t)free_slot;
        memset(ent, 0, 32);
        memcpy(ent, name11, 11);
        ent[11] = 0x20;
        s_log.first_cl = 0;
        s_log.file_size = 0;
        s_log.cur_cl = 0;
        s_log.pos_in_file = 0;
        if (!dir_write_entry(s_log.dir_idx, ent)) {
            s_begin_err = "dirWr";
            storage_owner_release(STORAGE_OWNER_LOGGING);
            return false;
        }
    }

    s_log.open = 1;
    s_log.committed_size = s_log.file_size;
    s_snf_active = 0;
    s_snf_plain = 0;
    {
        /* нормализованное имя для ROLLOVER */
        int n = 0;
        for (int i = 0; i < 8 && name11[i] != ' '; i++) {
            s_open_name[n++] = name11[i];
        }
        s_open_name[n++] = '.';
        for (int i = 8; i < 11 && name11[i] != ' '; i++) {
            s_open_name[n++] = name11[i];
        }
        s_open_name[n] = 0;
    }
    if (snf_name_is_snf(name_8_3)) {
        s_snf_active = 1;
        if (s_log.file_size == 0u) {
            uint8_t iv[SNF_IV_SIZE];
            snf_fill_iv(iv);
            snf_header_init(&s_snf_hdr, 0, iv);
            snf_derive_key(s_snf_hdr.uid, s_snf_key);
            s_snf_plain = 0;
            if (!snf_flush_header(false)) {
                s_begin_err = "snfHdr";
                s_log.open = 0;
                storage_owner_release(STORAGE_OWNER_LOGGING);
                return false;
            }
        } else if (!snf_load_existing_header()) {
            /* битый SNF — обнулить и новый заголовок */
            if (!log_truncate_open()) {
                s_begin_err = "snfTr";
                s_log.open = 0;
                storage_owner_release(STORAGE_OWNER_LOGGING);
                return false;
            }
            {
                uint8_t iv[SNF_IV_SIZE];
                snf_fill_iv(iv);
                snf_header_init(&s_snf_hdr, 0, iv);
                snf_derive_key(s_snf_hdr.uid, s_snf_key);
                s_snf_plain = 0;
                if (!snf_flush_header(false)) {
                    s_begin_err = "snfHdr";
                    s_log.open = 0;
                    storage_owner_release(STORAGE_OWNER_LOGGING);
                    return false;
                }
            }
        }
    }
    if (!storage_msc_sync()) {
        s_begin_err = "sync";
        s_log.open = 0;
        s_snf_active = 0;
        storage_owner_release(STORAGE_OWNER_LOGGING);
        return false;
    }
    return true;
}

static bool log_ensure_cluster(void)
{
    uint32_t csize = (uint32_t)s_log.spc * 512u;

    if (s_log.first_cl < 2) {
        uint16_t cl = fat16_alloc();
        if (cl < 2) {
            return false;
        }
        s_log.first_cl = cl;
        s_log.cur_cl = cl;
        return clear_cluster(cl) && log_checkpoint();
    }

    if (s_log.cur_cl < 2) {
        s_log.cur_cl = s_log.first_cl;
    }

    if (s_log.pos_in_file > 0 && (s_log.pos_in_file % csize) == 0) {
        uint16_t next = 0;
        if (!fat16_get(s_log.cur_cl, &next)) {
            return false;
        }
        if (next >= 0xFFF8u) {
            uint16_t cl = fat16_alloc();
            if (cl < 2) {
                return false;
            }
            if (!fat16_set(s_log.cur_cl, cl)) {
                return false;
            }
            s_log.cur_cl = cl;
            return clear_cluster(cl) && log_checkpoint();
        }
        s_log.cur_cl = next;
    }
    return true;
}

/** Обнулить текущий открытый лог (достигнут лимит размера). */
static bool log_truncate_open(void)
{
    uint8_t ent[32];
    if (!dir_read_entry(s_log.dir_idx, ent)) {
        return false;
    }
    uint16_t first = get_u16(&ent[26]);
    if (first >= 2u) {
        if (!fat16_free_chain(first)) {
            return false;
        }
    }
    memset(ent, 0, 32);
    memcpy(ent, s_log.name11, 11);
    ent[11] = 0x20;
    put_u16(&ent[26], 0);
    put_u32(&ent[28], 0);
    if (!dir_write_entry(s_log.dir_idx, ent)) {
        return false;
    }
    s_log.first_cl = 0;
    s_log.file_size = 0;
    s_log.committed_size = 0;
    s_log.cur_cl = 0;
    s_log.pos_in_file = 0;
    s_snf_plain = 0;
    return storage_msc_sync();
}

static void snf_fill_iv(uint8_t iv[SNF_IV_SIZE])
{
    uint8_t uid[SNF_UID_SIZE];
    uint32_t t = HAL_GetTick();
    snf_read_mcu_uid(uid);
    memcpy(iv, uid, 12);
    iv[12] = (uint8_t)t;
    iv[13] = (uint8_t)(t >> 8);
    iv[14] = (uint8_t)(t >> 16);
    iv[15] = (uint8_t)(t >> 24);
}

static bool snf_flush_header(bool restore_pos)
{
    uint8_t packed[SNF_HEADER_SIZE];
    uint32_t saved_pos = s_log.pos_in_file;
    uint16_t saved_cl = s_log.cur_cl;
    uint32_t saved_sz = s_log.file_size;

    s_snf_hdr.plain_len = s_snf_plain;
    snf_header_pack(&s_snf_hdr, packed);
    s_log.pos_in_file = 0;
    s_log.cur_cl = s_log.first_cl;
    if (!write_raw_direct(packed, (uint16_t)SNF_HEADER_SIZE)) {
        return false;
    }
    if (restore_pos) {
        s_log.pos_in_file = saved_pos;
        s_log.cur_cl = saved_cl;
        if (saved_sz > s_log.file_size) {
            s_log.file_size = saved_sz;
        }
    }
    return true;
}

static bool snf_load_existing_header(void)
{
    uint8_t packed[SNF_HEADER_SIZE];
    uint8_t sec[STORAGE_MSC_BLOCK_SIZE];
    uint32_t lba;

    if (s_log.first_cl < 2u || s_log.file_size < SNF_HEADER_SIZE) {
        return false;
    }
    lba = cluster_lba(s_log.first_cl);
    if (!storage_msc_read(lba, sec, 1)) {
        return false;
    }
    memcpy(packed, sec, SNF_HEADER_SIZE);
    if (!snf_header_parse(packed, &s_snf_hdr)) {
        return false;
    }
    snf_derive_key(s_snf_hdr.uid, s_snf_key);
    s_snf_plain = s_snf_hdr.plain_len;
    if (s_log.file_size < (SNF_HEADER_SIZE + s_snf_plain)) {
        s_snf_plain = s_log.file_size - SNF_HEADER_SIZE;
        s_snf_hdr.plain_len = s_snf_plain;
    }
    return true;
}

static bool write_raw_direct(const void *data, uint16_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    if (!s_log.open || !storage_owner_allow_log() || !p || len == 0) {
        return false;
    }

    while (len > 0) {
        if (!log_ensure_cluster()) {
            return false;
        }
        uint32_t csize = (uint32_t)s_log.spc * 512u;
        uint32_t off_in_cl = s_log.pos_in_file % csize;
        uint16_t chunk = len;
        uint32_t space = csize - off_in_cl;
        if (chunk > space) {
            chunk = (uint16_t)space;
        }

        uint32_t sec_in_cl = off_in_cl / 512u;
        uint32_t byte_in_sec = off_in_cl % 512u;
        uint32_t lba = cluster_lba(s_log.cur_cl) + sec_in_cl;

        uint8_t secbuf[STORAGE_MSC_BLOCK_SIZE];
        if (!storage_msc_read(lba, secbuf, 1)) {
            return false;
        }
        uint16_t can = (uint16_t)(512u - byte_in_sec);
        if (chunk > can) {
            chunk = can;
        }
        memcpy(&secbuf[byte_in_sec], p, chunk);
        if (!storage_msc_write_cached(lba, secbuf, 1)) {
            return false;
        }

        p += chunk;
        len = (uint16_t)(len - chunk);
        s_log.pos_in_file += chunk;
        if (s_log.pos_in_file > s_log.file_size) {
            s_log.file_size = s_log.pos_in_file;
        }
        if ((s_log.file_size - s_log.committed_size) >= LOG_SYNC_BYTES) {
            if (!log_checkpoint()) {
                return false;
            }
        }
    }
    return true;
}

static bool rollover_alt_name(const char *cur, char out[13])
{
    char stem[9];
    char ext[4];
    const char *dot;
    size_t sl;

    if (!cur || !out) {
        return false;
    }
    dot = strrchr(cur, '.');
    if (!dot || dot == cur) {
        return false;
    }
    sl = (size_t)(dot - cur);
    if (sl == 0u || sl > 8u) {
        return false;
    }
    memcpy(stem, cur, sl);
    stem[sl] = 0;
    {
        size_t el = strlen(dot + 1);
        if (el == 0u || el > 3u) {
            return false;
        }
        memcpy(ext, dot + 1, el + 1u);
    }
    if (sl >= 2u && stem[sl - 1u] == '2') {
        stem[sl - 1u] = 0;
    } else if (sl < 8u) {
        stem[sl] = '2';
        stem[sl + 1u] = 0;
    } else {
        stem[7] = '2';
        stem[8] = 0;
    }
    snprintf(out, 13, "%s.%s", stem, ext);
    return true;
}

/** Закрыть текущий файл и открыть парный *2 (или обратно) с маркером # ROLLOVER. */
static bool log_do_rollover(void)
{
    char prev[13];
    char next[13];
    char marker[80];
    char name11[11];

    snprintf(prev, sizeof(prev), "%s", s_open_name);
    if (!rollover_alt_name(prev, next)) {
        return false;
    }
    if (s_snf_active) {
        if (!snf_flush_header(true)) {
            return false;
        }
    }
    if (!dir_update_size() || !storage_msc_sync()) {
        return false;
    }
    s_log.open = 0;
    s_snf_active = 0;
    s_snf_plain = 0;

    if (parse_name_83(next, name11)) {
        (void)delete_by_name11(name11);
        (void)storage_msc_sync();
    }
    /* begin: owner=LOGGING уже есть → release+reacquire внутри begin */
    if (!storage_log_begin(next)) {
        return false;
    }
    snprintf(marker, sizeof(marker), "# ROLLOVER from=%s\r\n", prev);
    return storage_log_write_direct(marker, (uint16_t)strlen(marker));
}

bool storage_log_write_direct(const void *data, uint16_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    if (!s_log.open || !storage_owner_allow_log() || !p || len == 0) {
        return false;
    }

    while (len > 0) {
        uint32_t used = s_snf_active ? s_snf_plain : s_log.file_size;
        if (used >= STORAGE_LOG_MAX_BYTES) {
            if (!log_do_rollover()) {
                return false;
            }
            used = s_snf_active ? s_snf_plain : s_log.file_size;
        }

        uint32_t room = STORAGE_LOG_MAX_BYTES - used;
        uint16_t n = len;
        if ((uint32_t)n > room) {
            n = (uint16_t)room;
        }
        if (n > 256u) {
            n = 256u;
        }
        if (n == 0u) {
            if (!log_do_rollover()) {
                return false;
            }
            continue;
        }

        if (s_snf_active) {
            uint8_t buf[256];
            snf_aes_ctr_crypt(s_snf_key, s_snf_hdr.iv, s_snf_plain, p, buf, n);
            if (!write_raw_direct(buf, n)) {
                return false;
            }
            s_snf_plain += n;
        } else {
            if (!write_raw_direct(p, n)) {
                return false;
            }
        }
        p += n;
        len = (uint16_t)(len - n);
    }
    return true;
}

bool storage_log_write(const void *data, uint16_t len)
{
    if (!s_log.open || !storage_owner_allow_log()) {
        return false;
    }
    return storage_log_q_push(data, len);
}

bool storage_log_end(void)
{
    if (!s_log.open) {
        storage_owner_release(STORAGE_OWNER_LOGGING);
        return true;
    }
    if (!storage_log_q_flush()) {
        s_log.open = 0;
        s_snf_active = 0;
        storage_owner_release(STORAGE_OWNER_LOGGING);
        return false;
    }
    if (s_snf_active) {
        if (!snf_flush_header(true)) {
            s_log.open = 0;
            s_snf_active = 0;
            storage_owner_release(STORAGE_OWNER_LOGGING);
            return false;
        }
    }
    if (!log_finalize_chain()) {
        s_log.open = 0;
        s_snf_active = 0;
        storage_owner_release(STORAGE_OWNER_LOGGING);
        return false;
    }
    if (!dir_update_size()) {
        s_log.open = 0;
        s_snf_active = 0;
        storage_owner_release(STORAGE_OWNER_LOGGING);
        return false;
    }
    bool ok = storage_msc_sync();
    s_log.open = 0;
    s_snf_active = 0;
    storage_owner_release(STORAGE_OWNER_LOGGING);
    storage_log_q_reset_error();
    return ok;
}

static bool file_open_ro(const char *name_8_3, uint16_t *first_cl, uint32_t *size)
{
    char name11[11];
    uint8_t ent[32];
    if (!name_8_3 || !first_cl || !size) {
        return false;
    }
    if (!storage_msc_ensure_fat16() || !log_load_bpb()) {
        return false;
    }
    if (!parse_name_83(name_8_3, name11)) {
        return false;
    }
    int free_slot = -1;
    int found = dir_find(name11, &free_slot);
    (void)free_slot;
    if (found < 0) {
        return false;
    }
    if (!dir_read_entry((uint16_t)found, ent)) {
        return false;
    }
    *first_cl = get_u16(&ent[26]);
    *size = get_u32(&ent[28]);
    return true;
}

bool storage_log_stat(const char *name_8_3, uint32_t *size_out)
{
    uint16_t first = 0;
    uint32_t sz = 0;
    if (!file_open_ro(name_8_3, &first, &sz)) {
        if (size_out) {
            *size_out = 0;
        }
        return false;
    }
    if (size_out) {
        *size_out = sz;
        if (snf_name_is_snf(name_8_3) && first >= 2u && sz >= SNF_HEADER_SIZE) {
            uint8_t sec[STORAGE_MSC_BLOCK_SIZE];
            snf_header_t h;
            if (storage_msc_read(cluster_lba(first), sec, 1) &&
                snf_header_parse(sec, &h)) {
                *size_out = h.plain_len;
            } else if (sz >= SNF_HEADER_SIZE) {
                *size_out = sz - SNF_HEADER_SIZE;
            } else {
                *size_out = 0;
            }
        }
    }
    (void)first;
    return true;
}

bool storage_log_read_at(const char *name_8_3, uint32_t offset,
                         void *dst, uint16_t len, uint16_t *got)
{
    uint8_t *out = (uint8_t *)dst;
    uint16_t first = 0;
    uint32_t fsize = 0;
    char name11[11];
    uint8_t snf = 0;
    uint8_t key[SNF_KEY_SIZE];
    uint8_t iv[SNF_IV_SIZE];
    uint32_t plain_off = offset;
    uint32_t disk_off = offset;

    if (got) {
        *got = 0;
    }
    if (!out || len == 0) {
        return false;
    }
    if (!file_open_ro(name_8_3, &first, &fsize)) {
        return false;
    }
    if (first < 2u) {
        return true; /* EOF */
    }
    if (!parse_name_83(name_8_3, name11)) {
        return false;
    }

    if (snf_name_is_snf(name_8_3)) {
        snf_header_t h;
        uint8_t sec[STORAGE_MSC_BLOCK_SIZE];
        if (fsize < SNF_HEADER_SIZE) {
            return true;
        }
        if (!storage_msc_read(cluster_lba(first), sec, 1) ||
            !snf_header_parse(sec, &h)) {
            return false;
        }
        snf = 1;
        snf_derive_key(h.uid, key);
        memcpy(iv, h.iv, SNF_IV_SIZE);
        if (offset >= h.plain_len) {
            return true;
        }
        if ((uint32_t)len > (h.plain_len - offset)) {
            len = (uint16_t)(h.plain_len - offset);
        }
        disk_off = SNF_HEADER_SIZE + offset;
        if (disk_off >= fsize) {
            return true;
        }
        if ((uint32_t)len > (fsize - disk_off)) {
            len = (uint16_t)(fsize - disk_off);
        }
    } else {
        if (offset >= fsize) {
            return true;
        }
        if ((uint32_t)len > (fsize - offset)) {
            len = (uint16_t)(fsize - offset);
        }
    }

    uint32_t csize = (uint32_t)s_log.spc * 512u;
    if (csize == 0u) {
        return false;
    }

    uint16_t cl = first;
    uint32_t skip = disk_off;
    uint32_t base_off = 0;

    /* Продолжить seek с прошлого курсора (листание лога на LCD) */
    if (s_ro_seek_valid &&
        s_ro_seek_first == first &&
        memcmp(s_ro_seek_name, name11, 11) == 0 &&
        disk_off >= s_ro_seek_off) {
        cl = s_ro_seek_cl;
        skip = disk_off - s_ro_seek_off;
        base_off = s_ro_seek_off;
    }

    uint16_t guard = 0;
    while (skip >= csize) {
        uint16_t next = 0;
        if (!fat16_get(cl, &next) || next < 2u || next >= 0xFFF8u) {
            /* Цепочка короче dir size — как EOF, не «ошибка чтения» */
            return true;
        }
        cl = next;
        skip -= csize;
        base_off += csize;
        if ((++guard & 0x1Fu) == 0u) {
            watchdog_kick();
        }
        if (guard > s_log.max_cl) {
            return true;
        }
    }

    s_ro_seek_first = first;
    memcpy(s_ro_seek_name, name11, 11);
    s_ro_seek_cl = cl;
    s_ro_seek_off = base_off;
    s_ro_seek_valid = 1;

    uint16_t done = 0;
    while (done < len) {
        uint32_t off_in_cl = skip;
        skip = 0;
        uint32_t space = csize - off_in_cl;
        uint32_t need = (uint32_t)(len - done);
        if (need > space) {
            need = space;
        }
        if (need == 0u) {
            break;
        }

        uint32_t left = need;
        uint32_t pos = off_in_cl;
        while (left > 0) {
            uint32_t sec_in_cl = pos / 512u;
            uint32_t byte_in_sec = pos % 512u;
            uint32_t lba = cluster_lba(cl) + sec_in_cl;
            if (!storage_msc_read(lba, s_ro_secbuf, 1)) {
                if (got) {
                    *got = done;
                }
                return done > 0;
            }
            uint32_t can = 512u - byte_in_sec;
            if (can > left) {
                can = left;
            }
            memcpy(out + done, &s_ro_secbuf[byte_in_sec], can);
            done = (uint16_t)(done + can);
            left -= can;
            pos += can;
        }

        if (done < len) {
            uint16_t next = 0;
            if (!fat16_get(cl, &next) || next < 2u || next >= 0xFFF8u) {
                break;
            }
            cl = next;
            base_off += csize;
            s_ro_seek_cl = cl;
            s_ro_seek_off = base_off;
        }
    }
    if (snf && done > 0) {
        snf_aes_ctr_crypt(key, iv, plain_off, out, out, done);
    }
    if (got) {
        *got = done;
    }
    return true;
}
