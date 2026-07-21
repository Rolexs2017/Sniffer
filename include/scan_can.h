/**
 * @file scan_can.h
 * @brief Пассивный сканер CAN: listen-only сбор уникальных ID.
 */
#ifndef SCAN_CAN_H
#define SCAN_CAN_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCAN_CAN_ID_MAX  64u

typedef struct {
    uint32_t id;
    uint8_t  ext;
    uint8_t  rtr;
    uint8_t  dlc;
    uint8_t  data[8];
    uint32_t count;
} scan_can_entry_t;

typedef enum {
    SCAN_CAN_IDLE = 0,
    SCAN_CAN_RUNNING,
    SCAN_CAN_DONE,
    SCAN_CAN_STOPPED,
    SCAN_CAN_ERROR
} scan_can_state_t;

/**
 * Старт listen-only сбора ID.
 * @param duration_ms 0 = до scan_can_stop(); иначе авто-стоп по таймеру.
 */
bool scan_can_begin(uint32_t bitrate_hz, uint32_t duration_ms);
void scan_can_stop(void);
/** Вызывать из ui_poll после sniff_app_poll. */
void scan_can_poll(void);

scan_can_state_t scan_can_state(void);
uint8_t scan_can_progress_pct(void);
void scan_can_status_text(char *dst, size_t dst_sz);

uint16_t scan_can_count(void);
const scan_can_entry_t *scan_can_entries(void);
bool scan_can_overflow(void);

/** Строка «ID 7E0  OK» / «ID ---  -» для экрана сканера. */
void scan_can_live_text(char *dst, size_t dst_sz);

#ifdef __cplusplus
}
#endif

#endif /* SCAN_CAN_H */
