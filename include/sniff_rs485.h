/**
 * @file sniff_rs485.h
 */
#ifndef SNIFF_RS485_H
#define SNIFF_RS485_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool sniff_rs485_init(uint32_t baud);
void sniff_rs485_set_baud(uint32_t baud);
void sniff_rs485_enable(bool on);
void sniff_rs485_poll(void);
void sniff_rs485_on_byte(uint8_t b);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_RS485_H */
