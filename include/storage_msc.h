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

uint32_t storage_msc_block_count(void);
bool     storage_msc_read(uint32_t lba, uint8_t *buf, uint32_t count);
bool     storage_msc_write(uint32_t lba, const uint8_t *buf, uint32_t count);
bool     storage_msc_ensure_fat16(void); /* однократная разметка, если нет FAT */

#ifdef __cplusplus
}
#endif

#endif /* STORAGE_MSC_H */
