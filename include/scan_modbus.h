/**
 * @file scan_modbus.h
 * @brief Сканер адресов Modbus-RTU + чтение карты регистров (RS485).
 */
#ifndef SCAN_MODBUS_H
#define SCAN_MODBUS_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#ifndef SCAN_MB_ADDR_MIN
#define SCAN_MB_ADDR_MIN  1u
#endif
#ifndef SCAN_MB_ADDR_MAX
#define SCAN_MB_ADDR_MAX  247u
#endif

typedef enum {
    SCAN_MB_MAP_HOLDING = 0, /* FC03 */
    SCAN_MB_MAP_INPUT   = 1, /* FC04 */
    SCAN_MB_MAP_COILS   = 2  /* FC01 */
} scan_mb_map_type_t;

/**
 * Опрос адресов [start..end] запросом Read Holding Registers (FC 0x03).
 * timeout_ms — ожидание ответа на один адрес.
 */
bool scan_modbus_run(uint8_t start, uint8_t end, uint16_t timeout_ms,
                     uint8_t *found, uint8_t *count, uint8_t max_found);

/**
 * Прочитать карту регистров slave.
 * type H/I: out — uint16_t[qty], out_bytes >= qty*2
 * type C:   out — биты packed LSB-first в байтах, out_bytes >= (qty+7)/8
 * true только при полном успехе.
 */
bool scan_mb_read_map(uint8_t slave, scan_mb_map_type_t type,
                      uint16_t start, uint16_t qty,
                      void *out, uint16_t out_bytes, uint16_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* SCAN_MODBUS_H */
