/**
 * @file scan_i2c.h
 * @brief Активный сканер адресов I2C (master, PB6/PB7).
 */
#ifndef SCAN_I2C_H
#define SCAN_I2C_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef SCAN_I2C_ADDR_MIN
#define SCAN_I2C_ADDR_MIN  0x08u
#endif
#ifndef SCAN_I2C_ADDR_MAX
#define SCAN_I2C_ADDR_MAX  0x77u
#endif

/**
 * Сканирует 7-bit адреса [start..end].
 * found[] — найденные адреса, *count — число (до max_found).
 * На время скана EXTI-сниффер I2C отключается и восстанавливается.
 */
bool scan_i2c_run(uint8_t start, uint8_t end, uint8_t *found, uint8_t *count, uint8_t max_found);

#ifdef __cplusplus
}
#endif

#endif /* SCAN_I2C_H */
