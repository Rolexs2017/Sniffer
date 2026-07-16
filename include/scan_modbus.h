/**
 * @file scan_modbus.h
 * @brief Сканер адресов Modbus-RTU по RS485 (USART6).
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

/**
 * Опрос адресов [start..end] запросом Read Holding Registers (FC 0x03).
 * timeout_ms — ожидание ответа на один адрес.
 */
bool scan_modbus_run(uint8_t start, uint8_t end, uint16_t timeout_ms,
                     uint8_t *found, uint8_t *count, uint8_t max_found);

#ifdef __cplusplus
}
#endif

#endif /* SCAN_MODBUS_H */
