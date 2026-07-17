/**
 * @file sniff_rs485.c
 * @brief RS485 listen-only via USART6 + DE pin held LOW.
 */
#include "sniff_rs485.h"
#include "sniff_queue.h"
#include "frame_proto.h"
#include "sniffer_config.h"
#include "main.h"

extern UART_HandleTypeDef huart6;

static bool     s_enabled = true;
static uint8_t  s_buf[SNIFF_UART_RX_BUF];
static uint16_t s_len;
static uint32_t s_last_ms;
static uint32_t s_baud = SNIFF_RS485_BAUD;
static sniff_uart_format_t s_fmt = SNIFF_UART_8N1;
static sniff_rs485_frame_fn s_frame_hook;
static uint32_t s_idle_ms = 5;

static uint32_t idle_ms_for_baud(uint32_t baud)
{
    /* ~3.5 символа × 11 бит + запас */
    if (baud < 1200u) {
        baud = 1200u;
    }
    uint32_t ms = (38500u / baud) + 1u; /* 3.5*11*1000/baud ≈ 38500/baud */
    if (ms < 2u) {
        ms = 2u;
    }
    if (ms > 25u) {
        ms = 25u;
    }
    return ms;
}

static void de_listen(void)
{
    HAL_GPIO_WritePin(SNIFF_RS485_DE_PORT, SNIFF_RS485_DE_PIN, GPIO_PIN_RESET);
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

const char *sniff_uart_format_name(sniff_uart_format_t fmt)
{
    switch (fmt) {
    case SNIFF_UART_8E1: return "8E1";
    case SNIFF_UART_8O1: return "8O1";
    case SNIFF_UART_8N2: return "8N2";
    case SNIFF_UART_8N1:
    default:             return "8N1";
    }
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
    s_idle_ms = idle_ms_for_baud(baud);

    HAL_UART_Abort_IT(&huart6);
    huart6.Init.BaudRate = baud;
    apply_format(&huart6, fmt);
    (void)HAL_UART_Init(&huart6);
    de_listen();
}

bool sniff_rs485_init(uint32_t baud)
{
    de_listen();
    sniff_rs485_set_config(baud, s_fmt);
    s_len = 0;
    s_enabled = true;
    return true;
}

void sniff_rs485_set_baud(uint32_t baud)
{
    sniff_rs485_set_config(baud, s_fmt);
}

uint32_t sniff_rs485_get_baud(void)
{
    return s_baud;
}

sniff_uart_format_t sniff_rs485_get_format(void)
{
    return s_fmt;
}

void sniff_rs485_set_frame_hook(sniff_rs485_frame_fn fn)
{
    s_frame_hook = fn;
}

void sniff_rs485_enable(bool on)
{
    s_enabled = on;
}

void sniff_rs485_on_byte(uint8_t b)
{
    if (!s_enabled) {
        return;
    }
    if (s_len < SNIFF_UART_RX_BUF) {
        s_buf[s_len++] = b;
    }
    s_last_ms = HAL_GetTick();
}

void sniff_rs485_poll(void)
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
    (void)sniff_queue_push(FP_TYPE_RS485, 0, s_buf, s_len);
    s_len = 0;
}
