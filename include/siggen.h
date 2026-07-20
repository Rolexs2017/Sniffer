/**
 * @file siggen.h
 * @brief Генератор импульсов на PB15 (TIM1_CH3N): частота + заполнение.
 */
#ifndef SIGGEN_H
#define SIGGEN_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SIGGEN_FREQ_MIN_HZ   10u
#define SIGGEN_FREQ_MAX_HZ   100000u
#define SIGGEN_DUTY_MIN_PCT  1u
#define SIGGEN_DUTY_MAX_PCT  99u

bool     siggen_init(void);
void     siggen_start(void);
void     siggen_stop(void);
bool     siggen_is_run(void);
void     siggen_toggle(void);

void     siggen_freq_step(int dir);
void     siggen_duty_step(int dir);
void     siggen_set_freq_hz(uint32_t hz);
void     siggen_set_duty_pct(uint8_t pct);

uint32_t siggen_freq_hz(void);
uint8_t  siggen_duty_pct(void);
/** Скважность = 100 / duty% (×100 для 2 знаков: 250 = 2.50) */
uint32_t siggen_skvazh_x100(void);

#ifdef __cplusplus
}
#endif

#endif /* SIGGEN_H */
