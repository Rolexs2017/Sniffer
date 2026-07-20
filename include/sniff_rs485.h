/**
 * @file sniff_rs485.h
 */
#ifndef SNIFF_RS485_H
#define SNIFF_RS485_H

#include <stdint.h>
#include <stdbool.h>
#include "sniff_uart_fmt.h"

#ifdef __cplusplus
extern "C" {
#endif

bool sniff_rs485_init(uint32_t baud);
void sniff_rs485_set_config(uint32_t baud, sniff_uart_format_t fmt);
/** false — только параметры, без HAL (модуль RS485 без питания) */
void sniff_rs485_set_hw_apply(bool on);
void sniff_rs485_flush_rx(void);
/** Сброс буфера кадра (без переинициализации HAL). */
void sniff_rs485_clear_buffer(void);
/** После power-cycle: очистить буфер, ошибки UART, переinit. */
void sniff_rs485_bus_reset(void);
bool sniff_rs485_apply_hw(bool tx_rx_mode);

void sniff_rs485_enable(bool on);
void sniff_rs485_poll(void);
void sniff_rs485_on_byte(uint8_t b);

typedef void (*sniff_rs485_frame_fn)(const uint8_t *data, uint16_t len);
void sniff_rs485_set_frame_hook(sniff_rs485_frame_fn fn);
void sniff_rs485_set_idle_ms(uint16_t ms);

void sniff_rs485_turnaround_delay(void);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_RS485_H */
