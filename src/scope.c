/**
 * @file scope.c
 * @brief ADC1 CH2 (PA2) + TIM2 trigger + DMA2 Stream0 → буфер осциллографа.
 */
#include "scope.h"
#include "main.h"
#include "watchdog.h"
#include <string.h>

#define SCOPE_CAP_LEN   480u

static ADC_HandleTypeDef hadc1;
static TIM_HandleTypeDef htim2;
static DMA_HandleTypeDef hdma_adc1;

static uint16_t s_cap[SCOPE_CAP_LEN];
static uint16_t s_frame[SCOPE_PLOT_W];
static volatile uint8_t s_dma_done;
static volatile uint8_t s_dma_err;
static uint8_t s_active;
static uint8_t s_run;
static uint8_t s_armed; /* ждём один кадр (single / auto-restart) */
static uint8_t s_tb_idx;
static uint8_t s_vs_idx;
static uint8_t s_trig_idx; /* 0=auto 1=rise 2=fall */
static uint16_t s_vpp_mv;
static uint32_t s_freq_hz;
static uint32_t s_fs_hz;

/* Окно ≈ 10 делений по SCOPE_PLOT_W точкам */
static const struct {
    const char *label;
    uint32_t    fs_hz;
} s_tb[] = {
    { "50us/д",  600000u },
    { "100us/д", 300000u },
    { "200us/д", 150000u },
    { "500us/д",  60000u },
    { "1ms/д",    30000u },
    { "2ms/д",    15000u },
    { "5ms/д",     6000u },
    { "10ms/д",    3000u },
};
#define TB_COUNT  (sizeof(s_tb) / sizeof(s_tb[0]))

static const struct {
    const char *label;
    uint16_t    full_mv; /* полный размах экрана */
} s_vs[] = {
    { "3.3V", 3300u },
    { "1.65V", 1650u },
    { "0.8V",  825u },
};
#define VS_COUNT  (sizeof(s_vs) / sizeof(s_vs[0]))

static const char *const s_trig_lbl[] = { "Auto", "Rise", "Fall" };

void HAL_ADC_MspInit(ADC_HandleTypeDef *hadc)
{
    GPIO_InitTypeDef gpio = {0};
    if (hadc->Instance != ADC1) {
        return;
    }
    __HAL_RCC_ADC1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_DMA2_CLK_ENABLE();

    gpio.Pin = GPIO_PIN_2;
    gpio.Mode = GPIO_MODE_ANALOG;
    gpio.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &gpio);

    hdma_adc1.Instance = DMA2_Stream0;
    hdma_adc1.Init.Channel = DMA_CHANNEL_0;
    hdma_adc1.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hdma_adc1.Init.PeriphInc = DMA_PINC_DISABLE;
    hdma_adc1.Init.MemInc = DMA_MINC_ENABLE;
    hdma_adc1.Init.PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD;
    hdma_adc1.Init.MemDataAlignment = DMA_MDATAALIGN_HALFWORD;
    hdma_adc1.Init.Mode = DMA_NORMAL;
    hdma_adc1.Init.Priority = DMA_PRIORITY_HIGH;
    hdma_adc1.Init.FIFOMode = DMA_FIFOMODE_DISABLE;
    if (HAL_DMA_Init(&hdma_adc1) != HAL_OK) {
        return;
    }
    __HAL_LINKDMA(hadc, DMA_Handle, hdma_adc1);

    HAL_NVIC_SetPriority(DMA2_Stream0_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(DMA2_Stream0_IRQn);
}

void HAL_ADC_MspDeInit(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance != ADC1) {
        return;
    }
    HAL_NVIC_DisableIRQ(DMA2_Stream0_IRQn);
    HAL_DMA_DeInit(&hdma_adc1);
    HAL_GPIO_DeInit(GPIOA, GPIO_PIN_2);
    __HAL_RCC_ADC1_CLK_DISABLE();
}

void DMA2_Stream0_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&hdma_adc1);
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        s_dma_done = 1;
    }
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *hadc)
{
    if (hadc->Instance == ADC1) {
        s_dma_err = 1;
        s_dma_done = 1;
    }
}

static bool tim_set_rate(uint32_t fs_hz)
{
    if (fs_hz < 1000u) {
        fs_hz = 1000u;
    }
    /* TIM2 clk = 84 MHz (APB1×2) */
    uint32_t timclk = 84000000u;
    uint32_t div = timclk / fs_hz;
    if (div < 2u) {
        div = 2u;
    }
    uint32_t psc = 0;
    uint32_t arr = div - 1u;
    if (arr > 0xFFFFu) {
        psc = (arr / 0x10000u);
        arr = (div / (psc + 1u)) - 1u;
    }
    __HAL_TIM_DISABLE(&htim2);
    __HAL_TIM_SET_PRESCALER(&htim2, psc);
    __HAL_TIM_SET_AUTORELOAD(&htim2, arr);
    __HAL_TIM_SET_COUNTER(&htim2, 0);
    s_fs_hz = timclk / ((psc + 1u) * (arr + 1u));
    return true;
}

static bool adc_tim_init(void)
{
    __HAL_RCC_TIM2_CLK_ENABLE();

    htim2.Instance = TIM2;
    htim2.Init.Prescaler = 0;
    htim2.Init.CounterMode = TIM_COUNTERMODE_UP;
    htim2.Init.Period = 279; /* ~300 kHz default */
    htim2.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    htim2.Init.AutoReloadPreload = TIM_AUTORELOAD_PRELOAD_DISABLE;
    if (HAL_TIM_Base_Init(&htim2) != HAL_OK) {
        return false;
    }
    {
        TIM_MasterConfigTypeDef m = {0};
        m.MasterOutputTrigger = TIM_TRGO_UPDATE;
        m.MasterSlaveMode = TIM_MASTERSLAVEMODE_DISABLE;
        if (HAL_TIMEx_MasterConfigSynchronization(&htim2, &m) != HAL_OK) {
            return false;
        }
    }

    hadc1.Instance = ADC1;
    hadc1.Init.ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV4; /* 84/4=21 МГц */
    hadc1.Init.Resolution = ADC_RESOLUTION_12B;
    hadc1.Init.ScanConvMode = DISABLE;
    hadc1.Init.ContinuousConvMode = DISABLE;
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_RISING;
    hadc1.Init.ExternalTrigConv = ADC_EXTERNALTRIGCONV_T2_TRGO;
    hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc1.Init.NbrOfConversion = 1;
    hadc1.Init.DMAContinuousRequests = DISABLE;
    hadc1.Init.EOCSelection = ADC_EOC_SINGLE_CONV;
    if (HAL_ADC_Init(&hadc1) != HAL_OK) {
        return false;
    }
    {
        ADC_ChannelConfTypeDef c = {0};
        c.Channel = ADC_CHANNEL_2;
        c.Rank = 1;
        c.SamplingTime = ADC_SAMPLETIME_15CYCLES; /* ~1.4 МГц max @21 МГц */
        if (HAL_ADC_ConfigChannel(&hadc1, &c) != HAL_OK) {
            return false;
        }
    }
    return true;
}

static void capture_stop_hw(void)
{
    (void)HAL_ADC_Stop_DMA(&hadc1);
    (void)HAL_TIM_Base_Stop(&htim2);
}

static bool capture_start_hw(void)
{
    s_dma_done = 0;
    s_dma_err = 0;
    tim_set_rate(s_tb[s_tb_idx].fs_hz);
    if (HAL_ADC_Start_DMA(&hadc1, (uint32_t *)s_cap, SCOPE_CAP_LEN) != HAL_OK) {
        return false;
    }
    if (HAL_TIM_Base_Start(&htim2) != HAL_OK) {
        (void)HAL_ADC_Stop_DMA(&hadc1);
        return false;
    }
    return true;
}

static int find_trig(const uint16_t *buf, uint16_t n, uint16_t thr)
{
    if (s_trig_idx == 0u || n < (SCOPE_PLOT_W + 8u)) {
        return 0;
    }
    uint16_t last = n - SCOPE_PLOT_W;
    for (uint16_t i = 1; i < last; i++) {
        if (s_trig_idx == 1u) {
            if (buf[i - 1u] < thr && buf[i] >= thr) {
                return (int)i;
            }
        } else {
            if (buf[i - 1u] > thr && buf[i] <= thr) {
                return (int)i;
            }
        }
    }
    return 0; /* auto fallback */
}

static void analyze_frame(void)
{
    uint16_t mn = 4095u, mx = 0;
    for (uint16_t i = 0; i < SCOPE_PLOT_W; i++) {
        uint16_t v = s_frame[i];
        if (v < mn) {
            mn = v;
        }
        if (v > mx) {
            mx = v;
        }
    }
    s_vpp_mv = (uint16_t)(((uint32_t)(mx - mn) * 3300u) / 4095u);

    /* Грубая оценка частоты по пересечениям mid */
    uint16_t mid = (uint16_t)((mn + mx) / 2u);
    uint16_t crossings = 0;
    for (uint16_t i = 1; i < SCOPE_PLOT_W; i++) {
        if (s_frame[i - 1u] < mid && s_frame[i] >= mid) {
            crossings++;
        }
    }
    if (crossings >= 2u && s_fs_hz > 0u) {
        /* crossings за SCOPE_PLOT_W семплов ≈ периоды */
        uint32_t win_us = (SCOPE_PLOT_W * 1000000u) / s_fs_hz;
        if (win_us > 0u) {
            s_freq_hz = (crossings * 1000000u) / win_us;
        } else {
            s_freq_hz = 0;
        }
    } else {
        s_freq_hz = 0;
    }
}

static void process_capture(void)
{
    uint16_t thr = 2048u;
    int start = find_trig(s_cap, SCOPE_CAP_LEN, thr);
    if (start < 0) {
        start = 0;
    }
    if ((uint16_t)start + SCOPE_PLOT_W > SCOPE_CAP_LEN) {
        start = (int)(SCOPE_CAP_LEN - SCOPE_PLOT_W);
    }
    memcpy(s_frame, &s_cap[start], SCOPE_PLOT_W * sizeof(uint16_t));
    analyze_frame();
}

static uint8_t s_hw_ok;

bool scope_init(void)
{
    s_tb_idx = 1; /* 100us/д */
    s_vs_idx = 0;
    s_trig_idx = 0;
    s_active = 0;
    s_run = 0;
    s_armed = 0;
    s_hw_ok = adc_tim_init() ? 1u : 0u;
    return s_hw_ok != 0;
}

bool scope_start(void)
{
    if (!s_hw_ok && !scope_init()) {
        return false;
    }
    s_active = 1;
    s_run = 1;
    s_armed = 1;
    capture_stop_hw();
    return capture_start_hw();
}

void scope_stop(void)
{
    capture_stop_hw();
    s_run = 0;
    s_armed = 0;
    s_active = 0;
}

bool scope_active(void)
{
    return s_active != 0;
}

bool scope_is_run(void)
{
    return s_run != 0;
}

void scope_poll(void)
{
    if (!s_active || !s_armed) {
        return;
    }
    if (!s_dma_done) {
        return;
    }
    s_dma_done = 0;
    capture_stop_hw();
    if (!s_dma_err) {
        process_capture();
    }
    s_armed = 0;
    if (s_run) {
        s_armed = 1;
        (void)capture_start_hw();
    }
}

bool scope_take_frame(uint16_t *dst_plot_w)
{
    if (!dst_plot_w) {
        return false;
    }
    memcpy(dst_plot_w, s_frame, SCOPE_PLOT_W * sizeof(uint16_t));
    return true;
}

void scope_run_toggle(void)
{
    if (!s_active) {
        return;
    }
    if (s_run) {
        s_run = 0;
        /* дождаться текущего кадра, потом стоп */
    } else {
        s_run = 1;
        s_armed = 1;
        capture_stop_hw();
        (void)capture_start_hw();
    }
}

void scope_single(void)
{
    if (!s_active) {
        return;
    }
    s_run = 0;
    s_armed = 1;
    capture_stop_hw();
    (void)capture_start_hw();
}

void scope_timebase_step(int dir)
{
    if (dir > 0 && s_tb_idx + 1u < TB_COUNT) {
        s_tb_idx++;
    } else if (dir < 0 && s_tb_idx > 0u) {
        s_tb_idx--;
    }
    if (s_active && s_run) {
        capture_stop_hw();
        s_armed = 1;
        (void)capture_start_hw();
    }
}

void scope_vscale_step(int dir)
{
    if (dir > 0 && s_vs_idx + 1u < VS_COUNT) {
        s_vs_idx++;
    } else if (dir < 0 && s_vs_idx > 0u) {
        s_vs_idx--;
    }
}

void scope_trig_step(void)
{
    s_trig_idx = (uint8_t)((s_trig_idx + 1u) % 3u);
}

const char *scope_timebase_label(void)
{
    return s_tb[s_tb_idx].label;
}

const char *scope_vscale_label(void)
{
    return s_vs[s_vs_idx].label;
}

const char *scope_trig_label(void)
{
    return s_trig_lbl[s_trig_idx];
}

uint32_t scope_sample_rate_hz(void)
{
    return s_fs_hz ? s_fs_hz : s_tb[s_tb_idx].fs_hz;
}

uint16_t scope_vpp_mv(void)
{
    return s_vpp_mv;
}

uint32_t scope_est_freq_hz(void)
{
    return s_freq_hz;
}

uint16_t scope_map_y(uint16_t adc, uint16_t plot_h)
{
    if (plot_h < 2u) {
        return 0;
    }
    uint32_t full_mv = s_vs[s_vs_idx].full_mv;
    if (full_mv == 0u) {
        full_mv = 3300u;
    }
    /* adc → мВ относительно 0V (GND) */
    uint32_t mv = ((uint32_t)adc * 3300u) / 4095u;
    if (mv > full_mv) {
        mv = full_mv;
    }
    /* 0V внизу, full_mv вверху */
    uint32_t y = ((full_mv - mv) * (plot_h - 1u)) / full_mv;
    return (uint16_t)y;
}
