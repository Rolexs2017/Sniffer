/**
 * @file capture_policy.h
 * @brief Фильтр записи + триггер Arm/Capture + статистика сессии.
 */
#ifndef CAPTURE_POLICY_H
#define CAPTURE_POLICY_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CAP_TRIG_OFF = 0,   /* обычный режим: пишем сразу */
    CAP_TRIG_ARMED,     /* ждём условие, в файл не пишем */
    CAP_TRIG_RUN,       /* пишем после триггера */
    CAP_TRIG_DONE       /* авто-стоп */
} cap_trig_state_t;

typedef enum {
    CAP_FILT_ALL = 0,
    CAP_FILT_MATCH,
    CAP_FILT_EXCEPT
} cap_filt_mode_t;

typedef struct {
    cap_filt_mode_t mode;
    /* CAN */
    uint32_t can_id;
    uint32_t can_mask;   /* 0 = exact id when mode!=ALL */
    uint8_t  can_use;
    /* I2C */
    uint8_t  i2c_addr;
    uint8_t  i2c_use;
    /* Modbus */
    uint8_t  mb_addr;
    uint8_t  mb_fc;      /* 0xFF = any FC */
    uint8_t  mb_use;
    /* UART substring (ASCII, empty = off) */
    char     uart_sub[12];
    uint8_t  uart_use;
} cap_filter_t;

typedef struct {
    uint8_t  enabled;       /* 0 = off (immediate write) */
    uint8_t  proto;         /* 0=any 1=can 2=uart 3=i2c 4=mb */
    uint32_t can_id;
    uint8_t  i2c_addr;
    uint8_t  mb_addr;
    char     uart_sub[12];
    uint16_t stop_frames;   /* 0 = manual only */
    uint16_t stop_ms;       /* 0 = off */
} cap_trigger_cfg_t;

typedef struct {
    uint32_t frames_ui;
    uint32_t frames_file;
    uint32_t bytes_file;
    uint32_t filtered;
    uint32_t t0_ms;
    uint32_t trigger_ms;
} cap_stats_t;

void cap_policy_reset(void);
cap_filter_t *cap_filter(void);
cap_trigger_cfg_t *cap_trigger_cfg(void);
cap_trig_state_t cap_trig_state(void);
const cap_stats_t *cap_stats(void);

void cap_session_begin(void);
void cap_arm(void);          /* enabled trigger → ARMED */
void cap_force_run(void);    /* как обычный старт */
void cap_disarm(void);

/** Решение: писать ли кадр в файл. match=true если кадр «интересный». */
bool cap_should_log(bool match);
/** Уведомить о записанной строке / UI кадре. */
void cap_note_ui_frame(void);
void cap_note_file_bytes(uint16_t n);
void cap_note_filtered(void);

/** Авто-стоп по лимиту кадров/времени после триггера. */
bool cap_should_autostop(void);

void cap_filter_cycle_mode(void);
const char *cap_filter_mode_label(void);
const char *cap_trig_state_label(void);

#ifdef __cplusplus
}
#endif

#endif
