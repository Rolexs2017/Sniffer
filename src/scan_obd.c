/**
 * @file scan_obd.c
 * @brief Активный OBD Mode 01/03/07/0A/09/04 через ISO-TP.
 */
#include "scan_obd.h"
#include "sniff_can.h"
#include "obd_decode.h"
#include "obd_can.h"
#include "main.h"
#include <stdio.h>
#include <string.h>

#define OBD_TIMEOUT_MS 150u
#define PID_Q_MAX      48u
#define STEP_Q_MAX     24u

typedef enum {
    STEP_MODE01_SUP = 0,
    STEP_MODE01_VAL,
    STEP_MODE_DTC,   /* 03/07/0A */
    STEP_MODE09_SUP,
    STEP_MODE09_INF,
    STEP_MODE04
} step_kind_t;

typedef struct {
    step_kind_t kind;
    uint8_t     mode; /* 0x01, 0x03, … */
    uint8_t     pid;  /* PID / InfoType */
} step_t;

static scan_obd_state_t s_state = SCAN_OBD_IDLE;
static scan_obd_line_fn s_line_fn;
static uint8_t s_mode_mask;
static uint32_t s_bitrate;

static obd_isotp_t s_isotp;
static uint8_t s_waiting;
static uint32_t s_deadline;
static uint8_t s_expect_mode;
static uint8_t s_expect_pid;
static uint8_t s_expect_has_pid;
static uint8_t s_step_ok;
static uint8_t s_cur_mode_byte; /* for markers */
static uint8_t s_got_any_rsp;

static step_t s_steps[STEP_Q_MAX];
static uint8_t s_step_n;
static uint8_t s_step_i;

static uint8_t s_pid_q[PID_Q_MAX];
static uint8_t s_pid_n;
static uint8_t s_pid_i;
static uint8_t s_doing_vals; /* after support chain for mode01 */

static uint8_t s_modes_order[6];
static uint8_t s_modes_n;
static uint8_t s_modes_i;
static uint8_t s_in_mode;
static uint8_t s_progress_base;
static uint8_t s_progress_span;

static char s_status[40];

static void emit_line(const char *line)
{
    if (s_line_fn && line) {
        s_line_fn(line);
    }
}

static void set_status(const char *s)
{
    snprintf(s_status, sizeof(s_status), "%s", s ? s : "");
}

static bool is_obd_rsp(uint32_t id)
{
    return obd_can_is_rsp(id);
}

static bool is_support_pid(uint8_t pid)
{
    return (pid & 0x1Fu) == 0u;
}

static void enqueue_step(step_kind_t kind, uint8_t mode, uint8_t pid)
{
    if (s_step_n >= STEP_Q_MAX) {
        return;
    }
    s_steps[s_step_n].kind = kind;
    s_steps[s_step_n].mode = mode;
    s_steps[s_step_n].pid = pid;
    s_step_n++;
}

static void pid_q_push(uint8_t pid)
{
    if (s_pid_n >= PID_Q_MAX) {
        return;
    }
    for (uint8_t i = 0; i < s_pid_n; i++) {
        if (s_pid_q[i] == pid) {
            return;
        }
    }
    s_pid_q[s_pid_n++] = pid;
}

static void parse_support_bitmap(uint8_t base_pid, const uint8_t *data, uint8_t n)
{
    if (!data || n < 4u) {
        return;
    }
    for (uint8_t i = 0; i < 32u; i++) {
        uint8_t byte = data[i / 8u];
        uint8_t bit = (uint8_t)(7u - (i % 8u));
        if ((byte & (uint8_t)(1u << bit)) == 0) {
            continue;
        }
        uint8_t pid = (uint8_t)(base_pid + 1u + i);
        if (is_support_pid(pid)) {
            /* следующий блок поддержки */
            enqueue_step(STEP_MODE01_SUP, 0x01, pid);
        } else {
            pid_q_push(pid);
        }
    }
}

static void parse_mode09_support(const uint8_t *data, uint8_t n)
{
    if (!data || n < 4u) {
        return;
    }
    /* InfoTypes 01..20 in first 4 bytes (same bitmap layout as Mode01) */
    for (uint8_t i = 0; i < 32u; i++) {
        uint8_t byte = data[i / 8u];
        uint8_t bit = (uint8_t)(7u - (i % 8u));
        if ((byte & (uint8_t)(1u << bit)) == 0) {
            continue;
        }
        uint8_t it = (uint8_t)(1u + i);
        if (it == 0x02u || it == 0x04u || it == 0x06u) {
            enqueue_step(STEP_MODE09_INF, 0x09, it);
        }
    }
}

static void format_dtc(uint8_t a, uint8_t b, char *dst, size_t dst_sz)
{
    static const char sys[4] = { 'P', 'C', 'B', 'U' };
    char t = sys[(a >> 6) & 3u];
    uint8_t d1 = (uint8_t)((a >> 4) & 3u);
    uint8_t d2 = (uint8_t)(a & 0x0Fu);
    uint8_t d3 = (uint8_t)((b >> 4) & 0x0Fu);
    uint8_t d4 = (uint8_t)(b & 0x0Fu);
    snprintf(dst, dst_sz, "%c%u%X%X%X", t, (unsigned)d1, d2, d3, d4);
}

static void log_dtcs(uint8_t mode, const uint8_t *pdu, uint16_t len)
{
    /* response: 4X [count?] DTC pairs…  — classic: 43 NN aabb ccdd… or just pairs */
    if (len < 2u) {
        emit_line("RX DTC (empty)");
        return;
    }
    uint16_t off = 1;
    /* optional count byte */
    if (len >= 3u && pdu[1] <= 0x20u && (uint16_t)(2u + (uint16_t)pdu[1] * 2u) <= len) {
        off = 2;
    }
    uint8_t found = 0;
    while ((uint16_t)(off + 1u) < len) {
        uint8_t a = pdu[off];
        uint8_t b = pdu[off + 1u];
        off = (uint16_t)(off + 2u);
        if (a == 0 && b == 0) {
            continue;
        }
        char code[8];
        char line[48];
        format_dtc(a, b, code, sizeof(code));
        snprintf(line, sizeof(line), "RX DTC mode=%02X %s", mode, code);
        emit_line(line);
        found++;
    }
    if (!found) {
        char line[40];
        snprintf(line, sizeof(line), "RX DTC mode=%02X none", mode);
        emit_line(line);
    }
}

static void log_mode09(uint8_t inf, const uint8_t *pdu, uint16_t len)
{
    /* 49 <inf> [count] data… */
    if (len < 3u) {
        return;
    }
    uint16_t off = 2;
    if (inf == 0x02u || inf == 0x04u) {
        /* VIN / CALID: often count then ASCII */
        if (off < len && pdu[off] <= 0x10u) {
            off++;
        }
        char text[24];
        uint8_t n = 0;
        while (off < len && n < (uint8_t)(sizeof(text) - 1u)) {
            char c = (char)pdu[off++];
            if (c < 0x20 || c > 0x7E) {
                break;
            }
            text[n++] = c;
        }
        text[n] = 0;
        char line[48];
        if (inf == 0x02u) {
            snprintf(line, sizeof(line), "RX VIN=%s", text[0] ? text : "?");
        } else {
            snprintf(line, sizeof(line), "RX CALID=%s", text[0] ? text : "?");
        }
        emit_line(line);
        return;
    }
    if (inf == 0x06u) {
        char hex[20];
        uint8_t hx = 0;
        if (off < len && pdu[off] <= 0x10u) {
            off++;
        }
        while (off < len && hx < 8u) {
            snprintf(&hex[hx * 2u], 3, "%02X", pdu[off++]);
            hx++;
        }
        char line[40];
        snprintf(line, sizeof(line), "RX CVN=%s", hex[0] ? hex : "?");
        emit_line(line);
    }
}

static bool send_isotp_sf(uint8_t mode, uint8_t has_pid, uint8_t pid)
{
    uint8_t frame[8];
    uint8_t plen = has_pid ? 2u : 1u;
    memset(frame, 0x00, sizeof(frame));
    frame[0] = plen; /* SF PCI */
    frame[1] = mode;
    if (has_pid) {
        frame[2] = pid;
    }
    {
        char line[56];
        if (has_pid) {
            snprintf(line, sizeof(line),
                     "TX (id-0x7DF, svc-%02X, pid-%02X)", mode, pid);
        } else {
            snprintf(line, sizeof(line), "TX (id-0x7DF, svc-%02X)", mode);
        }
        emit_line(line);
    }
    return sniff_can_send(OBD_CAN_REQ_ID, false, 8, frame);
}

static void send_fc(uint32_t rsp_id)
{
    uint32_t tx_id = obd_can_fc_tx_id(rsp_id);
    uint8_t fc[8] = { 0x30, 0x00, 0x00, 0, 0, 0, 0, 0 };
    (void)sniff_can_send(tx_id, false, 8, fc);
}

static void on_can_frame(uint32_t id, bool ext, bool rtr, uint8_t dlc, const uint8_t *data)
{
    obd_pdu_t pdu;

    if (!s_waiting || ext || rtr || !data || !is_obd_rsp(id)) {
        return;
    }

    /* First Frame → Flow Control */
    if (dlc >= 2u && ((data[0] >> 4) == 0x1u)) {
        send_fc(id);
    }

    if (!obd_isotp_feed(&s_isotp, id, data, dlc, &pdu)) {
        return;
    }

    s_got_any_rsp = 1;
    s_waiting = 0;
    s_step_ok = 1;

    if (pdu.is_neg) {
        char line[64];
        snprintf(line, sizeof(line),
                 "RX (id-0x%lX, NRC-%02X, req_svc-%02X)",
                 (unsigned long)id, pdu.nrc, pdu.pid);
        emit_line(line);
        return;
    }

    /* Mode 01 positive: 0x41 */
    if (pdu.svc == 0x41u && pdu.has_pid) {
        if (is_support_pid(pdu.pid)) {
            parse_support_bitmap(pdu.pid, pdu.data, pdu.data_n);
            char line[56];
            snprintf(line, sizeof(line),
                     "RX (id-0x%lX, SUP PID %02X)", (unsigned long)id, pdu.pid);
            emit_line(line);
        } else {
            char summary[36];
            char line[80];
            summary[0] = 0;
            if (!obd_pid_format(pdu.pid, pdu.data, pdu.data_n, summary, sizeof(summary))) {
                const char *pn = obd_pid_name(pdu.pid);
                snprintf(summary, sizeof(summary), "%s", pn ? pn : "PID");
            }
            snprintf(line, sizeof(line),
                     "RX (id-0x%lX, PID %02X %s)",
                     (unsigned long)id, pdu.pid, summary);
            emit_line(line);
            snprintf(s_status, sizeof(s_status), "PID %02X %s", pdu.pid, summary);
        }
        return;
    }

    if (pdu.svc == 0x43u || pdu.svc == 0x47u || pdu.svc == 0x4Au) {
        uint8_t mode = (uint8_t)(pdu.svc & 0x3Fu);
        log_dtcs(mode, pdu.pdu, pdu.pdu_len);
        set_status("DTC ok");
        return;
    }

    if (pdu.svc == 0x49u && pdu.has_pid) {
        if (pdu.pid == 0x00u) {
            parse_mode09_support(pdu.data, pdu.data_n);
            emit_line("RX Mode09 supported");
        } else {
            log_mode09(pdu.pid, pdu.pdu, pdu.pdu_len);
        }
        return;
    }

    if (pdu.svc == 0x44u) {
        emit_line("RX (id-0x7E8, CLEAR DTC ok)");
        set_status("DTC cleared");
        return;
    }

    {
        char line[72];
        char summary[36];
        if (obd_uds_format(&pdu, summary, sizeof(summary))) {
            snprintf(line, sizeof(line), "RX (id-0x%lX, %s)",
                     (unsigned long)id, summary);
        } else {
            snprintf(line, sizeof(line), "RX (id-0x%lX, svc-%02X)",
                     (unsigned long)id, pdu.svc);
        }
        emit_line(line);
    }
}

static void begin_mode(uint8_t mode)
{
    char mark[40];
    s_cur_mode_byte = mode;
    s_step_n = 0;
    s_step_i = 0;
    s_pid_n = 0;
    s_pid_i = 0;
    s_doing_vals = 0;
    s_in_mode = 1;
    if (mode == 0x04u) {
        snprintf(mark, sizeof(mark), "# SCAN OBD mode=04 CLEAR");
    } else {
        snprintf(mark, sizeof(mark), "# SCAN OBD mode=%02X", mode);
    }
    emit_line(mark);

    if (mode == 0x01u) {
        enqueue_step(STEP_MODE01_SUP, 0x01, 0x00);
        set_status("Mode01 support");
    } else if (mode == 0x03u || mode == 0x07u || mode == 0x0Au) {
        enqueue_step(STEP_MODE_DTC, mode, 0);
        set_status(mode == 0x03u ? "Mode03 DTC" :
                   (mode == 0x07u ? "Mode07 DTC" : "Mode0A DTC"));
    } else if (mode == 0x09u) {
        enqueue_step(STEP_MODE09_SUP, 0x09, 0x00);
        set_status("Mode09 info");
    } else if (mode == 0x04u) {
        enqueue_step(STEP_MODE04, 0x04, 0);
        set_status("Mode04 clear");
    }
}

static void finish_scan(scan_obd_state_t st)
{
    s_waiting = 0;
    sniff_can_set_frame_hook(NULL);
    (void)sniff_can_set_opmode(SNIFF_CAN_MODE_LISTEN);
    if (st == SCAN_OBD_DONE) {
        emit_line("# SCAN OBD done");
        set_status(s_got_any_rsp ? "готово" : "нет ответа");
    } else if (st == SCAN_OBD_STOPPED) {
        emit_line("# SCAN OBD stop");
        set_status("стоп");
    } else if (st == SCAN_OBD_ERROR) {
        emit_line("# SCAN OBD error");
        set_status("ошибка");
    }
    s_state = st;
    s_in_mode = 0;
}

static bool start_step(const step_t *st)
{
    uint8_t has_pid = 1;
    uint8_t mode = st->mode;
    uint8_t pid = st->pid;

    if (st->kind == STEP_MODE_DTC || st->kind == STEP_MODE04) {
        has_pid = 0;
        pid = 0;
    }

    obd_isotp_reset(&s_isotp);
    if (!send_isotp_sf(mode, has_pid, pid)) {
        return false;
    }
    s_expect_mode = mode;
    s_expect_pid = pid;
    s_expect_has_pid = has_pid;
    s_step_ok = 0;
    s_waiting = 1;
    s_deadline = HAL_GetTick() + OBD_TIMEOUT_MS;
    {
        char t[36];
        if (has_pid) {
            snprintf(t, sizeof(t), "M%02X PID %02X", mode, pid);
        } else {
            snprintf(t, sizeof(t), "M%02X", mode);
        }
        set_status(t);
    }
    return true;
}

static void advance_after_response(void)
{
    /* After support steps, queue may have grown — continue steps first */
    if (s_step_i < s_step_n) {
        return;
    }
    /* Mode01: after support chain, poll value PIDs */
    if (s_cur_mode_byte == 0x01u && !s_doing_vals && s_pid_n > 0) {
        s_doing_vals = 1;
        s_step_n = 0;
        s_step_i = 0;
        for (uint8_t i = 0; i < s_pid_n && s_step_n < STEP_Q_MAX; i++) {
            enqueue_step(STEP_MODE01_VAL, 0x01, s_pid_q[i]);
        }
        return;
    }
    /* Mode done → next mode */
    s_in_mode = 0;
    s_modes_i++;
}

static void build_mode_list(uint8_t mask)
{
    static const uint8_t order[] = { 0x01, 0x03, 0x07, 0x0A, 0x09, 0x04 };
    static const uint8_t bits[] = {
        SCAN_OBD_MODE_01, SCAN_OBD_MODE_03, SCAN_OBD_MODE_07,
        SCAN_OBD_MODE_0A, SCAN_OBD_MODE_09, SCAN_OBD_MODE_04
    };
    s_modes_n = 0;
    for (uint8_t i = 0; i < 6u; i++) {
        if (mask & bits[i]) {
            s_modes_order[s_modes_n++] = order[i];
        }
    }
}

void scan_obd_set_line_fn(scan_obd_line_fn fn)
{
    s_line_fn = fn;
}

bool scan_obd_begin(uint8_t mode_mask, uint32_t bitrate_hz)
{
    if (mode_mask == 0) {
        set_status("нет Mode");
        s_state = SCAN_OBD_ERROR;
        return false;
    }
    if (s_state == SCAN_OBD_RUNNING) {
        scan_obd_stop();
    }

    s_mode_mask = mode_mask;
    s_bitrate = bitrate_hz ? bitrate_hz : 500000u;
    s_got_any_rsp = 0;
    s_waiting = 0;
    s_modes_i = 0;
    s_in_mode = 0;
    s_progress_base = 0;
    build_mode_list(mode_mask);
    if (s_modes_n == 0) {
        s_state = SCAN_OBD_ERROR;
        return false;
    }
    s_progress_span = (uint8_t)(100u / s_modes_n);

    if (!sniff_can_init(s_bitrate)) {
        set_status("нет MCP2515");
        s_state = SCAN_OBD_ERROR;
        return false;
    }
    if (!sniff_can_set_opmode(SNIFF_CAN_MODE_NORMAL)) {
        set_status("CAN normal fail");
        s_state = SCAN_OBD_ERROR;
        return false;
    }

    sniff_can_set_frame_hook(on_can_frame);
    s_state = SCAN_OBD_RUNNING;
    set_status("скан…");
    begin_mode(s_modes_order[0]);
    if (s_step_n > 0) {
        if (!start_step(&s_steps[0])) {
            finish_scan(SCAN_OBD_ERROR);
            return false;
        }
        s_step_i = 1;
    }
    return true;
}

void scan_obd_stop(void)
{
    if (s_state != SCAN_OBD_RUNNING) {
        sniff_can_set_frame_hook(NULL);
        (void)sniff_can_set_opmode(SNIFF_CAN_MODE_LISTEN);
        if (s_state == SCAN_OBD_IDLE) {
            return;
        }
        s_state = SCAN_OBD_STOPPED;
        return;
    }
    finish_scan(SCAN_OBD_STOPPED);
}

scan_obd_state_t scan_obd_state(void)
{
    return s_state;
}

uint8_t scan_obd_progress_pct(void)
{
    if (s_state == SCAN_OBD_DONE) {
        return 100;
    }
    if (s_state != SCAN_OBD_RUNNING || s_modes_n == 0) {
        return 0;
    }
    {
        uint8_t pct = (uint8_t)((s_modes_i * 100u) / s_modes_n);
        if (s_in_mode && s_step_n > 0) {
            uint8_t sub = (uint8_t)((s_step_i * s_progress_span) / (s_step_n + 1u));
            pct = (uint8_t)(pct + sub);
        }
        if (pct > 99u) {
            pct = 99u;
        }
        return pct;
    }
}

void scan_obd_status_text(char *dst, size_t dst_sz)
{
    if (!dst || dst_sz == 0) {
        return;
    }
    snprintf(dst, dst_sz, "%s", s_status);
}

void scan_obd_live_text(char *dst, size_t dst_sz)
{
    if (!dst || dst_sz == 0) {
        return;
    }
    if (s_state != SCAN_OBD_RUNNING) {
        snprintf(dst, dst_sz, "ECU --  -");
        return;
    }
    if (s_expect_has_pid) {
        snprintf(dst, dst_sz, "M%02X PID%02X  %s",
                 (unsigned)s_expect_mode, (unsigned)s_expect_pid,
                 s_step_ok ? "OK" : "-");
    } else {
        snprintf(dst, dst_sz, "M%02X  %s",
                 (unsigned)s_expect_mode,
                 s_step_ok ? "OK" : "-");
    }
}

void scan_obd_poll(void)
{
    if (s_state != SCAN_OBD_RUNNING) {
        return;
    }

    if (s_waiting) {
        if ((int32_t)(HAL_GetTick() - s_deadline) >= 0) {
            char line[48];
            snprintf(line, sizeof(line), "RX timeout mode=%02X", s_expect_mode);
            emit_line(line);
            s_waiting = 0;
            s_step_ok = 0;
            /* продолжаем — ECU мог не ответить на PID */
        } else {
            return;
        }
    }

    /* следующий шаг текущего mode */
    if (s_in_mode) {
        if (s_step_i < s_step_n) {
            if (!start_step(&s_steps[s_step_i])) {
                finish_scan(SCAN_OBD_ERROR);
                return;
            }
            s_step_i++;
            return;
        }
        advance_after_response();
        if (s_in_mode && s_step_i < s_step_n) {
            if (!start_step(&s_steps[s_step_i])) {
                finish_scan(SCAN_OBD_ERROR);
                return;
            }
            s_step_i++;
            return;
        }
    }

    if (s_modes_i >= s_modes_n) {
        finish_scan(SCAN_OBD_DONE);
        return;
    }

    begin_mode(s_modes_order[s_modes_i]);
    if (s_step_n == 0) {
        s_modes_i++;
        return;
    }
    if (!start_step(&s_steps[0])) {
        finish_scan(SCAN_OBD_ERROR);
        return;
    }
    s_step_i = 1;
}
