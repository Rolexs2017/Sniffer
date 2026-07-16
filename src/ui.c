/**
 * @file ui.c
 */
#include "ui.h"
#include "ili9341.h"
#include "xpt2046.h"
#include "sniffer_config.h"
#include "sniff_app.h"
#include "scan_i2c.h"
#include "scan_modbus.h"
#include "main.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    uint16_t x, y, w, h;
    const char *label;
} btn_t;

static const btn_t s_btn_i2c = { 10,  50, 145, 44, "I2C SCAN" };
static const btn_t s_btn_mb  = { 165, 50, 145, 44, "MODBUS" };
static const btn_t s_btn_info = { 10, 105, 300, 36, "REFRESH STATUS" };

static char s_status[96];
static char s_result[128];
static uint32_t s_last_touch_ms;
static uint32_t s_last_status_ms;

static void draw_button(const btn_t *b, uint16_t fill, uint16_t text)
{
    ili9341_fill_rect(b->x, b->y, b->w, b->h, fill);
    /* рамка */
    ili9341_fill_rect(b->x, b->y, b->w, 2, COLOR_WHITE);
    ili9341_fill_rect(b->x, (uint16_t)(b->y + b->h - 2), b->w, 2, COLOR_WHITE);
    ili9341_fill_rect(b->x, b->y, 2, b->h, COLOR_WHITE);
    ili9341_fill_rect((uint16_t)(b->x + b->w - 2), b->y, 2, b->h, COLOR_WHITE);

    uint16_t tw = (uint16_t)(strlen(b->label) * 12);
    uint16_t tx = (uint16_t)(b->x + (b->w > tw ? (b->w - tw) / 2 : 4));
    uint16_t ty = (uint16_t)(b->y + (b->h / 2) - 8);
    ili9341_draw_str(tx, ty, b->label, text, fill, 2);
}

static bool hit(const btn_t *b, uint16_t x, uint16_t y)
{
    return x >= b->x && x < (b->x + b->w) && y >= b->y && y < (b->y + b->h);
}

static void draw_header(void)
{
    ili9341_fill_rect(0, 0, TFT_WIDTH, 36, COLOR_NAVY);
    ili9341_draw_str(8, 10, "SNIFFER F411", COLOR_WHITE, COLOR_NAVY, 2);
}

static void draw_footer(void)
{
    ili9341_fill_rect(0, 210, TFT_WIDTH, 30, COLOR_DKGRAY);
    ili9341_draw_str(8, 218, s_status, COLOR_CYAN, COLOR_DKGRAY, 1);
}

static void draw_result_area(void)
{
    ili9341_fill_rect(10, 150, 300, 52, COLOR_BLACK);
    ili9341_draw_str(10, 152, "Result:", COLOR_GRAY, COLOR_BLACK, 1);
    /* wrap roughly */
    ili9341_draw_str(10, 168, s_result, COLOR_YELLOW, COLOR_BLACK, 1);
}

static void refresh_status_text(void)
{
    uint8_t ch = sniff_app_channels();
    snprintf(s_status, sizeof(s_status), "CH:%c%c%c%c%c  tap buttons",
             (ch & SNIFF_CH_CAN) ? 'C' : '-',
             (ch & SNIFF_CH_USART) ? 'U' : '-',
             (ch & SNIFF_CH_SPI) ? 'S' : '-',
             (ch & SNIFF_CH_I2C) ? 'I' : '-',
             (ch & SNIFF_CH_RS485) ? 'R' : '-');
    draw_footer();
}

static void format_addrs(char *dst, size_t dst_sz, const uint8_t *a, uint8_t n, bool hex)
{
    size_t pos = 0;
    if (n == 0) {
        snprintf(dst, dst_sz, "(none)");
        return;
    }
    for (uint8_t i = 0; i < n && pos + 8 < dst_sz; i++) {
        int w;
        if (hex) {
            w = snprintf(dst + pos, dst_sz - pos, "%s0x%02X", i ? " " : "", a[i]);
        } else {
            w = snprintf(dst + pos, dst_sz - pos, "%s%u", i ? " " : "", (unsigned)a[i]);
        }
        if (w < 0) {
            break;
        }
        pos += (size_t)w;
    }
}

static void do_scan_i2c(void)
{
    draw_button(&s_btn_i2c, COLOR_ORANGE, COLOR_BLACK);
    ili9341_draw_str(10, 168, "Scanning I2C...", COLOR_WHITE, COLOR_BLACK, 1);

    uint8_t found[32];
    uint8_t n = 0;
    if (scan_i2c_run(0x08, 0x77, found, &n, (uint8_t)sizeof(found))) {
        char list[96];
        format_addrs(list, sizeof(list), found, n, true);
        snprintf(s_result, sizeof(s_result), "I2C n=%u: %s", (unsigned)n, list);
    } else {
        snprintf(s_result, sizeof(s_result), "I2C scan failed");
    }
    draw_button(&s_btn_i2c, COLOR_BLUE, COLOR_WHITE);
    draw_result_area();
    refresh_status_text();
}

static void do_scan_modbus(void)
{
    draw_button(&s_btn_mb, COLOR_ORANGE, COLOR_BLACK);
    ili9341_draw_str(10, 168, "Scanning Modbus...", COLOR_WHITE, COLOR_BLACK, 1);

    uint8_t found[32];
    uint8_t n = 0;
    if (scan_modbus_run(1, 32, 50, found, &n, (uint8_t)sizeof(found))) {
        char list[96];
        format_addrs(list, sizeof(list), found, n, false);
        snprintf(s_result, sizeof(s_result), "MB n=%u: %s", (unsigned)n, list);
    } else {
        snprintf(s_result, sizeof(s_result), "Modbus scan failed");
    }
    sniff_app_uart_restart();
    draw_button(&s_btn_mb, COLOR_BLUE, COLOR_WHITE);
    draw_result_area();
    refresh_status_text();
}

static void redraw_all(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header();
    draw_button(&s_btn_i2c, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_btn_mb, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_btn_info, COLOR_DKGRAY, COLOR_WHITE);
    snprintf(s_result, sizeof(s_result), "Ready");
    draw_result_area();
    refresh_status_text();
}

bool ui_init(void)
{
    if (!ili9341_init()) {
        return false;
    }
    if (!xpt2046_init()) {
        return false;
    }
    s_last_touch_ms = 0;
    s_last_status_ms = 0;
    redraw_all();
    return true;
}

void ui_poll(void)
{
    uint32_t now = HAL_GetTick();
    if (now - s_last_status_ms > 1000) {
        s_last_status_ms = now;
        refresh_status_text();
    }

    if (!xpt2046_touched()) {
        return;
    }
    if (now - s_last_touch_ms < 350) {
        return; /* debounce */
    }

    uint16_t x = 0, y = 0;
    if (!xpt2046_read(&x, &y)) {
        return;
    }
    s_last_touch_ms = now;

    if (hit(&s_btn_i2c, x, y)) {
        do_scan_i2c();
    } else if (hit(&s_btn_mb, x, y)) {
        do_scan_modbus();
    } else if (hit(&s_btn_info, x, y)) {
        refresh_status_text();
        draw_result_area();
    }
}
