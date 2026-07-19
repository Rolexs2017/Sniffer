/**
 * @file w25q128.c
 */
#include "w25q128.h"
#include "spi1_bus.h"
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

static void bus_end(void)
{
    /* После полной операции W25Q — вернуть лимит MCP (claim_mcp тоже ставит). */
    spi1_release();
}

static void bus_begin(void)
{
    HAL_GPIO_WritePin(MCP2515_CS_PORT, MCP2515_CS_PIN, GPIO_PIN_SET);
    spi1_claim_w25q();
}

static bool spi_tx(const uint8_t *p, size_t n)
{
    if (n == 0) {
        return true;
    }
    return HAL_SPI_Transmit(&hspi1, (uint8_t *)p, (uint16_t)n, 200) == HAL_OK;
}

static bool spi_rx(uint8_t *p, size_t n)
{
    if (n == 0) {
        return true;
    }
    /* Длинные блоки: запас на HAL (до ~42 МГц в USB boost) */
    uint32_t to = 50u + (uint32_t)(n / 8u);
    if (to < 200u) {
        to = 200u;
    }
    return HAL_SPI_Receive(&hspi1, p, (uint16_t)n, to) == HAL_OK;
}

static uint8_t xfer(uint8_t tx)
{
    uint8_t rx = 0;
    (void)HAL_SPI_TransmitReceive(&hspi1, &tx, &rx, 1, 50);
    return rx;
}

static void write_enable(void)
{
    uint8_t cmd = 0x06;
    cs_low();
    (void)spi_tx(&cmd, 1);
    cs_high();
}

static void w25q_soft_reset(void)
{
    cs_high();
    HAL_GPIO_WritePin(MCP2515_CS_PORT, MCP2515_CS_PIN, GPIO_PIN_SET);
    spi1_claim_w25q();
    cs_low();
    (void)xfer(0x66); /* Enable Reset */
    cs_high();
    cs_low();
    (void)xfer(0x99); /* Reset */
    cs_high();
    bus_end();
    HAL_Delay(1);
}

static bool wait_busy(uint32_t timeout_ms)
{
    uint32_t t0 = HAL_GetTick();
    for (;;) {
        uint8_t cmd = 0x05;
        uint8_t sr = 0;
        cs_low();
        if (!spi_tx(&cmd, 1) || !spi_rx(&sr, 1)) {
            cs_high();
            return false;
        }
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
    uint8_t cmd = 0x9F;
    uint8_t idb[3];
    bus_begin();
    cs_low();
    if (!spi_tx(&cmd, 1) || !spi_rx(idb, 3)) {
        cs_high();
        bus_end();
        return 0xFFFFFFFFu;
    }
    cs_high();
    bus_end();
    return ((uint32_t)idb[0] << 16) | ((uint32_t)idb[1] << 8) | (uint32_t)idb[2];
}

bool w25q_init(void)
{
    cs_high();
    HAL_GPIO_WritePin(MCP2515_CS_PORT, MCP2515_CS_PIN, GPIO_PIN_SET);
    bus_begin();
    HAL_Delay(1);

    /* Wake / release power-down */
    {
        uint8_t cmd = 0xAB;
        cs_low();
        (void)spi_tx(&cmd, 1);
        cs_high();
    }
    HAL_Delay(1);

    uint32_t id = w25q_jedec_id();
    /* Winbond W25Q128: EF4018; также другие JEDEC ≠ 0/FFFFFF */
    s_ok = (id != 0u) && (id != 0x00FFFFFFu) && (id != 0xFFFFFFFFu) &&
           (((id & 0xFFFF00u) == 0xEF4000u) || ((id >> 16) == 0xEFu) ||
            ((id & 0xFF0000u) != 0u));
    bus_end();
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
    /* Fast Read 0x0B: addr + dummy — устойчиво на ~42 МГц */
    uint8_t hdr[5] = {
        0x0B,
        (uint8_t)(addr >> 16),
        (uint8_t)(addr >> 8),
        (uint8_t)addr,
        0xFF
    };
    bus_begin();
    cs_low();
    if (!spi_tx(hdr, sizeof(hdr)) || !spi_rx(buf, len)) {
        cs_high();
        bus_end();
        return false;
    }
    cs_high();
    bus_end();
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
    uint8_t hdr[4] = {
        0x02,
        (uint8_t)(addr >> 16),
        (uint8_t)(addr >> 8),
        (uint8_t)addr
    };
    write_enable();
    cs_low();
    if (!spi_tx(hdr, sizeof(hdr)) || !spi_tx(buf, len)) {
        cs_high();
        return false;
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
    bus_begin();
    while (len > 0) {
        uint32_t page_off = addr % W25Q_PAGE_SIZE;
        size_t chunk = W25Q_PAGE_SIZE - page_off;
        if (chunk > len) {
            chunk = len;
        }
        if (!w25q_page_program(addr, buf, chunk)) {
            bus_end();
            (void)w25q_init();
            return false;
        }
        addr += (uint32_t)chunk;
        buf += chunk;
        len -= chunk;
        watchdog_kick();
    }
    bus_end();
    return true;
}

bool w25q_sector_erase(uint32_t addr)
{
    addr &= ~(W25Q_SECTOR_SIZE - 1u);
    uint8_t hdr[4] = {
        0x20,
        (uint8_t)(addr >> 16),
        (uint8_t)(addr >> 8),
        (uint8_t)addr
    };
    bus_begin();
    write_enable();
    cs_low();
    if (!spi_tx(hdr, sizeof(hdr))) {
        cs_high();
        bus_end();
        return false;
    }
    cs_high();
    if (!wait_busy(2000u)) {
        bus_end();
        (void)w25q_init();
        return false;
    }
    bus_end();
    return true;
}
