/**
 * @file scan_modbus.c
 * @brief Modbus-RTU address scan + register map read on USART1 + RS485 DE.
 */
#include "scan_modbus.h"
#include "sniff_app.h"
#include "sniff_rs485.h"
#include "sniff_uart_fmt.h"
#include "mb_rtu.h"
#include "sniffer_config.h"
#include "watchdog.h"
#include "main.h"
#include <string.h>

extern UART_HandleTypeDef huart1;

static uint8_t  s_last_req[8];
static uint16_t s_last_req_len;
static uint8_t  s_dwt_ok;
static scan_modbus_sess_t *s_abort_sess;

static const uint16_t s_probe_regs[] = {
    0x2000u, 0x2001u, 0x2100u, 0u, 1u, 0x0064u, 0x0100u,
};
static const uint8_t s_probe_fcs[] = { 0x03u, 0x04u, 0x01u, 0x02u };

#define MB_PASSIVE_MS  80u
#define MB_SLICE_MS    15u

static void mb_dwt_init(void);
static uint32_t mb_idle_cyc(void);

static void scan_wdt_kick(void)
{
    watchdog_kick();
}

static bool scan_aborted(void)
{
    return s_abort_sess && s_abort_sess->abort;
}

static void mb_delay_cyc(uint32_t cycles)
{
    uint32_t c0;

    mb_dwt_init();
    c0 = DWT->CYCCNT;
    while ((DWT->CYCCNT - c0) < cycles) {
        if (scan_aborted()) {
            return;
        }
        scan_wdt_kick();
    }
}

static void de_tx(bool on)
{
    HAL_GPIO_WritePin(SNIFF_RS485_DE_PORT, SNIFF_RS485_DE_PIN,
                      on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

static void uart_flush_rx(void)
{
    while (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_RXNE)) {
        (void)huart1.Instance->DR;
    }
    __HAL_UART_CLEAR_OREFLAG(&huart1);
}

static void mb_dwt_init(void)
{
    if (s_dwt_ok) {
        return;
    }
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    s_dwt_ok = 1u;
}

static uint32_t mb_idle_cyc(void)
{
    return sniff_uart_idle_cycles(sniff_app_rs485_baud(),
                                  (sniff_uart_format_t)sniff_app_rs485_format());
}

static bool mb_frame_is_echo(const uint8_t *f, uint16_t len)
{
    return s_last_req_len > 0u && len == s_last_req_len &&
           memcmp(f, s_last_req, len) == 0;
}

static bool mb_frame_crc_ok(const uint8_t *f, uint16_t len)
{
    uint16_t c;

    if (len < 4u) {
        return false;
    }
    c = mb_rtu_crc16(f, (uint16_t)(len - 2u));
    return f[len - 2u] == (uint8_t)(c & 0xFFu) &&
           f[len - 1u] == (uint8_t)(c >> 8);
}

/** Собрать один RTU-кадр по паузе T3.5 (DWT) после последнего байта. */
static bool mb_collect_frame(uint8_t *frame, uint16_t *len, uint16_t timeout_ms)
{
    uint16_t got = 0;
    uint32_t t0 = HAL_GetTick();
    uint32_t last_cyc = 0;
    uint8_t had = 0;
    uint32_t idle_cyc;

    if (!frame || !len) {
        return false;
    }
    *len = 0;
    mb_dwt_init();
    idle_cyc = mb_idle_cyc();

    while ((HAL_GetTick() - t0) < timeout_ms) {
        scan_wdt_kick();
        if (scan_aborted()) {
            return false;
        }
        if (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_RXNE)) {
            if (got >= 256u) {
                return false;
            }
            frame[got++] = (uint8_t)(huart1.Instance->DR & 0xFFu);
            last_cyc = DWT->CYCCNT;
            had = 1u;
        } else if (had && last_cyc != 0u &&
                   (DWT->CYCCNT - last_cyc) >= idle_cyc) {
            *len = got;
            return got >= 4u;
        }
    }
    if (had && got >= 4u) {
        *len = got;
        return true;
    }
    return false;
}

static bool mb_frame_for_addr(const uint8_t *f, uint16_t len, uint8_t addr,
                              bool accept_exc)
{
    if (len < 4u || f[0] != addr || !mb_frame_crc_ok(f, len)) {
        return false;
    }
    if (f[1] & 0x80u) {
        return accept_exc;
    }
    return true;
}

static bool mb_tx_req(const uint8_t *req, uint16_t req_len)
{
    uart_flush_rx();
    s_last_req_len = 0;
    if (req && req_len > 0u && req_len <= sizeof(s_last_req)) {
        memcpy(s_last_req, req, req_len);
        s_last_req_len = req_len;
    }

    de_tx(true);
    mb_delay_cyc(mb_idle_cyc());

    if (HAL_UART_Transmit(&huart1, (uint8_t *)req, req_len, 100) != HAL_OK) {
        de_tx(false);
        s_last_req_len = 0;
        return false;
    }
    {
        uint32_t tc0 = HAL_GetTick();
        while (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_TC) == RESET) {
            scan_wdt_kick();
            if (scan_aborted()) {
                de_tx(false);
                s_last_req_len = 0;
                return false;
            }
            if ((HAL_GetTick() - tc0) > 100u) {
                de_tx(false);
                s_last_req_len = 0;
                return false;
            }
        }
    }
    mb_delay_cyc(mb_idle_cyc());
    de_tx(false);
    mb_delay_cyc(mb_idle_cyc());
    return true;
}

static bool mb_rx_match(uint8_t addr, uint16_t timeout_ms, bool accept_exc)
{
    uint32_t t0 = HAL_GetTick();
    uint8_t frame[256];
    uint16_t flen;

    while ((HAL_GetTick() - t0) < timeout_ms) {
        if (scan_aborted()) {
            return false;
        }
        if (!mb_collect_frame(frame, &flen, 50u)) {
            continue;
        }
        if (mb_frame_is_echo(frame, flen)) {
            continue;
        }
        if (mb_frame_for_addr(frame, flen, addr, accept_exc)) {
            return true;
        }
        scan_wdt_kick();
    }
    return false;
}

/** Принять ответ FC01/03/04; data_out — полезные байты после bytecount. */
static bool mb_rx_fc(uint8_t addr, uint8_t fc, uint8_t *data_out, uint8_t expect_bc,
                     uint16_t timeout_ms, bool accept_exc)
{
    uint32_t t0 = HAL_GetTick();
    uint8_t frame[256];
    uint16_t flen;

    while ((HAL_GetTick() - t0) < timeout_ms) {
        if (scan_aborted()) {
            return false;
        }
        if (!mb_collect_frame(frame, &flen, 50u)) {
            continue;
        }
        if (mb_frame_is_echo(frame, flen)) {
            continue;
        }
        if (frame[0] != addr || !mb_frame_crc_ok(frame, flen)) {
            continue;
        }
        if (frame[1] == (uint8_t)(fc | 0x80u)) {
            return accept_exc;
        }
        if (frame[1] != fc || flen < 5u) {
            continue;
        }
        if (!accept_exc && frame[2] != expect_bc) {
            continue;
        }
        if (data_out && frame[2] > 0u) {
            memcpy(data_out, &frame[3], frame[2]);
        }
        return true;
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
    {
        uint16_t crc = mb_rtu_crc16(req, 6);
        req[6] = (uint8_t)(crc & 0xFF);
        req[7] = (uint8_t)(crc >> 8);
    }

    if (!mb_tx_req(req, sizeof(req))) {
        return false;
    }
    return mb_rx_match(addr, timeout_ms, true);
}

static bool probe_report_id(uint8_t addr, uint16_t timeout_ms)
{
    uint8_t req[4];

    req[0] = addr;
    req[1] = 0x11;
    {
        uint16_t crc = mb_rtu_crc16(req, 2);
        req[2] = (uint8_t)(crc & 0xFF);
        req[3] = (uint8_t)(crc >> 8);
    }

    if (!mb_tx_req(req, sizeof(req))) {
        return false;
    }
    return mb_rx_match(addr, timeout_ms, true);
}

static bool probe_addr(uint8_t addr, uint16_t timeout_ms)
{
    uint8_t fi;
    uint8_t ri;

    s_abort_sess = NULL;
    for (uint32_t t0 = HAL_GetTick(); (HAL_GetTick() - t0) < MB_PASSIVE_MS; ) {
        uint8_t frame[256];
        uint16_t flen;

        if (mb_collect_frame(frame, &flen, MB_SLICE_MS)) {
            if (mb_frame_for_addr(frame, flen, addr, true)) {
                return true;
            }
        }
        scan_wdt_kick();
    }

    for (fi = 0; fi < sizeof(s_probe_fcs); fi++) {
        for (ri = 0; ri < sizeof(s_probe_regs) / sizeof(s_probe_regs[0]); ri++) {
            if (probe_fc_reg(addr, s_probe_fcs[fi], s_probe_regs[ri], timeout_ms)) {
                return true;
            }
            scan_wdt_kick();
            mb_delay_cyc(mb_idle_cyc());
        }
    }
    if (probe_report_id(addr, timeout_ms)) {
        return true;
    }
    return false;
}

static bool mb_bus_begin(void)
{
    sniff_app_pause_rs485();
    sniff_rs485_enable(false);
    de_tx(false);
    sniff_rs485_set_hw_apply(true);
    sniff_rs485_set_config(sniff_app_rs485_baud(),
                           (sniff_uart_format_t)sniff_app_rs485_format());
    if (!sniff_rs485_apply_hw(true)) {
        sniff_app_resume_rs485();
        return false;
    }
    sniff_rs485_flush_rx();
    return true;
}

static void mb_bus_end(void)
{
    de_tx(false);
    sniff_rs485_enable(true);
    sniff_app_resume_rs485();
}

bool scan_modbus_run(uint8_t start, uint8_t end, uint16_t timeout_ms,
                     uint8_t *found, uint8_t *count, uint8_t max_found,
                     scan_mb_progress_fn prog, void *prog_ctx)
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
    if (timeout_ms < 10u) {
        timeout_ms = 10u;
    }
    if (timeout_ms > 500u) {
        timeout_ms = 500u;
    }

    if (!mb_bus_begin()) {
        return false;
    }

    for (uint16_t addr = start; addr <= end; addr++) {
        scan_wdt_kick();
        bool hit = probe_addr((uint8_t)addr, timeout_ms);
        if (prog) {
            prog((uint8_t)addr, hit, prog_ctx);
        }
        if (hit) {
            if (*count < max_found) {
                found[(*count)++] = (uint8_t)addr;
            }
        } else {
            mb_delay_cyc(mb_idle_cyc());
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
        {
            uint16_t crc = mb_rtu_crc16(req, 6);
            req[6] = (uint8_t)(crc & 0xFF);
            req[7] = (uint8_t)(crc >> 8);
        }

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

bool scan_modbus_sess_begin(scan_modbus_sess_t *s)
{
    if (!s) {
        return false;
    }
    memset(s, 0, sizeof(*s));
    if (!mb_bus_begin()) {
        return false;
    }
    s->open = 1;
    return true;
}

void scan_modbus_sess_end(scan_modbus_sess_t *s)
{
    if (s && s->open) {
        s_abort_sess = NULL;
        mb_bus_end();
        s->open = 0;
    }
}

void scan_modbus_sess_abort(scan_modbus_sess_t *s)
{
    if (s) {
        s->abort = 1u;
    }
}

void scan_modbus_sess_addr_begin(scan_modbus_sess_t *s, uint8_t addr, uint16_t probe_ms)
{
    if (!s) {
        return;
    }
    if (probe_ms < 20u) {
        probe_ms = 20u;
    }
    if (probe_ms > 300u) {
        probe_ms = 300u;
    }
    s->addr = addr;
    s->probe_ms = probe_ms;
    s->phase = 0;
    s->passive_t0 = HAL_GetTick();
    s->fc_i = 0;
    s->reg_i = 0;
    s->report_done = 0;
}

scan_mb_tick_t scan_modbus_sess_tick(scan_modbus_sess_t *s)
{
    if (!s || !s->open) {
        return SCAN_MB_TICK_ABORT;
    }
    s_abort_sess = s;
    if (s->abort) {
        return SCAN_MB_TICK_ABORT;
    }

    if (s->phase == 0u) {
        uint8_t frame[256];
        uint16_t flen;

        if (mb_collect_frame(frame, &flen, MB_SLICE_MS)) {
            if (mb_frame_for_addr(frame, flen, s->addr, true)) {
                s_abort_sess = NULL;
                return SCAN_MB_TICK_FOUND;
            }
        }
        if ((HAL_GetTick() - s->passive_t0) >= MB_PASSIVE_MS) {
            s->phase = 1u;
        }
        s_abort_sess = NULL;
        return SCAN_MB_TICK_BUSY;
    }

    if (s->fc_i < sizeof(s_probe_fcs)) {
        if (probe_fc_reg(s->addr, s_probe_fcs[s->fc_i],
                         s_probe_regs[s->reg_i], s->probe_ms)) {
            s_abort_sess = NULL;
            return SCAN_MB_TICK_FOUND;
        }
        s->reg_i++;
        if (s->reg_i >= (sizeof(s_probe_regs) / sizeof(s_probe_regs[0]))) {
            s->reg_i = 0;
            s->fc_i++;
        }
        s_abort_sess = NULL;
        return SCAN_MB_TICK_BUSY;
    }

    if (!s->report_done) {
        s->report_done = 1u;
        if (probe_report_id(s->addr, s->probe_ms)) {
            s_abort_sess = NULL;
            return SCAN_MB_TICK_FOUND;
        }
        s_abort_sess = NULL;
        return SCAN_MB_TICK_BUSY;
    }

    s_abort_sess = NULL;
    return SCAN_MB_TICK_MISS;
}

bool scan_modbus_sess_probe(scan_modbus_sess_t *s, uint8_t addr, uint16_t timeout_ms)
{
    scan_modbus_sess_addr_begin(s, addr, timeout_ms);
    for (;;) {
        scan_mb_tick_t st = scan_modbus_sess_tick(s);
        if (st == SCAN_MB_TICK_FOUND) {
            return true;
        }
        if (st == SCAN_MB_TICK_MISS || st == SCAN_MB_TICK_ABORT) {
            return false;
        }
    }
}
