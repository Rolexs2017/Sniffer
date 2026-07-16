/**
 * @file w25q128.h
 * @brief Драйвер W25Q128 на SPI1 (низ платы BlackPill).
 */
#ifndef W25Q128_H
#define W25Q128_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define W25Q_PAGE_SIZE      256u
#define W25Q_SECTOR_SIZE    4096u
#define W25Q_FLASH_SIZE     (16u * 1024u * 1024u) /* 128 Mbit */

bool     w25q_init(void);
uint32_t w25q_jedec_id(void); /* 0xEF4018 typical for W25Q128 */
bool     w25q_read(uint32_t addr, uint8_t *buf, size_t len);
bool     w25q_page_program(uint32_t addr, const uint8_t *buf, size_t len);
bool     w25q_write(uint32_t addr, const uint8_t *buf, size_t len); /* page-aligned chunks */
bool     w25q_sector_erase(uint32_t addr);
bool     w25q_is_present(void);

#ifdef __cplusplus
}
#endif

#endif /* W25Q128_H */
