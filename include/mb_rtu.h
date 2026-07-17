/**
 * @file mb_rtu.h
 * @brief Классификация кадров Modbus-RTU (CRC + эвристика запрос/ответ).
 */
#ifndef MB_RTU_H
#define MB_RTU_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MB_DIR_REQ = 0,
    MB_DIR_RSP,
    MB_DIR_UNK,
    MB_DIR_BAD
} mb_dir_t;

typedef struct {
    mb_dir_t dir;
    uint8_t  addr;
    uint8_t  fc;
    uint16_t len;
    bool     crc_ok;
} mb_frame_info_t;

void mb_rtu_reset(void);
uint16_t mb_rtu_crc16(const uint8_t *data, uint16_t len);
bool mb_rtu_classify(const uint8_t *data, uint16_t len, mb_frame_info_t *out);

/** Короткое имя FC (например "RD_H", "WR_S") или "FCxx". */
const char *mb_rtu_fc_name(uint8_t fc);

#ifdef __cplusplus
}
#endif

#endif /* MB_RTU_H */
