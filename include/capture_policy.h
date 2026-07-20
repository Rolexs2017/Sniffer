/**
 * @file capture_policy.h
 * @brief Фильтр записи + статистика сессии (без триггеров — анализ на ПК).
 */
#ifndef CAPTURE_POLICY_H
#define CAPTURE_POLICY_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CAP_FILT_ALL = 0,
    CAP_FILT_MATCH,
    CAP_FILT_EXCEPT
} cap_filt_mode_t;

typedef struct {
    cap_filt_mode_t mode;
    uint32_t can_id;
    uint32_t can_mask;
    uint8_t  can_use;
    uint8_t  i2c_addr;
    uint8_t  i2c_use;
    uint8_t  mb_addr;
    uint8_t  mb_fc;      /* 0xFF = any FC */
    uint8_t  mb_use;
    char     uart_sub[12];
    uint8_t  uart_use;
} cap_filter_t;

typedef struct {
    uint32_t frames_ui;
    uint32_t frames_file;
    uint32_t bytes_file;
    uint32_t filtered;
    uint32_t t0_ms;
} cap_stats_t;

void cap_policy_reset(void);
cap_filter_t *cap_filter(void);
const cap_stats_t *cap_stats(void);

void cap_session_begin(void);

/** Решение: писать ли кадр в файл. match=true если кадр «интересный». */
bool cap_should_log(bool match);
void cap_note_ui_frame(void);
void cap_note_file_bytes(uint16_t n);
void cap_note_filtered(void);

void cap_filter_cycle_mode(void);
const char *cap_filter_mode_label(void);

#ifdef __cplusplus
}
#endif

#endif
