/**
 * @file w25q128.c
 */
#include "w25q128.h"
#include "sniffer_config.h"
#include "main.h"
#include "watchdog.h"

extern SPI_HandleTypeDef hspi1;

static bool s_ok;

static void cs_low(void)
{
    HAL_GPIO_WritePin(W25Q_CS_PORT, W25Q_CS_PIN, GPIO_PIN_RESET);
}

static void cs_high(void)
{
    HAL_GPIO_WritePin(W25Q_CS_PORT, W25Q_CS_PIN, GPIO_PIN_SET);
}

static uint8_t xfer(uint8_t tx)
{
    uint8_t rx = 0;
    (void)HAL_SPI_TransmitReceive(&hspi1, &tx, &rx, 1, 50);
    return rx;
}

static void write_enable(void)
{
    cs_low();
    (void)xfer(0x06);
    cs_high();
}

static void w25q_soft_reset(void)
{
    cs_high();
    HAL_GPIO_WritePin(MCP2515_CS_PORT, MCP2515_CS_PIN, GPIO_PIN_SET);
    cs_low();
    (void)xfer(0x66); /* Enable Reset */
    cs_high();
    cs_low();
    (void)xfer(0x99); /* Reset */
    cs_high();
    HAL_Delay(1);
}

static bool wait_busy(uint32_t timeout_ms)
{
    uint32_t t0 = HAL_GetTick();
    for (;;) {
        cs_low();
        (void)xfer(0x05);
        uint8_t sr = xfer(0xFF);
        cs_high();
        if ((sr & 0x01u) == 0) {
            return true;
        }
        if ((HAL_GetTick() - t0) > timeout_ms) {
            s_ok = false;
            w25q_soft_reset();
            return false;
        }
        if (((HAL_GetTick() - t0) & 0x3Fu) == 0u) {
            watchdog_kick();
        }
    }
}

uint32_t w25q_jedec_id(void)
{
    cs_low();
    (void)xfer(0x9F);
    uint32_t id = ((uint32_t)xfer(0xFF) << 16) |
                  ((uint32_t)xfer(0xFF) << 8) |
                  (uint32_t)xfer(0xFF);
    cs_high();
    return id;
}

bool w25q_init(void)
{
    cs_high();
    HAL_GPIO_WritePin(MCP2515_CS_PORT, MCP2515_CS_PIN, GPIO_PIN_SET);
    HAL_Delay(1);

    /* Wake / release power-down */
    cs_low();
    (void)xfer(0xAB);
    cs_high();
    HAL_Delay(1);

    uint32_t id = w25q_jedec_id();
    /* Winbond W25Q128: EF4018; также другие JEDEC ≠ 0/FFFFFF */
    s_ok = (id != 0u) && (id != 0x00FFFFFFu) && (id != 0xFFFFFFFFu) &&
           (((id & 0xFFFF00u) == 0xEF4000u) || ((id >> 16) == 0xEFu) ||
            ((id & 0xFF0000u) != 0u));
    return s_ok;
}

bool w25q_is_present(void)
{
    return s_ok;
}

bool w25q_read(uint32_t addr, uint8_t *buf, size_t len)
{
    if (!buf || addr + len > W25Q_FLASH_SIZE) {
        return false;
    }
    cs_low();
    (void)xfer(0x03);
    (void)xfer((uint8_t)(addr >> 16));
    (void)xfer((uint8_t)(addr >> 8));
    (void)xfer((uint8_t)addr);
    for (size_t i = 0; i < len; i++) {
        buf[i] = xfer(0xFF);
    }
    cs_high();
    return true;
}

static bool w25q_page_program(uint32_t addr, const uint8_t *buf, size_t len)
{
    if (!buf || len == 0 || len > W25Q_PAGE_SIZE) {
        return false;
    }
    if ((addr % W25Q_PAGE_SIZE) + len > W25Q_PAGE_SIZE) {
        return false; /* не пересекать границу страницы */
    }
    write_enable();
    cs_low();
    (void)xfer(0x02);
    (void)xfer((uint8_t)(addr >> 16));
    (void)xfer((uint8_t)(addr >> 8));
    (void)xfer((uint8_t)addr);
    for (size_t i = 0; i < len; i++) {
        (void)xfer(buf[i]);
    }
    cs_high();
    if (!wait_busy(200u)) {
        return false;
    }
    return true;
}

bool w25q_write(uint32_t addr, const uint8_t *buf, size_t len)
{
    if (!buf || len == 0 || addr + len > W25Q_FLASH_SIZE) {
        return false;
    }
    while (len > 0) {
        uint32_t page_off = addr % W25Q_PAGE_SIZE;
        size_t chunk = W25Q_PAGE_SIZE - page_off;
        if (chunk > len) {
            chunk = len;
        }
        if (!w25q_page_program(addr, buf, chunk)) {
            (void)w25q_init();
            return false;
        }
        addr += (uint32_t)chunk;
        buf += chunk;
        len -= chunk;
        watchdog_kick();
    }
    return true;
}

bool w25q_sector_erase(uint32_t addr)
{
    addr &= ~(W25Q_SECTOR_SIZE - 1u);
    write_enable();
    cs_low();
    (void)xfer(0x20);
    (void)xfer((uint8_t)(addr >> 16));
    (void)xfer((uint8_t)(addr >> 8));
    (void)xfer((uint8_t)addr);
    cs_high();
    if (!wait_busy(2000u)) {
        (void)w25q_init();
        return false;
    }
    return true;
}
