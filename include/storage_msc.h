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
bool     storage_msc_ensure_fat16(void); /* разметка, если нет FAT */
bool     storage_msc_format(void);       /* принудительная переразметка */
bool     storage_msc_get_space(storage_msc_space_t *out);

#ifdef __cplusplus
}
#endif

#endif /* STORAGE_MSC_H */
