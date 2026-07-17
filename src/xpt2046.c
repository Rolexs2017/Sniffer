/**
 * @file xpt2046.c
 * @brief XPT2046 через software SPI (GPIO), чтобы не конфликтовать с HAL SPI3 LCD.
 */
#include "xpt2046.h"
#include "sniffer_config.h"
#include "main.h"

extern SPI_HandleTypeDef hspi3;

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

#ifndef TOUCH_Z_THRESHOLD
#define TOUCH_Z_THRESHOLD  100
#endif

#ifndef TOUCH_SWAP_XY
#define TOUCH_SWAP_XY  1
#endif
#ifndef TOUCH_INVERT_X
#define TOUCH_INVERT_X 1
#endif
#ifndef TOUCH_INVERT_Y
#define TOUCH_INVERT_Y 1
#endif

static uint8_t s_enabled = 1;
static uint16_t s_last_z;
static uint16_t s_raw_x;
static uint16_t s_raw_y;

static uint16_t s_xmin = TOUCH_X_MIN;
static uint16_t s_xmax = TOUCH_X_MAX;
static uint16_t s_ymin = TOUCH_Y_MIN;
static uint16_t s_ymax = TOUCH_Y_MAX;

static void delay_short(void)
{
    for (volatile int i = 0; i < 8; i++) {
    }
}

static void tft_cs_hi(void)
{
    HAL_GPIO_WritePin(TFT_CS_PORT, TFT_CS_PIN, GPIO_PIN_SET);
}

static void touch_cs(bool on)
{
    HAL_GPIO_WritePin(TOUCH_CS_PORT, TOUCH_CS_PIN, on ? GPIO_PIN_RESET : GPIO_PIN_SET);
}

/* Временно переводим SPI3-пины в GPIO для bit-bang */
static void pins_to_gpio(void)
{
    GPIO_InitTypeDef g = {0};
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    /* PB3 SCK, PB5 MOSI — out */
    g.Pin = GPIO_PIN_3 | GPIO_PIN_5;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOB, &g);

    /* PB4 MISO — in */
    g.Pin = GPIO_PIN_4;
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOB, &g);

    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_3, GPIO_PIN_RESET); /* SCK idle low = Mode 0 */
}

static void pins_to_spi(void)
{
    GPIO_InitTypeDef g = {0};
    g.Pin = GPIO_PIN_3 | GPIO_PIN_5;
    g.Mode = GPIO_MODE_AF_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_VERY_HIGH;
    g.Alternate = GPIO_AF6_SPI3;
    HAL_GPIO_Init(GPIOB, &g);

    g.Pin = GPIO_PIN_4;
    g.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOB, &g);
}

static uint8_t bb_xfer(uint8_t out)
{
    uint8_t in = 0;
    for (int i = 0; i < 8; i++) {
        if (out & 0x80u) {
            HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_SET);
        } else {
            HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_RESET);
        }
        out <<= 1;
        delay_short();
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_3, GPIO_PIN_SET); /* rising: sample */
        delay_short();
        in <<= 1;
        if (HAL_GPIO_ReadPin(GPIOB, GPIO_PIN_4) == GPIO_PIN_SET) {
            in |= 1u;
        }
        HAL_GPIO_WritePin(GPIOB, GPIO_PIN_3, GPIO_PIN_RESET);
        delay_short();
    }
    return in;
}

static uint16_t read_adc(uint8_t cmd)
{
    tft_cs_hi();
    pins_to_gpio();
    touch_cs(true);
    delay_short();

    (void)bb_xfer(cmd);
    uint8_t hi = bb_xfer(0);
    uint8_t lo = bb_xfer(0);

    touch_cs(false);
    pins_to_spi();

    return (uint16_t)((((uint16_t)hi << 8) | lo) >> 3) & 0x0FFFu;
}

static uint16_t read_z(void)
{
    uint16_t z1 = read_adc(0xB1);
    uint16_t z2 = read_adc(0xC1);
    if (z1 > z2) {
        s_last_z = (uint16_t)(z1 - z2);
    } else {
        s_last_z = z1; /* иногда хватает одного канала */
    }
    return s_last_z;
}

void xpt2046_enable(bool on)
{
    s_enabled = on ? 1u : 0u;
    tft_cs_hi();
    touch_cs(false);
    pins_to_spi();
}

bool xpt2046_init(void)
{
    tft_cs_hi();
    touch_cs(false);
    s_enabled = 1;
    s_last_z = 0;
    s_raw_x = 0;
    s_raw_y = 0;
    s_xmin = TOUCH_X_MIN;
    s_xmax = TOUCH_X_MAX;
    s_ymin = TOUCH_Y_MIN;
    s_ymax = TOUCH_Y_MAX;
    (void)read_adc(0xD0);
    pins_to_spi();
    return true;
}

void xpt2046_get_cal(xpt2046_cal_t *cal)
{
    if (!cal) {
        return;
    }
    cal->x_min = s_xmin;
    cal->x_max = s_xmax;
    cal->y_min = s_ymin;
    cal->y_max = s_ymax;
}

void xpt2046_set_cal(const xpt2046_cal_t *cal)
{
    if (!cal) {
        return;
    }
    if (cal->x_max > (uint16_t)(cal->x_min + 100u)) {
        s_xmin = cal->x_min;
        s_xmax = cal->x_max;
    }
    if (cal->y_max > (uint16_t)(cal->y_min + 100u)) {
        s_ymin = cal->y_min;
        s_ymax = cal->y_max;
    }
}

void xpt2046_reset_cal(void)
{
    s_xmin = TOUCH_X_MIN;
    s_xmax = TOUCH_X_MAX;
    s_ymin = TOUCH_Y_MIN;
    s_ymax = TOUCH_Y_MAX;
}

static uint16_t map_u16(uint16_t v, uint16_t in_min, uint16_t in_max, uint16_t out_max)
{
    if (in_max <= in_min) {
        return 0;
    }
    if (v < in_min) {
        v = in_min;
    }
    if (v > in_max) {
        v = in_max;
    }
    return (uint16_t)(((uint32_t)(v - in_min) * out_max) / (uint32_t)(in_max - in_min));
}

static void xpt2046_sample_raw(uint16_t *x, uint16_t *y, uint16_t *z)
{
    uint32_t sx = 0, sy = 0;
    for (int i = 0; i < 3; i++) {
        sx += read_adc(0xD1);
        sy += read_adc(0x91);
    }
    s_raw_x = (uint16_t)(sx / 3);
    s_raw_y = (uint16_t)(sy / 3);
    s_last_z = read_z();
    pins_to_spi();
    if (x) {
        *x = s_raw_x;
    }
    if (y) {
        *y = s_raw_y;
    }
    if (z) {
        *z = s_last_z;
    }
}

bool xpt2046_read(uint16_t *x, uint16_t *y)
{
    if (!x || !y || !s_enabled) {
        return false;
    }

    bool irq = (HAL_GPIO_ReadPin(TOUCH_IRQ_PORT, TOUCH_IRQ_PIN) == GPIO_PIN_RESET);

    uint16_t rx, ry, rz;
    xpt2046_sample_raw(&rx, &ry, &rz);

    /* Только давление Z (+ IRQ как подсказка). Без mid-range эвристики —
     * она давала ложные касания от шума. */
    bool pressed = (rz >= TOUCH_Z_THRESHOLD);
    if (!pressed && irq && rz >= (TOUCH_Z_THRESHOLD / 2u)) {
        pressed = true;
    }
    if (!pressed) {
        return false;
    }

    if (rx < (s_xmin > 50u ? (uint16_t)(s_xmin - 50u) : 0u) ||
        rx > (uint16_t)(s_xmax + 50u) ||
        ry < (s_ymin > 50u ? (uint16_t)(s_ymin - 50u) : 0u) ||
        ry > (uint16_t)(s_ymax + 50u)) {
        return false;
    }

    /* повторный сэмпл — координаты должны совпасть */
    uint16_t rx2, ry2, rz2;
    xpt2046_sample_raw(&rx2, &ry2, &rz2);
    if (rz2 < (TOUCH_Z_THRESHOLD / 2u)) {
        return false;
    }
    int16_t dx = (int16_t)rx - (int16_t)rx2;
    int16_t dy = (int16_t)ry - (int16_t)ry2;
    if (dx < 0) {
        dx = (int16_t)(-dx);
    }
    if (dy < 0) {
        dy = (int16_t)(-dy);
    }
    if (dx > 80 || dy > 80) {
        return false;
    }
    rx = (uint16_t)(((uint32_t)rx + rx2) / 2u);
    ry = (uint16_t)(((uint32_t)ry + ry2) / 2u);

    uint16_t raw_x = rx;
    uint16_t raw_y = ry;

#if TOUCH_SWAP_XY
    uint16_t t = raw_x;
    raw_x = raw_y;
    raw_y = t;
#endif

    uint16_t sx_scr = map_u16(raw_x, s_xmin, s_xmax, TFT_WIDTH - 1);
    uint16_t sy_scr = map_u16(raw_y, s_ymin, s_ymax, TFT_HEIGHT - 1);

#if TOUCH_INVERT_X
    sx_scr = (uint16_t)((TFT_WIDTH - 1) - sx_scr);
#endif
#if TOUCH_INVERT_Y
    sy_scr = (uint16_t)((TFT_HEIGHT - 1) - sy_scr);
#endif

    *x = sx_scr;
    *y = sy_scr;
    return true;
}

bool xpt2046_read_raw(uint16_t *raw_x, uint16_t *raw_y)
{
    if (!raw_x || !raw_y || !s_enabled) {
        return false;
    }
    uint16_t rx, ry, rz;
    xpt2046_sample_raw(&rx, &ry, &rz);
    if (rz < TOUCH_Z_THRESHOLD) {
        return false;
    }
    uint16_t rx2, ry2, rz2;
    xpt2046_sample_raw(&rx2, &ry2, &rz2);
    if (rz2 < (TOUCH_Z_THRESHOLD / 2u)) {
        return false;
    }
    rx = (uint16_t)(((uint32_t)rx + rx2) / 2u);
    ry = (uint16_t)(((uint32_t)ry + ry2) / 2u);
#if TOUCH_SWAP_XY
    uint16_t t = rx;
    rx = ry;
    ry = t;
#endif
    *raw_x = rx;
    *raw_y = ry;
    return true;
}
