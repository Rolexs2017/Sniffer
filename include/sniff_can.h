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

void sniff_can_on_rx(uint32_t id, bool ext, bool rtr, uint8_t dlc, const uint8_t *data);
void sniff_can_on_int(void); /* MCP2515 INT pin */

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_CAN_H */
