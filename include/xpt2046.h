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
bool xpt2046_probe(void);
void xpt2046_enable(bool on);
bool xpt2046_bus_ok(void);
bool xpt2046_touched(void);
bool xpt2046_read(uint16_t *x, uint16_t *y);
uint16_t xpt2046_raw_z(void);
void xpt2046_sample_raw(uint16_t *x, uint16_t *y, uint16_t *z);

#ifdef __cplusplus
}
#endif

#endif /* XPT2046_H */
