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

static uint8_t uart_bits_per_char(sniff_uart_format_t fmt)
{
    return (fmt == SNIFF_UART_8N2) ? 12u : 11u;
}

uint32_t sniff_uart_idle_ms(uint32_t baud)
{
    /* T3.5 для poll по HAL_GetTick (достаточно на низких baud) */
    if (baud < 1200u) {
        baud = 1200u;
    }
    uint32_t ms = (38500u / baud) + 1u;
    if (ms < 1u) {
        ms = 1u;
    }
    if (ms > 30u) {
        ms = 30u;
    }
    return ms;
}

uint32_t sniff_uart_idle_cycles(uint32_t baud, sniff_uart_format_t fmt)
{
    if (baud < 1200u) {
        baud = 1200u;
    }
    /* T3.5 = 3.5 * bits / baud; +10% margin */
    uint32_t bits = uart_bits_per_char(fmt);
    uint64_t c = (uint64_t)35u * (uint64_t)bits * (uint64_t)SystemCoreClock;
    c /= (uint64_t)baud * 10u;
    c += c / 10u;
    if (c < 2000u) {
        c = 2000u;
    }
    return (uint32_t)c;
}
