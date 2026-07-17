/**
 * @file watchdog.c
 * @brief IWDG на LSI ≈32 кГц: PSC=64, RLR=1999 → ~4.0 с номинально.
 */
#include "watchdog.h"
#include "main.h"

static IWDG_HandleTypeDef s_hiwdg;
static uint8_t s_ready;

void watchdog_init(void)
{
    s_hiwdg.Instance = IWDG;
    s_hiwdg.Init.Prescaler = IWDG_PRESCALER_64;
    s_hiwdg.Init.Reload = 1999u;
    if (HAL_IWDG_Init(&s_hiwdg) != HAL_OK) {
        s_ready = 0;
        return;
    }
    s_ready = 1;
}

void watchdog_kick(void)
{
    if (s_ready) {
        (void)HAL_IWDG_Refresh(&s_hiwdg);
    }
}
