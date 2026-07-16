/**
 * @file sniff_usart.h
 */
#ifndef SNIFF_USART_H
#define SNIFF_USART_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool sniff_usart_init(uint32_t baud);
void sniff_usart_set_baud(uint32_t baud);
void sniff_usart_enable(bool on);
void sniff_usart_poll(void); /* flush idle chunks */

void sniff_usart_on_byte(uint8_t b); /* from IRQ */

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_USART_H */
