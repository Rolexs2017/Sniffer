/**
 * @file sniff_uart_fmt.c
 */
#include "sniff_uart_fmt.h"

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

void sniff_uart_apply_format(UART_HandleTypeDef *h, sniff_uart_format_t fmt)
{
    if (!h) {
        return;
    }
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

uint32_t sniff_uart_idle_ms(uint32_t baud)
{
    /* ~3.5 символа × 11 бит + запас */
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
