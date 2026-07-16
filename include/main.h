/**
 * @file main.h
 */
#ifndef MAIN_H
#define MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

#include "stm32f4xx_hal.h"

extern SPI_HandleTypeDef  hspi1; /* W25Q128 + MCP2515 */
extern SPI_HandleTypeDef  hspi2; /* SPI bus sniffer (slave) */
extern SPI_HandleTypeDef  hspi3; /* ILI9341 + XPT2046 */
extern UART_HandleTypeDef huart1; /* host <-> PC */
extern UART_HandleTypeDef huart2; /* USART sniffer */
extern UART_HandleTypeDef huart6; /* RS485 sniffer */

void Error_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* MAIN_H */
