/**
 * @file obd_decode.c
 * @brief ISO-TP reassembly, OBD Mode01, UDS service/DID/NRC labels.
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
    out->pdu_len = len;
    {
        uint16_t copy = len;
        if (copy > OBD_PDU_STORE) {
            copy = OBD_PDU_STORE;
        }
        memcpy(out->pdu, buf, copy);
    }

    /* Negative response: 7F <svc> <NRC> */
    if (buf[0] == 0x7Fu && len >= 3) {
        out->is_neg = 1;
        out->nrc = buf[2];
        out->has_pid = 1;
        out->pid = buf[1]; /* запрошенный сервис */
        out->data_n = (uint8_t)((len > 3u) ? (len - 3u) : 0u);
        if (out->data_n > sizeof(out->data)) {
            out->data_n = (uint8_t)sizeof(out->data);
        }
        if (out->data_n) {
            memcpy(out->data, &buf[3], out->data_n);
        }
        return true;
    }

    /* UDS DID services: 22/62, 2E/6E — DID 16-bit */
    {
        uint8_t base = (uint8_t)(buf[0] & 0x3Fu);
        bool pos = (buf[0] & 0x40u) != 0;
        if ((base == 0x22u || base == 0x2Eu) && len >= 3) {
            out->has_did = 1;
            out->did = (uint16_t)(((uint16_t)buf[1] << 8) | buf[2]);
            out->data_n = (uint8_t)((len > 3u) ? (len - 3u) : 0u);
            if (out->data_n > sizeof(out->data)) {
                out->data_n = (uint8_t)sizeof(out->data);
            }
            if (out->data_n) {
                memcpy(out->data, &buf[3], out->data_n);
            }
            (void)pos;
            return true;
        }
    }

    /* Classic OBD / прочие: svc + optional 1-byte PID/param */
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

    if (ft == 0x0u) {
        uint8_t plen = (uint8_t)(pci & 0x0Fu);
        if (plen == 0 || plen > 7 || (uint8_t)(plen + 1u) > dlc) {
            return false;
        }
        s->active = 0;
        return emit_pdu(&data[1], plen, false, out);
    }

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

    return false;
}

const char *obd_pid_name(uint8_t pid)
{
    switch (pid) {
    case 0x00: return "SUP01";
    case 0x01: return "MIL";
    case 0x03: return "FUELSYS";
    case 0x04: return "LOAD";
    case 0x05: return "ECT";
    case 0x06: return "STFT1";
    case 0x07: return "LTFT1";
    case 0x08: return "STFT2";
    case 0x09: return "LTFT2";
    case 0x0A: return "FUEL_P";
    case 0x0B: return "MAP";
    case 0x0C: return "RPM";
    case 0x0D: return "VSS";
    case 0x0E: return "ADV";
    case 0x0F: return "IAT";
    case 0x10: return "MAF";
    case 0x11: return "TPS";
    case 0x12: return "AIR_CMD";
    case 0x13: return "O2PRES";
    case 0x14: return "O2S1";
    case 0x15: return "O2S2";
    case 0x16: return "O2S3";
    case 0x17: return "O2S4";
    case 0x18: return "O2S5";
    case 0x19: return "O2S6";
    case 0x1A: return "O2S7";
    case 0x1B: return "O2S8";
    case 0x1C: return "OBD";
    case 0x1F: return "RUNTM";
    case 0x20: return "SUP21";
    case 0x21: return "MIL_km";
    case 0x22: return "FRP_rel";
    case 0x23: return "FRP";
    case 0x2C: return "EGR_CMD";
    case 0x2D: return "EGR_ERR";
    case 0x2E: return "EVAP";
    case 0x2F: return "FUEL%";
    case 0x30: return "WARMUP";
    case 0x31: return "CLR_km";
    case 0x32: return "EVAP_P";
    case 0x33: return "BARO";
    case 0x3C: return "CAT_B1";
    case 0x3D: return "CAT_B2";
    case 0x3E: return "CAT_B1S2";
    case 0x3F: return "CAT_B2S2";
    case 0x40: return "SUP41";
    case 0x42: return "VPWR";
    case 0x43: return "ALOAD";
    case 0x44: return "LAMBDA";
    case 0x45: return "TP_REL";
    case 0x46: return "AAT";
    case 0x47: return "TP_B";
    case 0x48: return "TP_C";
    case 0x49: return "APP_D";
    case 0x4A: return "APP_E";
    case 0x4B: return "APP_F";
    case 0x4C: return "TAC";
    case 0x4D: return "MIL_min";
    case 0x4E: return "CLR_min";
    case 0x51: return "FUELTYP";
    case 0x52: return "ETH%";
    case 0x59: return "FRP_abs";
    case 0x5A: return "APP_REL";
    case 0x5B: return "HYB_BAT";
    case 0x5C: return "EOT";
    case 0x5D: return "INJ_TM";
    case 0x5E: return "FUEL_R";
    case 0x61: return "TQ_DEM";
    case 0x62: return "TQ_ACT";
    case 0x63: return "TQ_REF";
    case 0xA6: return "ODO";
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
    case 0x04:
    case 0x11:
    case 0x2C:
    case 0x2E:
    case 0x2F:
    case 0x45:
    case 0x47:
    case 0x48:
    case 0x49:
    case 0x4A:
    case 0x4B:
    case 0x4C:
    case 0x52:
    case 0x5A:
    case 0x5B:
        if (n >= 1) {
            snprintf(dst, dst_sz, "%u%%", (unsigned)((data[0] * 100u) / 255u));
            return true;
        }
        break;
    case 0x05:
    case 0x0F:
    case 0x46:
    case 0x5C:
        if (n >= 1) {
            snprintf(dst, dst_sz, "%dC", (int)data[0] - 40);
            return true;
        }
        break;
    case 0x06:
    case 0x07:
    case 0x08:
    case 0x09:
    case 0x2D:
        if (n >= 1) {
            int t = ((int)data[0] - 128) * 100 / 128;
            snprintf(dst, dst_sz, "%d%%", t);
            return true;
        }
        break;
    case 0x0A:
        if (n >= 1) {
            snprintf(dst, dst_sz, "%ukPa", (unsigned)data[0] * 3u);
            return true;
        }
        break;
    case 0x0B:
    case 0x33:
        if (n >= 1) {
            snprintf(dst, dst_sz, "%ukPa", (unsigned)data[0]);
            return true;
        }
        break;
    case 0x0C:
        if (n >= 2) {
            unsigned rpm = ((unsigned)data[0] * 256u + data[1]) / 4u;
            snprintf(dst, dst_sz, "%u rpm", rpm);
            return true;
        }
        break;
    case 0x0D:
        if (n >= 1) {
            snprintf(dst, dst_sz, "%u km/h", (unsigned)data[0]);
            return true;
        }
        break;
    case 0x0E:
        if (n >= 1) {
            int adv = (int)data[0] / 2 - 64;
            snprintf(dst, dst_sz, "%d deg", adv);
            return true;
        }
        break;
    case 0x10:
        if (n >= 2) {
            unsigned maf10 = ((unsigned)data[0] * 256u + data[1]);
            snprintf(dst, dst_sz, "%u.%02u g/s", maf10 / 100u, maf10 % 100u);
            return true;
        }
        break;
    case 0x14: case 0x15: case 0x16: case 0x17:
    case 0x18: case 0x19: case 0x1A: case 0x1B:
        if (n >= 1) {
            /* A/200 V */
            unsigned mv = (unsigned)data[0] * 5u;
            snprintf(dst, dst_sz, "%u.%02uV", mv / 1000u, (mv % 1000u) / 10u);
            return true;
        }
        break;
    case 0x1F:
    case 0x21:
    case 0x31:
        if (n >= 2) {
            unsigned v = (unsigned)data[0] * 256u + data[1];
            if (pid == 0x1F) {
                snprintf(dst, dst_sz, "%us", v);
            } else {
                snprintf(dst, dst_sz, "%u km", v);
            }
            return true;
        }
        break;
    case 0x22:
        if (n >= 2) {
            unsigned raw = (unsigned)data[0] * 256u + data[1];
            unsigned x1000 = (raw * 79u) / 1000u; /* 0.079*raw ≈ */
            snprintf(dst, dst_sz, "%u.%03u kPa", x1000 / 1000u, x1000 % 1000u);
            return true;
        }
        break;
    case 0x23:
    case 0x59:
        if (n >= 2) {
            unsigned kpa = 10u * ((unsigned)data[0] * 256u + data[1]);
            snprintf(dst, dst_sz, "%u kPa", kpa);
            return true;
        }
        break;
    case 0x30:
        if (n >= 1) {
            snprintf(dst, dst_sz, "%u", (unsigned)data[0]);
            return true;
        }
        break;
    case 0x3C: case 0x3D: case 0x3E: case 0x3F:
        if (n >= 2) {
            int t10 = (int)((unsigned)data[0] * 256u + data[1]) - 400;
            snprintf(dst, dst_sz, "%d.%dC", t10 / 10, (t10 < 0 ? -t10 : t10) % 10);
            return true;
        }
        break;
    case 0x42:
        if (n >= 2) {
            unsigned mv = (unsigned)data[0] * 256u + data[1];
            snprintf(dst, dst_sz, "%u.%02u V", mv / 1000u, (mv % 1000u) / 10u);
            return true;
        }
        break;
    case 0x43:
        if (n >= 2) {
            unsigned raw = (unsigned)data[0] * 256u + data[1];
            snprintf(dst, dst_sz, "%u%%", (raw * 100u) / 255u);
            return true;
        }
        break;
    case 0x44:
        if (n >= 2) {
            unsigned raw = (unsigned)data[0] * 256u + data[1];
            unsigned lam10000 = (raw * 2u * 10000u) / 65536u;
            snprintf(dst, dst_sz, "%u.%04u", lam10000 / 10000u, lam10000 % 10000u);
            return true;
        }
        break;
    case 0x4D:
    case 0x4E:
        if (n >= 2) {
            unsigned m = (unsigned)data[0] * 256u + data[1];
            snprintf(dst, dst_sz, "%u min", m);
            return true;
        }
        break;
    case 0x51:
        if (n >= 1) {
            snprintf(dst, dst_sz, "type%u", (unsigned)data[0]);
            return true;
        }
        break;
    case 0x5D:
        if (n >= 2) {
            int raw = (int)((unsigned)data[0] * 256u + data[1]);
            int deg = raw / 128 - 210;
            snprintf(dst, dst_sz, "%d deg", deg);
            return true;
        }
        break;
    case 0x5E:
        if (n >= 2) {
            unsigned raw = (unsigned)data[0] * 256u + data[1];
            snprintf(dst, dst_sz, "%u.%02u L/h", raw / 20u, (raw % 20u) * 5u);
            return true;
        }
        break;
    case 0x61:
    case 0x62:
        if (n >= 1) {
            snprintf(dst, dst_sz, "%d%%", (int)data[0] - 125);
            return true;
        }
        break;
    case 0x63:
        if (n >= 2) {
            unsigned nm = (unsigned)data[0] * 256u + data[1];
            snprintf(dst, dst_sz, "%u Nm", nm);
            return true;
        }
        break;
    case 0xA6:
        if (n >= 4) {
            uint32_t raw = ((uint32_t)data[0] << 24) | ((uint32_t)data[1] << 16) |
                           ((uint32_t)data[2] << 8) | (uint32_t)data[3];
            snprintf(dst, dst_sz, "%lu.%u km",
                     (unsigned long)(raw / 10u), (unsigned)(raw % 10u));
            return true;
        }
        break;
    default:
        break;
    }
    return false;
}

const char *uds_svc_name(uint8_t svc)
{
    static char s_unk[8];
    uint8_t base = (uint8_t)(svc & 0x3Fu);
    bool pos = (svc & 0x40u) != 0;

    switch (base) {
    case 0x10: return pos ? "DSC+" : "DSC";
    case 0x11: return pos ? "ER+" : "ER";
    case 0x14: return pos ? "CDTC+" : "CDTC";
    case 0x19: return pos ? "RDTC+" : "RDTC";
    case 0x22: return pos ? "RDBI+" : "RDBI";
    case 0x23: return pos ? "RMBA+" : "RMBA";
    case 0x27: return pos ? "SA+" : "SA";
    case 0x28: return pos ? "CC+" : "CC";
    case 0x2E: return pos ? "WDBI+" : "WDBI";
    case 0x2F: return pos ? "IOCBI+" : "IOCBI";
    case 0x31: return pos ? "RC+" : "RC";
    case 0x34: return pos ? "RD+" : "RD";
    case 0x36: return pos ? "TD+" : "TD";
    case 0x37: return pos ? "RTE+" : "RTE";
    case 0x3E: return pos ? "TP+" : "TP";
    case 0x01: return pos ? "OBD1+" : "OBD1";
    case 0x09: return pos ? "OBD9+" : "OBD9";
    default:
        snprintf(s_unk, sizeof(s_unk), "%02X", svc);
        return s_unk;
    }
}

const char *uds_nrc_name(uint8_t nrc)
{
    switch (nrc) {
    case 0x10: return "GR";
    case 0x11: return "SNS";
    case 0x12: return "SFNS";
    case 0x13: return "IMLOIF";
    case 0x14: return "RTL";
    case 0x21: return "BUSY";
    case 0x22: return "CNC";
    case 0x24: return "RSE";
    case 0x25: return "NFC";
    case 0x26: return "P2IE";
    case 0x31: return "ROOR";
    case 0x33: return "SAD";
    case 0x35: return "IK";
    case 0x36: return "ENOA";
    case 0x37: return "RTDNE";
    case 0x70: return "ULR";
    case 0x71: return "TDS";
    case 0x72: return "GPF";
    case 0x73: return "WBSC";
    case 0x78: return "RCRRP";
    case 0x7E: return "SNSIAS";
    case 0x7F: return "SNSIAS";
    default:   return NULL;
    }
}

bool obd_uds_format(const obd_pdu_t *pdu, char *dst, size_t dst_sz)
{
    if (!pdu || !dst || dst_sz == 0) {
        return false;
    }
    dst[0] = 0;

    /* Negative UDS */
    if (pdu->is_neg) {
        const char *nr = uds_nrc_name(pdu->nrc);
        const char *sn = uds_svc_name(pdu->pid);
        if (nr) {
            snprintf(dst, dst_sz, "NRC %s %s", sn, nr);
        } else {
            snprintf(dst, dst_sz, "NRC %s %02X", sn, pdu->nrc);
        }
        return true;
    }

    /* Classic OBD Mode 01 / response 41 — numeric value if possible */
    {
        uint8_t base = (uint8_t)(pdu->svc & 0x3Fu);
        if ((base == 0x01u || base == 0x09u) && pdu->has_pid) {
            char val[20];
            val[0] = 0;
            if ((pdu->svc & 0x40u) && base == 0x01u) {
                (void)obd_pid_format(pdu->pid, pdu->data, pdu->data_n, val, sizeof(val));
            }
            const char *pn = obd_pid_name(pdu->pid);
            if (val[0]) {
                snprintf(dst, dst_sz, "%s %s", pn ? pn : "PID", val);
                return true;
            }
            if (pn) {
                snprintf(dst, dst_sz, "%s %02X", pn, pdu->pid);
                return true;
            }
            snprintf(dst, dst_sz, "OBD %02X/%02X", pdu->svc, pdu->pid);
            return true;
        }
    }

    /* UDS with DID */
    if (pdu->has_did) {
        const char *sn = uds_svc_name(pdu->svc);
        if (pdu->data_n > 0) {
            snprintf(dst, dst_sz, "%s %04X n=%u", sn, (unsigned)pdu->did,
                     (unsigned)pdu->data_n);
        } else {
            snprintf(dst, dst_sz, "%s %04X", sn, (unsigned)pdu->did);
        }
        return true;
    }

    /* Other UDS / diagnostic services */
    {
        uint8_t base = (uint8_t)(pdu->svc & 0x3Fu);
        if (base == 0x10u || base == 0x11u || base == 0x14u || base == 0x19u ||
            base == 0x27u || base == 0x28u || base == 0x2Fu || base == 0x31u ||
            base == 0x34u || base == 0x36u || base == 0x37u || base == 0x3Eu ||
            base == 0x23u) {
            const char *sn = uds_svc_name(pdu->svc);
            if (pdu->has_pid) {
                snprintf(dst, dst_sz, "%s %02X n=%u", sn, pdu->pid,
                         (unsigned)pdu->pdu_len);
            } else {
                snprintf(dst, dst_sz, "%s n=%u", sn, (unsigned)pdu->pdu_len);
            }
            return true;
        }
    }

    return false;
}
