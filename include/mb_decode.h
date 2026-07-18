/**
 * @file mb_decode.h
 * @brief Краткий разбор PDU Modbus для UI.
 */
#ifndef MB_DECODE_H
#define MB_DECODE_H

#include "mb_rtu.h"
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** ~48 символов: "1 RD_Hld @0 qty=10" / "1 RD_Hld n=4 00FF…" */
void mb_decode_brief(const uint8_t *data, uint16_t len, const mb_frame_info_t *info,
                     char *dst, size_t dst_sz);

#ifdef __cplusplus
}
#endif

#endif
