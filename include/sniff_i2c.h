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

#define SNIFF_I2C_FLAG_READ     (1u << 0)
#define SNIFF_I2C_FLAG_NACK     (1u << 1)
#define SNIFF_I2C_EV_START      (1u << 2)
#define SNIFF_I2C_EV_STOP       (1u << 3)
#define SNIFF_I2C_EV_ADDR_ACK   (1u << 4) /* адрес подтверждён (не NACK) */

bool sniff_i2c_init(void);
void sniff_i2c_enable(bool on);
void sniff_i2c_poll(void);

/* Call from EXTI on SCL rising (sample SDA) and both-edge START/STOP detect */
void sniff_i2c_on_scl_rise(void);
void sniff_i2c_on_sda_edge(bool sda_now, bool scl_high);

/* Для активного скана: снять EXTI / вернуть EXTI */
void sniff_i2c_pins_to_idle(void);
void sniff_i2c_pins_to_exti(void);

/**
 * UI hook: START…STOP кадр.
 * @param scl_khz оценка частоты SCL (0 если неизвестна)
 */
typedef void (*sniff_i2c_frame_fn)(uint8_t addr, bool is_read,
                                   const uint8_t *data, uint16_t len, uint8_t flags,
                                   uint16_t scl_khz);
void sniff_i2c_set_frame_hook(sniff_i2c_frame_fn fn);
uint32_t sniff_i2c_ring_dropped(void);
uint32_t sniff_i2c_overload_count(void);
/** 0 = неизвестно; иначе оценка kHz последней транзакции. */
uint16_t sniff_i2c_last_scl_khz(void);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_I2C_H */
