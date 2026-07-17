/**
 * @file sniff_usart.h
 */
#ifndef SNIFF_USART_H
#define SNIFF_USART_H

#include <stdint.h>
#include <stdbool.h>
#include "sniff_rs485.h" /* sniff_uart_format_t */

#ifdef __cplusplus
extern "C" {
#endif

bool sniff_usart_init(uint32_t baud);
void sniff_usart_set_baud(uint32_t baud);
void sniff_usart_set_config(uint32_t baud, sniff_uart_format_t fmt);
uint32_t sniff_usart_get_baud(void);
sniff_uart_format_t sniff_usart_get_format(void);

void sniff_usart_enable(bool on);
void sniff_usart_poll(void);
void sniff_usart_on_byte(uint8_t b);

typedef void (*sniff_usart_frame_fn)(const uint8_t *data, uint16_t len);
void sniff_usart_set_frame_hook(sniff_usart_frame_fn fn);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_USART_H */
