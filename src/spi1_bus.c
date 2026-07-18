/**
 * @file spi1_bus.c
 */
#include "spi1_bus.h"
#include "main.h"

static uint32_t s_presc = SPI_BAUDRATEPRESCALER_8; /* как в MX_SPI1_Init */
static uint8_t  s_boost;
static uint8_t  s_owner; /* 0=none 1=w25q 2=mcp */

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
    s_owner = 1u;
    spi1_set_prescaler(s_boost ? SPI1_PRESCALER_W25Q_USB : SPI1_PRESCALER_W25Q);
}

void spi1_claim_mcp(void)
{
    if (s_boost) {
        /* USB владеет flash — не роняем SPI до скорости MCP */
        return;
    }
    s_owner = 2u;
    spi1_set_prescaler(SPI1_PRESCALER_MCP);
}

void spi1_release(void)
{
    /* После W25Q вернуть лимит MCP, чтобы sniff_can не работал на 21 МГц */
    if (s_boost) {
        return;
    }
    if (s_owner == 1u) {
        s_owner = 0;
        spi1_set_prescaler(SPI1_PRESCALER_MCP);
    }
}

void spi1_w25q_boost(bool on)
{
    s_boost = on ? 1u : 0u;
    spi1_set_prescaler(s_boost ? SPI1_PRESCALER_W25Q_USB : SPI1_PRESCALER_W25Q);
    if (!s_boost) {
        s_owner = 0;
    }
}

bool spi1_w25q_boost_active(void)
{
    return s_boost != 0;
}
