/**
 * @file scan_obd.h
 * @brief Активный OBD-сканер (ISO-TP TX/RX через MCP2515).
 */
#ifndef SCAN_OBD_H
#define SCAN_OBD_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCAN_OBD_MODE_01  (1u << 0) /* current data */
#define SCAN_OBD_MODE_03  (1u << 1) /* stored DTC */
#define SCAN_OBD_MODE_07  (1u << 2) /* pending DTC */
#define SCAN_OBD_MODE_0A  (1u << 3) /* permanent DTC */
#define SCAN_OBD_MODE_09  (1u << 4) /* vehicle info */
#define SCAN_OBD_MODE_04  (1u << 5) /* clear DTC — отдельно */

typedef enum {
    SCAN_OBD_IDLE = 0,
    SCAN_OBD_RUNNING,
    SCAN_OBD_DONE,
    SCAN_OBD_ERROR,
    SCAN_OBD_STOPPED
} scan_obd_state_t;

/** Строка без \\r\\n — UI пишет в лог/экран. */
typedef void (*scan_obd_line_fn)(const char *line);

/**
 * Старт скана. mode_mask — SCAN_OBD_MODE_* (04 обычно отдельно).
 * bitrate_hz — 125k/250k/500k/1M.
 */
bool scan_obd_begin(uint8_t mode_mask, uint32_t bitrate_hz);

void scan_obd_stop(void);
/** Вызывать из ui_poll / main loop (после sniff_app_poll). */
void scan_obd_poll(void);

scan_obd_state_t scan_obd_state(void);
uint8_t scan_obd_progress_pct(void);
void scan_obd_status_text(char *dst, size_t dst_sz);

void scan_obd_set_line_fn(scan_obd_line_fn fn);

/** Строка «M01 PID0C  OK» / «M01 PID0C  -» для экрана сканера. */
void scan_obd_live_text(char *dst, size_t dst_sz);

#ifdef __cplusplus
}
#endif

#endif /* SCAN_OBD_H */
