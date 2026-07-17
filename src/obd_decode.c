/**
 * @file obd_decode.c
 */
#include "obd_decode.h"
#include <stdio.h>
#include <string.h>

void obd_isotp_reset(obd_isotp_t *s)
{
    if (!s) {
        return;
    }
    memset(s, 0, sizeof(*s));
}

static bool emit_pdu(const uint8_t *buf, uint16_t len, bool multi, obd_pdu_t *out)
{
    if (!out || !buf || len == 0) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->complete = true;
    out->multi = multi;
    out->svc = buf[0];
    if (len >= 2) {
        out->pid = buf[1];
        out->has_pid = 1;
        out->data_n = (uint8_t)((len > 2u) ? (len - 2u) : 0u);
        if (out->data_n > sizeof(out->data)) {
            out->data_n = (uint8_t)sizeof(out->data);
        }
        if (out->data_n) {
            memcpy(out->data, &buf[2], out->data_n);
        }
    } else {
        out->has_pid = 0;
        out->data_n = 0;
    }
    return true;
}

bool obd_isotp_feed(obd_isotp_t *s, uint32_t id, const uint8_t *data, uint8_t dlc,
                    obd_pdu_t *out)
{
    if (!s || !data || !out || dlc == 0) {
        return false;
    }

    uint8_t pci = data[0];
    uint8_t ft = (uint8_t)(pci >> 4);

    /* Single Frame */
    if (ft == 0x0u) {
        uint8_t plen = (uint8_t)(pci & 0x0Fu);
        if (plen == 0 || plen > 7 || (uint8_t)(plen + 1u) > dlc) {
            return false;
        }
        s->active = 0;
        return emit_pdu(&data[1], plen, false, out);
    }

    /* First Frame */
    if (ft == 0x1u) {
        if (dlc < 2) {
            return false;
        }
        uint16_t total = (uint16_t)(((uint16_t)(pci & 0x0Fu) << 8) | data[1]);
        if (total < 8u || total > OBD_ISOTP_MAX) {
            s->active = 0;
            return false;
        }
        s->id = id;
        s->expect = total;
        s->got = 0;
        s->next_sn = 1;
        s->active = 1;
        uint8_t copy = (uint8_t)(dlc - 2u);
        if (copy > total) {
            copy = (uint8_t)total;
        }
        memcpy(s->buf, &data[2], copy);
        s->got = copy;
        return false;
    }

    /* Consecutive Frame */
    if (ft == 0x2u) {
        if (!s->active || id != s->id) {
            return false;
        }
        uint8_t sn = (uint8_t)(pci & 0x0Fu);
        if (sn != s->next_sn) {
            s->active = 0;
            return false;
        }
        s->next_sn = (uint8_t)((s->next_sn + 1u) & 0x0Fu);
        uint8_t copy = (uint8_t)(dlc > 1u ? (dlc - 1u) : 0u);
        uint16_t left = (uint16_t)(s->expect - s->got);
        if (copy > left) {
            copy = (uint8_t)left;
        }
        if (copy && (s->got + copy) <= OBD_ISOTP_MAX) {
            memcpy(&s->buf[s->got], &data[1], copy);
            s->got = (uint16_t)(s->got + copy);
        }
        if (s->got >= s->expect) {
            s->active = 0;
            return emit_pdu(s->buf, s->expect, true, out);
        }
        return false;
    }

    /* Flow Control — ignore */
    return false;
}

const char *obd_pid_name(uint8_t pid)
{
    switch (pid) {
    case 0x04: return "LOAD";
    case 0x05: return "ECT";
    case 0x0B: return "MAP";
    case 0x0C: return "RPM";
    case 0x0D: return "VSS";
    case 0x0F: return "IAT";
    case 0x10: return "MAF";
    case 0x11: return "TPS";
    case 0x1C: return "OBD";
    case 0x1F: return "RUNTM";
    case 0x21: return "MIL_km";
    case 0x2F: return "FUEL%";
    case 0x33: return "BARO";
    case 0x42: return "VPWR";
    case 0x46: return "AAT";
    default:   return NULL;
    }
}

bool obd_pid_format(uint8_t pid, const uint8_t *data, uint8_t n,
                    char *dst, size_t dst_sz)
{
    if (!dst || dst_sz == 0) {
        return false;
    }
    dst[0] = 0;
    if (!data) {
        return false;
    }

    switch (pid) {
    case 0x04: /* % */
        if (n >= 1) {
            snprintf(dst, dst_sz, "%u%%", (unsigned)((data[0] * 100u) / 255u));
            return true;
        }
        break;
    case 0x05: case 0x0F: case 0x46: /* C */
        if (n >= 1) {
            snprintf(dst, dst_sz, "%dC", (int)data[0] - 40);
            return true;
        }
        break;
    case 0x0B: case 0x33: /* kPa */
        if (n >= 1) {
            snprintf(dst, dst_sz, "%ukPa", (unsigned)data[0]);
            return true;
        }
        break;
    case 0x0C: /* RPM */
        if (n >= 2) {
            unsigned rpm = ((unsigned)data[0] * 256u + data[1]) / 4u;
            snprintf(dst, dst_sz, "%u rpm", rpm);
            return true;
        }
        break;
    case 0x0D: /* km/h */
        if (n >= 1) {
            snprintf(dst, dst_sz, "%u km/h", (unsigned)data[0]);
            return true;
        }
        break;
    case 0x10: /* g/s */
        if (n >= 2) {
            unsigned maf10 = ((unsigned)data[0] * 256u + data[1]);
            snprintf(dst, dst_sz, "%u.%02u g/s", maf10 / 100u, maf10 % 100u);
            return true;
        }
        break;
    case 0x11: case 0x2F: /* % */
        if (n >= 1) {
            snprintf(dst, dst_sz, "%u%%", (unsigned)((data[0] * 100u) / 255u));
            return true;
        }
        break;
    case 0x1F: /* s */
        if (n >= 2) {
            unsigned sec = (unsigned)data[0] * 256u + data[1];
            snprintf(dst, dst_sz, "%us", sec);
            return true;
        }
        break;
    case 0x21: /* km */
        if (n >= 2) {
            unsigned km = (unsigned)data[0] * 256u + data[1];
            snprintf(dst, dst_sz, "%u km", km);
            return true;
        }
        break;
    case 0x42: /* V */
        if (n >= 2) {
            unsigned mv = (unsigned)data[0] * 256u + data[1];
            snprintf(dst, dst_sz, "%u.%02u V", mv / 1000u, (mv % 1000u) / 10u);
            return true;
        }
        break;
    default:
        break;
    }
    return false;
}
