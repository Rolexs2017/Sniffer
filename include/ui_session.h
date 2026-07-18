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
void ui_session_mark(const char *note);
void ui_session_format_stats(char *dst, uint16_t dst_sz);

uint16_t ui_session_hex_bytes(char *dst, uint16_t dst_sz,
                              const uint8_t *data, uint16_t len, uint16_t max_bytes);

#ifdef __cplusplus
}
#endif

#endif /* UI_SESSION_H */
