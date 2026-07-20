/**
 * @file ui_session.c
 */
#include "ui_session.h"
#include "storage_msc.h"
#include "capture_policy.h"
#include "main.h"
#include <stdio.h>
#include <string.h>

#define BIN_MAGIC  0xA5u

static uint32_t s_ui_log_last_ms;

static void flog_begin_session(const char *proto, const char *params)
{
    char hdr[160];
    if (params && params[0]) {
        snprintf(hdr, sizeof(hdr), "# SESSION %s %s\r\n", proto, params);
    } else {
        snprintf(hdr, sizeof(hdr), "# SESSION %s\r\n", proto);
    }
    (void)storage_log_write(hdr, (uint16_t)strlen(hdr));
    cap_note_file_bytes((uint16_t)strlen(hdr));
    {
        static const char fmt[] = "# FMT bin1\r\n";
        (void)storage_log_write(fmt, (uint16_t)(sizeof(fmt) - 1u));
        cap_note_file_bytes((uint16_t)(sizeof(fmt) - 1u));
    }
}

bool ui_session_begin(const char *name_8_3, const char *proto, const char *params)
{
    if (!name_8_3 || !proto) {
        return false;
    }
    if (storage_log_is_open()) {
        (void)storage_log_end();
    }
    if (!storage_log_begin(name_8_3)) {
        return false;
    }
    cap_session_begin();
    s_ui_log_last_ms = 0;
    flog_begin_session(proto, params);
    return true;
}

static void write_log_line(const char *body)
{
    if (!body || !body[0]) {
        return;
    }
    (void)storage_log_write(body, (uint16_t)strlen(body));
    cap_note_file_bytes((uint16_t)strlen(body));
}

void ui_session_flog_line(const char *body)
{
    (void)ui_session_flog_line_ex(body, true);
}

bool ui_session_flog_line_ex(const char *body, bool match)
{
    if (!cap_should_log(match)) {
        return false;
    }
    write_log_line(body);
    return true;
}

bool ui_session_flog_bin(uint8_t type, const uint8_t *meta, uint8_t meta_len,
                         const uint8_t *data, uint16_t data_len, bool match)
{
    uint8_t buf[8 + 64 + 384];
    uint16_t payload;
    uint16_t n = 0;

    if (!cap_should_log(match)) {
        return false;
    }
    if (meta_len > 64u) {
        meta_len = 64u;
    }
    if (data_len > 384u) {
        data_len = 384u;
    }
    payload = (uint16_t)(meta_len + data_len);
    if (payload == 0 || (uint16_t)(4u + payload) > sizeof(buf)) {
        return false;
    }

    buf[n++] = BIN_MAGIC;
    buf[n++] = type;
    buf[n++] = meta_len;
    buf[n++] = (uint8_t)(payload & 0xFFu);
    buf[n++] = (uint8_t)((payload >> 8) & 0xFFu);
    if (meta_len && meta) {
        memcpy(&buf[n], meta, meta_len);
        n = (uint16_t)(n + meta_len);
    }
    if (data_len && data) {
        memcpy(&buf[n], data, data_len);
        n = (uint16_t)(n + data_len);
    }
    (void)storage_log_write(buf, n);
    cap_note_file_bytes(n);
    return true;
}

void ui_session_mark(const char *note)
{
    char body[96];
    snprintf(body, sizeof(body), "# MARK %s\r\n", note && note[0] ? note : "user");
    write_log_line(body);
}

void ui_session_format_stats(char *dst, uint16_t dst_sz)
{
    const cap_stats_t *s = cap_stats();
    uint32_t sec = (HAL_GetTick() - s->t0_ms) / 1000u;
    snprintf(dst, dst_sz, "%lus f=%lu w=%lu",
             (unsigned long)sec,
             (unsigned long)s->frames_ui,
             (unsigned long)s->frames_file);
}

uint16_t ui_session_hex_bytes(char *dst, uint16_t dst_sz,
                              const uint8_t *data, uint16_t len, uint16_t max_bytes)
{
    static const char hx[] = "0123456789ABCDEF";
    uint16_t n;
    uint16_t i;

    if (!dst || dst_sz == 0) {
        return 0;
    }
    dst[0] = '\0';
    if (!data || len == 0 || dst_sz < 3) {
        return 0;
    }
    n = len;
    if (n > max_bytes) {
        n = max_bytes;
    }
    if ((uint16_t)(n * 2u + 1u) > dst_sz) {
        n = (uint16_t)((dst_sz - 1u) / 2u);
    }
    for (i = 0; i < n; i++) {
        dst[i * 2u]     = hx[data[i] >> 4];
        dst[i * 2u + 1] = hx[data[i] & 0x0Fu];
    }
    dst[n * 2u] = '\0';
    return n;
}

bool ui_session_ui_log_ok(uint32_t period_ms)
{
    uint32_t now = HAL_GetTick();
    if (period_ms == 0) {
        period_ms = 50u;
    }
    if ((now - s_ui_log_last_ms) < period_ms) {
        return false;
    }
    s_ui_log_last_ms = now;
    return true;
}
