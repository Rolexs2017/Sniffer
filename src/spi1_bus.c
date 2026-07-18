/**
 * @file spi1_bus.c
 */
#include "spi1_bus.h"
#include "main.h"

static uint32_t s_presc = SPI_BAUDRATEPRESCALER_8; /* как в MX_SPI1_Init */

static void spi1_set_prescaler(uint32_t presc)
{
    if (s_presc == presc) {
        return;
    }
    /* Меняем BR без полного DeInit — SPI должен быть idle (оба CS HIGH). */
    __HAL_SPI_DISABLE(&hspi1);
    MODIFY_REG(hspi1.Instance->CR1, SPI_CR1_BR_Msk, presc);
    hspi1.Init.BaudRatePrescaler = presc;
    s_presc = presc;
    __HAL_SPI_ENABLE(&hspi1);
}

void spi1_claim_w25q(void)
{
    spi1_set_prescaler(SPI1_PRESCALER_W25Q);
}

void spi1_claim_mcp(void)
{
    spi1_set_prescaler(SPI1_PRESCALER_MCP);
}
