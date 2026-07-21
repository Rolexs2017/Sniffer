/**
 * @file scan_can.c
 * @brief Пассивный сбор уникальных CAN ID (listen-only).
 */
#include "scan_can.h"
#include "sniff_can.h"
#include "main.h"
#include <stdio.h>
#include <string.h>

static scan_can_state_t s_state = SCAN_CAN_IDLE;
static scan_can_entry_t s_tab[SCAN_CAN_ID_MAX];
static uint16_t s_n;
static uint8_t s_overflow;
static uint32_t s_bitrate;
static uint32_t s_duration_ms;
static uint32_t s_t0_ms;
static uint32_t s_live_id;
static uint8_t s_live_ext;
static uint8_t s_live_got;
static char s_status[40];

static void set_status(const char *s)
{
    snprintf(s_status, sizeof(s_status), "%s", s ? s : "");
}

static int find_entry(uint32_t id, bool ext)
{
    uint8_t e = ext ? 1u : 0u;
    for (uint16_t i = 0; i < s_n; i++) {
        if (s_tab[i].id == id && s_tab[i].ext == e) {
            return (int)i;
        }
    }
    return -1;
}

static void on_frame(uint32_t id, bool ext, bool rtr, uint8_t dlc, const uint8_t *data)
{
    int idx;
    uint8_t n;

    if (s_state != SCAN_CAN_RUNNING) {
        return;
    }

    idx = find_entry(id, ext);
    if (idx < 0) {
        if (s_n >= SCAN_CAN_ID_MAX) {
            s_overflow = 1u;
            return;
        }
        idx = (int)s_n;
        s_tab[s_n].id = id;
        s_tab[s_n].ext = ext ? 1u : 0u;
        s_tab[s_n].count = 0;
        s_n++;
    }

    s_tab[idx].rtr = rtr ? 1u : 0u;
    s_tab[idx].dlc = dlc > 8u ? 8u : dlc;
    s_tab[idx].count++;
    s_live_id = id;
    s_live_ext = ext ? 1u : 0u;
    s_live_got = 1u;
    n = s_tab[idx].dlc;
    if (n && data && !rtr) {
        memcpy(s_tab[idx].data, data, n);
        if (n < 8u) {
            memset(s_tab[idx].data + n, 0, (size_t)(8u - n));
        }
    }
}

static void finish(scan_can_state_t st)
{
    sniff_can_set_frame_hook(NULL);
    s_state = st;
    if (st == SCAN_CAN_DONE) {
        set_status(s_overflow ? "done (full)" : "done");
    } else if (st == SCAN_CAN_STOPPED) {
        set_status("stop");
    }
}

bool scan_can_begin(uint32_t bitrate_hz, uint32_t duration_ms)
{
    if (s_state == SCAN_CAN_RUNNING) {
        scan_can_stop();
    }

    memset(s_tab, 0, sizeof(s_tab));
    s_n = 0;
    s_overflow = 0;
    s_bitrate = bitrate_hz ? bitrate_hz : 500000u;
    s_duration_ms = duration_ms;
    s_t0_ms = HAL_GetTick();
    s_live_id = 0;
    s_live_ext = 0;
    s_live_got = 0;

    if (!sniff_can_init(s_bitrate)) {
        s_state = SCAN_CAN_ERROR;
        set_status("нет MCP2515");
        return false;
    }
    (void)sniff_can_set_opmode(SNIFF_CAN_MODE_LISTEN);
    sniff_can_set_frame_hook(on_frame);
    sniff_can_enable(true);

    s_state = SCAN_CAN_RUNNING;
    set_status("listen");
    return true;
}

void scan_can_stop(void)
{
    if (s_state == SCAN_CAN_RUNNING) {
        finish(SCAN_CAN_STOPPED);
    } else if (s_state != SCAN_CAN_DONE && s_state != SCAN_CAN_ERROR) {
        sniff_can_set_frame_hook(NULL);
        s_state = SCAN_CAN_STOPPED;
        set_status("stop");
    }
}

void scan_can_poll(void)
{
    if (s_state != SCAN_CAN_RUNNING) {
        return;
    }
    if (s_duration_ms != 0u) {
        uint32_t elapsed = HAL_GetTick() - s_t0_ms;
        if (elapsed >= s_duration_ms) {
            finish(SCAN_CAN_DONE);
        }
    }
}

scan_can_state_t scan_can_state(void)
{
    return s_state;
}

uint8_t scan_can_progress_pct(void)
{
    uint32_t elapsed;
    if (s_state != SCAN_CAN_RUNNING || s_duration_ms == 0u) {
        if (s_state == SCAN_CAN_DONE || s_state == SCAN_CAN_STOPPED) {
            return 100u;
        }
        return 0u;
    }
    elapsed = HAL_GetTick() - s_t0_ms;
    if (elapsed >= s_duration_ms) {
        return 100u;
    }
    return (uint8_t)((elapsed * 100u) / s_duration_ms);
}

void scan_can_status_text(char *dst, size_t dst_sz)
{
    if (!dst || dst_sz == 0) {
        return;
    }
    snprintf(dst, dst_sz, "%s", s_status);
}

uint16_t scan_can_count(void)
{
    return s_n;
}

const scan_can_entry_t *scan_can_entries(void)
{
    return s_tab;
}

bool scan_can_overflow(void)
{
    return s_overflow != 0u;
}

void scan_can_live_text(char *dst, size_t dst_sz)
{
    if (!dst || dst_sz == 0) {
        return;
    }
    if (s_state != SCAN_CAN_RUNNING || !s_live_got) {
        snprintf(dst, dst_sz, "ID ---  -");
        return;
    }
    if (s_live_ext) {
        snprintf(dst, dst_sz, "ID x%lX  OK", (unsigned long)s_live_id);
    } else {
        snprintf(dst, dst_sz, "ID %03lX  OK", (unsigned long)s_live_id);
    }
}
