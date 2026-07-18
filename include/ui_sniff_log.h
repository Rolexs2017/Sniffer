/**
 * @file ui_sniff_log.h
 * @brief Общий кольцевой live-лог для экранов сниффера/сканера.
 */
#ifndef UI_SNIFF_LOG_H
#define UI_SNIFF_LOG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UI_SNIFF_LOG_LINES  10u
#define UI_SNIFF_LOG_COLS   32u

typedef struct {
    char lines[UI_SNIFF_LOG_LINES][UI_SNIFF_LOG_COLS];
    uint8_t head;
    uint8_t count;
    uint8_t dirty;
} sniff_ui_log_t;

typedef enum {
    SNIFF_LOG_STYLE_MARK = 0,
    SNIFF_LOG_STYLE_CYAN,
    SNIFF_LOG_STYLE_OBD
} sniff_log_style_t;

void sniff_ui_log_clear(sniff_ui_log_t *log, uint16_t *frames);
void sniff_ui_log_push(sniff_ui_log_t *log, const char *line);
void sniff_ui_log_draw(sniff_ui_log_t *log, sniff_log_style_t style,
                       uint16_t y0, uint8_t max_lines);

#ifdef __cplusplus
}
#endif

#endif /* UI_SNIFF_LOG_H */
