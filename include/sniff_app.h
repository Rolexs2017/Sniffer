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
void sniff_app_uart_restart(void);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_APP_H */
