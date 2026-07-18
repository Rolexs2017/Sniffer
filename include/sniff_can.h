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

typedef enum {
    SNIFF_CAN_MODE_LISTEN = 0, /* sniffer: без ACK */
    SNIFF_CAN_MODE_NORMAL = 1  /* scanner: TX+RX с ACK */
} sniff_can_opmode_t;

bool sniff_can_init(uint32_t bitrate);
void sniff_can_set_bitrate(uint32_t bitrate);
void sniff_can_enable(bool on);
void sniff_can_poll(void);

void sniff_can_on_int(void); /* MCP2515 INT pin — только HW, без UI-hook */

/** Переключить listen/normal. После init по умолчанию listen. */
bool sniff_can_set_opmode(sniff_can_opmode_t mode);
sniff_can_opmode_t sniff_can_get_opmode(void);

/** Отправить std/ext кадр (нужен NORMAL). false — нет модуля / TX busy / listen. */
bool sniff_can_send(uint32_t id, bool ext, uint8_t dlc, const uint8_t *data);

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
