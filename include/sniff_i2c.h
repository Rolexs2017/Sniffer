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

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_I2C_H */
