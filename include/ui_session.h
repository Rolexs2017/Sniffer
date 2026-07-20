/**
 * @file ui_session.h
 * @brief Общая логика сессии сниффера: лог-файл + capture policy.
 */
#ifndef UI_SESSION_H
#define UI_SESSION_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool ui_session_begin(const char *name_8_3, const char *proto, const char *params);
void ui_session_flog_line(const char *body);
/** Записать строку только если cap_should_log(match). */
bool ui_session_flog_line_ex(const char *body, bool match);
/**
 * Компактная бинарная запись в .SNF (меньше CPU/flash чем ASCII hex).
 * type: 1=UART 2=MB 3=I2C 4=CAN 5=OBD
 * meta/meta_len — опциональный префикс (CAN id и т.п.).
 */
bool ui_session_flog_bin(uint8_t type, const uint8_t *meta, uint8_t meta_len,
                         const uint8_t *data, uint16_t data_len, bool match);
void ui_session_mark(const char *note);
void ui_session_format_stats(char *dst, uint16_t dst_sz);

uint16_t ui_session_hex_bytes(char *dst, uint16_t dst_sz,
                              const uint8_t *data, uint16_t len, uint16_t max_bytes);

/** Для UI: не чаще раза в period_ms (файл пишется всегда через flog_*). */
bool ui_session_ui_log_ok(uint32_t period_ms);

#ifdef __cplusplus
}
#endif

#endif /* UI_SESSION_H */
