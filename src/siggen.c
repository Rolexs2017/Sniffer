/**
 * @file siggen.c
 * @brief PB15 = TIM1_CH3N; частота TIM1 общая с подсветкой (CH1).
 */
#include "siggen.h"
#include "ili9341.h"
#include "sniffer_config.h"
#include "main.h"

static uint32_t s_freq_hz = 1000u;
static uint8_t  s_duty_pct = 50u;
static uint8_t  s_run;

static uint32_t freq_step_of(uint32_t f)
{
    if (f < 100u) {
        return 1u;
    }
    if (f < 1000u) {
        return 10u;
    }
    if (f < 10000u) {
        return 100u;
    }
    return 1000u;
}

static uint8_t duty_step_of(uint8_t d)
{
    (void)d;
    return 5u;
}

static void apply_hw(void)
{
    if (!ili9341_pwm_ready()) {
        return;
    }
    if (!s_run) {
        ili9341_pwm_ch3_enable(false);
        return;
    }
    (void)ili9341_pwm_set_hz(s_freq_hz);
    ili9341_pwm_set_ch3_duty(s_duty_pct);
    ili9341_pwm_ch3_enable(true);
}

bool siggen_init(void)
{
    s_freq_hz = 1000u;
    s_duty_pct = 50u;
    s_run = 0;
    /* Старт: 30 кГц 50% тестовый меандр (как раньше) — пока ген не в Stop явно.
     * Держим Stop, PB15 low; пользователь жмёт Пуск. */
    if (ili9341_pwm_ready()) {
        ili9341_pwm_ch3_enable(false);
    }
    return true;
}

void siggen_start(void)
{
    s_run = 1;
    apply_hw();
}

void siggen_stop(void)
{
    s_run = 0;
    apply_hw();
    /* TIM1 общий с подсветкой — вернуть ~30 кГц, чтобы BL не мерцал */
    if (ili9341_pwm_ready()) {
        (void)ili9341_pwm_set_hz(30000u);
    }
}

bool siggen_is_run(void)
{
    return s_run != 0;
}

void siggen_toggle(void)
{
    if (s_run) {
        siggen_stop();
    } else {
        siggen_start();
    }
}

void siggen_set_freq_hz(uint32_t hz)
{
    if (hz < SIGGEN_FREQ_MIN_HZ) {
        hz = SIGGEN_FREQ_MIN_HZ;
    }
    if (hz > SIGGEN_FREQ_MAX_HZ) {
        hz = SIGGEN_FREQ_MAX_HZ;
    }
    s_freq_hz = hz;
    if (s_run) {
        apply_hw();
    }
}

void siggen_set_duty_pct(uint8_t pct)
{
    if (pct < SIGGEN_DUTY_MIN_PCT) {
        pct = SIGGEN_DUTY_MIN_PCT;
    }
    if (pct > SIGGEN_DUTY_MAX_PCT) {
        pct = SIGGEN_DUTY_MAX_PCT;
    }
    s_duty_pct = pct;
    if (s_run) {
        apply_hw();
    }
}

void siggen_freq_step(int dir)
{
    uint32_t st = freq_step_of(s_freq_hz);
    if (dir > 0) {
        if (s_freq_hz > SIGGEN_FREQ_MAX_HZ - st) {
            s_freq_hz = SIGGEN_FREQ_MAX_HZ;
        } else {
            s_freq_hz += st;
        }
    } else if (dir < 0) {
        if (s_freq_hz < SIGGEN_FREQ_MIN_HZ + st) {
            s_freq_hz = SIGGEN_FREQ_MIN_HZ;
        } else {
            s_freq_hz -= st;
        }
    }
    if (s_run) {
        apply_hw();
    }
}

void siggen_duty_step(int dir)
{
    uint8_t st = duty_step_of(s_duty_pct);
    if (dir > 0) {
        if (s_duty_pct > SIGGEN_DUTY_MAX_PCT - st) {
            s_duty_pct = SIGGEN_DUTY_MAX_PCT;
        } else {
            s_duty_pct = (uint8_t)(s_duty_pct + st);
        }
    } else if (dir < 0) {
        if (s_duty_pct < SIGGEN_DUTY_MIN_PCT + st) {
            s_duty_pct = SIGGEN_DUTY_MIN_PCT;
        } else {
            s_duty_pct = (uint8_t)(s_duty_pct - st);
        }
    }
    if (s_run) {
        apply_hw();
    }
}

uint32_t siggen_freq_hz(void)
{
    return s_freq_hz;
}

uint8_t siggen_duty_pct(void)
{
    return s_duty_pct;
}

uint32_t siggen_skvazh_x100(void)
{
    if (s_duty_pct == 0u) {
        return 0;
    }
    return (10000u + (s_duty_pct / 2u)) / s_duty_pct; /* 100/duty * 100 */
}
