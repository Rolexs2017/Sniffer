/**
 * @file ui_log_bin.c
 * @brief bin1 → ASCII для просмотра .SNF на LCD (как expand_bin1_plaintext на ПК).
 */
#include "ui_log_bin.h"
#include "storage_msc.h"
#include "mb_rtu.h"
#include <stdio.h>
#include <string.h>

static void line_put_str(char *line, uint8_t *col, const char *s, uint8_t max_col)
{
    if (!s) {
        return;
    }
    while (*s && *col + 1u < max_col) {
        line[(*col)++] = *s++;
    }
    line[*col] = '\0';
}

static void line_put_hex(char *line, uint8_t *col,
                         const uint8_t *d, uint16_t n, uint8_t max_col)
{
    static const char hx[] = "0123456789ABCDEF";

    for (uint16_t k = 0; k < n && *col + 2u < max_col; k++) {
        line[(*col)++] = hx[d[k] >> 4];
        line[(*col)++] = hx[d[k] & 0x0Fu];
    }
    line[*col] = '\0';
}

static bool bin_record_total(const uint8_t *chunk, uint16_t got, uint16_t i,
                             uint16_t *total_out)
{
    uint16_t payload;
    uint8_t meta_len;

    if (!chunk || !total_out || i + 5u > got || chunk[i] != UI_LOG_BIN_MAGIC) {
        return false;
    }
    meta_len = chunk[i + 2u];
    payload = (uint16_t)chunk[i + 3u] | ((uint16_t)chunk[i + 4u] << 8);
    if (payload < meta_len) {
        return false;
    }
    *total_out = (uint16_t)(5u + payload);
    return i + *total_out <= got;
}

static void bin_decode_mb(char *line, uint8_t max_col,
                          const uint8_t *meta, uint8_t meta_len,
                          const uint8_t *body, uint16_t body_len)
{
    const char *tag = "??";
    uint8_t col = 0;

    line[0] = '\0';
    if (meta_len >= 1u) {
        switch (meta[0]) {
        case MB_DIR_REQ:
            tag = "TX";
            break;
        case MB_DIR_RSP:
            tag = "RX";
            break;
        case MB_DIR_BAD:
            tag = "BD";
            break;
        default:
            break;
        }
    }
    line_put_str(line, &col, tag, max_col);
    if (meta_len >= 2u) {
        char tmp[8];
        snprintf(tmp, sizeof(tmp), " %03u", (unsigned)meta[1]);
        line_put_str(line, &col, tmp, max_col);
    }
    if (meta_len >= 3u) {
        char tmp[8];
        snprintf(tmp, sizeof(tmp), "/%02X ", (unsigned)meta[2]);
        line_put_str(line, &col, tmp, max_col);
    }
    line_put_hex(line, &col, body, body_len, max_col);
    if (meta_len >= 4u) {
        line_put_str(line, &col, meta[3] ? " OK" : " FL", max_col);
    }
}

static void bin_decode_i2c(char *line, uint8_t max_col,
                           const uint8_t *meta, uint8_t meta_len,
                           const uint8_t *body, uint16_t body_len)
{
    uint8_t col = 0;
    uint8_t addr = meta_len >= 1u ? meta[0] : 0u;
    uint8_t flags = meta_len >= 2u ? meta[1] : 0u;
    char tmp[12];

    line[0] = '\0';
    line_put_str(line, &col, (flags & 0x01u) ? "I2 RX " : "I2 TX ", max_col);
    snprintf(tmp, sizeof(tmp), "%02X ", (unsigned)addr);
    line_put_str(line, &col, tmp, max_col);
    line_put_str(line, &col, (flags & 0x02u) ? "NA " : "AK ", max_col);
    line_put_hex(line, &col, body, body_len, max_col);
}

static void bin_decode_can(char *line, uint8_t max_col,
                           const uint8_t *meta, uint8_t meta_len,
                           const uint8_t *body, uint16_t body_len)
{
    uint8_t col = 0;
    char tmp[16];

    line[0] = '\0';
    line_put_str(line, &col, "CAN ", max_col);
    if (meta_len >= 4u) {
        uint32_t id = (uint32_t)meta[0] |
                      ((uint32_t)meta[1] << 8) |
                      ((uint32_t)meta[2] << 16) |
                      ((uint32_t)meta[3] << 24);
        uint8_t fl = meta_len >= 5u ? meta[4] : 0u;
        snprintf(tmp, sizeof(tmp), "%lX%c%c ",
                 (unsigned long)id,
                 (fl & 1u) ? 'E' : 'S',
                 (fl & 2u) ? 'R' : 'D');
        line_put_str(line, &col, tmp, max_col);
    }
    line_put_hex(line, &col, body, body_len, max_col);
}

static bool bin_decode_record(const uint8_t *chunk, uint16_t got, uint16_t i,
                              char *line, uint8_t max_col)
{
    uint8_t typ;
    uint8_t meta_len;
    uint16_t payload;
    uint16_t total;
    const uint8_t *meta;
    const uint8_t *body;
    uint16_t body_len;

    if (!bin_record_total(chunk, got, i, &total)) {
        return false;
    }
    typ = chunk[i + 1u];
    meta_len = chunk[i + 2u];
    payload = (uint16_t)chunk[i + 3u] | ((uint16_t)chunk[i + 4u] << 8);
    meta = &chunk[i + 5u];
    body = &chunk[i + 5u + meta_len];
    body_len = (uint16_t)(payload - meta_len);
    line[0] = '\0';

    switch (typ) {
    case 1u: {
        uint8_t col = 0;
        line_put_str(line, &col, "U RX ", max_col);
        line_put_hex(line, &col, body, body_len, max_col);
        break;
    }
    case 2u:
        bin_decode_mb(line, max_col, meta, meta_len, body, body_len);
        break;
    case 3u:
        bin_decode_i2c(line, max_col, meta, meta_len, body, body_len);
        break;
    case 4u:
        bin_decode_can(line, max_col, meta, meta_len, body, body_len);
        break;
    default: {
        uint8_t col = 0;
        char tmp[12];
        snprintf(tmp, sizeof(tmp), "?%u ", (unsigned)typ);
        line_put_str(line, &col, tmp, max_col);
        line_put_hex(line, &col, body, body_len, max_col);
        break;
    }
    }
    return line[0] != '\0';
}

static uint8_t read_text_line(const uint8_t *chunk, uint16_t got, uint16_t *io,
                              char *line, uint8_t max_col)
{
    uint16_t i = *io;
    uint8_t col = 0;

    line[0] = '\0';
    while (i < got && col + 1u < max_col) {
        uint8_t b = chunk[i];
        if (b == '\n' || b == '\r') {
            break;
        }
        char c = (char)b;
        if (b < 0x20u && b != '\t') {
            c = '.';
        } else if (b == 0x7Fu) {
            c = '.';
        }
        line[col++] = c;
        i++;
    }
    line[col] = '\0';
    if (i < got && chunk[i] == '\r') {
        i++;
    }
    if (i < got && chunk[i] == '\n') {
        i++;
    }
    *io = i;
    return col;
}

static void align_chunk_start(const uint8_t *chunk, uint16_t got, uint16_t *io)
{
    uint16_t i = *io;

    while (i < got) {
        if (chunk[i] == UI_LOG_BIN_MAGIC || chunk[i] == '#') {
            break;
        }
        if (chunk[i] == '\n' || chunk[i] == '\r') {
            i++;
            break;
        }
        i++;
    }
    *io = i;
}

bool ui_log_bin_probe(const char *name_8_3)
{
    uint8_t buf[256];
    uint16_t got = 0;

    if (!name_8_3) {
        return false;
    }
    if (!storage_log_read_at(name_8_3, 0, buf, (uint16_t)sizeof(buf), &got)) {
        return false;
    }
    for (uint16_t i = 0; i + 10u <= got; i++) {
        if (memcmp(buf + i, "# FMT bin1", 10u) == 0) {
            return true;
        }
    }
    return false;
}

uint8_t ui_log_bin_fill_lines(const uint8_t *chunk, uint16_t got,
                              uint32_t start, uint32_t file_size,
                              char lines[][UI_LOG_BIN_COLS], uint8_t max_lines,
                              uint32_t *out_off, uint32_t *out_next,
                              uint8_t *at_end)
{
    uint16_t i = 0;
    uint8_t n = 0;

    if (!chunk || !lines || !out_off || !out_next || !at_end || max_lines == 0u) {
        if (at_end) {
            *at_end = 1;
        }
        return 0;
    }

    *at_end = 0;
    *out_off = start;
    *out_next = start;

    if (start > 0u) {
        align_chunk_start(chunk, got, &i);
        *out_off = start + i;
    }

    while (n < max_lines && i < got) {
        while (i < got && (chunk[i] == '\r' || chunk[i] == '\n')) {
            i++;
        }
        if (i >= got) {
            break;
        }

        if (chunk[i] == UI_LOG_BIN_MAGIC) {
            uint16_t total = 0;
            if (!bin_record_total(chunk, got, i, &total)) {
                break;
            }
            if (bin_decode_record(chunk, got, i, lines[n], UI_LOG_BIN_COLS)) {
                n++;
            }
            i += total;
        } else {
            if (read_text_line(chunk, got, &i, lines[n], UI_LOG_BIN_COLS) > 0u) {
                n++;
            } else if (i < got) {
                i++;
            }
        }
    }

    *out_next = start + i;
    if (*out_next >= file_size) {
        *at_end = 1;
    } else if (n < max_lines && i >= got) {
        *at_end = 0;
    } else if (n >= max_lines) {
        *at_end = 0;
    } else {
        *at_end = 1;
    }
    return n;
}
