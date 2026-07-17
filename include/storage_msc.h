/**
 * @file storage_msc.h
 * @brief Блоковое хранилище 512 B поверх W25Q (RMW 4 KB) + FAT16 seed.
 */
#ifndef STORAGE_MSC_H
#define STORAGE_MSC_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define STORAGE_MSC_BLOCK_SIZE  512u

typedef struct {
    uint32_t total_bytes;
    uint32_t free_bytes;
    bool     ok;
} storage_msc_space_t;

uint32_t storage_msc_block_count(void);
bool     storage_msc_read(uint32_t lba, uint8_t *buf, uint32_t count);
bool     storage_msc_write(uint32_t lba, const uint8_t *buf, uint32_t count);
bool     storage_msc_write_cached(uint32_t lba, const uint8_t *buf, uint32_t count); /* без erase flush */
bool     storage_msc_sync(void);
bool     storage_msc_ensure_fat16(void); /* разметка, если нет FAT */
bool     storage_msc_format(void);       /* принудительная переразметка */
bool     storage_msc_get_space(storage_msc_space_t *out);

/* Простой append-лог в корне FAT16 (8.3), напр. "MBLOG.TXT" */
bool     storage_log_begin(const char *name_8_3);
bool     storage_log_write(const void *data, uint16_t len);
bool     storage_log_end(void);
bool     storage_log_is_open(void);

#ifdef __cplusplus
}
#endif

#endif /* STORAGE_MSC_H */
