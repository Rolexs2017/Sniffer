/**
 * @file wall_time.h
 * @brief Мягкие часы: Unix epoch + HAL_GetTick (без батареи).
 */
#ifndef WALL_TIME_H
#define WALL_TIME_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void wall_time_init(void);
/** Задать текущее Unix-время (сек). Привязка к HAL_GetTick. */
void wall_time_set_unix(uint32_t unix_sec);
bool wall_time_is_set(void);
uint32_t wall_time_unix_now(void);
/** "YYYY-MM-DD HH:MM:SS" или "----/--/-- --:--:--" */
void wall_time_format(char *dst, uint16_t dst_sz);
/** Коротко для лога: "2026-07-18T08:30:00" или "". */
void wall_time_format_iso(char *dst, uint16_t dst_sz);

#ifdef __cplusplus
}
#endif

#endif
