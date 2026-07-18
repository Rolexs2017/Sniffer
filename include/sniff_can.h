/**
 * @file sniff_can.h
 */
#ifndef SNIFF_CAN_H
#define SNIFF_CAN_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool sniff_can_init(uint32_t bitrate);
void sniff_can_set_bitrate(uint32_t bitrate);
void sniff_can_enable(bool on);
void sniff_can_poll(void);

void sniff_can_on_int(void); /* MCP2515 INT pin — только HW, без UI-hook */

/* UI hook: из sniff_can_poll (main loop), не из EXTI */
typedef void (*sniff_can_frame_fn)(uint32_t id, bool ext, bool rtr,
                                   uint8_t dlc, const uint8_t *data);
void sniff_can_set_frame_hook(sniff_can_frame_fn fn);
uint32_t sniff_can_ring_dropped(void);
uint32_t sniff_can_hw_overflow(void);
/** Оценка bus load 0…100 за последнее окно (~1 с). */
uint8_t sniff_can_bus_load_pct(void);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_CAN_H */
