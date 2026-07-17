/**
 * @file storage_log.c
 * @brief Append-only текстовый лог в корне FAT16 на W25Q (8.3 имя).
 */
#include "storage_msc.h"
#include <string.h>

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

    uint16_t dir_idx;
    uint32_t file_size;
    uint16_t first_cl;
    uint16_t cur_cl;
    uint32_t pos_in_file;
    uint8_t  open;
} fat_log_t;

static fat_log_t s_log;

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

bool storage_log_is_open(void)
{
    return s_log.open != 0;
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

    int found = -1;
    int free_slot = -1;
    for (uint16_t i = 0; i < s_log.root_ent; i++) {
        if (!dir_read_entry(i, ent)) {
            return false;
        }
        if (ent[0] == 0x00) {
            if (free_slot < 0) {
                free_slot = (int)i;
            }
            break;
        }
        if (ent[0] == 0xE5) {
            if (free_slot < 0) {
                free_slot = (int)i;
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

bool storage_log_write(const void *data, uint16_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    if (!s_log.open || !p || len == 0) {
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
