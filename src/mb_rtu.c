/**
 * @file mb_rtu.c
 * @brief Modbus-RTU: CRC и эвристика направления кадра.
 */
#include "mb_rtu.h"
#include "stm32f4xx_hal.h"

static uint8_t  s_have_req;
static uint8_t  s_req_addr;
static uint8_t  s_req_fc;
static uint32_t s_req_ms;

void mb_rtu_reset(void)
{
    s_have_req = 0;
    s_req_addr = 0;
    s_req_fc = 0;
    s_req_ms = 0;
}

uint16_t mb_rtu_crc16(const uint8_t *data, uint16_t len)
{
    uint16_t crc = 0xFFFF;
    for (uint16_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; b++) {
            if (crc & 1u) {
                crc = (uint16_t)((crc >> 1) ^ 0xA001u);
            } else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

const char *mb_dir_name(mb_dir_t dir)
{
    switch (dir) {
    case MB_DIR_REQ: return "REQ";
    case MB_DIR_RSP: return "RSP";
    case MB_DIR_BAD: return "BAD";
    case MB_DIR_UNK:
    default:         return "???";
    }
}

static bool looks_like_request(const uint8_t *d, uint16_t len, uint8_t fc)
{
    switch (fc) {
    case 0x01: case 0x02: case 0x03: case 0x04:
    case 0x05: case 0x06: case 0x08:
        return len == 8;
    case 0x0F: case 0x10:
        if (len < 9) {
            return false;
        }
        return len == (uint16_t)(9u + d[6]);
    case 0x07: case 0x0B: case 0x0C: case 0x11:
        return len == 4;
    default:
        return false;
    }
}

static bool looks_like_response(const uint8_t *d, uint16_t len, uint8_t fc)
{
    switch (fc) {
    case 0x01: case 0x02: case 0x03: case 0x04:
        if (len < 5) {
            return false;
        }
        return len == (uint16_t)(5u + d[2]);
    case 0x05: case 0x06: case 0x08:
    case 0x0F: case 0x10:
        return len == 8;
    case 0x07: case 0x0B: case 0x0C: case 0x11:
        return len >= 5;
    default:
        return false;
    }
}

bool mb_rtu_classify(const uint8_t *data, uint16_t len, mb_frame_info_t *out)
{
    if (!data || !out) {
        return false;
    }

    out->len = len;
    out->addr = (len >= 1) ? data[0] : 0;
    out->fc = (len >= 2) ? data[1] : 0;
    out->crc_ok = false;
    out->dir = MB_DIR_UNK;

    if (len < 4) {
        out->dir = MB_DIR_BAD;
        return true;
    }

    uint16_t crc = mb_rtu_crc16(data, (uint16_t)(len - 2u));
    out->crc_ok = (data[len - 2] == (uint8_t)(crc & 0xFF) &&
                   data[len - 1] == (uint8_t)(crc >> 8));
    if (!out->crc_ok) {
        out->dir = MB_DIR_BAD;
        return true;
    }

    uint8_t fc = data[1];
    uint32_t now = HAL_GetTick();

    /* Exception response */
    if (fc & 0x80u) {
        out->dir = MB_DIR_RSP;
        s_have_req = 0;
        return true;
    }

    /* После запроса — ответ с тем же addr/FC */
    if (s_have_req && data[0] == s_req_addr &&
        (fc == s_req_fc) &&
        (now - s_req_ms) < 1000u &&
        looks_like_response(data, len, fc)) {
        out->dir = MB_DIR_RSP;
        s_have_req = 0;
        return true;
    }

    if (looks_like_request(data, len, fc)) {
        /* 05/06: запрос и ответ одинаковой длины — если ждём ответ, это RSP */
        if (s_have_req && data[0] == s_req_addr && fc == s_req_fc &&
            (fc == 0x05u || fc == 0x06u) && (now - s_req_ms) < 1000u) {
            out->dir = MB_DIR_RSP;
            s_have_req = 0;
            return true;
        }
        out->dir = MB_DIR_REQ;
        s_req_addr = data[0];
        s_req_fc = fc;
        s_req_ms = now;
        s_have_req = 1;
        return true;
    }

    if (looks_like_response(data, len, fc)) {
        out->dir = MB_DIR_RSP;
        s_have_req = 0;
        return true;
    }

    out->dir = MB_DIR_UNK;
    return true;
}
