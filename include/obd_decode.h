/**
 * @file obd_decode.h
 * @brief ISO-TP + OBD-II Mode01 PID + пассивный UDS decode.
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
#define OBD_PDU_STORE  48u

typedef struct {
    uint32_t id;
    uint16_t expect;
    uint16_t got;
    uint8_t  next_sn;
    uint8_t  active;
    uint8_t  buf[OBD_ISOTP_MAX];
} obd_isotp_t;

typedef struct {
    uint8_t  svc;
    uint8_t  pid;        /* OBD PID (1 байт) */
    uint16_t did;        /* UDS DID (2 байта) */
    uint8_t  nrc;        /* Negative Response Code */
    uint8_t  has_pid;
    uint8_t  has_did;
    uint8_t  is_neg;     /* 0x7F */
    uint8_t  data_n;
    uint8_t  data[16];
    uint16_t pdu_len;
    uint8_t  pdu[OBD_PDU_STORE];
    bool     complete;
    bool     multi;
} obd_pdu_t;

void obd_isotp_reset(obd_isotp_t *s);

bool obd_isotp_feed(obd_isotp_t *s, uint32_t id, const uint8_t *data, uint8_t dlc,
                    obd_pdu_t *out);

const char *obd_pid_name(uint8_t pid);
bool obd_pid_format(uint8_t pid, const uint8_t *data, uint8_t n,
                    char *dst, size_t dst_sz);

/** Короткое имя UDS-сервиса (запрос или положительный ответ). */
const char *uds_svc_name(uint8_t svc);
/** Короткое имя NRC (или NULL). */
const char *uds_nrc_name(uint8_t nrc);

/**
 * Краткий текст для UI/лога (~40 символов): OBD PID value или UDS svc/DID/NRC.
 * @return true если распознан OBD Mode01/09 или UDS.
 */
bool obd_uds_format(const obd_pdu_t *pdu, char *dst, size_t dst_sz);

#ifdef __cplusplus
}
#endif

#endif /* OBD_DECODE_H */
