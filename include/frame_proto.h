/**
 * @file frame_proto.h
 * @brief Типы/флаги кадров сниффера (внутренняя очередь; хост-протокол удалён).
 */
#ifndef FRAME_PROTO_H
#define FRAME_PROTO_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FP_MAX_PAYLOAD      512u

#define FP_TYPE_CAN         0x01u
#define FP_TYPE_USART       0x02u
/* 0x03 reserved (бывший SPI) */
#define FP_TYPE_I2C         0x04u
#define FP_TYPE_RS485       0x05u

/* CAN payload: id_be24(3) | dlc(1) | data[0..8] ; flags: bit0=EXT, bit1=RTR */
#define FP_CAN_FLAG_EXT     (1u << 0)
#define FP_CAN_FLAG_RTR     (1u << 1)

/* I2C flags */
#define FP_I2C_FLAG_READ    (1u << 0)
#define FP_I2C_FLAG_NACK    (1u << 1)

typedef struct {
    uint8_t  type;
    uint8_t  flags;
    uint16_t len;
    uint8_t  payload[FP_MAX_PAYLOAD];
} fp_frame_t;

#ifdef __cplusplus
}
#endif

#endif /* FRAME_PROTO_H */
