/**
 * @file sniff_uart_fmt.h
 * @brief Общий формат линии UART (8N1/8E1/8O1/8N2) для USART и RS485.
 */
#ifndef SNIFF_UART_FMT_H
#define SNIFF_UART_FMT_H

#include <stdint.h>
#include "stm32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SNIFF_UART_8N1 = 0,
    SNIFF_UART_8E1,
    SNIFF_UART_8O1,
    SNIFF_UART_8N2
} sniff_uart_format_t;

const char *sniff_uart_format_name(sniff_uart_format_t fmt);
void sniff_uart_apply_format(UART_HandleTypeDef *h, sniff_uart_format_t fmt);
/** Modbus T3.5 в мс (для HAL_GetTick, baud ≤ ~9600). */
uint32_t sniff_uart_idle_ms(uint32_t baud);
/** Modbus T3.5 в тактах DWT (для RS485 на 115200+). */
uint32_t sniff_uart_idle_cycles(uint32_t baud, sniff_uart_format_t fmt);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_UART_FMT_H */
