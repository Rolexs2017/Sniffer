/**
 * @file sniff_usart.c
 * @brief USART RX-only sniffer (huart2).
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
static const uint32_t IDLE_FLUSH_MS = 5;

bool sniff_usart_init(uint32_t baud)
{
    sniff_usart_set_baud(baud);
    s_len = 0;
    s_enabled = true;
    /* IT start: sniff_app_uart_start_it() after all inits */
    return true;
}

void sniff_usart_set_baud(uint32_t baud)
{
    HAL_UART_Abort_IT(&huart2);
    huart2.Init.BaudRate = baud;
    (void)HAL_UART_Init(&huart2);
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
    if ((HAL_GetTick() - s_last_ms) < IDLE_FLUSH_MS && s_len < SNIFF_UART_RX_BUF) {
        return;
    }
    (void)sniff_queue_push(FP_TYPE_USART, 0, s_buf, s_len);
    s_len = 0;
}
