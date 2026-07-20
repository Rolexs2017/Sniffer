/**
 * @file sniff_usart.c
 * @brief USART2 RX-only: IRQ → event-ring, poll → кадры → hook.
 */
#include "sniff_usart.h"
#include "sniff_uart_cap.h"
#include "sniffer_config.h"
#include "main.h"

extern UART_HandleTypeDef huart2;

static bool s_enabled = true;
static uint32_t s_baud = SNIFF_USART_BAUD;
static sniff_uart_format_t s_fmt = SNIFF_UART_8N1;
static sniff_usart_frame_fn s_frame_hook;
static sniff_uart_cap_t s_cap;

static void update_idle(void)
{
    /* ms → cycles; sniff_uart_idle_ms даёт грубый idle */
    uint32_t ms = sniff_uart_idle_ms(s_baud);
    if (ms == 0) {
        ms = 1u;
    }
    sniff_uart_cap_set_idle_cyc(&s_cap,
        (uint32_t)(((uint64_t)ms * (uint64_t)SystemCoreClock) / 1000u));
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
    update_idle();

    HAL_UART_Abort_IT(&huart2);
    huart2.Init.BaudRate = baud;
    huart2.Init.Mode = UART_MODE_RX;
    sniff_uart_apply_format(&huart2, fmt);
    (void)HAL_UART_Init(&huart2);
}

bool sniff_usart_init(uint32_t baud)
{
    sniff_uart_cap_init(&s_cap);
    sniff_usart_set_config(baud, s_fmt);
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
        update_idle();
        return;
    }
    sniff_uart_cap_set_idle_cyc(&s_cap,
        (uint32_t)(((uint64_t)ms * (uint64_t)SystemCoreClock) / 1000u));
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
    sniff_uart_cap_on_byte(&s_cap, b);
}

void sniff_usart_poll(void)
{
    uint8_t frame[SNIFF_UART_RX_BUF];
    uint16_t len;
    uint8_t n;

    (void)sniff_uart_cap_assemble(&s_cap);
    for (n = 0; n < 8u; n++) {
        if (!sniff_uart_cap_pop_frame(&s_cap, frame, &len, sizeof(frame))) {
            break;
        }
        if (s_frame_hook && len) {
            s_frame_hook(frame, len);
        }
    }
}
