/**
 * @file sniff_app.h
 * @brief Оркестратор сниффера.
 */
#ifndef SNIFF_APP_H
#define SNIFF_APP_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void sniff_app_init(void);
void sniff_app_poll(void);

uint8_t sniff_app_channels(void);
void sniff_app_set_channels(uint8_t channels);
void sniff_app_uart_restart(void);

/* RS485 UART: скорость + формат (8N1/8E1/8O1/8N2) */
void sniff_app_set_rs485_config(uint32_t baud, uint8_t format);
uint32_t sniff_app_rs485_baud(void);
uint8_t sniff_app_rs485_format(void);

/* USART2 RX sniffer */
void sniff_app_set_usart_config(uint32_t baud, uint8_t format);
uint32_t sniff_app_usart_baud(void);
uint8_t sniff_app_usart_format(void);

/* CAN (MCP2515) */
void sniff_app_set_can_bitrate(uint32_t bitrate);
uint32_t sniff_app_can_bitrate(void);

/* USB MSC: пауза RS485 (SPI/flash); пины UART больше не делят с USB */
void sniff_app_pause_rs485(void);
void sniff_app_resume_rs485(void);

/* PB12 — питание модуля RS485 (hold/unhold; USB → rs485_pwr_cut) */
void sniff_app_rs485_pwr_hold(void);
void sniff_app_rs485_pwr_unhold(void);
void sniff_app_rs485_pwr_cut(void);
/** После Modbus scan TX — вернуть listen + RX IT */
void sniff_app_rs485_listen_resume(void);
/** Сброс USART1 (RS485) + буфера после glitch / power-cycle. */
void sniff_app_rs485_bus_recover(void);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_APP_H */
