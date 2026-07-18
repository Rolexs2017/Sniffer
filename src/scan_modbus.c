/**
 * @file scan_modbus.c
 * @brief Modbus-RTU address scan + register map read on USART6 + RS485 DE.
 */
#include "scan_modbus.h"
#include "sniff_rs485.h"
#include "mb_rtu.h"
#include "sniffer_config.h"
#include "watchdog.h"
#include "main.h"
#include <string.h>

extern UART_HandleTypeDef huart6;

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

static bool mb_tx_req(const uint8_t *req, uint16_t req_len)
{
    uart_flush_rx();
    de_tx(true);
    if (HAL_UART_Transmit(&huart6, (uint8_t *)req, req_len, 50) != HAL_OK) {
        de_tx(false);
        return false;
    }
    uint32_t tc0 = HAL_GetTick();
    while (__HAL_UART_GET_FLAG(&huart6, UART_FLAG_TC) == RESET) {
        if ((HAL_GetTick() - tc0) > 50u) {
            de_tx(false);
            return false;
        }
    }
    de_tx(false);
    return true;
}

/** Принять ответ FC01/03/04; data_out — полезные байты после bytecount. */
static bool mb_rx_fc(uint8_t addr, uint8_t fc, uint8_t *data_out, uint8_t expect_bc,
                     uint16_t timeout_ms)
{
    uint8_t rsp[3 + 128 + 2];
    uint16_t need_max = (uint16_t)(3u + expect_bc + 2u);
    if (need_max > sizeof(rsp)) {
        return false;
    }
    memset(rsp, 0, sizeof(rsp));
    uint32_t t0 = HAL_GetTick();
    uint16_t got = 0;
    uint16_t need = 0;

    while ((HAL_GetTick() - t0) < timeout_ms) {
        if (__HAL_UART_GET_FLAG(&huart6, UART_FLAG_RXNE)) {
            uint8_t b = (uint8_t)(huart6.Instance->DR & 0xFF);
            if (got < sizeof(rsp)) {
                rsp[got++] = b;
            } else {
                return false;
            }
            if (got >= 3) {
                if (rsp[0] != addr) {
                    got = 0;
                    continue;
                }
                if (rsp[1] == (uint8_t)(fc | 0x80u)) {
                    /* exception 5 bytes */
                    if (got >= 5) {
                        uint16_t c = mb_rtu_crc16(rsp, 3);
                        if (rsp[3] == (uint8_t)(c & 0xFF) && rsp[4] == (uint8_t)(c >> 8)) {
                            return false;
                        }
                    }
                    continue;
                }
                if (rsp[1] != fc) {
                    got = 0;
                    continue;
                }
                need = (uint16_t)(3u + rsp[2] + 2u);
                if (rsp[2] != expect_bc || need > sizeof(rsp)) {
                    return false;
                }
            }
            if (need > 0 && got >= need) {
                uint16_t c = mb_rtu_crc16(rsp, (uint16_t)(need - 2u));
                if (rsp[need - 2] == (uint8_t)(c & 0xFF) &&
                    rsp[need - 1] == (uint8_t)(c >> 8)) {
                    if (data_out && expect_bc > 0) {
                        memcpy(data_out, &rsp[3], expect_bc);
                    }
                    return true;
                }
                return false;
            }
        }
    }
    return false;
}

static bool probe_addr(uint8_t addr, uint16_t timeout_ms)
{
    uint8_t req[8];
    req[0] = addr;
    req[1] = 0x03;
    req[2] = 0x00;
    req[3] = 0x00;
    req[4] = 0x00;
    req[5] = 0x01;
    uint16_t crc = mb_rtu_crc16(req, 6);
    req[6] = (uint8_t)(crc & 0xFF);
    req[7] = (uint8_t)(crc >> 8);

    if (!mb_tx_req(req, sizeof(req))) {
        return false;
    }

    /* Допускаем exception как «устройство есть» */
    uint8_t data[2];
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
            if (got >= 5) {
                if (rsp[0] != addr) {
                    got = 0;
                    continue;
                }
                if (rsp[1] == 0x83) {
                    uint16_t c = mb_rtu_crc16(rsp, 3);
                    if (rsp[3] == (uint8_t)(c & 0xFF) && rsp[4] == (uint8_t)(c >> 8)) {
                        return true;
                    }
                } else if (rsp[1] == 0x03 && got >= 7) {
                    uint8_t bc = rsp[2];
                    uint16_t need = (uint16_t)(3u + bc + 2u);
                    if (got >= need && need <= sizeof(rsp)) {
                        uint16_t c = mb_rtu_crc16(rsp, (uint16_t)(need - 2u));
                        if (rsp[need - 2] == (uint8_t)(c & 0xFF) &&
                            rsp[need - 1] == (uint8_t)(c >> 8)) {
                            (void)data;
                            return true;
                        }
                    }
                }
            }
        }
    }
    return false;
}

static bool mb_bus_begin(void)
{
    sniff_rs485_enable(false);
    HAL_UART_Abort_IT(&huart6);
    de_tx(false);
    uart_flush_rx();
    huart6.Init.Mode = UART_MODE_TX_RX;
    return HAL_UART_Init(&huart6) == HAL_OK;
}

static void mb_bus_end(void)
{
    de_tx(false);
    sniff_rs485_enable(true);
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

    if (!mb_bus_begin()) {
        return false;
    }

    for (uint16_t addr = start; addr <= end; addr++) {
        if (probe_addr((uint8_t)addr, timeout_ms)) {
            if (*count < max_found) {
                found[(*count)++] = (uint8_t)addr;
            }
        }
        if ((addr & 0x0Fu) == 0u) {
            watchdog_kick();
        }
    }

    mb_bus_end();
    return true;
}

bool scan_mb_read_map(uint8_t slave, scan_mb_map_type_t type,
                      uint16_t start, uint16_t qty,
                      void *out, uint16_t out_bytes, uint16_t timeout_ms)
{
    if (!out || qty == 0 || slave < SCAN_MB_ADDR_MIN || slave > SCAN_MB_ADDR_MAX) {
        return false;
    }
    if (timeout_ms < 20u) {
        timeout_ms = 20u;
    }
    if (timeout_ms > 500u) {
        timeout_ms = 500u;
    }

    uint8_t fc;
    uint16_t max_chunk;
    if (type == SCAN_MB_MAP_HOLDING) {
        fc = 0x03;
        max_chunk = 16u;
        if (out_bytes < (uint16_t)(qty * 2u)) {
            return false;
        }
    } else if (type == SCAN_MB_MAP_INPUT) {
        fc = 0x04;
        max_chunk = 16u;
        if (out_bytes < (uint16_t)(qty * 2u)) {
            return false;
        }
    } else if (type == SCAN_MB_MAP_COILS) {
        fc = 0x01;
        max_chunk = 64u;
        if (out_bytes < (uint16_t)((qty + 7u) / 8u)) {
            return false;
        }
        memset(out, 0, out_bytes);
    } else {
        return false;
    }

    if (!mb_bus_begin()) {
        return false;
    }

    uint16_t done = 0;
    bool ok = true;
    uint8_t *out_b = (uint8_t *)out;
    uint16_t *out_w = (uint16_t *)out;

    while (done < qty) {
        uint16_t chunk = (uint16_t)(qty - done);
        if (chunk > max_chunk) {
            chunk = max_chunk;
        }

        uint8_t req[8];
        req[0] = slave;
        req[1] = fc;
        req[2] = (uint8_t)((start + done) >> 8);
        req[3] = (uint8_t)(start + done);
        req[4] = (uint8_t)(chunk >> 8);
        req[5] = (uint8_t)chunk;
        uint16_t crc = mb_rtu_crc16(req, 6);
        req[6] = (uint8_t)(crc & 0xFF);
        req[7] = (uint8_t)(crc >> 8);

        uint8_t expect_bc;
        if (type == SCAN_MB_MAP_COILS) {
            expect_bc = (uint8_t)((chunk + 7u) / 8u);
        } else {
            expect_bc = (uint8_t)(chunk * 2u);
        }

        uint8_t data[128];
        if (!mb_tx_req(req, sizeof(req)) ||
            !mb_rx_fc(slave, fc, data, expect_bc, timeout_ms)) {
            ok = false;
            break;
        }

        if (type == SCAN_MB_MAP_COILS) {
            /* packed bits: copy into bit positions starting at done */
            for (uint16_t i = 0; i < chunk; i++) {
                uint8_t bit = (data[i / 8u] >> (i % 8u)) & 1u;
                uint16_t abs = (uint16_t)(done + i);
                if (bit) {
                    out_b[abs / 8u] |= (uint8_t)(1u << (abs % 8u));
                }
            }
        } else {
            for (uint16_t i = 0; i < chunk; i++) {
                out_w[done + i] = (uint16_t)(((uint16_t)data[i * 2u] << 8) |
                                             (uint16_t)data[i * 2u + 1u]);
            }
        }

        done = (uint16_t)(done + chunk);
        watchdog_kick();
    }

    mb_bus_end();
    return ok;
}
