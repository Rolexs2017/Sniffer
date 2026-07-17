/**
 * @file obd_decode.h
 * @brief ISO-TP (SF/FF/CF) + decode типовых OBD-II Mode 01 PID.
 */
#ifndef OBD_DECODE_H
#define OBD_DECODE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OBD_ISOTP_MAX  64u

typedef struct {
    uint32_t id;
    uint16_t expect;
    uint16_t got;
    uint8_t  next_sn;
    uint8_t  active;
    uint8_t  buf[OBD_ISOTP_MAX];
} obd_isotp_t;

typedef struct {
    uint8_t  svc;       /* 0x01 / 0x41 / … */
    uint8_t  pid;
    uint8_t  has_pid;
    uint8_t  data_n;
    uint8_t  data[8];
    bool     complete;  /* полный PDU готов */
    bool     multi;     /* был FF/CF */
} obd_pdu_t;

void obd_isotp_reset(obd_isotp_t *s);

/**
 * Подать CAN-кадр (до 8 байт). При готовности PDU заполняет out и возвращает true.
 * partial FF тоже может вернуть false, пока CF не соберутся.
 */
bool obd_isotp_feed(obd_isotp_t *s, uint32_t id, const uint8_t *data, uint8_t dlc,
                    obd_pdu_t *out);

/** Краткое имя PID Mode01 (или NULL). */
const char *obd_pid_name(uint8_t pid);

/**
 * Форматирует значение Mode01 в dst (например "2450 rpm").
 * @return true если удалось декодировать.
 */
bool obd_pid_format(uint8_t pid, const uint8_t *data, uint8_t n,
                    char *dst, size_t dst_sz);

#ifdef __cplusplus
}
#endif

#endif /* OBD_DECODE_H */
