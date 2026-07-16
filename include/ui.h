/**
 * @file ui.h
 * @brief Простой UI на ILI9341 + touch.
 */
#ifndef UI_H
#define UI_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool ui_init(void);
void ui_poll(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_H */
