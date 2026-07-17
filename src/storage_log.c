/**
 * @file storage_log.c
 * @brief Append-only текстовый лог в корне FAT16 на W25Q (8.3 имя) + ротация.
 */
#include "storage_msc.h"
#include <string.h>
#include <stdio.h>

#define PART_START_LBA  64u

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
    uint8_t  open;
} fat_log_t;

static fat_log_t s_log;

/* Базовые активные логи (без ротаций). */
static const char *const s_log_bases[] = {
    "MBLOG.TXT",
    "UARTLOG.TXT",
    "I2CLOG.TXT",
    "CANLOG.TXT",
    "OBDLOG.TXT",
};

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
    uint8_t fs[STORAGE_MSC_BLOCK_SIZE];
    if (!storage_msc_read(s_log.fat1 + sec, fs, 1)) {
        return false;
    }
    *out = get_u16(&fs[idx]);
    return true;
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
    for (uint16_t cl = 2; cl <= s_log.max_cl; cl++) {
        uint16_t e = 0;
        if (!fat16_get(cl, &e)) {
            return 0;
        }
        if (e == 0) {
            if (!fat16_set(cl, 0xFFFF)) {
                return 0;
            }
            return cl;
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

/** Имя ротации: MBLOG.TXT → MBLOG1.TXT; UARTLOG.TXT → UARTLO1.TXT */
static void make_rot_name(char out[13], const char *base_8_3, uint8_t rot)
{
    char name11[11];
    char base[9];
    uint8_t blen = 0;
    parse_name_83(base_8_3, name11);
    for (uint8_t i = 0; i < 8 && name11[i] != ' '; i++) {
        base[blen++] = name11[i];
    }
    base[blen] = '\0';
    if (blen > 6u) {
        blen = 6u;
        base[6] = '\0';
    }
    snprintf(out, 13, "%s%u.TXT", base, (unsigned)rot);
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

static bool rename_entry(uint16_t idx, const char new11[11])
{
    uint8_t ent[32];
    if (!dir_read_entry(idx, ent)) {
        return false;
    }
    memcpy(ent, new11, 11);
    return dir_write_entry(idx, ent);
}

bool storage_log_is_open(void)
{
    return s_log.open != 0;
}

uint32_t storage_log_size(void)
{
    return s_log.open ? s_log.file_size : 0u;
}

bool storage_log_delete(const char *name_8_3)
{
    char name11[11];
    if (!parse_name_83(name_8_3, name11)) {
        return false;
    }
    if (s_log.open && memcmp(s_log.name11, name11, 11) == 0) {
        s_log.open = 0;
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
        s_log.open = 0;
    }
    if (!storage_msc_ensure_fat16() || !log_load_bpb()) {
        return false;
    }
    for (unsigned i = 0; i < sizeof(s_log_bases) / sizeof(s_log_bases[0]); i++) {
        char name11[11];
        char rot[13];
        parse_name_83(s_log_bases[i], name11);
        if (!delete_by_name11(name11)) {
            return false;
        }
        for (uint8_t r = 1; r <= STORAGE_LOG_ROTATIONS; r++) {
            make_rot_name(rot, s_log_bases[i], r);
            parse_name_83(rot, name11);
            if (!delete_by_name11(name11)) {
                return false;
            }
        }
    }
    return storage_msc_sync();
}

bool storage_log_begin(const char *name_8_3)
{
    char name11[11];
    uint8_t ent[32];

    s_log.open = 0;
    if (!storage_msc_ensure_fat16()) {
        return false;
    }
    if (!log_load_bpb()) {
        return false;
    }
    if (!parse_name_83(name_8_3, name11)) {
        return false;
    }
    memcpy(s_log.name11, name11, 11);

    int free_slot = -1;
    int found = dir_find(name11, &free_slot);

    if (found >= 0) {
        s_log.dir_idx = (uint16_t)found;
        if (!dir_read_entry(s_log.dir_idx, ent)) {
            return false;
        }
        s_log.first_cl = get_u16(&ent[26]);
        s_log.file_size = get_u32(&ent[28]);
        if (!log_seek_end()) {
            return false;
        }
    } else {
        if (free_slot < 0) {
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
            return false;
        }
    }

    s_log.open = 1;
    return storage_msc_sync();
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
        return clear_cluster(cl);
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
            return clear_cluster(cl);
        }
        s_log.cur_cl = next;
    }
    return true;
}

static bool name11_to_str(const char name11[11], char out[13])
{
    uint8_t n = 0;
    for (uint8_t i = 0; i < 8 && name11[i] != ' '; i++) {
        out[n++] = name11[i];
    }
    out[n++] = '.';
    for (uint8_t i = 8; i < 11 && name11[i] != ' '; i++) {
        out[n++] = name11[i];
    }
    out[n] = '\0';
    return n > 1;
}

static bool log_do_rotate(void)
{
    char active[13];
    char rot_name[13];
    char name11[11];

    if (!name11_to_str(s_log.name11, active)) {
        return false;
    }
    if (!dir_update_size()) {
        return false;
    }

    /* Удалить самую старую копию */
    make_rot_name(rot_name, active, STORAGE_LOG_ROTATIONS);
    parse_name_83(rot_name, name11);
    if (!delete_by_name11(name11)) {
        return false;
    }

    /* Сдвиг: N-1 → N, …, 1 → 2 */
    for (uint8_t r = STORAGE_LOG_ROTATIONS; r > 1u; r--) {
        char from[13];
        char to[13];
        char from11[11];
        char to11[11];
        make_rot_name(from, active, (uint8_t)(r - 1u));
        make_rot_name(to, active, r);
        parse_name_83(from, from11);
        parse_name_83(to, to11);
        int free_slot = -1;
        int idx = dir_find(from11, &free_slot);
        (void)free_slot;
        if (idx >= 0) {
            /* цель не должна существовать (уже удалили max) */
            int tfree = -1;
            int tidx = dir_find(to11, &tfree);
            (void)tfree;
            if (tidx >= 0) {
                if (!delete_by_name11(to11)) {
                    return false;
                }
            }
            if (!rename_entry((uint16_t)idx, to11)) {
                return false;
            }
        }
    }

    /* Активный → …1 */
    {
        char to[13];
        char to11[11];
        make_rot_name(to, active, 1);
        parse_name_83(to, to11);
        int tfree = -1;
        int tidx = dir_find(to11, &tfree);
        (void)tfree;
        if (tidx >= 0) {
            if (!delete_by_name11(to11)) {
                return false;
            }
        }
        if (!rename_entry(s_log.dir_idx, to11)) {
            return false;
        }
    }

    /* Новый пустой активный файл */
    int free_slot = -1;
    int found = dir_find(s_log.name11, &free_slot);
    if (found >= 0) {
        if (!delete_by_name11(s_log.name11)) {
            return false;
        }
        free_slot = -1;
        found = dir_find(s_log.name11, &free_slot);
    }
    if (free_slot < 0) {
        return false;
    }
    s_log.dir_idx = (uint16_t)free_slot;
    uint8_t ent[32];
    memset(ent, 0, 32);
    memcpy(ent, s_log.name11, 11);
    ent[11] = 0x20;
    if (!dir_write_entry(s_log.dir_idx, ent)) {
        return false;
    }
    s_log.first_cl = 0;
    s_log.file_size = 0;
    s_log.cur_cl = 0;
    s_log.pos_in_file = 0;
    return storage_msc_sync();
}

bool storage_log_write(const void *data, uint16_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    if (!s_log.open || !p || len == 0) {
        return false;
    }

    if (s_log.file_size >= STORAGE_LOG_MAX_BYTES) {
        if (!log_do_rotate()) {
            return false;
        }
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
    }
    return true;
}

bool storage_log_end(void)
{
    if (!s_log.open) {
        return true;
    }
    if (!dir_update_size()) {
        s_log.open = 0;
        return false;
    }
    bool ok = storage_msc_sync();
    s_log.open = 0;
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
    if (got) {
        *got = 0;
    }
    if (!out || len == 0) {
        return false;
    }
    if (!file_open_ro(name_8_3, &first, &fsize)) {
        return false;
    }
    if (offset >= fsize || first < 2u) {
        return true; /* EOF */
    }
    uint32_t remain_file = fsize - offset;
    if (len > remain_file) {
        len = (uint16_t)remain_file;
    }

    uint32_t csize = (uint32_t)s_log.spc * 512u;
    uint16_t cl = first;
    uint32_t skip = offset;
    while (skip >= csize) {
        uint16_t next = 0;
        if (!fat16_get(cl, &next) || next < 2u || next >= 0xFFF8u) {
            return false;
        }
        cl = next;
        skip -= csize;
    }

    uint16_t done = 0;
    while (done < len) {
        uint32_t off_in_cl = skip;
        skip = 0;
        uint32_t space = csize - off_in_cl;
        uint16_t chunk = (uint16_t)(len - done);
        if (chunk > space) {
            chunk = (uint16_t)space;
        }

        uint32_t left = chunk;
        uint32_t pos = off_in_cl;
        while (left > 0) {
            uint32_t sec_in_cl = pos / 512u;
            uint32_t byte_in_sec = pos % 512u;
            uint32_t lba = cluster_lba(cl) + sec_in_cl;
            uint8_t secbuf[STORAGE_MSC_BLOCK_SIZE];
            if (!storage_msc_read(lba, secbuf, 1)) {
                return false;
            }
            uint16_t can = (uint16_t)(512u - byte_in_sec);
            if (can > left) {
                can = (uint16_t)left;
            }
            memcpy(out + done, &secbuf[byte_in_sec], can);
            done = (uint16_t)(done + can);
            left = (uint16_t)(left - can);
            pos += can;
        }

        if (done < len) {
            uint16_t next = 0;
            if (!fat16_get(cl, &next) || next < 2u || next >= 0xFFF8u) {
                break;
            }
            cl = next;
        }
    }
    if (got) {
        *got = done;
    }
    return true;
}
