/**
 * @file sniff_rs485.h
 */
#ifndef SNIFF_RS485_H
#define SNIFF_RS485_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SNIFF_UART_8N1 = 0,
    SNIFF_UART_8E1,
    SNIFF_UART_8O1,
    SNIFF_UART_8N2
} sniff_uart_format_t;

bool sniff_rs485_init(uint32_t baud);
void sniff_rs485_set_baud(uint32_t baud);
void sniff_rs485_set_config(uint32_t baud, sniff_uart_format_t fmt);
uint32_t sniff_rs485_get_baud(void);
sniff_uart_format_t sniff_rs485_get_format(void);
const char *sniff_uart_format_name(sniff_uart_format_t fmt);

void sniff_rs485_enable(bool on);
void sniff_rs485_poll(void);
void sniff_rs485_on_byte(uint8_t b);

/* UI hook: вызывается из sniff_rs485_poll при закрытии idle-кадра */
typedef void (*sniff_rs485_frame_fn)(const uint8_t *data, uint16_t len);
void sniff_rs485_set_frame_hook(sniff_rs485_frame_fn fn);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_RS485_H */
