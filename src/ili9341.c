/**
 * @file ili9341.c
 * @brief ILI9341 SPI — CS удерживается на всю транзакцию (важно для клонов).
 */
#include "ili9341.h"
#include "sniffer_config.h"
#include "main.h"

extern SPI_HandleTypeDef hspi3;

static uint8_t s_bl_pct = 100;
static TIM_HandleTypeDef s_htim1;
static uint8_t s_bl_pwm_ok;
static uint32_t s_pwm_arr = 2799u;
static uint32_t s_pwm_hz = 30000u;
static uint8_t s_ch3_on;
static uint8_t s_ch3_duty = 50u;

static void bl_apply_compare(void)
{
    if (!s_bl_pwm_ok) {
        return;
    }
    uint32_t pulse = ((uint32_t)s_bl_pct * s_pwm_arr) / 100u;
    __HAL_TIM_SET_COMPARE(&s_htim1, TIM_CHANNEL_1, pulse);
}

static void ch3_apply_compare(void)
{
    if (!s_bl_pwm_ok || !s_ch3_on) {
        return;
    }
    uint32_t pulse = ((uint32_t)s_ch3_duty * s_pwm_arr) / 100u;
    if (pulse == 0u) {
        pulse = 1u;
    }
    if (pulse >= s_pwm_arr) {
        pulse = s_pwm_arr - 1u;
    }
    __HAL_TIM_SET_COMPARE(&s_htim1, TIM_CHANNEL_3, pulse);
}

static void backlight_pwm_init(void)
{
    __HAL_RCC_TIM1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();

    GPIO_InitTypeDef g = {0};
    g.Pin = TFT_BL_PIN;
    g.Mode = GPIO_MODE_AF_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_LOW;
    g.Alternate = GPIO_AF1_TIM1;
    HAL_GPIO_Init(TFT_BL_PORT, &g);

    /* TIM1 @ 84 МГц: по умолчанию 30 кГц */
    s_htim1.Instance = TIM1;
    s_htim1.Init.Prescaler = 0;
    s_htim1.Init.CounterMode = TIM_COUNTERMODE_UP;
    s_htim1.Init.Period = 2799;
    s_htim1.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    s_htim1.Init.RepetitionCounter = 0;
    s_htim1.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_ENABLE;
    if (HAL_TIM_PWM_Init(&s_htim1) != HAL_OK) {
        g.Mode = GPIO_MODE_OUTPUT_PP;
        g.Alternate = 0;
        HAL_GPIO_Init(TFT_BL_PORT, &g);
        HAL_GPIO_WritePin(TFT_BL_PORT, TFT_BL_PIN, GPIO_PIN_SET);
        s_bl_pwm_ok = 0;
        return;
    }

    TIM_OC_InitTypeDef oc = {0};
    oc.OCMode = TIM_OCMODE_PWM1;
    oc.Pulse = 2799;
    oc.OCPolarity = TIM_OCPOLARITY_HIGH;
    oc.OCNPolarity = TIM_OCNPOLARITY_HIGH;
    oc.OCFastMode = TIM_OCFAST_DISABLE;
    oc.OCIdleState = TIM_OCIDLESTATE_RESET;
    oc.OCNIdleState = TIM_OCNIDLESTATE_RESET;
    (void)HAL_TIM_PWM_ConfigChannel(&s_htim1, &oc, TIM_CHANNEL_1);
    (void)HAL_TIM_PWM_Start(&s_htim1, TIM_CHANNEL_1);

    /* PB15 TIM1_CH3N — генератор (включается из siggen); PA10 = USART1 RX */
    __HAL_RCC_GPIOB_CLK_ENABLE();
    g.Pin = SCOPE_TEST_OUT_PIN;
    g.Speed = GPIO_SPEED_FREQ_HIGH;
    g.Alternate = GPIO_AF1_TIM1;
    g.Mode = GPIO_MODE_AF_PP;
    HAL_GPIO_Init(SCOPE_TEST_OUT_PORT, &g);
    oc.Pulse = 1400;
    (void)HAL_TIM_PWM_ConfigChannel(&s_htim1, &oc, TIM_CHANNEL_3);
    /* не стартуем CH3N — ждём siggen_start */

    __HAL_TIM_MOE_ENABLE(&s_htim1);
    s_pwm_arr = 2799u;
    s_pwm_hz = 30000u;
    s_bl_pwm_ok = 1;
    s_ch3_on = 0;
    bl_apply_compare();
}

void ili9341_set_backlight(uint8_t percent)
{
    if (percent > 100u) {
        percent = 100u;
    }
    if (percent > 0u && percent < 5u) {
        percent = 5u;
    }
    s_bl_pct = percent;
    if (s_bl_pwm_ok) {
        bl_apply_compare();
    } else {
        HAL_GPIO_WritePin(TFT_BL_PORT, TFT_BL_PIN,
                          percent ? GPIO_PIN_SET : GPIO_PIN_RESET);
    }
}

uint8_t ili9341_get_backlight(void)
{
    return s_bl_pct;
}

bool ili9341_pwm_ready(void)
{
    return s_bl_pwm_ok != 0;
}

uint32_t ili9341_pwm_get_hz(void)
{
    return s_pwm_hz;
}

bool ili9341_pwm_set_hz(uint32_t hz)
{
    if (!s_bl_pwm_ok || hz < 10u || hz > 100000u) {
        return false;
    }
    /* TIM1 clk = 84 МГц (APB2) */
    const uint32_t timclk = 84000000u;
    uint32_t div = timclk / hz;
    if (div < 2u) {
        div = 2u;
    }
    uint32_t psc = 0;
    uint32_t arr = div - 1u;
    while (arr > 0xFFFFu) {
        psc++;
        arr = (div / (psc + 1u)) - 1u;
        if (psc > 0xFFFFu) {
            return false;
        }
    }
    if (arr < 99u) {
        /* мало разрешения для % — поднять ARR */
        psc = 0;
        arr = 99u;
        /* фактическая частота будет выше запрошенной — пересчитаем ниже */
        uint32_t need = timclk / (hz * 100u);
        if (need > 0u) {
            psc = need - 1u;
            arr = 99u;
        }
    }

    __HAL_TIM_DISABLE(&s_htim1);
    __HAL_TIM_SET_PRESCALER(&s_htim1, psc);
    __HAL_TIM_SET_AUTORELOAD(&s_htim1, arr);
    s_htim1.Instance->EGR = TIM_EGR_UG;
    s_pwm_arr = arr;
    s_pwm_hz = timclk / ((psc + 1u) * (arr + 1u));
    bl_apply_compare();
    ch3_apply_compare();
    __HAL_TIM_ENABLE(&s_htim1);
    return true;
}

void ili9341_pwm_set_ch3_duty(uint8_t pct)
{
    if (pct < 1u) {
        pct = 1u;
    }
    if (pct > 99u) {
        pct = 99u;
    }
    s_ch3_duty = pct;
    ch3_apply_compare();
}

void ili9341_pwm_ch3_enable(bool on)
{
    if (!s_bl_pwm_ok) {
        return;
    }
    if (on) {
        GPIO_InitTypeDef g = {0};
        __HAL_RCC_GPIOB_CLK_ENABLE();
        g.Pin = SCOPE_TEST_OUT_PIN;
        g.Mode = GPIO_MODE_AF_PP;
        g.Pull = GPIO_NOPULL;
        g.Speed = GPIO_SPEED_FREQ_HIGH;
        g.Alternate = GPIO_AF1_TIM1;
        HAL_GPIO_Init(SCOPE_TEST_OUT_PORT, &g);
        ch3_apply_compare();
        if (!s_ch3_on) {
            (void)HAL_TIMEx_PWMN_Start(&s_htim1, TIM_CHANNEL_3);
            s_ch3_on = 1;
        }
    } else {
        if (s_ch3_on) {
            (void)HAL_TIMEx_PWMN_Stop(&s_htim1, TIM_CHANNEL_3);
            s_ch3_on = 0;
        }
        GPIO_InitTypeDef g = {0};
        g.Pin = SCOPE_TEST_OUT_PIN;
        g.Mode = GPIO_MODE_OUTPUT_PP;
        g.Pull = GPIO_NOPULL;
        g.Speed = GPIO_SPEED_FREQ_HIGH;
        HAL_GPIO_Init(SCOPE_TEST_OUT_PORT, &g);
        HAL_GPIO_WritePin(SCOPE_TEST_OUT_PORT, SCOPE_TEST_OUT_PIN, GPIO_PIN_RESET);
    }
}

/* ASCII 32..126 */
static const uint8_t font5x7[][5] = {
    {0x00,0x00,0x00,0x00,0x00},{0x00,0x00,0x5F,0x00,0x00},{0x00,0x07,0x00,0x07,0x00},
    {0x14,0x7F,0x14,0x7F,0x14},{0x24,0x2A,0x7F,0x2A,0x12},{0x23,0x13,0x08,0x64,0x62},
    {0x36,0x49,0x55,0x22,0x50},{0x00,0x05,0x03,0x00,0x00},{0x00,0x1C,0x22,0x41,0x00},
    {0x00,0x41,0x22,0x1C,0x00},{0x08,0x2A,0x1C,0x2A,0x08},{0x08,0x08,0x3E,0x08,0x08},
    {0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},{0x00,0x60,0x60,0x00,0x00},
    {0x20,0x10,0x08,0x04,0x02},{0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},{0x18,0x14,0x12,0x7F,0x10},
    {0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},{0x00,0x36,0x36,0x00,0x00},
    {0x00,0x56,0x36,0x00,0x00},{0x00,0x08,0x14,0x22,0x41},{0x14,0x14,0x14,0x14,0x14},
    {0x41,0x22,0x14,0x08,0x00},{0x02,0x01,0x51,0x09,0x06},{0x32,0x49,0x79,0x41,0x3E},
    {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},
    {0x7F,0x41,0x41,0x22,0x1C},{0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x01,0x01},
    {0x3E,0x41,0x41,0x51,0x32},{0x7F,0x08,0x08,0x08,0x7F},{0x00,0x41,0x7F,0x41,0x00},
    {0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x04,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},
    {0x7F,0x09,0x09,0x09,0x06},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},{0x3F,0x40,0x40,0x40,0x3F},
    {0x1F,0x20,0x40,0x20,0x1F},{0x7F,0x20,0x18,0x20,0x7F},{0x63,0x14,0x08,0x14,0x63},
    {0x03,0x04,0x78,0x04,0x03},{0x61,0x51,0x49,0x45,0x43},{0x00,0x7F,0x41,0x41,0x00},
    {0x02,0x04,0x08,0x10,0x20},{0x00,0x41,0x41,0x7F,0x00},{0x04,0x02,0x01,0x02,0x04},
    {0x40,0x40,0x40,0x40,0x40},{0x00,0x01,0x02,0x04,0x00},{0x20,0x54,0x54,0x54,0x78},
    {0x7F,0x48,0x44,0x44,0x38},{0x38,0x44,0x44,0x44,0x20},{0x38,0x44,0x44,0x48,0x7F},
    {0x38,0x54,0x54,0x54,0x18},{0x08,0x7E,0x09,0x01,0x02},{0x08,0x14,0x54,0x54,0x3C},
    {0x7F,0x08,0x04,0x04,0x78},{0x00,0x44,0x7D,0x40,0x00},{0x20,0x40,0x44,0x3D,0x00},
    {0x7F,0x10,0x28,0x44,0x00},{0x00,0x41,0x7F,0x40,0x00},{0x7C,0x04,0x18,0x04,0x78},
    {0x7C,0x08,0x04,0x04,0x78},{0x38,0x44,0x44,0x44,0x38},{0x7C,0x14,0x14,0x14,0x08},
    {0x08,0x14,0x14,0x18,0x7C},{0x7C,0x08,0x04,0x04,0x08},{0x48,0x54,0x54,0x54,0x20},
    {0x04,0x3F,0x44,0x40,0x20},{0x3C,0x40,0x40,0x20,0x7C},{0x1C,0x20,0x40,0x20,0x1C},
    {0x3C,0x40,0x30,0x40,0x3C},{0x44,0x28,0x10,0x28,0x44},{0x0C,0x50,0x50,0x50,0x3C},
    {0x44,0x64,0x54,0x4C,0x44},
};

/* Кириллица: А-Я (0..31), а-я (32..63), Ё (64), ё (65) */
static const uint8_t font_cyr5x7[][5] = {
    {0x7E,0x11,0x11,0x11,0x7E}, /* А */
    {0x7F,0x49,0x49,0x49,0x31}, /* Б */
    {0x7F,0x49,0x49,0x49,0x36}, /* В */
    {0x7F,0x01,0x01,0x01,0x01}, /* Г */
    {0x60,0x31,0x2F,0x21,0x7F}, /* Д */
    {0x7F,0x49,0x49,0x49,0x41}, /* Е */
    {0x77,0x08,0x7F,0x08,0x77}, /* Ж */
    {0x41,0x49,0x49,0x49,0x36}, /* З */
    {0x7F,0x10,0x08,0x04,0x7F}, /* И */
    {0x7C,0x21,0x12,0x09,0x7C}, /* Й */
    {0x7F,0x08,0x14,0x22,0x41}, /* К */
    {0x40,0x3F,0x01,0x01,0x7F}, /* Л */
    {0x7F,0x02,0x0C,0x02,0x7F}, /* М */
    {0x7F,0x08,0x08,0x08,0x7F}, /* Н */
    {0x3E,0x41,0x41,0x41,0x3E}, /* О */
    {0x7F,0x01,0x01,0x01,0x7F}, /* П */
    {0x7F,0x09,0x09,0x09,0x06}, /* Р */
    {0x3E,0x41,0x41,0x41,0x22}, /* С */
    {0x01,0x01,0x7F,0x01,0x01}, /* Т */
    {0x27,0x48,0x48,0x48,0x3F}, /* У */
    {0x1E,0x21,0x7F,0x21,0x1E}, /* Ф */
    {0x63,0x14,0x08,0x14,0x63}, /* Х */
    {0x3F,0x20,0x20,0x3F,0x60}, /* Ц */
    {0x07,0x08,0x08,0x08,0x7F}, /* Ч */
    {0x7F,0x40,0x7F,0x40,0x7F}, /* Ш */
    {0x7F,0x40,0x7F,0x40,0x7F}, /* Щ (упрощ.) */
    {0x01,0x7F,0x48,0x48,0x30}, /* Ъ */
    {0x7F,0x48,0x30,0x00,0x7F}, /* Ы */
    {0x7F,0x48,0x48,0x48,0x30}, /* Ь */
    {0x22,0x49,0x49,0x49,0x3E}, /* Э */
    {0x7F,0x08,0x3E,0x41,0x3E}, /* Ю */
    {0x46,0x29,0x19,0x09,0x7F}, /* Я */
    /* а-я */
    {0x20,0x54,0x54,0x54,0x78}, /* а */
    {0x3C,0x4A,0x4A,0x49,0x31}, /* б */
    {0x7C,0x54,0x54,0x54,0x28}, /* в */
    {0x7C,0x04,0x04,0x04,0x04}, /* г */
    {0x60,0x38,0x24,0x38,0x60}, /* д */
    {0x38,0x54,0x54,0x54,0x18}, /* е */
    {0x6C,0x10,0x7C,0x10,0x6C}, /* ж */
    {0x44,0x54,0x54,0x54,0x28}, /* з */
    {0x7C,0x20,0x10,0x08,0x7C}, /* и */
    {0x7C,0x41,0x22,0x11,0x7C}, /* й */
    {0x7C,0x10,0x28,0x44,0x00}, /* к */
    {0x40,0x3C,0x04,0x04,0x7C}, /* л */
    {0x7C,0x08,0x10,0x08,0x7C}, /* м */
    {0x7C,0x10,0x10,0x10,0x7C}, /* н */
    {0x38,0x44,0x44,0x44,0x38}, /* о */
    {0x7C,0x04,0x04,0x04,0x7C}, /* п */
    {0x7C,0x14,0x14,0x14,0x08}, /* р */
    {0x38,0x44,0x44,0x44,0x20}, /* с */
    {0x04,0x04,0x7C,0x04,0x04}, /* т */
    {0x0C,0x50,0x50,0x50,0x3C}, /* у */
    {0x18,0x24,0x7E,0x24,0x18}, /* ф */
    {0x44,0x28,0x10,0x28,0x44}, /* х */
    {0x3C,0x20,0x20,0x3C,0x60}, /* ц */
    {0x0C,0x10,0x10,0x10,0x7C}, /* ч */
    {0x7C,0x40,0x7C,0x40,0x7C}, /* ш */
    {0x7C,0x40,0x7C,0x40,0x7C}, /* щ */
    {0x04,0x7C,0x50,0x50,0x20}, /* ъ */
    {0x7C,0x50,0x20,0x00,0x7C}, /* ы */
    {0x7C,0x50,0x50,0x50,0x20}, /* ь */
    {0x28,0x54,0x54,0x54,0x38}, /* э */
    {0x7C,0x10,0x38,0x44,0x38}, /* ю */
    {0x48,0x54,0x34,0x14,0x7C}, /* я */
    {0x7F,0x49,0x49,0x49,0x41}, /* Ё ≈ Е */
    {0x38,0x54,0x54,0x54,0x18}, /* ё ≈ е */
};

static int utf8_decode(const char **ps, uint32_t *cp)
{
    const uint8_t *s = (const uint8_t *)(*ps);
    if (!s || !*s) {
        return 0;
    }
    if (s[0] < 0x80u) {
        *cp = s[0];
        *ps += 1;
        return 1;
    }
    if ((s[0] & 0xE0u) == 0xC0u && (s[1] & 0xC0u) == 0x80u) {
        *cp = ((uint32_t)(s[0] & 0x1Fu) << 6) | (uint32_t)(s[1] & 0x3Fu);
        *ps += 2;
        return 1;
    }
    if ((s[0] & 0xF0u) == 0xE0u && (s[1] & 0xC0u) == 0x80u && (s[2] & 0xC0u) == 0x80u) {
        *cp = ((uint32_t)(s[0] & 0x0Fu) << 12) |
              ((uint32_t)(s[1] & 0x3Fu) << 6) |
              (uint32_t)(s[2] & 0x3Fu);
        *ps += 3;
        return 1;
    }
    /* битый байт — пропуск */
    *cp = '?';
    *ps += 1;
    return 1;
}

static const uint8_t *glyph_for(uint32_t cp)
{
    /* ▲ U+25B2 / ▼ U+25BC — стрелки для кнопок UI */
    static const uint8_t arrow_up[5]   = {0x04, 0x06, 0x1F, 0x06, 0x04};
    static const uint8_t arrow_down[5] = {0x08, 0x18, 0x3E, 0x18, 0x08};

    if (cp >= 32u && cp <= 126u) {
        return font5x7[cp - 32u];
    }
    if (cp == 0x25B2u) {
        return arrow_up;
    }
    if (cp == 0x25BCu) {
        return arrow_down;
    }
    if (cp == 0x0401u) { /* Ё */
        return font_cyr5x7[64];
    }
    if (cp == 0x0451u) { /* ё */
        return font_cyr5x7[65];
    }
    if (cp >= 0x0410u && cp <= 0x044Fu) {
        return font_cyr5x7[cp - 0x0410u];
    }
    return font5x7['?' - 32];
}

static void set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
static void wr_buf(const uint8_t *p, uint16_t n);
static void end_txn(void);

static void draw_glyph(uint16_t x, uint16_t y, uint32_t cp, uint16_t fg, uint16_t bg, uint8_t scale)
{
    if (scale == 0) {
        scale = 1;
    }
    const uint8_t *g = glyph_for(cp);
    if (scale == 1) {
        /* Один set_window + burst 5×7 вместо 35 SPI-транзакций на пиксель */
        uint8_t pix[5u * 7u * 2u];
        uint16_t p = 0;
        for (uint8_t row = 0; row < 7; row++) {
            for (uint8_t col = 0; col < 5; col++) {
                uint16_t color = (g[col] & (1u << row)) ? fg : bg;
                pix[p++] = (uint8_t)(color >> 8);
                pix[p++] = (uint8_t)color;
            }
        }
        set_window(x, y, (uint16_t)(x + 4u), (uint16_t)(y + 6u));
        HAL_GPIO_WritePin(TFT_DC_PORT, TFT_DC_PIN, GPIO_PIN_SET);
        wr_buf(pix, (uint16_t)sizeof(pix));
        end_txn();
        return;
    }
    for (uint8_t col = 0; col < 5; col++) {
        uint8_t line = g[col];
        for (uint8_t row = 0; row < 7; row++) {
            uint16_t color = (line & (1u << row)) ? fg : bg;
            ili9341_fill_rect((uint16_t)(x + col * scale), (uint16_t)(y + row * scale),
                              scale, scale, color);
        }
    }
}

static void touch_idle(void)
{
    HAL_GPIO_WritePin(TOUCH_CS_PORT, TOUCH_CS_PIN, GPIO_PIN_SET);
}

static void cs_low(void)
{
    touch_idle();
    HAL_GPIO_WritePin(TFT_CS_PORT, TFT_CS_PIN, GPIO_PIN_RESET);
}

static void cs_high(void)
{
    HAL_GPIO_WritePin(TFT_CS_PORT, TFT_CS_PIN, GPIO_PIN_SET);
}

static void wr8(uint8_t v)
{
    (void)HAL_SPI_Transmit(&hspi3, &v, 1, 50);
}

static void wr_buf(const uint8_t *p, uint16_t n)
{
    (void)HAL_SPI_Transmit(&hspi3, (uint8_t *)p, n, 200);
}

/* Команда: CS↓, DC=0, байт; CS остаётся LOW для следующих data */
static void write_cmd(uint8_t c)
{
    cs_low();
    HAL_GPIO_WritePin(TFT_DC_PORT, TFT_DC_PIN, GPIO_PIN_RESET);
    wr8(c);
}

static void write_data(const uint8_t *p, uint16_t n)
{
    HAL_GPIO_WritePin(TFT_DC_PORT, TFT_DC_PIN, GPIO_PIN_SET);
    wr_buf(p, n);
}

static void write_data8(uint8_t d)
{
    write_data(&d, 1);
}

static void end_txn(void)
{
    cs_high();
}

static void set_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    uint8_t caset[4] = {
        (uint8_t)(x0 >> 8), (uint8_t)x0,
        (uint8_t)(x1 >> 8), (uint8_t)x1
    };
    uint8_t raset[4] = {
        (uint8_t)(y0 >> 8), (uint8_t)y0,
        (uint8_t)(y1 >> 8), (uint8_t)y1
    };

    write_cmd(0x2A);
    write_data(caset, 4);
    write_cmd(0x2B);
    write_data(raset, 4);
    write_cmd(0x2C);
    /* CS still low, ready for pixels */
}

bool ili9341_init(void)
{
    touch_idle();
    cs_high();
    backlight_pwm_init();
    ili9341_set_backlight(100);

    HAL_GPIO_WritePin(TFT_RST_PORT, TFT_RST_PIN, GPIO_PIN_RESET);
    HAL_Delay(50);
    HAL_GPIO_WritePin(TFT_RST_PORT, TFT_RST_PIN, GPIO_PIN_SET);
    HAL_Delay(150);

    write_cmd(0x01); /* SWRESET */
    end_txn();
    HAL_Delay(150);

    write_cmd(0xCB);
    write_data8(0x39); write_data8(0x2C); write_data8(0x00); write_data8(0x34); write_data8(0x02);
    write_cmd(0xCF);
    write_data8(0x00); write_data8(0xC1); write_data8(0x30);
    write_cmd(0xE8);
    write_data8(0x85); write_data8(0x00); write_data8(0x78);
    write_cmd(0xEA);
    write_data8(0x00); write_data8(0x00);
    write_cmd(0xED);
    write_data8(0x64); write_data8(0x03); write_data8(0x12); write_data8(0x81);
    write_cmd(0xF7);
    write_data8(0x20);

    write_cmd(0xC0); write_data8(0x23); /* Power control */
    write_cmd(0xC1); write_data8(0x10);
    write_cmd(0xC5); write_data8(0x3E); write_data8(0x28);
    write_cmd(0xC7); write_data8(0x86);

    /* Landscape 320x240: MV|BGR (Adafruit rotation=1) */
    write_cmd(0x36); write_data8(0x28);
    write_cmd(0x3A); write_data8(0x55); /* 16-bit pixel */

    write_cmd(0xB1); write_data8(0x00); write_data8(0x1B);
    write_cmd(0xB6); write_data8(0x08); write_data8(0x82); write_data8(0x27);
    write_cmd(0xF2); write_data8(0x00);
    write_cmd(0x26); write_data8(0x01);

    write_cmd(0xE0);
    {
        static const uint8_t p[] = {
            0x0F,0x31,0x2B,0x0C,0x0E,0x08,0x4E,0xF1,0x37,0x07,0x10,0x03,0x0E,0x09,0x00
        };
        write_data(p, sizeof(p));
    }
    write_cmd(0xE1);
    {
        static const uint8_t p[] = {
            0x00,0x0E,0x14,0x03,0x11,0x07,0x31,0xC1,0x48,0x08,0x0F,0x0C,0x31,0x36,0x0F
        };
        write_data(p, sizeof(p));
    }

    write_cmd(0x11); /* Sleep Out */
    end_txn();
    HAL_Delay(150);
    write_cmd(0x29); /* Display ON */
    end_txn();
    HAL_Delay(30);

    /* Диагностика заливка убрана — быстрее старт */
    ili9341_fill(COLOR_BLACK);
    return true;
}

void ili9341_fill(uint16_t color)
{
    ili9341_fill_rect(0, 0, TFT_WIDTH, TFT_HEIGHT, color);
}

void ili9341_draw_pixel(uint16_t x, uint16_t y, uint16_t color)
{
    if (x >= TFT_WIDTH || y >= TFT_HEIGHT) {
        return;
    }
    ili9341_fill_rect(x, y, 1, 1, color);
}

void ili9341_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    if (w == 0 || h == 0 || x >= TFT_WIDTH || y >= TFT_HEIGHT) {
        return;
    }
    if (x + w > TFT_WIDTH) {
        w = (uint16_t)(TFT_WIDTH - x);
    }
    if (y + h > TFT_HEIGHT) {
        h = (uint16_t)(TFT_HEIGHT - y);
    }

    set_window(x, y, (uint16_t)(x + w - 1), (uint16_t)(y + h - 1));
    HAL_GPIO_WritePin(TFT_DC_PORT, TFT_DC_PIN, GPIO_PIN_SET);

    uint8_t buf[128];
    for (uint16_t i = 0; i < sizeof(buf); i += 2) {
        buf[i] = (uint8_t)(color >> 8);
        buf[i + 1] = (uint8_t)color;
    }

    uint32_t pixels = (uint32_t)w * (uint32_t)h;
    while (pixels > 0) {
        uint32_t chunk = pixels > 64u ? 64u : pixels;
        wr_buf(buf, (uint16_t)(chunk * 2u));
        pixels -= chunk;
    }
    end_txn();
}

uint16_t ili9341_str_width(const char *s, uint8_t scale)
{
    if (!s) {
        return 0;
    }
    if (scale == 0) {
        scale = 1;
    }
    uint16_t n = 0;
    uint32_t cp;
    while (utf8_decode(&s, &cp)) {
        if (cp == '\n') {
            continue;
        }
        n++;
    }
    return (uint16_t)(n * 6u * scale);
}

void ili9341_draw_str(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale)
{
    if (!s) {
        return;
    }
    if (scale == 0) {
        scale = 1;
    }
    uint16_t cx = x;
    uint8_t adv = (uint8_t)(6u * scale);
    uint32_t cp;
    while (utf8_decode(&s, &cp)) {
        if (cp == '\n') {
            y = (uint16_t)(y + 8u * scale);
            cx = x;
            continue;
        }
        draw_glyph(cx, y, cp, fg, bg, scale);
        cx = (uint16_t)(cx + adv);
    }
}
