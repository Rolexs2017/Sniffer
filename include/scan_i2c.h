/**
 * @file scan_i2c.h
 * @brief Активный сканер адресов I2C + чтение карты регистров (master, PB6/PB7).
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

/** Ширина адреса регистра: 8 или 16 бит. */
#define SCAN_I2C_REG_WIDTH_8   8u
#define SCAN_I2C_REG_WIDTH_16  16u

/** Вызывается после проверки каждого адреса (found=true — ACK). */
typedef void (*scan_i2c_progress_fn)(uint8_t addr7, bool found, void *ctx);

/**
 * Сканирует 7-bit адреса [start..end].
 * found[] — найденные адреса, *count — число (до max_found).
 * На время скана EXTI-сниффер I2C отключается и восстанавливается.
 */
bool scan_i2c_run(uint8_t start, uint8_t end, uint8_t *found, uint8_t *count, uint8_t max_found,
                  scan_i2c_progress_fn prog, void *prog_ctx);

typedef struct {
    uint8_t open;
} scan_i2c_sess_t;

bool scan_i2c_sess_begin(scan_i2c_sess_t *s);
void scan_i2c_sess_end(scan_i2c_sess_t *s);
bool scan_i2c_sess_probe(scan_i2c_sess_t *s, uint8_t addr7);

/**
 * Прочитать len байт с устройства addr7, начиная с reg_start.
 * width — SCAN_I2C_REG_WIDTH_8 или _16.
 * true только при полном успехе.
 */
bool scan_i2c_read_regs(uint8_t addr7, uint8_t width, uint16_t reg_start,
                        uint8_t *buf, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* SCAN_I2C_H */
