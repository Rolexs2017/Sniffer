/**
 * @file sniff_usart.c
 * @brief USART2 RX-only sniffer (PA3).
 */
#include "sniff_usart.h"
#include "sniff_queue.h"
#include "frame_proto.h"
#include "sniffer_config.h"
#include "main.h"
#include <string.h>

extern UART_HandleTypeDef huart2;

static bool     s_enabled = true;
static uint8_t  s_buf[SNIFF_UART_RX_BUF];
static uint16_t s_len;
static uint32_t s_last_ms;
static uint32_t s_baud = SNIFF_USART_BAUD;
static sniff_uart_format_t s_fmt = SNIFF_UART_8N1;
static sniff_usart_frame_fn s_frame_hook;
static uint32_t s_idle_ms = 5;

void sniff_usart_set_config(uint32_t baud, sniff_uart_format_t fmt)
{
    if (baud == 0) {
        baud = SNIFF_USART_BAUD;
    }
    if (fmt > SNIFF_UART_8N2) {
        fmt = SNIFF_UART_8N1;
    }
    s_baud = baud;
    s_fmt = fmt;
    s_idle_ms = sniff_uart_idle_ms(baud);

    HAL_UART_Abort_IT(&huart2);
    huart2.Init.BaudRate = baud;
    huart2.Init.Mode = UART_MODE_RX;
    sniff_uart_apply_format(&huart2, fmt);
    (void)HAL_UART_Init(&huart2);
}

bool sniff_usart_init(uint32_t baud)
{
    sniff_usart_set_config(baud, s_fmt);
    s_len = 0;
    s_enabled = true;
    return true;
}

void sniff_usart_set_frame_hook(sniff_usart_frame_fn fn)
{
    s_frame_hook = fn;
}

void sniff_usart_set_idle_ms(uint16_t ms)
{
    if (ms == 0) {
        s_idle_ms = sniff_uart_idle_ms(s_baud);
    } else {
        s_idle_ms = ms;
    }
}

void sniff_usart_enable(bool on)
{
    s_enabled = on;
}

void sniff_usart_on_byte(uint8_t b)
{
    if (!s_enabled) {
        return;
    }
    if (s_len < SNIFF_UART_RX_BUF) {
        s_buf[s_len++] = b;
    }
    s_last_ms = HAL_GetTick();
}

void sniff_usart_poll(void)
{
    if (s_len == 0) {
        return;
    }
    if ((HAL_GetTick() - s_last_ms) < s_idle_ms && s_len < SNIFF_UART_RX_BUF) {
        return;
    }
    uint8_t frame[SNIFF_UART_RX_BUF];
    uint16_t len;
    HAL_NVIC_DisableIRQ(USART2_IRQn);
    len = s_len;
    if (len > SNIFF_UART_RX_BUF) {
        len = SNIFF_UART_RX_BUF;
    }
    if (len) {
        memcpy(frame, s_buf, len);
    }
    s_len = 0;
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    if (len == 0) {
        return;
    }
    if (s_frame_hook) {
        s_frame_hook(frame, len);
    }
    (void)sniff_queue_push(FP_TYPE_USART, 0, frame, len);
}
