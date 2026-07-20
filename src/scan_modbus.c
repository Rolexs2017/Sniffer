/**
 * @file scan_modbus.c
 * @brief Modbus-RTU address scan + register map read on USART6 + RS485 DE.
 */
#include "scan_modbus.h"
#include "sniff_app.h"
#include "sniff_rs485.h"
#include "mb_rtu.h"
#include "sniffer_config.h"
#include "watchdog.h"
#include "main.h"
#include <string.h>

extern UART_HandleTypeDef huart6;

static void scan_wdt_kick(void)
{
    watchdog_kick();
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

static bool mb_tx_req(const uint8_t *req, uint16_t req_len)
{
    uart_flush_rx();
    de_tx(true);
    /* DE до первого бита + после TC — иначе MAX3485 не выдаёт/обрезает кадр */
    sniff_rs485_turnaround_delay();

    if (HAL_UART_Transmit(&huart6, (uint8_t *)req, req_len, 100) != HAL_OK) {
        de_tx(false);
        return false;
    }
    uint32_t tc0 = HAL_GetTick();
    while (__HAL_UART_GET_FLAG(&huart6, UART_FLAG_TC) == RESET) {
        scan_wdt_kick();
        if ((HAL_GetTick() - tc0) > 100u) {
            de_tx(false);
            return false;
        }
    }
    sniff_rs485_turnaround_delay();
    de_tx(false);
    sniff_rs485_turnaround_delay();
    uart_flush_rx();
    return true;
}

/** Принять ответ FC01/03/04; data_out — полезные байты после bytecount.
 *  accept_exc: true — exception с валидным CRC считается успехом (probe). */
static bool mb_rx_fc(uint8_t addr, uint8_t fc, uint8_t *data_out, uint8_t expect_bc,
                     uint16_t timeout_ms, bool accept_exc)
{
    uint8_t rsp[3 + 128 + 2];
    uint16_t need_max = (uint16_t)(3u + expect_bc + 2u);
    if (need_max > sizeof(rsp) && !accept_exc) {
        return false;
    }
    memset(rsp, 0, sizeof(rsp));
    uint32_t t0 = HAL_GetTick();
    uint16_t got = 0;
    uint16_t need = 0;

    while ((HAL_GetTick() - t0) < timeout_ms) {
        scan_wdt_kick();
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
                    if (got >= 5) {
                        uint16_t c = mb_rtu_crc16(rsp, 3);
                        if (rsp[3] == (uint8_t)(c & 0xFF) && rsp[4] == (uint8_t)(c >> 8)) {
                            return accept_exc;
                        }
                    }
                    continue;
                }
                if (rsp[1] != fc) {
                    got = 0;
                    continue;
                }
                need = (uint16_t)(3u + rsp[2] + 2u);
                if ((!accept_exc && rsp[2] != expect_bc) || need > sizeof(rsp)) {
                    return false;
                }
            }
            if (need > 0 && got >= need) {
                uint16_t c = mb_rtu_crc16(rsp, (uint16_t)(need - 2u));
                if (rsp[need - 2] == (uint8_t)(c & 0xFF) &&
                    rsp[need - 1] == (uint8_t)(c >> 8)) {
                    uint8_t bc = rsp[2];
                    if (data_out && bc > 0) {
                        memcpy(data_out, &rsp[3], bc);
                    }
                    return true;
                }
                return false;
            }
        }
    }
    return false;
}

/** Любой валидный RTU-ответ с addr (FC03/04/11, exception тоже). */
static bool mb_rx_any(uint8_t addr, uint16_t timeout_ms, bool accept_exc)
{
    uint8_t rsp[128];
    uint16_t got = 0;
    uint16_t need = 0;
    uint32_t t0 = HAL_GetTick();

    while ((HAL_GetTick() - t0) < timeout_ms) {
        scan_wdt_kick();
        if (__HAL_UART_GET_FLAG(&huart6, UART_FLAG_RXNE)) {
            uint8_t b = (uint8_t)(huart6.Instance->DR & 0xFF);
            if (got < sizeof(rsp)) {
                rsp[got++] = b;
            } else {
                return false;
            }
            if (got >= 2u) {
                if (rsp[0] != addr) {
                    got = 0;
                    continue;
                }
                if (rsp[1] & 0x80u) {
                    need = 5u;
                } else if (got >= 3u) {
                    need = (uint16_t)(3u + rsp[2] + 2u);
                    if (need > sizeof(rsp)) {
                        return false;
                    }
                }
            }
            if (need > 0u && got >= need) {
                uint16_t c = mb_rtu_crc16(rsp, (uint16_t)(need - 2u));
                if (rsp[need - 2u] != (uint8_t)(c & 0xFFu) ||
                    rsp[need - 1u] != (uint8_t)(c >> 8)) {
                    return false;
                }
                if ((rsp[1] & 0x80u) != 0u) {
                    return accept_exc;
                }
                return true;
            }
        }
    }
    return false;
}

static bool probe_fc_reg(uint8_t addr, uint8_t fc, uint16_t reg, uint16_t timeout_ms)
{
    uint8_t req[8];
    req[0] = addr;
    req[1] = fc;
    req[2] = (uint8_t)(reg >> 8);
    req[3] = (uint8_t)reg;
    req[4] = 0x00;
    req[5] = 0x01;
    uint16_t crc = mb_rtu_crc16(req, 6);
    req[6] = (uint8_t)(crc & 0xFF);
    req[7] = (uint8_t)(crc >> 8);

    if (!mb_tx_req(req, sizeof(req))) {
        return false;
    }
    return mb_rx_any(addr, timeout_ms, true);
}

static bool probe_report_id(uint8_t addr, uint16_t timeout_ms)
{
    uint8_t req[4];
    req[0] = addr;
    req[1] = 0x11;
    uint16_t crc = mb_rtu_crc16(req, 2);
    req[2] = (uint8_t)(crc & 0xFF);
    req[3] = (uint8_t)(crc >> 8);

    if (!mb_tx_req(req, sizeof(req))) {
        return false;
    }
    return mb_rx_any(addr, timeout_ms, true);
}

static bool probe_addr(uint8_t addr, uint16_t timeout_ms)
{
    static const uint16_t regs[] = { 0u, 1u, 0x0064u };
    static const uint8_t fcs[] = { 0x03, 0x04 };

    for (uint8_t fi = 0; fi < sizeof(fcs); fi++) {
        for (uint8_t ri = 0; ri < sizeof(regs) / sizeof(regs[0]); ri++) {
            if (probe_fc_reg(addr, fcs[fi], regs[ri], timeout_ms)) {
                return true;
            }
            scan_wdt_kick();
            sniff_rs485_turnaround_delay();
        }
    }
    if (probe_report_id(addr, timeout_ms)) {
        return true;
    }
    return false;
}

static bool mb_bus_begin(void)
{
    sniff_rs485_enable(false);
    HAL_UART_Abort_IT(&huart6);
    de_tx(false);
    sniff_rs485_set_hw_apply(true);
    if (!sniff_rs485_apply_hw(true)) {
        return false;
    }
    sniff_rs485_flush_rx();
    return true;
}

static void mb_bus_end(void)
{
    de_tx(false);
    sniff_rs485_enable(true);
    sniff_app_rs485_listen_resume();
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

    sniff_app_rs485_pwr_hold();
    if (!mb_bus_begin()) {
        sniff_app_rs485_pwr_unhold();
        return false;
    }

    for (uint16_t addr = start; addr <= end; addr++) {
        scan_wdt_kick();
        if (probe_addr((uint8_t)addr, timeout_ms)) {
            if (*count < max_found) {
                found[(*count)++] = (uint8_t)addr;
            }
        } else {
            sniff_rs485_turnaround_delay();
        }
    }

    mb_bus_end();
    sniff_app_rs485_pwr_unhold();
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

    sniff_app_rs485_pwr_hold();
    if (!mb_bus_begin()) {
        sniff_app_rs485_pwr_unhold();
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
            !mb_rx_fc(slave, fc, data, expect_bc, timeout_ms, false)) {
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
    sniff_app_rs485_pwr_unhold();
    return ok;
}
