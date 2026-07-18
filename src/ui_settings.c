/**
 * @file ui_settings.c
 */
#include "ui_settings.h"
#include "w25q128.h"
#include "sniffer_config.h"
#include <string.h>
#include <stddef.h>

#define UI_SET_MAGIC   0x534E4632u /* 'SNF2' */
#define UI_SET_ADDR    (W25Q_FLASH_SIZE - W25Q_SECTOR_SIZE)

typedef struct {
    uint32_t magic;
    uint8_t  brightness;
    uint8_t  usb_readonly;
    uint8_t  mb_scan_from;
    uint8_t  mb_scan_to;
    uint16_t uart_idle_ms;
    uint8_t  trig_stop_frames;
    uint8_t  reserved0; /* было wall_valid — layout flash */
    uint16_t trig_stop_ms;
    uint16_t x_min, x_max, y_min, y_max;
    uint32_t reserved1; /* было wall_unix */
    uint32_t crc;
} ui_set_blob_t;

static uint32_t blob_crc(const ui_set_blob_t *b)
{
    const uint8_t *p = (const uint8_t *)b;
    uint32_t c = 0;
    for (size_t i = 0; i < offsetof(ui_set_blob_t, crc); i++) {
        c = (c * 131u) + p[i];
    }
    return c;
}

void ui_settings_defaults(ui_settings_t *s)
{
    if (!s) {
        return;
    }
    memset(s, 0, sizeof(*s));
    s->brightness = 100;
    s->cal.x_min = 200;
    s->cal.x_max = 3900;
    s->cal.y_min = 200;
    s->cal.y_max = 3900;
    s->uart_idle_ms = 5;
    s->mb_scan_from = 1;
    s->mb_scan_to = 32;
    s->usb_readonly = 0;
    s->log_plain_txt = 0; /* .SNF по умолчанию */
    s->trig_stop_frames = 0;
    s->trig_stop_ms = 0;
}

bool ui_settings_load(ui_settings_t *s)
{
    if (!s) {
        return false;
    }
    ui_settings_defaults(s);
    if (!w25q_is_present()) {
        return false;
    }
    ui_set_blob_t b;
    if (!w25q_read(UI_SET_ADDR, (uint8_t *)&b, sizeof(b))) {
        return false;
    }
    if (b.magic != UI_SET_MAGIC || b.crc != blob_crc(&b)) {
        return false;
    }
    if (b.brightness >= 5u && b.brightness <= 100u) {
        s->brightness = b.brightness;
    }
    if (b.x_max > (uint16_t)(b.x_min + 100u) &&
        b.y_max > (uint16_t)(b.y_min + 100u)) {
        s->cal.x_min = b.x_min;
        s->cal.x_max = b.x_max;
        s->cal.y_min = b.y_min;
        s->cal.y_max = b.y_max;
    }
    if (b.uart_idle_ms >= 1u && b.uart_idle_ms <= 200u) {
        s->uart_idle_ms = b.uart_idle_ms;
    }
    if (b.mb_scan_from >= 1u && b.mb_scan_to >= b.mb_scan_from &&
        b.mb_scan_to <= 247u) {
        s->mb_scan_from = b.mb_scan_from;
        s->mb_scan_to = b.mb_scan_to;
    }
    s->usb_readonly = b.usb_readonly ? 1u : 0u;
    s->log_plain_txt = b.reserved0 ? 1u : 0u;
    s->trig_stop_frames = b.trig_stop_frames;
    s->trig_stop_ms = b.trig_stop_ms;
    return true;
}

bool ui_settings_save(const ui_settings_t *s)
{
    if (!s || !w25q_is_present()) {
        return false;
    }
    ui_set_blob_t b;
    memset(&b, 0, sizeof(b));
    b.magic = UI_SET_MAGIC;
    b.brightness = s->brightness;
    b.usb_readonly = s->usb_readonly ? 1u : 0u;
    b.mb_scan_from = s->mb_scan_from;
    b.mb_scan_to = s->mb_scan_to;
    b.uart_idle_ms = s->uart_idle_ms;
    b.trig_stop_frames = s->trig_stop_frames;
    b.reserved0 = s->log_plain_txt ? 1u : 0u;
    b.trig_stop_ms = s->trig_stop_ms;
    b.x_min = s->cal.x_min;
    b.x_max = s->cal.x_max;
    b.y_min = s->cal.y_min;
    b.y_max = s->cal.y_max;
    b.reserved1 = 0;
    b.crc = blob_crc(&b);
    if (!w25q_sector_erase(UI_SET_ADDR)) {
        return false;
    }
    return w25q_write(UI_SET_ADDR, (const uint8_t *)&b, sizeof(b));
}
