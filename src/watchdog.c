/**
 * @file watchdog.c
 * @brief Independent Watchdog (IWDG) на LSI ≈32 кГц, PSC=64.
 */
#include "watchdog.h"
#include "sniffer_config.h"
#include "main.h"

static IWDG_HandleTypeDef s_hiwdg;
static uint8_t s_ready;

void watchdog_init(void)
{
#if defined(WATCHDOG_DISABLE)
    s_ready = 0;
    (void)s_hiwdg;
#else
    s_hiwdg.Instance = IWDG;
    s_hiwdg.Init.Prescaler = IWDG_PRESCALER_64;
    s_hiwdg.Init.Reload = WATCHDOG_IWDG_RELOAD;
    if (HAL_IWDG_Init(&s_hiwdg) != HAL_OK) {
        s_ready = 0;
        return;
    }
    s_ready = 1;
#endif
}

void watchdog_kick(void)
{
#if !defined(WATCHDOG_DISABLE)
    if (s_ready) {
        (void)HAL_IWDG_Refresh(&s_hiwdg);
    }
#else
    (void)s_ready;
#endif
}
