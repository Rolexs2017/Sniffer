/**
 * @file spi1_bus.h
 * @brief Общий SPI1: W25Q (быстро) и MCP2515 (≤10 МГц).
 */
#ifndef SPI1_BUS_H
#define SPI1_BUS_H

#include "stm32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

/* APB2=84 МГц: /2 → 42 МГц (W25Q Fast Read), /8 → 10.5 МГц (MCP2515 max) */
#ifndef SPI1_PRESCALER_W25Q
#define SPI1_PRESCALER_W25Q  SPI_BAUDRATEPRESCALER_2
#endif
#ifndef SPI1_PRESCALER_MCP
#define SPI1_PRESCALER_MCP   SPI_BAUDRATEPRESCALER_8
#endif

void spi1_claim_w25q(void);
void spi1_claim_mcp(void);

#ifdef __cplusplus
}
#endif

#endif /* SPI1_BUS_H */
