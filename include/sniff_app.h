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

/* CDC RX bytes from USB */
void sniff_app_on_usb_rx(const uint8_t *data, uint32_t len);

/* Weak hook — реализуй отправку в USB CDC */
void sniff_app_usb_tx(const uint8_t *data, uint16_t len);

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

/* USB MSC занимает PA11/PA12 — пауза RS485 */
void sniff_app_pause_rs485(void);
void sniff_app_resume_rs485(void);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_APP_H */
