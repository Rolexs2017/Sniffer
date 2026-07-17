/**
 * @file xpt2046.h
 */
#ifndef XPT2046_H
#define XPT2046_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool xpt2046_init(void);
void xpt2046_enable(bool on);
bool xpt2046_read(uint16_t *x, uint16_t *y);

/** Сырые ADC после SWAP (до map/invert), при нажатии. */
bool xpt2046_read_raw(uint16_t *raw_x, uint16_t *raw_y);

typedef struct {
    uint16_t x_min;
    uint16_t x_max;
    uint16_t y_min;
    uint16_t y_max;
} xpt2046_cal_t;

void xpt2046_get_cal(xpt2046_cal_t *cal);
void xpt2046_set_cal(const xpt2046_cal_t *cal);
void xpt2046_reset_cal(void);

#ifdef __cplusplus
}
#endif

#endif /* XPT2046_H */
