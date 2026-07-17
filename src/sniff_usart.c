/**
 * @file sniff_usart.c
 * @brief USART2 RX-only sniffer (PA3).
 */
#include "sniff_usart.h"
#include "sniff_queue.h"
#include "frame_proto.h"
#include "sniffer_config.h"
#include "main.h"

extern UART_HandleTypeDef huart2;

static bool     s_enabled = true;
static uint8_t  s_buf[SNIFF_UART_RX_BUF];
static uint16_t s_len;
static uint32_t s_last_ms;
static uint32_t s_baud = SNIFF_USART_BAUD;
static sniff_uart_format_t s_fmt = SNIFF_UART_8N1;
static sniff_usart_frame_fn s_frame_hook;
static uint32_t s_idle_ms = 5;

static uint32_t idle_ms_for_baud(uint32_t baud)
{
    if (baud < 1200u) {
        baud = 1200u;
    }
    uint32_t ms = (38500u / baud) + 1u;
    if (ms < 2u) {
        ms = 2u;
    }
    if (ms > 25u) {
        ms = 25u;
    }
    return ms;
}

static void apply_format(UART_HandleTypeDef *h, sniff_uart_format_t fmt)
{
    switch (fmt) {
    case SNIFF_UART_8E1:
        h->Init.WordLength = UART_WORDLENGTH_9B;
        h->Init.Parity = UART_PARITY_EVEN;
        h->Init.StopBits = UART_STOPBITS_1;
        break;
    case SNIFF_UART_8O1:
        h->Init.WordLength = UART_WORDLENGTH_9B;
        h->Init.Parity = UART_PARITY_ODD;
        h->Init.StopBits = UART_STOPBITS_1;
        break;
    case SNIFF_UART_8N2:
        h->Init.WordLength = UART_WORDLENGTH_8B;
        h->Init.Parity = UART_PARITY_NONE;
        h->Init.StopBits = UART_STOPBITS_2;
        break;
    case SNIFF_UART_8N1:
    default:
        h->Init.WordLength = UART_WORDLENGTH_8B;
        h->Init.Parity = UART_PARITY_NONE;
        h->Init.StopBits = UART_STOPBITS_1;
        break;
    }
}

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
    s_idle_ms = idle_ms_for_baud(baud);

    HAL_UART_Abort_IT(&huart2);
    huart2.Init.BaudRate = baud;
    huart2.Init.Mode = UART_MODE_RX;
    apply_format(&huart2, fmt);
    (void)HAL_UART_Init(&huart2);
}

bool sniff_usart_init(uint32_t baud)
{
    sniff_usart_set_config(baud, s_fmt);
    s_len = 0;
    s_enabled = true;
    return true;
}

void sniff_usart_set_baud(uint32_t baud)
{
    sniff_usart_set_config(baud, s_fmt);
}

uint32_t sniff_usart_get_baud(void)
{
    return s_baud;
}

sniff_uart_format_t sniff_usart_get_format(void)
{
    return s_fmt;
}

void sniff_usart_set_frame_hook(sniff_usart_frame_fn fn)
{
    s_frame_hook = fn;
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
    if (s_frame_hook) {
        s_frame_hook(s_buf, s_len);
    }
    (void)sniff_queue_push(FP_TYPE_USART, 0, s_buf, s_len);
    s_len = 0;
}
