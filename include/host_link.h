/**
 * @file host_link.h
 * @brief Связь с ПК: USART1 (USB‑UART адаптер).
 */
#ifndef HOST_LINK_H
#define HOST_LINK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void host_link_init(void);
void host_link_poll(void);
void host_link_on_byte(uint8_t b);
void host_link_rx_restart(void);
uint8_t *host_link_rx_ptr(void);

#ifdef __cplusplus
}
#endif

#endif /* HOST_LINK_H */
