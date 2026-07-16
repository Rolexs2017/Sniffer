/**
 * @file xpt2046.c
 * @brief Resistive touch on shared SPI3 (separate CS).
 */
#include "xpt2046.h"
#include "sniffer_config.h"
#include "main.h"

extern SPI_HandleTypeDef hspi3;

/* Сырые калибровочные пределы — подстрой при необходимости */
#ifndef TOUCH_X_MIN
#define TOUCH_X_MIN  200
#endif
#ifndef TOUCH_X_MAX
#define TOUCH_X_MAX  3900
#endif
#ifndef TOUCH_Y_MIN
#define TOUCH_Y_MIN  200
#endif
#ifndef TOUCH_Y_MAX
#define TOUCH_Y_MAX  3900
#endif

static void tft_cs_idle(void)
{
    HAL_GPIO_WritePin(TFT_CS_PORT, TFT_CS_PIN, GPIO_PIN_SET);
}

static void touch_cs(bool on)
{
    HAL_GPIO_WritePin(TOUCH_CS_PORT, TOUCH_CS_PIN, on ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

static uint16_t read_adc(uint8_t cmd)
{
    uint8_t tx[3] = { cmd, 0, 0 };
    uint8_t rx[3] = { 0 };
    tft_cs_idle();
    touch_cs(true);
    (void)HAL_SPI_TransmitReceive(&hspi3, tx, rx, 3, 20);
    touch_cs(false);
    return (uint16_t)(((rx[1] << 8) | rx[2]) >> 3);
}

bool xpt2046_init(void)
{
    tft_cs_idle();
    touch_cs(false);
    return true;
}

bool xpt2046_touched(void)
{
    return HAL_GPIO_ReadPin(TOUCH_IRQ_PORT, TOUCH_IRQ_PIN) == GPIO_PIN_RESET;
}

static uint16_t map_u16(uint16_t v, uint16_t in_min, uint16_t in_max, uint16_t out_max)
{
    if (v < in_min) {
        v = in_min;
    }
    if (v > in_max) {
        v = in_max;
    }
    return (uint16_t)(((uint32_t)(v - in_min) * out_max) / (in_max - in_min + 1u));
}

bool xpt2046_read(uint16_t *x, uint16_t *y)
{
    if (!x || !y || !xpt2046_touched()) {
        return false;
    }

    /* усреднение */
    uint32_t sx = 0, sy = 0;
    const int n = 4;
    for (int i = 0; i < n; i++) {
        sx += read_adc(0xD0); /* X */
        sy += read_adc(0x90); /* Y */
    }
    uint16_t raw_x = (uint16_t)(sx / n);
    uint16_t raw_y = (uint16_t)(sy / n);

    /* landscape: подогнать оси под ILI9341 MADCTL 0x28 */
    *x = map_u16(raw_x, TOUCH_X_MIN, TOUCH_X_MAX, TFT_WIDTH - 1);
    *y = map_u16(raw_y, TOUCH_Y_MIN, TOUCH_Y_MAX, TFT_HEIGHT - 1);
    return true;
}
