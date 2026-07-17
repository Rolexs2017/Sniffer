/**
 * @file ui_settings.h
 * @brief Сохранение яркости и калибровки тача в последний сектор W25Q.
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
    uint8_t       brightness; /* 5…100 */
    xpt2046_cal_t cal;
} ui_settings_t;

void ui_settings_defaults(ui_settings_t *s);
bool ui_settings_load(ui_settings_t *s);
bool ui_settings_save(const ui_settings_t *s);

#ifdef __cplusplus
}
#endif

#endif /* UI_SETTINGS_H */
