/**
 * @file ui_settings.h
 * @brief Яркость, калибровка, лимиты и флаги (последний сектор W25Q).
 */
#ifndef UI_SETTINGS_H
#define UI_SETTINGS_H

#include <stdint.h>
#include <stdbool.h>
#include "xpt2046.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t       brightness;   /* 5…100 */
    xpt2046_cal_t cal;
    uint16_t      uart_idle_ms; /* 1…100 */
    uint8_t       mb_scan_from; /* 1…247 */
    uint8_t       mb_scan_to;
    uint8_t       usb_readonly;
    uint8_t       log_plain_txt; /* 0=.SNF (default), 1=открытый .TXT */
    uint8_t       trig_stop_frames; /* 0=off, else N after trigger */
    uint16_t      trig_stop_ms;     /* 0=off */
} ui_settings_t;

void ui_settings_defaults(ui_settings_t *s);
bool ui_settings_load(ui_settings_t *s);
bool ui_settings_save(const ui_settings_t *s);

#ifdef __cplusplus
}
#endif

#endif /* UI_SETTINGS_H */
