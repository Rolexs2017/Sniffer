/**
 * @file sniff_rs485.c
 * @brief RS485 listen-only via USART6 + DE pin held LOW.
 */
#include "sniff_rs485.h"
#include "sniffer_config.h"
#include "watchdog.h"
#include "main.h"
#include <string.h>

extern UART_HandleTypeDef huart6;

static bool     s_enabled = true;
static uint8_t  s_buf[SNIFF_UART_RX_BUF];
static uint16_t s_len;
static uint32_t s_last_cyc;
static uint32_t s_idle_cyc = 28000u;
static uint32_t s_baud = SNIFF_RS485_BAUD;
static sniff_uart_format_t s_fmt = SNIFF_UART_8N1;
static sniff_rs485_frame_fn s_frame_hook;
static uint8_t s_hw_apply = 1;
static uint8_t s_dwt_ok;

static void de_listen(void)
{
    HAL_GPIO_WritePin(SNIFF_RS485_DE_PORT, SNIFF_RS485_DE_PIN, GPIO_PIN_RESET);
}

static void dwt_init_once(void)
{
    if (s_dwt_ok) {
        return;
    }
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    s_dwt_ok = 1;
}

static void update_idle_cycles(void)
{
    dwt_init_once();
    s_idle_cyc = sniff_uart_idle_cycles(s_baud, s_fmt);
}

static uint32_t cyc_elapsed(uint32_t from)
{
    return DWT->CYCCNT - from;
}

static void emit_frame(void)
{
    uint8_t frame[SNIFF_UART_RX_BUF];
    uint16_t len = s_len;
    sniff_rs485_frame_fn hook;

    if (len == 0) {
        return;
    }
    if (len > SNIFF_UART_RX_BUF) {
        len = SNIFF_UART_RX_BUF;
    }
    memcpy(frame, s_buf, len);
    s_len = 0;
    hook = s_frame_hook;
    if (hook) {
        hook(frame, len);
    }
}

void sniff_rs485_set_hw_apply(bool on)
{
    s_hw_apply = on ? 1u : 0u;
}

void sniff_rs485_flush_rx(void)
{
    while (__HAL_UART_GET_FLAG(&huart6, UART_FLAG_RXNE)) {
        (void)huart6.Instance->DR;
    }
    __HAL_UART_CLEAR_OREFLAG(&huart6);
}

void sniff_rs485_clear_buffer(void)
{
    HAL_NVIC_DisableIRQ(USART6_IRQn);
    s_len = 0;
    s_last_cyc = 0;
    HAL_NVIC_EnableIRQ(USART6_IRQn);
}

void sniff_rs485_bus_reset(void)
{
    sniff_rs485_clear_buffer();
    if (!s_hw_apply) {
        return;
    }
    (void)HAL_UART_AbortReceive_IT(&huart6);
    __HAL_UART_CLEAR_PEFLAG(&huart6);
    __HAL_UART_CLEAR_FEFLAG(&huart6);
    __HAL_UART_CLEAR_NEFLAG(&huart6);
    __HAL_UART_CLEAR_OREFLAG(&huart6);
    huart6.ErrorCode = HAL_UART_ERROR_NONE;
    sniff_rs485_flush_rx();
    (void)sniff_rs485_apply_hw(true);
    de_listen();
}

void sniff_rs485_turnaround_delay(void)
{
    uint32_t baud = s_baud ? s_baud : SNIFF_RS485_BAUD;
    uint32_t ms = (38500u / baud) + 1u;
    if (ms < 2u) {
        ms = 2u;
    }
    if (ms > 10u) {
        ms = 10u;
    }
    uint32_t t0 = HAL_GetTick();
    while ((HAL_GetTick() - t0) < ms) {
        watchdog_kick();
    }
}

bool sniff_rs485_apply_hw(bool tx_rx_mode)
{
    if (!s_hw_apply) {
        return false;
    }
    HAL_UART_Abort_IT(&huart6);
    huart6.Init.BaudRate = s_baud;
    sniff_uart_apply_format(&huart6, s_fmt);
    huart6.Init.Mode = tx_rx_mode ? UART_MODE_TX_RX : UART_MODE_RX;
    if (HAL_UART_Init(&huart6) != HAL_OK) {
        return false;
    }
    de_listen();
    return true;
}

void sniff_rs485_set_config(uint32_t baud, sniff_uart_format_t fmt)
{
    if (baud == 0) {
        baud = SNIFF_RS485_BAUD;
    }
    if (fmt > SNIFF_UART_8N2) {
        fmt = SNIFF_UART_8N1;
    }
    s_baud = baud;
    s_fmt = fmt;
    update_idle_cycles();

    if (!s_hw_apply) {
        return;
    }

    HAL_UART_Abort_IT(&huart6);
    huart6.Init.BaudRate = baud;
    sniff_uart_apply_format(&huart6, fmt);
    (void)HAL_UART_Init(&huart6);
    de_listen();
}

bool sniff_rs485_init(uint32_t baud)
{
    de_listen();
    dwt_init_once();
    sniff_rs485_set_config(baud, s_fmt);
    s_len = 0;
    s_enabled = true;
    return true;
}

void sniff_rs485_set_frame_hook(sniff_rs485_frame_fn fn)
{
    s_frame_hook = fn;
}

void sniff_rs485_set_idle_ms(uint16_t ms)
{
    dwt_init_once();
    if (ms == 0) {
        update_idle_cycles();
        return;
    }
    s_idle_cyc = ((uint64_t)ms * (uint64_t)SystemCoreClock) / 1000u;
    if (s_idle_cyc < 2000u) {
        s_idle_cyc = 2000u;
    }
}

void sniff_rs485_enable(bool on)
{
    s_enabled = on;
}

void sniff_rs485_on_byte(uint8_t b)
{
    uint32_t now;

    if (!s_enabled) {
        return;
    }

    dwt_init_once();
    now = DWT->CYCCNT;

    /* Пауза ≥ T3.5 — предыдущий кадр закончен (важно на 115200) */
    if (s_len > 0 && cyc_elapsed(s_last_cyc) >= s_idle_cyc) {
        emit_frame();
    }

    if (s_len >= SNIFF_UART_RX_BUF) {
        /* Переполнение — resync, иначе режем кадр до CRC */
        s_len = 0;
    }
    s_buf[s_len++] = b;
    s_last_cyc = now;
}

void sniff_rs485_poll(void)
{
    if (s_len == 0) {
        return;
    }
    dwt_init_once();
    if (cyc_elapsed(s_last_cyc) >= s_idle_cyc) {
        HAL_NVIC_DisableIRQ(USART6_IRQn);
        emit_frame();
        HAL_NVIC_EnableIRQ(USART6_IRQn);
    }
}
