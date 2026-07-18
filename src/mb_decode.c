/**
 * @file mb_decode.c
 */
#include "mb_decode.h"
#include <stdio.h>

void mb_decode_brief(const uint8_t *data, uint16_t len, const mb_frame_info_t *info,
                     char *dst, size_t dst_sz)
{
    if (!dst || dst_sz == 0) {
        return;
    }
    dst[0] = '\0';
    if (!data || !info || len < 2) {
        return;
    }
    const char *fc = mb_rtu_fc_name(info->fc);
    uint8_t base = (uint8_t)(info->fc & 0x7Fu);

    if (info->dir == MB_DIR_BAD) {
        snprintf(dst, dst_sz, "%u %s BAD", info->addr, fc);
        return;
    }
    if ((info->fc & 0x80u) && len >= 3) {
        snprintf(dst, dst_sz, "%u %s exc=%u", info->addr, fc, data[2]);
        return;
    }

    if (info->dir == MB_DIR_REQ) {
        switch (base) {
        case 0x01: case 0x02: case 0x03: case 0x04:
            if (len >= 6) {
                uint16_t a = (uint16_t)((data[2] << 8) | data[3]);
                uint16_t q = (uint16_t)((data[4] << 8) | data[5]);
                snprintf(dst, dst_sz, "%u %s @%u qty=%u", info->addr, fc, a, q);
                return;
            }
            break;
        case 0x05: case 0x06:
            if (len >= 6) {
                uint16_t a = (uint16_t)((data[2] << 8) | data[3]);
                uint16_t v = (uint16_t)((data[4] << 8) | data[5]);
                snprintf(dst, dst_sz, "%u %s @%u =%u", info->addr, fc, a, v);
                return;
            }
            break;
        default:
            break;
        }
        snprintf(dst, dst_sz, "%u %s REQ n=%u", info->addr, fc, info->len);
        return;
    }

    if (info->dir == MB_DIR_RSP) {
        switch (base) {
        case 0x01: case 0x02: case 0x03: case 0x04:
            if (len >= 3) {
                uint8_t n = data[2];
                if (n >= 2 && len >= 5) {
                    uint16_t v = (uint16_t)((data[3] << 8) | data[4]);
                    snprintf(dst, dst_sz, "%u %s n=%u [%04X…]", info->addr, fc, n, v);
                } else {
                    snprintf(dst, dst_sz, "%u %s n=%u", info->addr, fc, n);
                }
                return;
            }
            break;
        case 0x05: case 0x06:
            if (len >= 6) {
                uint16_t a = (uint16_t)((data[2] << 8) | data[3]);
                uint16_t v = (uint16_t)((data[4] << 8) | data[5]);
                snprintf(dst, dst_sz, "%u %s @%u =%u", info->addr, fc, a, v);
                return;
            }
            break;
        default:
            break;
        }
        snprintf(dst, dst_sz, "%u %s RSP n=%u", info->addr, fc, info->len);
        return;
    }

    snprintf(dst, dst_sz, "%u %s n=%u", info->addr, fc, info->len);
}
