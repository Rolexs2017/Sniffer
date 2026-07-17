/**
 * @file sniff_i2c.h
 */
#ifndef SNIFF_I2C_H
#define SNIFF_I2C_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool sniff_i2c_init(void);
void sniff_i2c_enable(bool on);
void sniff_i2c_poll(void);

/* Call from EXTI on SCL rising (sample SDA) and both-edge START/STOP detect */
void sniff_i2c_on_scl_rise(void);
void sniff_i2c_on_sda_edge(bool sda_now, bool scl_high);

/* Для активного скана: снять EXTI / вернуть EXTI */
void sniff_i2c_pins_to_idle(void);
void sniff_i2c_pins_to_exti(void);

/* UI hook: вызывается из sniff_i2c_poll (не из EXTI) */
typedef void (*sniff_i2c_frame_fn)(uint8_t addr, bool is_read,
                                   const uint8_t *data, uint16_t len, uint8_t flags);
void sniff_i2c_set_frame_hook(sniff_i2c_frame_fn fn);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_I2C_H */
