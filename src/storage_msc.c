/**
 * @file storage_msc.c
 * @brief Блоки 512 B на W25Q + MBR + FAT16 (разметка до USB connect).
 */
#include "storage_msc.h"
#include "w25q128.h"
#include "watchdog.h"
#include <string.h>

static uint8_t s_sector_buf[W25Q_SECTOR_SIZE];
static int32_t s_cached_erase = -1;
static uint8_t s_dirty;

/* Раздел начинается с LBA 64 — привычно для Windows */
#define PART_START_LBA       64u
/* FAT16: >= 4085 кластеров; при spc=8 на W25Q128 получается ~4078 → Windows ломается */
#define FAT16_MIN_CLUSTERS   4085u

uint32_t storage_msc_block_count(void)
{
    /* Последний erase-сектор (4 KB) зарезервирован под ui_settings. */
    return (W25Q_FLASH_SIZE - W25Q_SECTOR_SIZE) / STORAGE_MSC_BLOCK_SIZE;
}

static bool flush_cache(void)
{
    if (s_cached_erase < 0 || !s_dirty) {
        return true;
    }
    uint32_t addr = (uint32_t)s_cached_erase * W25Q_SECTOR_SIZE;
    if (!w25q_sector_erase(addr)) {
        return false;
    }
    if (!w25q_write(addr, s_sector_buf, W25Q_SECTOR_SIZE)) {
        return false;
    }
    s_dirty = 0;
    return true;
}

static bool load_erase_block(uint32_t erase_idx)
{
    if ((int32_t)erase_idx == s_cached_erase) {
        return true;
    }
    if (!flush_cache()) {
        return false;
    }
    uint32_t addr = erase_idx * W25Q_SECTOR_SIZE;
    if (!w25q_read(addr, s_sector_buf, W25Q_SECTOR_SIZE)) {
        return false;
    }
    s_cached_erase = (int32_t)erase_idx;
    s_dirty = 0;
    return true;
}

bool storage_msc_read(uint32_t lba, uint8_t *buf, uint32_t count)
{
    if (!buf || count == 0) {
        return false;
    }
    uint32_t max = storage_msc_block_count();
    if (lba + count > max) {
        return false;
    }
    for (uint32_t i = 0; i < count; i++) {
        uint32_t abs = lba + i;
        uint32_t erase_idx = (abs * STORAGE_MSC_BLOCK_SIZE) / W25Q_SECTOR_SIZE;
        uint32_t off = (abs * STORAGE_MSC_BLOCK_SIZE) % W25Q_SECTOR_SIZE;
        if (!load_erase_block(erase_idx)) {
            return false;
        }
        memcpy(buf + i * STORAGE_MSC_BLOCK_SIZE, s_sector_buf + off, STORAGE_MSC_BLOCK_SIZE);
    }
    return true;
}

bool storage_msc_write(uint32_t lba, const uint8_t *buf, uint32_t count)
{
    if (!storage_msc_write_cached(lba, buf, count)) {
        return false;
    }
    return flush_cache();
}

bool storage_msc_write_cached(uint32_t lba, const uint8_t *buf, uint32_t count)
{
    if (!buf || count == 0) {
        return false;
    }
    uint32_t max = storage_msc_block_count();
    if (lba + count > max) {
        return false;
    }
    for (uint32_t i = 0; i < count; i++) {
        uint32_t abs = lba + i;
        uint32_t erase_idx = (abs * STORAGE_MSC_BLOCK_SIZE) / W25Q_SECTOR_SIZE;
        uint32_t off = (abs * STORAGE_MSC_BLOCK_SIZE) % W25Q_SECTOR_SIZE;
        if (!load_erase_block(erase_idx)) {
            return false;
        }
        memcpy(s_sector_buf + off, buf + i * STORAGE_MSC_BLOCK_SIZE, STORAGE_MSC_BLOCK_SIZE);
        s_dirty = 1;
    }
    return true;
}

bool storage_msc_read_bytes(uint32_t lba, uint32_t offset, uint8_t *buf, uint32_t len)
{
    if (!buf || len == 0 || offset >= STORAGE_MSC_BLOCK_SIZE) {
        return false;
    }
    uint32_t max = storage_msc_block_count();
    if (lba >= max) {
        return false;
    }
    uint32_t avail = (max - lba) * STORAGE_MSC_BLOCK_SIZE;
    if (offset >= avail || len > (avail - offset)) {
        return false;
    }

    while (len > 0) {
        uint32_t erase_idx = (lba * STORAGE_MSC_BLOCK_SIZE) / W25Q_SECTOR_SIZE;
        uint32_t erase_off = (lba * STORAGE_MSC_BLOCK_SIZE) % W25Q_SECTOR_SIZE + offset;
        uint32_t in_erase = W25Q_SECTOR_SIZE - erase_off;
        uint32_t chunk = in_erase;
        if (chunk > len) {
            chunk = len;
        }

        /* Уже в кэше — без лишнего SPI */
        if ((int32_t)erase_idx == s_cached_erase) {
            memcpy(buf, s_sector_buf + erase_off, chunk);
        } else if (!s_dirty) {
            /* Прямое чтение нужного куска (не тянем весь 4K erase-блок) */
            uint32_t addr = erase_idx * W25Q_SECTOR_SIZE + erase_off;
            if (!w25q_read(addr, buf, chunk)) {
                return false;
            }
        } else {
            if (!load_erase_block(erase_idx)) {
                return false;
            }
            memcpy(buf, s_sector_buf + erase_off, chunk);
        }

        buf += chunk;
        len -= chunk;
        /* Сдвиг LBA/offset по байтам */
        {
            uint32_t abs = lba * STORAGE_MSC_BLOCK_SIZE + offset + chunk;
            lba = abs / STORAGE_MSC_BLOCK_SIZE;
            offset = abs % STORAGE_MSC_BLOCK_SIZE;
        }
    }
    return true;
}

bool storage_msc_write_bytes(uint32_t lba, uint32_t offset, const uint8_t *buf, uint32_t len)
{
    if (!buf || len == 0 || offset >= STORAGE_MSC_BLOCK_SIZE) {
        return false;
    }
    uint32_t max = storage_msc_block_count();
    if (lba >= max) {
        return false;
    }
    uint32_t avail = (max - lba) * STORAGE_MSC_BLOCK_SIZE;
    if (offset >= avail || len > (avail - offset)) {
        return false;
    }

    while (len > 0) {
        uint32_t erase_idx = (lba * STORAGE_MSC_BLOCK_SIZE) / W25Q_SECTOR_SIZE;
        uint32_t erase_off = (lba * STORAGE_MSC_BLOCK_SIZE) % W25Q_SECTOR_SIZE + offset;
        uint32_t chunk = STORAGE_MSC_BLOCK_SIZE - offset;
        if (chunk > len) {
            chunk = len;
        }
        if (!load_erase_block(erase_idx)) {
            return false;
        }
        memcpy(s_sector_buf + erase_off, buf, chunk);
        s_dirty = 1;
        buf += chunk;
        len -= chunk;
        lba++;
        offset = 0;
    }
    /* Flush на SCSI SYNC / usb_msc_stop — не erase на каждый 512 B */
    return true;
}

bool storage_msc_sync(void)
{
    return flush_cache();
}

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

static bool write_zero_sectors(uint32_t lba, uint32_t count)
{
    if (count == 0) {
        return true;
    }
    uint8_t z[STORAGE_MSC_BLOCK_SIZE];
    memset(z, 0, sizeof(z));
    for (uint32_t i = 0; i < count; i++) {
        if (!storage_msc_write(lba + i, z, 1)) {
            return false;
        }
        if ((i & 7u) == 0u) {
            watchdog_kick();
        }
    }
    return true;
}

static bool fat16_looks_valid(uint32_t boot_lba)
{
    uint8_t b[STORAGE_MSC_BLOCK_SIZE];
    if (!storage_msc_read(boot_lba, b, 1)) {
        return false;
    }
    if (b[510] != 0x55 || b[511] != 0xAA) {
        return false;
    }
    /* bytes/sec == 512, FAT16 string */
    if (b[11] != 0x00 || b[12] != 0x02) {
        return false;
    }
    if (!(b[54] == 'F' && b[55] == 'A' && b[56] == 'T')) {
        return false;
    }
    return true;
}

static bool mbr_looks_valid(void)
{
    uint8_t m[STORAGE_MSC_BLOCK_SIZE];
    if (!storage_msc_read(0, m, 1)) {
        return false;
    }
    if (m[510] != 0x55 || m[511] != 0xAA) {
        return false;
    }
    /* partition 0: bootable optional, type FAT16 LBA 0x0E or 0x06 */
    uint8_t ptype = m[450];
    if (ptype != 0x0E && ptype != 0x06 && ptype != 0x04) {
        return false;
    }
    uint32_t start = (uint32_t)m[454] | ((uint32_t)m[455] << 8) |
                     ((uint32_t)m[456] << 16) | ((uint32_t)m[457] << 24);
    return start == PART_START_LBA && fat16_looks_valid(start);
}

static bool write_mbr(uint32_t part_sectors)
{
    uint8_t m[STORAGE_MSC_BLOCK_SIZE];
    memset(m, 0, sizeof(m));

    /* Partition 0 @ 446 */
    m[446] = 0x00;          /* not bootable */
    m[447] = 0x01;          /* CHS start dummy */
    m[448] = 0x01;
    m[449] = 0x00;
    m[450] = 0x0E;          /* FAT16 LBA */
    m[451] = 0xFE;          /* CHS end dummy */
    m[452] = 0xFF;
    m[453] = 0xFF;
    put_u32(&m[454], PART_START_LBA);
    put_u32(&m[458], part_sectors);

    m[510] = 0x55;
    m[511] = 0xAA;
    return storage_msc_write(0, m, 1);
}

static bool write_fat16_volume(uint32_t boot_lba, uint32_t vol_sectors)
{
    const uint16_t reserved = 1;
    const uint8_t  num_fats = 2;
    const uint16_t root_ent = 512;
    const uint16_t spc = 4; /* 2 KB cluster — иначе <4085 кластеров (невалидный FAT16) */
    const uint16_t root_sec = (uint16_t)((root_ent * 32u + 511u) / 512u);

    uint16_t fat_sec = 32;
    for (int pass = 0; pass < 8; pass++) {
        uint32_t data_start = (uint32_t)reserved + (uint32_t)num_fats * fat_sec + root_sec;
        if (data_start >= vol_sectors) {
            return false;
        }
        uint32_t clusters = (vol_sectors - data_start) / spc;
        if (clusters < 0xFF5u) {
            /* FAT16 needs >= 4085 clusters ideally; smaller still mounts as FAT12/16 */
        }
        uint16_t need = (uint16_t)(((clusters + 2u) * 2u + 511u) / 512u);
        if (need < 1) {
            need = 1;
        }
        if (need == fat_sec) {
            break;
        }
        fat_sec = need;
    }

    uint8_t bpb[STORAGE_MSC_BLOCK_SIZE];
    memset(bpb, 0, sizeof(bpb));
    bpb[0] = 0xEB;
    bpb[1] = 0x3C;
    bpb[2] = 0x90;
    memcpy(&bpb[3], "MSDOS5.0", 8);
    put_u16(&bpb[11], 512);
    bpb[13] = (uint8_t)spc;
    put_u16(&bpb[14], reserved);
    bpb[16] = num_fats;
    put_u16(&bpb[17], root_ent);
    if (vol_sectors < 0x10000u) {
        put_u16(&bpb[19], (uint16_t)vol_sectors);
        put_u32(&bpb[32], 0);
    } else {
        put_u16(&bpb[19], 0);
        put_u32(&bpb[32], vol_sectors);
    }
    bpb[21] = 0xF0; /* removable */
    put_u16(&bpb[22], fat_sec);
    put_u16(&bpb[24], 32);  /* sectors/track */
    put_u16(&bpb[26], 64);  /* heads */
    put_u32(&bpb[28], PART_START_LBA); /* hidden sectors */
    bpb[36] = 0x00; /* drive number for removable */
    bpb[38] = 0x29;
    put_u32(&bpb[39], 0x534E4946u);
    memcpy(&bpb[43], "SNIFFER    ", 11);
    memcpy(&bpb[54], "FAT16   ", 8);
    bpb[510] = 0x55;
    bpb[511] = 0xAA;

    if (!storage_msc_write(boot_lba, bpb, 1)) {
        return false;
    }

    uint8_t fat[STORAGE_MSC_BLOCK_SIZE];
    uint32_t fat1 = boot_lba + reserved;
    uint32_t fat2 = fat1 + fat_sec;

    for (uint16_t s = 0; s < fat_sec; s++) {
        memset(fat, 0, sizeof(fat));
        if (s == 0) {
            fat[0] = 0xF0;
            fat[1] = 0xFF;
            fat[2] = 0xFF;
            fat[3] = 0xFF;
        }
        if (!storage_msc_write(fat1 + s, fat, 1) ||
            !storage_msc_write(fat2 + s, fat, 1)) {
            return false;
        }
        if ((s & 3u) == 0u) {
            watchdog_kick();
        }
    }

    uint32_t root_lba = fat2 + fat_sec;
    uint8_t root[STORAGE_MSC_BLOCK_SIZE];
    memset(root, 0, sizeof(root));
    memcpy(&root[0], "SNIFFER    ", 11);
    root[11] = 0x08;
    if (!storage_msc_write(root_lba, root, 1)) {
        return false;
    }
    return write_zero_sectors(root_lba + 1, root_sec > 1 ? (uint32_t)(root_sec - 1) : 0);
}

bool storage_msc_ensure_fat16(void)
{
    if (mbr_looks_valid()) {
        return true;
    }
    return storage_msc_format();
}

bool storage_msc_format(void)
{
    uint32_t total = storage_msc_block_count();
    if (total <= PART_START_LBA + 256u) {
        return false;
    }
    uint32_t part_sectors = total - PART_START_LBA;

    if (!write_zero_sectors(0, 8)) {
        return false;
    }
    if (!write_mbr(part_sectors)) {
        return false;
    }
    if (!write_fat16_volume(PART_START_LBA, part_sectors)) {
        return false;
    }
    return mbr_looks_valid();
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

static uint32_t fat16_cluster_count_from_bpb(uint32_t boot_lba)
{
    uint8_t b[STORAGE_MSC_BLOCK_SIZE];

    if (!storage_msc_read(boot_lba, b, 1) || b[510] != 0x55 || b[511] != 0xAA) {
        return 0;
    }
    if (!(b[54] == 'F' && b[55] == 'A' && b[56] == 'T')) {
        return 0;
    }
    if (get_u16(&b[11]) != 512 || b[13] == 0 || b[16] == 0) {
        return 0;
    }
    uint16_t fat_sec = get_u16(&b[22]);
    if (fat_sec == 0) {
        return 0;
    }
    uint32_t vol = get_u16(&b[19]) ? get_u16(&b[19]) : get_u32(&b[32]);
    uint16_t root_ent = get_u16(&b[17]);
    uint16_t reserved = get_u16(&b[14]);
    uint8_t nfats = b[16];
    uint8_t spc = b[13];
    uint32_t root_sec = ((uint32_t)root_ent * 32u + 511u) / 512u;
    uint32_t data_start = (uint32_t)reserved + (uint32_t)nfats * fat_sec + root_sec;

    if (data_start >= vol) {
        return 0;
    }
    return (vol - data_start) / spc;
}

bool storage_msc_fat16_windows_ok(void)
{
    uint8_t m[STORAGE_MSC_BLOCK_SIZE];

    if (!mbr_looks_valid() || !storage_msc_read(0, m, 1)) {
        return false;
    }
    uint32_t boot = get_u32(&m[454]);
    if (boot == 0) {
        boot = PART_START_LBA;
    }
    return fat16_cluster_count_from_bpb(boot) >= FAT16_MIN_CLUSTERS;
}

bool storage_msc_get_space(storage_msc_space_t *out)
{
    if (!out) {
        return false;
    }
    memset(out, 0, sizeof(*out));

    uint8_t m[STORAGE_MSC_BLOCK_SIZE];
    if (!storage_msc_read(0, m, 1) || m[510] != 0x55 || m[511] != 0xAA) {
        return false;
    }

    uint32_t boot_lba = 0;
    uint8_t ptype = m[450];
    if (ptype == 0x0E || ptype == 0x06 || ptype == 0x04 || ptype == 0x0B || ptype == 0x0C) {
        boot_lba = get_u32(&m[454]);
    } else if (m[54] == 'F' && m[55] == 'A') {
        boot_lba = 0; /* superfloppy */
    } else {
        return false;
    }

    uint8_t b[STORAGE_MSC_BLOCK_SIZE];
    if (!storage_msc_read(boot_lba, b, 1)) {
        return false;
    }
    if (b[510] != 0x55 || b[511] != 0xAA) {
        return false;
    }

    uint16_t bps = get_u16(&b[11]);
    uint8_t spc = b[13];
    uint16_t reserved = get_u16(&b[14]);
    uint8_t nfats = b[16];
    uint16_t root_ent = get_u16(&b[17]);
    uint16_t fat_sec16 = get_u16(&b[22]);
    uint32_t tot16 = get_u16(&b[19]);
    uint32_t tot32 = get_u32(&b[32]);
    uint32_t fat_sec32 = get_u32(&b[36]); /* FAT32 only if fat_sec16==0 */

    if (bps != 512 || spc == 0 || nfats == 0) {
        return false;
    }

    uint32_t vol_sec = tot16 ? tot16 : tot32;
    uint32_t fat_sec = fat_sec16 ? fat_sec16 : fat_sec32;
    if (vol_sec == 0 || fat_sec == 0) {
        return false;
    }

    uint32_t root_sec = ((uint32_t)root_ent * 32u + (bps - 1u)) / bps;
    uint32_t data_start = (uint32_t)reserved + (uint32_t)nfats * fat_sec + root_sec;
    if (data_start >= vol_sec) {
        return false;
    }
    uint32_t data_sec = vol_sec - data_start;
    uint32_t clusters = data_sec / spc;
    if (clusters < 2) {
        return false;
    }

    uint32_t fat1 = boot_lba + reserved;
    uint32_t free_cl = 0;
    uint32_t max_cl = clusters + 1u; /* last valid cluster index */
    bool is_fat32 = (fat_sec16 == 0);

    if (is_fat32) {
        for (uint32_t s = 0; s < fat_sec; s++) {
            uint8_t fs[STORAGE_MSC_BLOCK_SIZE];
            if (!storage_msc_read(fat1 + s, fs, 1)) {
                return false;
            }
            for (uint32_t i = 0; i < bps; i += 4) {
                uint32_t cl = (s * (bps / 4u)) + (i / 4u);
                if (cl < 2u || cl > max_cl) {
                    continue;
                }
                uint32_t e = get_u32(&fs[i]) & 0x0FFFFFFFu;
                if (e == 0) {
                    free_cl++;
                }
            }
        }
    } else {
        for (uint32_t s = 0; s < fat_sec; s++) {
            uint8_t fs[STORAGE_MSC_BLOCK_SIZE];
            if (!storage_msc_read(fat1 + s, fs, 1)) {
                return false;
            }
            for (uint32_t i = 0; i < bps; i += 2) {
                uint32_t cl = (s * (bps / 2u)) + (i / 2u);
                if (cl < 2u || cl > max_cl) {
                    continue;
                }
                uint16_t e = get_u16(&fs[i]);
                if (e == 0) {
                    free_cl++;
                }
            }
        }
    }

    out->total_bytes = clusters * (uint32_t)spc * bps;
    out->free_bytes = free_cl * (uint32_t)spc * bps;
    out->ok = true;
    return true;
}
