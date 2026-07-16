/**
 * @file storage_msc.c
 */
#include "storage_msc.h"
#include "w25q128.h"
#include <string.h>

static uint8_t s_sector_buf[W25Q_SECTOR_SIZE];
static int32_t s_cached_erase = -1;
static uint8_t s_dirty;

uint32_t storage_msc_block_count(void)
{
    return W25Q_FLASH_SIZE / STORAGE_MSC_BLOCK_SIZE;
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

bool storage_msc_ensure_fat16(void)
{
    uint8_t bpb[STORAGE_MSC_BLOCK_SIZE];
    if (!storage_msc_read(0, bpb, 1)) {
        return false;
    }
    if (bpb[510] == 0x55 && bpb[511] == 0xAA &&
        (bpb[82] == 'F' || bpb[54] == 'F')) {
        return true; /* уже есть FAT */
    }

    const uint32_t total_sec = storage_msc_block_count(); /* 32768 */
    const uint16_t reserved = 1;
    const uint8_t  num_fats = 2;
    const uint16_t root_ent = 512;
    const uint16_t spc = 8; /* 4 KB — размер erase W25Q */
    const uint16_t root_sec = (uint16_t)((root_ent * 32u + 511u) / 512u);

    uint16_t fat_sec = 32;
    for (int pass = 0; pass < 6; pass++) {
        uint32_t data_start = (uint32_t)reserved + (uint32_t)num_fats * fat_sec + root_sec;
        if (data_start >= total_sec) {
            return false;
        }
        uint32_t clusters = (total_sec - data_start) / spc;
        uint16_t need = (uint16_t)(((clusters + 2u) * 2u + 511u) / 512u);
        if (need == fat_sec) {
            break;
        }
        fat_sec = need;
    }

    memset(bpb, 0, sizeof(bpb));
    bpb[0] = 0xEB;
    bpb[1] = 0x3C;
    bpb[2] = 0x90;
    memcpy(&bpb[3], "MSDOS5.0", 8);
    put_u16(&bpb[11], 512);          /* bytes/sec */
    bpb[13] = (uint8_t)spc;
    put_u16(&bpb[14], reserved);
    bpb[16] = num_fats;
    put_u16(&bpb[17], root_ent);
    put_u16(&bpb[19], (uint16_t)total_sec); /* <65536 */
    bpb[21] = 0xF8;
    put_u16(&bpb[22], fat_sec);
    put_u16(&bpb[24], 63);
    put_u16(&bpb[26], 255);
    put_u32(&bpb[28], 0);
    put_u32(&bpb[32], 0);
    bpb[36] = 0x80;
    bpb[38] = 0x29;
    put_u32(&bpb[39], 0x534E4946u); /* serial */
    memcpy(&bpb[43], "SNIFFER    ", 11);
    memcpy(&bpb[54], "FAT16   ", 8);
    bpb[510] = 0x55;
    bpb[511] = 0xAA;

    if (!storage_msc_write(0, bpb, 1)) {
        return false;
    }

    /* FAT tables */
    uint8_t fat[STORAGE_MSC_BLOCK_SIZE];
    memset(fat, 0, sizeof(fat));
    fat[0] = 0xF8;
    fat[1] = 0xFF;
    fat[2] = 0xFF;
    fat[3] = 0xFF;

    uint32_t fat1 = reserved;
    uint32_t fat2 = reserved + fat_sec;
    for (uint16_t s = 0; s < fat_sec; s++) {
        if (s == 0) {
            if (!storage_msc_write(fat1 + s, fat, 1) ||
                !storage_msc_write(fat2 + s, fat, 1)) {
                return false;
            }
        } else {
            memset(fat, 0, sizeof(fat));
            if (!storage_msc_write(fat1 + s, fat, 1) ||
                !storage_msc_write(fat2 + s, fat, 1)) {
                return false;
            }
        }
    }

    /* Root: volume label */
    uint8_t root[STORAGE_MSC_BLOCK_SIZE];
    memset(root, 0, sizeof(root));
    memcpy(&root[0], "SNIFFER    ", 11);
    root[11] = 0x08; /* ATTR_VOLUME_ID */
    uint32_t root_lba = reserved + (uint32_t)num_fats * fat_sec;
    if (!storage_msc_write(root_lba, root, 1)) {
        return false;
    }
    memset(root, 0, sizeof(root));
    for (uint16_t s = 1; s < root_sec; s++) {
        if (!storage_msc_write(root_lba + s, root, 1)) {
            return false;
        }
    }
    return true;
}
