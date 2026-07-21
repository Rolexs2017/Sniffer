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

/** Вызывается после опроса каждого адреса (found=true — ответ slave). */
typedef void (*scan_mb_progress_fn)(uint8_t addr, bool found, void *ctx);

bool scan_modbus_run(uint8_t start, uint8_t end, uint16_t timeout_ms,
                     uint8_t *found, uint8_t *count, uint8_t max_found,
                     scan_mb_progress_fn prog, void *prog_ctx);

/** Пошаговый скан из ui_poll (кнопка Стоп). */
typedef enum {
    SCAN_MB_TICK_BUSY = 0,
    SCAN_MB_TICK_FOUND,
    SCAN_MB_TICK_MISS,
    SCAN_MB_TICK_ABORT
} scan_mb_tick_t;

typedef struct {
    uint8_t  open;
    uint8_t  abort;
    uint8_t  addr;
    uint16_t probe_ms;
    uint8_t  phase;       /* 0=passive 1=active */
    uint32_t passive_t0;
    uint8_t  fc_i;
    uint8_t  reg_i;
    uint8_t  report_done;
} scan_modbus_sess_t;

bool scan_modbus_sess_begin(scan_modbus_sess_t *s);
void scan_modbus_sess_end(scan_modbus_sess_t *s);
void scan_modbus_sess_abort(scan_modbus_sess_t *s);
void scan_modbus_sess_addr_begin(scan_modbus_sess_t *s, uint8_t addr, uint16_t probe_ms);
scan_mb_tick_t scan_modbus_sess_tick(scan_modbus_sess_t *s);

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
