/**
 * @file ui_sniff_log.c
 */
#include "ui_sniff_log.h"
#include "ili9341.h"
#include <stdio.h>
#include <string.h>

#define SNIFF_LOG_LINE_H  18u
#define SNIFF_LOG_SCALE   2u

void sniff_ui_log_clear(sniff_ui_log_t *log, uint16_t *frames)
{
    if (!log) {
        return;
    }
    memset(log->lines, 0, sizeof(log->lines));
    log->head = 0;
    log->count = 0;
    log->dirty = 1;
    if (frames) {
        *frames = 0;
    }
}

void sniff_ui_log_push(sniff_ui_log_t *log, const char *line)
{
    if (!log) {
        return;
    }
    snprintf(log->lines[log->head], UI_SNIFF_LOG_COLS, "%s", line ? line : "");
    log->head = (uint8_t)((log->head + 1u) % UI_SNIFF_LOG_LINES);
    if (log->count < UI_SNIFF_LOG_LINES) {
        log->count++;
    }
    log->dirty = 1;
}

void sniff_ui_log_draw(sniff_ui_log_t *log, sniff_log_style_t style,
                       uint16_t y0, uint8_t max_lines)
{
    uint16_t h;
    uint8_t n;
    uint8_t first;

    if (!log) {
        return;
    }
    h = (uint16_t)(max_lines * SNIFF_LOG_LINE_H);
    ili9341_fill_rect(8, y0, 304, h, COLOR_BLACK);

    n = log->count;
    if (n == 0) {
        ili9341_draw_str(8, y0, "(ожидание кадров...)", COLOR_GRAY, COLOR_BLACK, 1);
        log->dirty = 0;
        return;
    }
    if (n > max_lines) {
        n = max_lines;
    }
    first = (uint8_t)((log->head + UI_SNIFF_LOG_LINES - n) % UI_SNIFF_LOG_LINES);
    for (uint8_t i = 0; i < n; i++) {
        const char *text = log->lines[(first + i) % UI_SNIFF_LOG_LINES];
        uint16_t color = COLOR_CYAN;
        char c0 = text[0];
        if (style == SNIFF_LOG_STYLE_MARK) {
            color = COLOR_GRAY;
            if (c0 == '>') {
                color = COLOR_CYAN;
            } else if (c0 == '<') {
                color = COLOR_GREEN;
            } else if (c0 == '!') {
                color = COLOR_RED;
            }
        } else if (style == SNIFF_LOG_STYLE_OBD) {
            color = (c0 == '<') ? COLOR_GREEN : COLOR_CYAN;
        }
        ili9341_draw_str(8, (uint16_t)(y0 + i * SNIFF_LOG_LINE_H), text, color,
                         COLOR_BLACK, SNIFF_LOG_SCALE);
    }
    log->dirty = 0;
}
