/**
 * @file frame_proto.c
 */
#include "frame_proto.h"
#include <string.h>

static uint8_t fp_crc8(const uint8_t *data, size_t len)
{
    uint8_t crc = 0;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            if (crc & 0x80u) {
                crc = (uint8_t)((crc << 1) ^ 0x31u);
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

static bool fp_encode(const fp_frame_t *frame, uint8_t *out, size_t out_cap, size_t *out_len)
{
    if (!frame || !out || !out_len) {
        return false;
    }
    if (frame->len > FP_MAX_PAYLOAD) {
        return false;
    }
    size_t total = FP_HEADER_SIZE + frame->len + 1u;
    if (out_cap < total) {
        return false;
    }

    out[0] = FP_MAGIC0;
    out[1] = FP_MAGIC1;
    out[2] = frame->type;
    out[3] = frame->flags;
    out[4] = (uint8_t)(frame->len & 0xFFu);
    out[5] = (uint8_t)((frame->len >> 8) & 0xFFu);
    if (frame->len > 0) {
        memcpy(&out[6], frame->payload, frame->len);
    }

    /* CRC over type, flags, len, payload */
    out[6 + frame->len] = fp_crc8(&out[2], 4u + frame->len);
    *out_len = total;
    return true;
}

bool fp_send(fp_tx_fn tx, uint8_t type, uint8_t flags, const uint8_t *payload, uint16_t len)
{
    if (!tx || len > FP_MAX_PAYLOAD) {
        return false;
    }
    fp_frame_t f;
    f.type  = type;
    f.flags = flags;
    f.len   = len;
    if (len && payload) {
        memcpy(f.payload, payload, len);
    }
    uint8_t buf[FP_HEADER_SIZE + FP_MAX_PAYLOAD + 1];
    size_t n = 0;
    if (!fp_encode(&f, buf, sizeof(buf), &n)) {
        return false;
    }
    tx(buf, (uint16_t)n);
    return true;
}

/* ---- RX parser (host commands) ---- */
typedef enum {
    ST_MAGIC0 = 0,
    ST_MAGIC1,
    ST_TYPE,
    ST_FLAGS,
    ST_LEN0,
    ST_LEN1,
    ST_PAYLOAD,
    ST_CRC
} parse_state_t;

static parse_state_t s_st;
static fp_frame_t    s_rx;
static uint16_t      s_idx;
static fp_cmd_fn     s_on_cmd;

void fp_parser_init(fp_cmd_fn on_cmd)
{
    s_st = ST_MAGIC0;
    s_idx = 0;
    s_on_cmd = on_cmd;
    memset(&s_rx, 0, sizeof(s_rx));
}

void fp_parser_feed(const uint8_t *data, size_t len)
{
    if (!data) {
        return;
    }
    for (size_t i = 0; i < len; i++) {
        uint8_t b = data[i];
        switch (s_st) {
        case ST_MAGIC0:
            s_st = (b == FP_MAGIC0) ? ST_MAGIC1 : ST_MAGIC0;
            break;
        case ST_MAGIC1:
            s_st = (b == FP_MAGIC1) ? ST_TYPE : ST_MAGIC0;
            break;
        case ST_TYPE:
            s_rx.type = b;
            s_st = ST_FLAGS;
            break;
        case ST_FLAGS:
            s_rx.flags = b;
            s_st = ST_LEN0;
            break;
        case ST_LEN0:
            s_rx.len = b;
            s_st = ST_LEN1;
            break;
        case ST_LEN1:
            s_rx.len |= (uint16_t)b << 8;
            s_idx = 0;
            if (s_rx.len > FP_MAX_PAYLOAD) {
                s_st = ST_MAGIC0;
            } else if (s_rx.len == 0) {
                s_st = ST_CRC;
            } else {
                s_st = ST_PAYLOAD;
            }
            break;
        case ST_PAYLOAD:
            s_rx.payload[s_idx++] = b;
            if (s_idx >= s_rx.len) {
                s_st = ST_CRC;
            }
            break;
        case ST_CRC: {
            uint8_t hdr[4] = { s_rx.type, s_rx.flags,
                               (uint8_t)(s_rx.len & 0xFF),
                               (uint8_t)((s_rx.len >> 8) & 0xFF) };
            uint8_t crc = fp_crc8(hdr, 4);
            if (s_rx.len) {
                /* recompute: easier over contiguous temp — use rolling */
                crc = 0;
                crc = fp_crc8(hdr, 4);
                /* combine: fp_crc8 is not incremental easily; concat */
                uint8_t tmp[4 + FP_MAX_PAYLOAD];
                memcpy(tmp, hdr, 4);
                memcpy(tmp + 4, s_rx.payload, s_rx.len);
                crc = fp_crc8(tmp, 4u + s_rx.len);
            }
            if (crc == b && (s_rx.type & 0x80u) && s_on_cmd) {
                uint8_t cmd = (uint8_t)(s_rx.type & 0x7Fu);
                /* Prefer payload[0] as sub-cmd if type==FP_TYPE_CMD */
                if (s_rx.type == FP_TYPE_CMD && s_rx.len >= 1) {
                    cmd = s_rx.payload[0];
                    s_on_cmd(cmd, s_rx.payload + 1, (uint16_t)(s_rx.len - 1));
                } else {
                    s_on_cmd(cmd, s_rx.payload, s_rx.len);
                }
            }
            s_st = ST_MAGIC0;
            break;
        }
        default:
            s_st = ST_MAGIC0;
            break;
        }
    }
}
