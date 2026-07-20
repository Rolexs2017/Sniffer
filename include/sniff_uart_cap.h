/**
 * @file sniff_uart_cap.h
 * @brief Плотный UART: event-ring в IRQ + сборка кадров в poll (без hook из IRQ).
 */
#ifndef SNIFF_UART_CAP_H
#define SNIFF_UART_CAP_H

#include <stdint.h>
#include <stdbool.h>
#include "sniffer_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef SNIFF_UART_BYTE_RING
#define SNIFF_UART_BYTE_RING  2048u
#endif
#ifndef SNIFF_UART_FRAME_RING
#define SNIFF_UART_FRAME_RING 12u
#endif

typedef struct {
    uint16_t evt[SNIFF_UART_BYTE_RING]; /* lo=byte, 0x0100=BREAK */
    volatile uint16_t w;
    volatile uint16_t r;
    volatile uint32_t drop_bytes;
} sniff_byte_ring_t;

typedef struct {
    uint16_t len;
    uint8_t  data[SNIFF_UART_RX_BUF];
} sniff_frame_slot_t;

typedef struct {
    sniff_frame_slot_t slot[SNIFF_UART_FRAME_RING];
    volatile uint8_t w;
    volatile uint8_t r;
    volatile uint32_t drop_frames;
} sniff_frame_ring_t;

typedef struct {
    sniff_byte_ring_t  rx;
    sniff_frame_ring_t frames;
    uint8_t  asm_buf[SNIFF_UART_RX_BUF];
    uint16_t asm_len;
    uint32_t last_cyc;
    uint32_t idle_cyc;
    uint8_t  dwt_ok;
} sniff_uart_cap_t;

void sniff_uart_cap_init(sniff_uart_cap_t *c);
void sniff_uart_cap_reset(sniff_uart_cap_t *c);
void sniff_uart_cap_set_idle_cyc(sniff_uart_cap_t *c, uint32_t idle_cyc);
void sniff_uart_cap_on_byte(sniff_uart_cap_t *c, uint8_t b);
uint8_t sniff_uart_cap_assemble(sniff_uart_cap_t *c);
bool sniff_uart_cap_pop_frame(sniff_uart_cap_t *c, uint8_t *out, uint16_t *len,
                              uint16_t out_max);
uint32_t sniff_uart_cap_drop_bytes(const sniff_uart_cap_t *c);
uint32_t sniff_uart_cap_drop_frames(const sniff_uart_cap_t *c);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_UART_CAP_H */
