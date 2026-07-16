/**
 * @file frame_proto.h
 * @brief Бинарный протокол кадров USB CDC.
 *
 * Frame: magic(2) type(1) flags(1) len(2 LE) payload(len) crc8
 * magic = 0xAA 0x55
 * crc8  = Dallas/Maxim over type..payload (poly 0x31, init 0)
 */
#ifndef FRAME_PROTO_H
#define FRAME_PROTO_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FP_MAGIC0           0xAAu
#define FP_MAGIC1           0x55u
#define FP_HEADER_SIZE      6u
#define FP_MAX_PAYLOAD      512u

/* Data types (device → host) */
#define FP_TYPE_CAN         0x01u
#define FP_TYPE_USART       0x02u
#define FP_TYPE_SPI         0x03u
#define FP_TYPE_I2C         0x04u
#define FP_TYPE_RS485       0x05u
#define FP_TYPE_STATUS      0x10u
#define FP_TYPE_LOG         0x11u
#define FP_TYPE_SCAN_I2C    0x20u
#define FP_TYPE_SCAN_MODBUS 0x21u

/* Command types (host → device), high bit set */
#define FP_TYPE_CMD         0x80u
#define FP_CMD_PING         0x01u
#define FP_CMD_SET_CHANNELS 0x02u
#define FP_CMD_SET_USART_BAUD 0x03u
#define FP_CMD_SET_RS485_BAUD 0x04u
#define FP_CMD_SET_CAN_BITRATE 0x05u
#define FP_CMD_GET_STATUS   0x06u
#define FP_CMD_SCAN_I2C     0x10u
#define FP_CMD_SCAN_MODBUS  0x11u

/* CAN payload: id_be24(3) | dlc(1) | data[0..8] ; flags: bit0=EXT, bit1=RTR */
#define FP_CAN_FLAG_EXT     (1u << 0)
#define FP_CAN_FLAG_RTR     (1u << 1)

/* I2C flags */
#define FP_I2C_FLAG_READ    (1u << 0)
#define FP_I2C_FLAG_NACK    (1u << 1)
#define FP_I2C_FLAG_ERR     (1u << 2)

typedef struct {
    uint8_t  type;
    uint8_t  flags;
    uint16_t len;
    uint8_t  payload[FP_MAX_PAYLOAD];
} fp_frame_t;

typedef void (*fp_tx_fn)(const uint8_t *data, uint16_t len);
typedef void (*fp_cmd_fn)(uint8_t cmd, const uint8_t *payload, uint16_t len);

uint8_t  fp_crc8(const uint8_t *data, size_t len);
bool     fp_encode(const fp_frame_t *frame, uint8_t *out, size_t out_cap, size_t *out_len);
void     fp_parser_init(fp_cmd_fn on_cmd);
void     fp_parser_feed(const uint8_t *data, size_t len);
bool     fp_send(fp_tx_fn tx, uint8_t type, uint8_t flags, const uint8_t *payload, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* FRAME_PROTO_H */
