/**
 * @file ui_session.c
 */
#include "ui_session.h"
#include "storage_msc.h"
#include "capture_policy.h"
#include "main.h"
#include <stdio.h>
#include <string.h>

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
}

bool ui_session_begin(const char *name_8_3, const char *proto, const char *params)
{
    if (!name_8_3 || !proto) {
        return false;
    }
    /* Хвост прошлой сессии / clear без release блокировал бы open */
    if (storage_log_is_open()) {
        (void)storage_log_end();
    }
    if (!storage_log_begin(name_8_3)) {
        return false;
    }
    cap_session_begin();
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

void ui_session_mark(const char *note)
{
    char body[96];
    snprintf(body, sizeof(body), "# MARK %s\r\n", note && note[0] ? note : "user");
    /* маркеры всегда пишем в RUN/OFF */
    if (cap_trig_state() == CAP_TRIG_ARMED) {
        return;
    }
    write_log_line(body);
}

void ui_session_format_stats(char *dst, uint16_t dst_sz)
{
    const cap_stats_t *s = cap_stats();
    uint32_t sec = (HAL_GetTick() - s->t0_ms) / 1000u;
    const char *tr = cap_trig_state_label();
    if (tr && tr[0]) {
        snprintf(dst, dst_sz, "%lus f=%lu w=%lu %s",
                 (unsigned long)sec,
                 (unsigned long)s->frames_ui,
                 (unsigned long)s->frames_file,
                 tr);
    } else {
        snprintf(dst, dst_sz, "%lus f=%lu w=%lu dropQ=%lu",
                 (unsigned long)sec,
                 (unsigned long)s->frames_ui,
                 (unsigned long)s->frames_file,
                 (unsigned long)s->filtered);
    }
}

uint16_t ui_session_hex_bytes(char *dst, uint16_t dst_sz,
                              const uint8_t *data, uint16_t len, uint16_t max_bytes)
{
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
        snprintf(&dst[i * 2u], 3, "%02X", data[i]);
    }
    return n;
}
