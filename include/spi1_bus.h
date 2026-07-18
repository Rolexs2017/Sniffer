/**
 * @file spi1_bus.h
 * @brief Общий SPI1: W25Q (быстро) и MCP2515 (≤10 МГц).
 */
#ifndef SPI1_BUS_H
#define SPI1_BUS_H

#include "stm32f4xx_hal.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* APB2=84 МГц:
 *  /2 → 42 МГц — макс. для SPI1 master (W25Q Fast Read 0x0B)
 *  /4 → 21 МГц — обычная работа рядом с MCP
 *  /8 → 10.5 МГц — лимит MCP2515
 */
#ifndef SPI1_PRESCALER_W25Q
#define SPI1_PRESCALER_W25Q      SPI_BAUDRATEPRESCALER_4
#endif
#ifndef SPI1_PRESCALER_W25Q_USB
#define SPI1_PRESCALER_W25Q_USB  SPI_BAUDRATEPRESCALER_2
#endif
#ifndef SPI1_PRESCALER_MCP
#define SPI1_PRESCALER_MCP       SPI_BAUDRATEPRESCALER_8
#endif

void spi1_claim_w25q(void);
void spi1_claim_mcp(void);
/** После транзакции W25Q — вернуть прескалер MCP (если не USB boost). */
void spi1_release(void);

/** USB MSC: SPI1 на максимум, MCP не снижает скорость. */
void spi1_w25q_boost(bool on);
bool spi1_w25q_boost_active(void);

#ifdef __cplusplus
}
#endif

#endif /* SPI1_BUS_H */
