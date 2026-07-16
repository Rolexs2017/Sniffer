/**
 * @file scan_modbus.c
 * @brief Modbus-RTU address scan on USART6 + RS485 DE.
 */
#include "scan_modbus.h"
#include "sniff_rs485.h"
#include "sniffer_config.h"
#include "main.h"
#include <string.h>

extern UART_HandleTypeDef huart6;

static uint16_t mb_crc16(const uint8_t *data, uint16_t len)
{
    uint16_t crc = 0xFFFF;
    for (uint16_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; b++) {
            if (crc & 1u) {
                crc = (uint16_t)((crc >> 1) ^ 0xA001u);
            } else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

static void de_tx(bool on)
{
    HAL_GPIO_WritePin(SNIFF_RS485_DE_PORT, SNIFF_RS485_DE_PIN,
                      on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void uart_flush_rx(void)
{
    while (__HAL_UART_GET_FLAG(&huart6, UART_FLAG_RXNE)) {
        (void)huart6.Instance->DR;
    }
    __HAL_UART_CLEAR_OREFLAG(&huart6);
}

static bool probe_addr(uint8_t addr, uint16_t timeout_ms)
{
    /* Read Holding Registers: addr, FC03, start=0, qty=1 */
    uint8_t req[8];
    req[0] = addr;
    req[1] = 0x03;
    req[2] = 0x00;
    req[3] = 0x00;
    req[4] = 0x00;
    req[5] = 0x01;
    uint16_t crc = mb_crc16(req, 6);
    req[6] = (uint8_t)(crc & 0xFF);
    req[7] = (uint8_t)(crc >> 8);

    uart_flush_rx();
    de_tx(true);
    if (HAL_UART_Transmit(&huart6, req, sizeof(req), 50) != HAL_OK) {
        de_tx(false);
        return false;
    }
    /* дождаться конца передачи */
    while (__HAL_UART_GET_FLAG(&huart6, UART_FLAG_TC) == RESET) {
    }
    de_tx(false);

    uint8_t rsp[8];
    memset(rsp, 0, sizeof(rsp));
    uint32_t t0 = HAL_GetTick();
    uint16_t got = 0;

    while ((HAL_GetTick() - t0) < timeout_ms) {
        if (__HAL_UART_GET_FLAG(&huart6, UART_FLAG_RXNE)) {
            uint8_t b = (uint8_t)(huart6.Instance->DR & 0xFF);
            if (got < sizeof(rsp)) {
                rsp[got++] = b;
            }
            /* минимальный ответ: addr+fc+bytecount+2data+crc = 7, или exception = 5 */
            if (got >= 5) {
                if (rsp[0] != addr) {
                    got = 0; /* мусор — сброс */
                    continue;
                }
                if (rsp[1] == 0x83) {
                    /* exception: 5 bytes */
                    if (got >= 5) {
                        uint16_t c = mb_crc16(rsp, 3);
                        if (rsp[3] == (uint8_t)(c & 0xFF) && rsp[4] == (uint8_t)(c >> 8)) {
                            return true; /* slave ответил */
                        }
                    }
                } else if (rsp[1] == 0x03 && got >= 7) {
                    uint8_t bc = rsp[2];
                    uint16_t need = (uint16_t)(3u + bc + 2u);
                    if (got >= need && need <= sizeof(rsp)) {
                        uint16_t c = mb_crc16(rsp, (uint16_t)(need - 2u));
                        if (rsp[need - 2] == (uint8_t)(c & 0xFF) &&
                            rsp[need - 1] == (uint8_t)(c >> 8)) {
                            return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

bool scan_modbus_run(uint8_t start, uint8_t end, uint16_t timeout_ms,
                     uint8_t *found, uint8_t *count, uint8_t max_found)
{
    if (!found || !count || max_found == 0) {
        return false;
    }
    *count = 0;
    if (start < SCAN_MB_ADDR_MIN) {
        start = SCAN_MB_ADDR_MIN;
    }
    if (end > SCAN_MB_ADDR_MAX) {
        end = SCAN_MB_ADDR_MAX;
    }
    if (start > end) {
        return false;
    }
    if (timeout_ms < 10) {
        timeout_ms = 10;
    }
    if (timeout_ms > 500) {
        timeout_ms = 500;
    }

    sniff_rs485_enable(false);
    HAL_UART_Abort_IT(&huart6);
    de_tx(false);
    uart_flush_rx();

    /* Убедиться что TX+RX активны */
    huart6.Init.Mode = UART_MODE_TX_RX;
    (void)HAL_UART_Init(&huart6);

    for (uint16_t addr = start; addr <= end; addr++) {
        if (probe_addr((uint8_t)addr, timeout_ms)) {
            if (*count < max_found) {
                found[(*count)++] = (uint8_t)addr;
            }
        }
    }

    de_tx(false);
    sniff_rs485_enable(true);
    /* IT restart — sniff_app uart_start_it будет вызван снаружи */
    return true;
}
