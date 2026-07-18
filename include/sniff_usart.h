/**
 * @file sniff_usart.h
 */
#ifndef SNIFF_USART_H
#define SNIFF_USART_H

#include <stdint.h>
#include <stdbool.h>
#include "sniff_uart_fmt.h"

#ifdef __cplusplus
extern "C" {
#endif

bool sniff_usart_init(uint32_t baud);
void sniff_usart_set_config(uint32_t baud, sniff_uart_format_t fmt);

void sniff_usart_enable(bool on);
void sniff_usart_poll(void);
void sniff_usart_on_byte(uint8_t b);

typedef void (*sniff_usart_frame_fn)(const uint8_t *data, uint16_t len);
void sniff_usart_set_frame_hook(sniff_usart_frame_fn fn);
/** Принудительный idle gap (мс); 0 = авто от baud. */
void sniff_usart_set_idle_ms(uint16_t ms);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_USART_H */
