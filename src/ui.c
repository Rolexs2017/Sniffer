/**
 * @file ui.c
 * @brief Главный экран + Сниффер (CAN/OBD/UART/Modbus/I2C) / Сканер / USB.
 */
#include "ui.h"
#include "ili9341.h"
#include "xpt2046.h"
#include "sniffer_config.h"
#include "sniff_app.h"
#include "sniff_rs485.h"
#include "sniff_usart.h"
#include "sniff_i2c.h"
#include "sniff_can.h"
#include "scan_i2c.h"
#include "scan_modbus.h"
#include "mb_rtu.h"
#include "frame_proto.h"
#include "usb_msc.h"
#include "storage_msc.h"
#include "sniff_queue.h"
#include "auto_baud.h"
#include "obd_decode.h"
#include "ui_settings.h"
#include "w25q128.h"
#include "main.h"
#include <stdio.h>
#include <string.h>

typedef enum {
    UI_HOME = 0,
    UI_SNIFF_MENU,
    UI_SNIFF_MB,
    UI_SNIFF_UART,
    UI_SNIFF_I2C,
    UI_SNIFF_CAN,
    UI_SNIFF_OBD,
    UI_SCAN_MENU,
    UI_SCAN_I2C,
    UI_SCAN_MB,
    UI_USB,
    UI_SETTINGS,
    UI_CAL,
    UI_LOG_LIST,
    UI_LOG_VIEW
} ui_screen_t;

typedef enum {
    SNIFF_IF_CAN = 0,
    SNIFF_IF_UART,
    SNIFF_IF_MB,
    SNIFF_IF_I2C,
    SNIFF_IF_OBD
} sniff_iface_t;

typedef struct {
    uint16_t x, y, w, h;
    const char *label;
} btn_t;

static const btn_t s_home_sniff = { 10,  40, 300, 32, "Сниффер" };
static const btn_t s_home_scan  = { 10,  76, 300, 32, "Сканер" };
static const btn_t s_home_usb   = { 10, 112, 300, 32, "USB-накопитель" };
static const btn_t s_home_logs  = { 10, 148, 300, 32, "Логи" };
static const btn_t s_home_set   = { 10, 184, 300, 32, "Настройки" };

static const btn_t s_set_bl_m   = { 10,  48, 70, 40, "-" };
static const btn_t s_set_bl_p   = { 240, 48, 70, 40, "+" };
static const btn_t s_set_cal    = { 10, 100, 300, 40, "Калибровка тача" };
static const btn_t s_set_reset  = { 10, 148, 145, 36, "Сброс тача" };
static const btn_t s_set_back   = { 165, 148, 145, 36, "Назад" };

static const btn_t s_sniff_can  = { 10,  40, 145, 36, "CAN" };
static const btn_t s_sniff_uart = { 165, 40, 145, 36, "UART" };
static const btn_t s_sniff_mb   = { 10,  80, 145, 36, "Modbus" };
static const btn_t s_sniff_i2c  = { 165, 80, 145, 36, "I2C" };
static const btn_t s_sniff_obd  = { 10, 120, 300, 36, "OBD/UDS" };
static const btn_t s_sniff_back = { 10, 160, 300, 36, "Назад" };

/* Сниффер Modbus / UART / I2C / CAN / OBD — idle */
static const btn_t s_smb_baud = { 10,  40, 145, 32, NULL };
static const btn_t s_smb_fmt  = { 165, 40, 145, 32, NULL };
static const btn_t s_smb_run  = { 10,  80, 145, 36, NULL };
static const btn_t s_smb_back = { 165, 80, 145, 36, "Назад" };

/* Режим прослушивания: Стоп | Пауза | Очист */
static const btn_t s_run_stop  = { 10,  40, 96, 32, "Стоп" };
static const btn_t s_run_pause = { 112, 40, 96, 32, NULL };
static const btn_t s_run_clear = { 214, 40, 96, 32, "Очист" };

#define SNIFF_LOG_IDLE_Y0     140u
#define SNIFF_LOG_IDLE_LINES  3u
#define SNIFF_LOG_RUN_Y0      76u
#define SNIFF_LOG_RUN_LINES   6u
#define SNIFF_LOG_LINE_H      18u
#define SNIFF_LOG_SCALE       2u

static const btn_t s_menu_i2c = { 10,  48, 300, 44, "I2C" };
static const btn_t s_menu_mb  = { 10, 100, 300, 44, "Modbus RTU" };
static const btn_t s_menu_back = { 10, 152, 300, 36, "Назад" };

static const btn_t s_i2c_scan = { 10,  48, 300, 40, "Сканировать" };
static const btn_t s_i2c_back = { 10,  96, 300, 36, "Назад" };

static const btn_t s_mb_baud = { 10,  44, 300, 36, NULL }; /* label dynamic */
static const btn_t s_mb_fmt  = { 10,  88, 300, 36, NULL };
static const btn_t s_mb_scan = { 10, 132, 145, 36, "Скан" };
static const btn_t s_mb_back = { 165, 132, 145, 36, "Назад" };

static const btn_t s_btn_usb_clr  = { 10,  138, 300, 32, "Очистить логи" };
static const btn_t s_btn_usb_fmt  = { 10,  174, 145, 32, "Формат" };
static const btn_t s_btn_usb_back = { 165, 174, 145, 32, "Назад" };
static const btn_t s_btn_yes = { 10,  130, 145, 40, "Да" };
static const btn_t s_btn_no  = { 165, 130, 145, 40, "Нет" };

static const btn_t s_log_back = { 10, 200, 300, 32, "Назад" };
static const btn_t s_log_up   = { 10,  200, 72, 32, "▲" };
static const btn_t s_log_dn   = { 86,  200, 72, 32, "▼" };
static const btn_t s_log_end  = { 162, 200, 72, 32, "Конец" };
static const btn_t s_log_vbk  = { 238, 200, 72, 32, "Назад" };

#define LOG_VIEW_LINES  10
#define LOG_VIEW_COLS   40
#define LOG_VIEW_CHUNK  768u

static const char *const s_log_names[] = {
    "MBLOG.TXT", "UARTLOG.TXT", "I2CLOG.TXT", "CANLOG.TXT", "OBDLOG.TXT"
};
#define LOG_FILE_COUNT  (sizeof(s_log_names) / sizeof(s_log_names[0]))

static const btn_t s_log_items[LOG_FILE_COUNT] = {
    { 10,  40, 300, 28, NULL },
    { 10,  72, 300, 28, NULL },
    { 10, 104, 300, 28, NULL },
    { 10, 136, 300, 28, NULL },
    { 10, 168, 300, 28, NULL },
};

static const uint32_t s_mb_bauds[] = { 9600u, 19200u, 38400u, 57600u, 115200u };
#define MB_BAUD_COUNT  (sizeof(s_mb_bauds) / sizeof(s_mb_bauds[0]))
/* idx == MB_BAUD_COUNT → AUTO */
#define MB_BAUD_AUTO_IDX  ((uint8_t)MB_BAUD_COUNT)

static const uint32_t s_can_rates[] = { 1000000u, 500000u, 250000u, 125000u, 100000u };
#define CAN_RATE_COUNT (sizeof(s_can_rates) / sizeof(s_can_rates[0]))

static ui_screen_t s_screen;
static uint8_t s_home_sel; /* KEY highlight 0..4 */
static uint8_t s_scan_sel; /* KEY: 0=I2C 1=MB на меню сканера */
static uint8_t s_sniff_sel; /* KEY: 0..4 CAN/UART/Modbus/I2C/OBD */
static uint8_t s_usb_confirm; /* 0=нет 1=формат 2=очистка логов */
static uint8_t s_log_list_sel;
static uint8_t s_log_file_idx;
static char s_log_view_name[13];
static uint32_t s_log_view_size;
static uint32_t s_log_view_off;
static uint32_t s_log_view_next;
static uint8_t s_log_view_n;
static uint8_t s_log_at_end;
static char s_log_view_lines[LOG_VIEW_LINES][LOG_VIEW_COLS];
static char s_log_item_lbl[LOG_FILE_COUNT][28];
static uint8_t s_bl_idx; /* 0..4 → 20/40/60/80/100 */
static uint8_t s_cal_step; /* 0=TL 1=BR */
static uint16_t s_cal_rx0, s_cal_ry0;
static char s_bl_lbl[24];

static const uint8_t s_bl_levels[] = { 20u, 40u, 60u, 80u, 100u };
#define BL_LEVEL_COUNT  (sizeof(s_bl_levels) / sizeof(s_bl_levels[0]))
static uint8_t s_mb_baud_idx;
static uint8_t s_mb_fmt_idx;
static uint8_t s_mb_running;
static uint8_t s_mb_paused;
static uint8_t s_mb_channels_saved;
static uint16_t s_mb_frame_count;
static auto_baud_t s_mb_auto;

static uint8_t s_ua_baud_idx;
static uint8_t s_ua_fmt_idx;
static uint8_t s_ua_running;
static uint8_t s_ua_paused;
static uint8_t s_ua_channels_saved;
static uint16_t s_ua_frame_count;
static auto_baud_t s_ua_auto;
static char s_ua_baud_lbl[28];
static char s_ua_fmt_lbl[20];
static char s_ua_run_lbl[12];

/* Сниффер I2C */
static uint8_t s_i2_filter;   /* 0=все 1=W 2=R */
static uint8_t s_i2_adr_fmt;  /* 0=HEX 1=DEC */
static uint8_t s_i2_running;
static uint8_t s_i2_paused;
static uint8_t s_i2_channels_saved;
static uint16_t s_i2_frame_count;
static char s_i2_filt_lbl[20];
static char s_i2_adr_lbl[16];
static char s_i2_run_lbl[12];

/* Сниффер CAN */
static uint8_t s_can_rate_idx;
static uint8_t s_can_filt; /* 0=все 1=STD 2=EXT */
static uint8_t s_can_running;
static uint8_t s_can_paused;
static uint8_t s_can_channels_saved;
static uint16_t s_can_frame_count;
static char s_can_rate_lbl[24];
static char s_can_filt_lbl[16];
static char s_can_run_lbl[12];

/* Сниффер OBD (CAN) */
static uint8_t s_obd_rate_idx;
static uint8_t s_obd_filt; /* 0=OBD IDs 1=все */
static uint8_t s_obd_running;
static uint8_t s_obd_paused;
static uint8_t s_obd_channels_saved;
static uint16_t s_obd_frame_count;
static char s_obd_rate_lbl[24];
static char s_obd_filt_lbl[16];
static char s_obd_run_lbl[12];
static char s_pause_lbl[20];
static obd_isotp_t s_obd_isotp;

#define SNIFF_LOG_LINES 10
#define SNIFF_LOG_COLS  32
#define MB_LOG_COLS     SNIFF_LOG_COLS
#define UA_LOG_COLS     SNIFF_LOG_COLS
#define I2_LOG_COLS     SNIFF_LOG_COLS
#define CAN_LOG_COLS    SNIFF_LOG_COLS
#define OBD_LOG_COLS    SNIFF_LOG_COLS

typedef struct {
    char lines[SNIFF_LOG_LINES][SNIFF_LOG_COLS];
    uint8_t count;
    uint8_t dirty;
} sniff_ui_log_t;

typedef enum {
    SNIFF_LOG_STYLE_MARK = 0, /* > cyan, < green, ! red */
    SNIFF_LOG_STYLE_CYAN,
    SNIFF_LOG_STYLE_OBD       /* < green, иначе cyan */
} sniff_log_style_t;

static sniff_ui_log_t s_mb_log;
static sniff_ui_log_t s_ua_log;
static sniff_ui_log_t s_i2_log;
static sniff_ui_log_t s_can_log;
static sniff_ui_log_t s_obd_log;
static char s_status[96];
static char s_result[128];
static char s_mb_baud_lbl[28];
static char s_mb_fmt_lbl[20];
static char s_smb_run_lbl[12];
static uint32_t s_last_touch_ms;
static uint32_t s_last_status_ms;
static uint32_t s_last_key_ms;
static uint32_t s_usb_total_cached;
static uint32_t s_usb_free_cached;
static uint8_t  s_usb_space_ok;
static uint8_t  s_usb_mounted_cached;

static void led_blink(uint8_t times)
{
    for (uint8_t i = 0; i < times; i++) {
        SNIFF_LED_ON();
        HAL_Delay(40);
        SNIFF_LED_OFF();
        HAL_Delay(40);
    }
}

static void draw_button(const btn_t *b, uint16_t fill, uint16_t text)
{
    const char *label = b->label ? b->label : "";
    ili9341_fill_rect(b->x, b->y, b->w, b->h, fill);
    ili9341_fill_rect(b->x, b->y, b->w, 2, COLOR_WHITE);
    ili9341_fill_rect(b->x, (uint16_t)(b->y + b->h - 2), b->w, 2, COLOR_WHITE);
    ili9341_fill_rect(b->x, b->y, 2, b->h, COLOR_WHITE);
    ili9341_fill_rect((uint16_t)(b->x + b->w - 2), b->y, 2, b->h, COLOR_WHITE);

    uint16_t tw = ili9341_str_width(label, 2);
    uint16_t tx = (uint16_t)(b->x + (b->w > tw ? (b->w - tw) / 2 : 4));
    uint16_t ty = (uint16_t)(b->y + (b->h / 2) - 8);
    ili9341_draw_str(tx, ty, label, text, fill, 2);
}

static bool hit(const btn_t *b, uint16_t x, uint16_t y)
{
    return x >= b->x && x < (b->x + b->w) && y >= b->y && y < (b->y + b->h);
}

static void draw_header(const char *title)
{
    ili9341_fill_rect(0, 0, TFT_WIDTH, 36, COLOR_NAVY);
    ili9341_draw_str(8, 10, title, COLOR_WHITE, COLOR_NAVY, 2);
}

static void set_status(const char *s)
{
    char next[sizeof(s_status)];
    snprintf(next, sizeof(next), "%s", s ? s : "");
    if (strcmp(s_status, next) == 0) {
        return;
    }
    memcpy(s_status, next, sizeof(s_status));
}

static void draw_result_area(uint16_t y)
{
    ili9341_fill_rect(10, y, 300, 52, COLOR_BLACK);
    ili9341_draw_str(10, y, "Результат:", COLOR_GRAY, COLOR_BLACK, 1);
    ili9341_draw_str(10, (uint16_t)(y + 14), s_result, COLOR_YELLOW, COLOR_BLACK, 2);
}

static void format_addrs(char *dst, size_t dst_sz, const uint8_t *a, uint8_t n, bool hex)
{
    size_t pos = 0;
    if (n == 0) {
        snprintf(dst, dst_sz, "(нет)");
        return;
    }
    for (uint8_t i = 0; i < n && pos + 8 < dst_sz; i++) {
        int w = hex ? snprintf(dst + pos, dst_sz - pos, "%s0x%02X", i ? " " : "", a[i])
                    : snprintf(dst + pos, dst_sz - pos, "%s%u", i ? " " : "", (unsigned)a[i]);
        if (w < 0) {
            break;
        }
        pos += (size_t)w;
    }
}

static void redraw_home(void);
static void redraw_sniff_menu(void);
static void redraw_sniff_mb(void);
static void redraw_sniff_uart(void);
static void redraw_sniff_i2c(void);
static void redraw_sniff_can(void);
static void redraw_sniff_obd(void);
static void redraw_scan_menu(void);
static void redraw_scan_i2c(void);
static void redraw_scan_mb(void);
static void redraw_usb(void);
static void redraw_usb_confirm(void);
static void do_usb_format(void);
static void do_usb_clear_logs(void);
static void redraw_settings(void);
static void redraw_cal(void);
static void redraw_log_list(void);
static void redraw_log_view(void);
static void go_settings(void);
static void go_cal(void);
static void go_log_list(void);
static void go_log_view(uint8_t idx);
static void leave_settings(void);
static void settings_persist(void);
static void mb_sniff_stop(void);
static void ua_sniff_stop(void);
static void i2_sniff_stop(void);
static void can_sniff_stop(void);
static void obd_sniff_stop(void);

static uint8_t baud_index_of(uint32_t baud)
{
    for (uint8_t i = 0; i < MB_BAUD_COUNT; i++) {
        if (s_mb_bauds[i] == baud) {
            return i;
        }
    }
    return (uint8_t)(MB_BAUD_COUNT - 1u); /* 115200 */
}

static bool baud_is_auto(uint8_t idx)
{
    return idx == MB_BAUD_AUTO_IDX;
}

static void format_baud_label(char *dst, size_t n, uint8_t idx, const auto_baud_t *ab)
{
    if (baud_is_auto(idx)) {
        if (ab && auto_baud_locked(ab)) {
            snprintf(dst, n, "A %lu", (unsigned long)auto_baud_rate(ab));
        } else if (ab && ab->rates) {
            snprintf(dst, n, "AUTO %lu", (unsigned long)auto_baud_rate(ab));
        } else {
            snprintf(dst, n, "AUTO");
        }
    } else {
        snprintf(dst, n, "%lu бод", (unsigned long)s_mb_bauds[idx % MB_BAUD_COUNT]);
    }
}

static void sync_mb_settings_from_app(void)
{
    s_mb_baud_idx = baud_index_of(sniff_app_rs485_baud());
    s_mb_fmt_idx = sniff_app_rs485_format();
    if (s_mb_fmt_idx > (uint8_t)SNIFF_UART_8N2) {
        s_mb_fmt_idx = (uint8_t)SNIFF_UART_8N1;
    }
}

static void sync_ua_settings_from_app(void)
{
    s_ua_baud_idx = baud_index_of(sniff_app_usart_baud());
    s_ua_fmt_idx = sniff_app_usart_format();
    if (s_ua_fmt_idx > (uint8_t)SNIFF_UART_8N2) {
        s_ua_fmt_idx = (uint8_t)SNIFF_UART_8N1;
    }
}

static void apply_mb_settings(void)
{
    uint32_t baud = baud_is_auto(s_mb_baud_idx) ? auto_baud_rate(&s_mb_auto)
                                                 : s_mb_bauds[s_mb_baud_idx];
    sniff_app_set_rs485_config(baud, s_mb_fmt_idx);
}

static void apply_ua_settings(void)
{
    uint32_t baud = baud_is_auto(s_ua_baud_idx) ? auto_baud_rate(&s_ua_auto)
                                                 : s_mb_bauds[s_ua_baud_idx];
    sniff_app_set_usart_config(baud, s_ua_fmt_idx);
}

static void update_mb_labels(void)
{
    format_baud_label(s_mb_baud_lbl, sizeof(s_mb_baud_lbl), s_mb_baud_idx, &s_mb_auto);
    snprintf(s_mb_fmt_lbl, sizeof(s_mb_fmt_lbl), "%s",
             sniff_uart_format_name((sniff_uart_format_t)s_mb_fmt_idx));
    snprintf(s_smb_run_lbl, sizeof(s_smb_run_lbl), "%s",
             s_mb_running ? "Стоп" : "Старт");
}

static void update_ua_labels(void)
{
    format_baud_label(s_ua_baud_lbl, sizeof(s_ua_baud_lbl), s_ua_baud_idx, &s_ua_auto);
    snprintf(s_ua_fmt_lbl, sizeof(s_ua_fmt_lbl), "%s",
             sniff_uart_format_name((sniff_uart_format_t)s_ua_fmt_idx));
    snprintf(s_ua_run_lbl, sizeof(s_ua_run_lbl), "%s",
             s_ua_running ? "Стоп" : "Старт");
}

static void draw_mb_setting_btn(const btn_t *b, const char *label, uint16_t fill)
{
    btn_t tmp = *b;
    tmp.label = label;
    draw_button(&tmp, fill, COLOR_WHITE);
}

static void sniff_ui_log_clear(sniff_ui_log_t *log, uint16_t *frames)
{
    memset(log->lines, 0, sizeof(log->lines));
    log->count = 0;
    log->dirty = 1;
    if (frames) {
        *frames = 0;
    }
}

static void sniff_ui_log_push(sniff_ui_log_t *log, const char *line)
{
    if (log->count < SNIFF_LOG_LINES) {
        snprintf(log->lines[log->count], SNIFF_LOG_COLS, "%s", line);
        log->count++;
    } else {
        for (uint8_t i = 1; i < SNIFF_LOG_LINES; i++) {
            memcpy(log->lines[i - 1], log->lines[i], SNIFF_LOG_COLS);
        }
        snprintf(log->lines[SNIFF_LOG_LINES - 1], SNIFF_LOG_COLS, "%s", line);
    }
    log->dirty = 1;
}

static void sniff_ui_log_draw(sniff_ui_log_t *log, sniff_log_style_t style,
                              uint16_t y0, uint8_t max_lines)
{
    uint16_t h = (uint16_t)(max_lines * SNIFF_LOG_LINE_H);
    ili9341_fill_rect(8, y0, 304, h, COLOR_BLACK);

    uint8_t start = 0;
    uint8_t n = log->count;
    if (n > max_lines) {
        start = (uint8_t)(n - max_lines);
        n = max_lines;
    }
    for (uint8_t i = 0; i < n; i++) {
        const char *text = log->lines[start + i];
        uint16_t color = COLOR_CYAN;
        char c0 = text[0];
        if (style == SNIFF_LOG_STYLE_MARK) {
            color = COLOR_GRAY;
            if (c0 == '>') {
                color = COLOR_CYAN;
            } else if (c0 == '<') {
                color = COLOR_GREEN;
            } else if (c0 == '!') {
                color = COLOR_RED;
            }
        } else if (style == SNIFF_LOG_STYLE_OBD) {
            color = (c0 == '<') ? COLOR_GREEN : COLOR_CYAN;
        }
        ili9341_draw_str(8, (uint16_t)(y0 + i * SNIFF_LOG_LINE_H), text, color, COLOR_BLACK, SNIFF_LOG_SCALE);
    }
    log->dirty = 0;
}

static void sniff_set_run_status(uint8_t paused, uint16_t frames, const char *unit)
{
    char st[64];
    if (paused) {
        snprintf(st, sizeof(st), "ПАУЗА  %s: %u  drop: %lu",
                 unit, (unsigned)frames, (unsigned long)sniff_queue_dropped());
    } else {
        snprintf(st, sizeof(st), "%s: %u  drop: %lu",
                 unit, (unsigned)frames, (unsigned long)sniff_queue_dropped());
    }
    set_status(st);
}

static void update_pause_label(uint8_t paused)
{
    snprintf(s_pause_lbl, sizeof(s_pause_lbl), "%s", paused ? "Продолж" : "Пауза");
}

static void draw_sniff_run_bar(uint8_t paused)
{
    update_pause_label(paused);
    draw_button(&s_run_stop, COLOR_RED, COLOR_WHITE);
    draw_mb_setting_btn(&s_run_pause, s_pause_lbl, paused ? COLOR_ORANGE : COLOR_BLUE);
    draw_button(&s_run_clear, COLOR_DKGRAY, COLOR_WHITE);
}

/* Относительные метки времени в файле лога (от Старт сессии) */
static uint32_t s_flog_t0;
static uint32_t s_flog_last;
static uint8_t  s_flog_has_prev;

static void flog_begin_session(const char *proto, const char *params)
{
    char hdr[192];
    s_flog_t0 = HAL_GetTick();
    s_flog_last = s_flog_t0;
    s_flog_has_prev = 0;
    if (params && params[0]) {
        snprintf(hdr, sizeof(hdr),
                 "# SESSION %s %s; time=ms from start (+t Δt)\r\n",
                 proto, params);
    } else {
        snprintf(hdr, sizeof(hdr),
                 "# SESSION %s; time=ms from start (+t Δt)\r\n",
                 proto);
    }
    (void)storage_log_write(hdr, (uint16_t)strlen(hdr));
}

static void flog_write_line(const char *body)
{
    char line[400];
    uint32_t now = HAL_GetTick();
    uint32_t rel = now - s_flog_t0;
    uint32_t dlt = s_flog_has_prev ? (now - s_flog_last) : 0u;
    s_flog_last = now;
    s_flog_has_prev = 1;
    snprintf(line, sizeof(line), "[+%lu Δ%lu] %s",
             (unsigned long)rel, (unsigned long)dlt, body ? body : "");
    (void)storage_log_write(line, (uint16_t)strlen(line));
}

static void mb_log_clear(void) { sniff_ui_log_clear(&s_mb_log, &s_mb_frame_count); }
static void mb_log_push(const char *line) { sniff_ui_log_push(&s_mb_log, line); }
static void mb_log_draw(void)
{
    uint16_t y0 = s_mb_running ? SNIFF_LOG_RUN_Y0 : SNIFF_LOG_IDLE_Y0;
    uint8_t n = s_mb_running ? SNIFF_LOG_RUN_LINES : SNIFF_LOG_IDLE_LINES;
    sniff_ui_log_draw(&s_mb_log, SNIFF_LOG_STYLE_MARK, y0, n);
}

static void on_mb_rs485_frame(const uint8_t *data, uint16_t len)
{
    if (!s_mb_running || !data || len == 0) {
        return;
    }

    mb_frame_info_t info;
    if (!mb_rtu_classify(data, len, &info)) {
        return;
    }

    s_mb_frame_count++;

    if (baud_is_auto(s_mb_baud_idx) && info.crc_ok &&
        (info.dir == MB_DIR_REQ || info.dir == MB_DIR_RSP)) {
        bool was = auto_baud_locked(&s_mb_auto);
        auto_baud_on_good(&s_mb_auto);
        if (!was && auto_baud_locked(&s_mb_auto)) {
            update_mb_labels();
        }
    }

    /* Экран: адрес, FC-имя, CRC OK/FAIL */
    if (!s_mb_paused) {
        char line[MB_LOG_COLS];
        char mark = '?';
        const char *tag = "???";
        if (info.dir == MB_DIR_REQ) {
            mark = '>';
            tag = "TX";
        } else if (info.dir == MB_DIR_RSP) {
            mark = '<';
            tag = "RX";
        } else if (info.dir == MB_DIR_BAD) {
            mark = '!';
            tag = "BAD";
        }

        const char *fcn = mb_rtu_fc_name(info.fc);
        const char *crc = info.crc_ok ? "OK" : "FAIL";
        if (len >= 2) {
            snprintf(line, sizeof(line), "%c%s a%u %s CRC%s",
                     mark, tag, (unsigned)info.addr, fcn, crc);
        } else {
            snprintf(line, sizeof(line), "%c%s n=%u CRC%s", mark, tag, (unsigned)len, crc);
        }
        mb_log_push(line);
    }

    /* Файл: валидные и BAD (с пометкой CRC) */
    if (len < 4 || !storage_log_is_open()) {
        return;
    }
    if (info.dir != MB_DIR_REQ && info.dir != MB_DIR_RSP && info.dir != MB_DIR_BAD) {
        return;
    }

    {
        const char *tag = (info.dir == MB_DIR_REQ) ? "TX"
                        : (info.dir == MB_DIR_RSP) ? "RX" : "BAD";
        char file_line[192];
        char data_hex[128];
        uint16_t dlen = (uint16_t)(len - 4u);
        uint16_t max_d = (uint16_t)((sizeof(data_hex) - 1u) / 2u);
        if (dlen > max_d) {
            dlen = max_d;
        }
        data_hex[0] = 0;
        for (uint16_t i = 0; i < dlen; i++) {
            snprintf(&data_hex[i * 2u], 3, "%02X", data[2u + i]);
        }

        snprintf(file_line, sizeof(file_line),
                 "%s ( adr - %03u, fc - %s/%02X, datd - %s, CRC - %s %02X%02X)\r\n",
                 tag,
                 (unsigned)info.addr,
                 mb_rtu_fc_name(info.fc),
                 info.fc,
                 data_hex,
                 info.crc_ok ? "OK" : "FAIL",
                 data[len - 2u],
                 data[len - 1u]);
        flog_write_line(file_line);
    }
}

static void mb_sniff_stop(void)
{
    if (!s_mb_running) {
        sniff_rs485_set_frame_hook(NULL);
        (void)storage_log_end();
        return;
    }
    s_mb_running = 0;
    s_mb_paused = 0;
    sniff_rs485_set_frame_hook(NULL);
    (void)storage_log_end();
    sniff_app_set_channels(s_mb_channels_saved ? s_mb_channels_saved : SNIFF_DEFAULT_CHANNELS);
    update_mb_labels();
}

static void mb_sniff_start(void)
{
    if (baud_is_auto(s_mb_baud_idx)) {
        auto_baud_begin(&s_mb_auto, s_mb_bauds, (uint8_t)MB_BAUD_COUNT, 700u, 3u);
        s_mb_auto.since_ms = HAL_GetTick();
    }
    apply_mb_settings();
    mb_rtu_reset();
    if (!s_mb_running) {
        s_mb_channels_saved = sniff_app_channels();
    }
    if (!storage_log_begin("MBLOG.TXT")) {
        set_status("ошибка файла лога");
        return;
    }
    update_mb_labels();
    {
        char p[48];
        snprintf(p, sizeof(p), "%s %s", s_mb_baud_lbl, s_mb_fmt_lbl);
        flog_begin_session("Modbus", p);
    }
    sniff_queue_clear_stats();
    sniff_app_set_channels(SNIFF_CH_RS485);
    sniff_rs485_set_frame_hook(on_mb_rs485_frame);
    s_mb_running = 1;
    s_mb_paused = 0;
    update_mb_labels();
}

static void mb_sniff_toggle(void)
{
    if (s_mb_running) {
        mb_sniff_stop();
        if (s_screen == UI_SNIFF_MB) {
            redraw_sniff_mb();
            set_status("остановлено");
        }
    } else {
        mb_log_clear();
        mb_sniff_start();
        if (s_screen == UI_SNIFF_MB) {
            redraw_sniff_mb();
        }
    }
}

static void mb_sniff_toggle_pause(void)
{
    if (!s_mb_running) {
        return;
    }
    s_mb_paused = s_mb_paused ? 0u : 1u;
    if (s_screen == UI_SNIFF_MB) {
        draw_sniff_run_bar(s_mb_paused);
        sniff_set_run_status(s_mb_paused, s_mb_frame_count, "кадров");
    }
}

static void mb_sniff_clear_view(void)
{
    if (!s_mb_running) {
        return;
    }
    mb_log_clear();
    if (s_screen == UI_SNIFF_MB) {
        mb_log_draw();
        sniff_set_run_status(s_mb_paused, s_mb_frame_count, "кадров");
    }
}

static void ua_log_clear(void) { sniff_ui_log_clear(&s_ua_log, &s_ua_frame_count); }
static void ua_log_push(const char *line) { sniff_ui_log_push(&s_ua_log, line); }
static void ua_log_draw(void)
{
    uint16_t y0 = s_ua_running ? SNIFF_LOG_RUN_Y0 : SNIFF_LOG_IDLE_Y0;
    uint8_t n = s_ua_running ? SNIFF_LOG_RUN_LINES : SNIFF_LOG_IDLE_LINES;
    sniff_ui_log_draw(&s_ua_log, SNIFF_LOG_STYLE_CYAN, y0, n);
}

static void on_ua_frame(const uint8_t *data, uint16_t len)
{
    if (!s_ua_running || !data || len == 0) {
        return;
    }

    s_ua_frame_count++;

    /* Auto-baud: CRC Modbus или высокая доля ASCII */
    if (baud_is_auto(s_ua_baud_idx) && !auto_baud_locked(&s_ua_auto)) {
        bool good = false;
        if (len >= 4) {
            uint16_t crc = mb_rtu_crc16(data, (uint16_t)(len - 2u));
            if (data[len - 2] == (uint8_t)(crc & 0xFF) &&
                data[len - 1] == (uint8_t)(crc >> 8)) {
                good = true;
            }
        }
        if (!good && len >= 4) {
            uint16_t ok = 0;
            for (uint16_t i = 0; i < len; i++) {
                uint8_t c = data[i];
                if ((c >= 0x20u && c <= 0x7Eu) || c == '\r' || c == '\n' || c == '\t') {
                    ok++;
                }
            }
            if ((ok * 100u / len) >= 80u) {
                good = true;
            }
        }
        if (good) {
            bool was = auto_baud_locked(&s_ua_auto);
            auto_baud_on_good(&s_ua_auto);
            if (!was && auto_baud_locked(&s_ua_auto)) {
                update_ua_labels();
            }
        }
    }

    if (!s_ua_paused) {
        char line[UA_LOG_COLS];
        snprintf(line, sizeof(line), "RX n=%u", (unsigned)len);
        if (len >= 1) {
            snprintf(line, sizeof(line), "RX n=%u %02X%s",
                     (unsigned)len, data[0], (len > 1) ? ".." : "");
        }
        ua_log_push(line);
    }

    if (!storage_log_is_open()) {
        return;
    }

    char file_line[320];
    char data_hex[256];
    uint16_t dlen = len;
    uint16_t max_d = (uint16_t)((sizeof(data_hex) - 1u) / 2u);
    if (dlen > max_d) {
        dlen = max_d;
    }
    data_hex[0] = 0;
    for (uint16_t i = 0; i < dlen; i++) {
        snprintf(&data_hex[i * 2u], 3, "%02X", data[i]);
    }

    snprintf(file_line, sizeof(file_line),
             "RX ( datd - %s)\r\n", data_hex);
    flog_write_line(file_line);
}

static void ua_sniff_stop(void)
{
    if (!s_ua_running) {
        sniff_usart_set_frame_hook(NULL);
        (void)storage_log_end();
        return;
    }
    s_ua_running = 0;
    s_ua_paused = 0;
    sniff_usart_set_frame_hook(NULL);
    (void)storage_log_end();
    sniff_app_set_channels(s_ua_channels_saved ? s_ua_channels_saved : SNIFF_DEFAULT_CHANNELS);
    update_ua_labels();
}

static void ua_sniff_start(void)
{
    if (baud_is_auto(s_ua_baud_idx)) {
        auto_baud_begin(&s_ua_auto, s_mb_bauds, (uint8_t)MB_BAUD_COUNT, 700u, 3u);
        s_ua_auto.since_ms = HAL_GetTick();
    }
    apply_ua_settings();
    if (!s_ua_running) {
        s_ua_channels_saved = sniff_app_channels();
    }
    if (!storage_log_begin("UARTLOG.TXT")) {
        set_status("ошибка файла лога");
        return;
    }
    update_ua_labels();
    {
        char p[48];
        snprintf(p, sizeof(p), "%s %s", s_ua_baud_lbl, s_ua_fmt_lbl);
        flog_begin_session("UART", p);
    }
    sniff_queue_clear_stats();
    sniff_app_set_channels(SNIFF_CH_USART);
    sniff_usart_set_frame_hook(on_ua_frame);
    s_ua_running = 1;
    s_ua_paused = 0;
    update_ua_labels();
}

static void ua_sniff_toggle(void)
{
    if (s_ua_running) {
        ua_sniff_stop();
        if (s_screen == UI_SNIFF_UART) {
            redraw_sniff_uart();
            set_status("остановлено");
        }
    } else {
        ua_log_clear();
        ua_sniff_start();
        if (s_screen == UI_SNIFF_UART) {
            redraw_sniff_uart();
        }
    }
}

static void ua_sniff_toggle_pause(void)
{
    if (!s_ua_running) {
        return;
    }
    s_ua_paused = s_ua_paused ? 0u : 1u;
    if (s_screen == UI_SNIFF_UART) {
        draw_sniff_run_bar(s_ua_paused);
        sniff_set_run_status(s_ua_paused, s_ua_frame_count, "чанков");
    }
}

static void ua_sniff_clear_view(void)
{
    if (!s_ua_running) {
        return;
    }
    ua_log_clear();
    if (s_screen == UI_SNIFF_UART) {
        ua_log_draw();
        sniff_set_run_status(s_ua_paused, s_ua_frame_count, "чанков");
    }
}

static void update_i2_labels(void)
{
    static const char *filt[] = { "все", "W", "R" };
    if (s_i2_filter > 2) {
        s_i2_filter = 0;
    }
    snprintf(s_i2_filt_lbl, sizeof(s_i2_filt_lbl), "%s", filt[s_i2_filter]);
    snprintf(s_i2_adr_lbl, sizeof(s_i2_adr_lbl), "%s", s_i2_adr_fmt ? "DEC" : "HEX");
    snprintf(s_i2_run_lbl, sizeof(s_i2_run_lbl), "%s", s_i2_running ? "Стоп" : "Старт");
}

static void i2_log_clear(void) { sniff_ui_log_clear(&s_i2_log, &s_i2_frame_count); }
static void i2_log_push(const char *line) { sniff_ui_log_push(&s_i2_log, line); }
static void i2_log_draw(void)
{
    uint16_t y0 = s_i2_running ? SNIFF_LOG_RUN_Y0 : SNIFF_LOG_IDLE_Y0;
    uint8_t n = s_i2_running ? SNIFF_LOG_RUN_LINES : SNIFF_LOG_IDLE_LINES;
    sniff_ui_log_draw(&s_i2_log, SNIFF_LOG_STYLE_MARK, y0, n);
}

static void on_i2_frame(uint8_t addr, bool is_read, const uint8_t *data, uint16_t len,
                        uint8_t flags, uint16_t scl_khz)
{
    if (!s_i2_running) {
        return;
    }
    if (s_i2_filter == 1 && is_read) {
        return;
    }
    if (s_i2_filter == 2 && !is_read) {
        return;
    }

    s_i2_frame_count++;
    const char *tag = is_read ? "RX" : "TX";
    char mark = is_read ? '<' : '>';
    const char *ack = (flags & FP_I2C_FLAG_NACK) ? "NACK" : "ACK";

    if (!s_i2_paused) {
        char line[I2_LOG_COLS];
        if (s_i2_adr_fmt) {
            if (scl_khz) {
                snprintf(line, sizeof(line), "S %c%s %u%c %s n=%u %uk P",
                         mark, tag, (unsigned)addr, is_read ? 'R' : 'W',
                         ack, (unsigned)len, (unsigned)scl_khz);
            } else {
                snprintf(line, sizeof(line), "S %c%s %u%c %s n=%u P",
                         mark, tag, (unsigned)addr, is_read ? 'R' : 'W',
                         ack, (unsigned)len);
            }
        } else {
            if (scl_khz) {
                snprintf(line, sizeof(line), "S %c%s %02X%c %s n=%u %uk P",
                         mark, tag, addr, is_read ? 'R' : 'W',
                         ack, (unsigned)len, (unsigned)scl_khz);
            } else {
                snprintf(line, sizeof(line), "S %c%s %02X%c %s n=%u P",
                         mark, tag, addr, is_read ? 'R' : 'W',
                         ack, (unsigned)len);
            }
        }
        i2_log_push(line);
    }

    if (!storage_log_is_open()) {
        return;
    }

    char file_line[320];
    char data_hex[256];
    char adr_s[12];
    uint16_t dlen = len;
    uint16_t max_d = (uint16_t)((sizeof(data_hex) - 1u) / 2u);
    if (dlen > max_d) {
        dlen = max_d;
    }
    data_hex[0] = 0;
    for (uint16_t i = 0; i < dlen; i++) {
        snprintf(&data_hex[i * 2u], 3, "%02X", data ? data[i] : 0);
    }
    if (s_i2_adr_fmt) {
        snprintf(adr_s, sizeof(adr_s), "%03u", (unsigned)addr);
    } else {
        snprintf(adr_s, sizeof(adr_s), "0x%02X", addr);
    }

    snprintf(file_line, sizeof(file_line),
             "S %s P ( adr - %s, cmd - %c, %s, scl - %ukHz, datd - %s)\r\n",
             tag, adr_s, is_read ? 'R' : 'W', ack, (unsigned)scl_khz, data_hex);
    flog_write_line(file_line);
}

static void i2_sniff_stop(void)
{
    if (!s_i2_running) {
        sniff_i2c_set_frame_hook(NULL);
        (void)storage_log_end();
        return;
    }
    s_i2_running = 0;
    s_i2_paused = 0;
    sniff_i2c_set_frame_hook(NULL);
    (void)storage_log_end();
    sniff_app_set_channels(s_i2_channels_saved ? s_i2_channels_saved : SNIFF_DEFAULT_CHANNELS);
    update_i2_labels();
}

static void i2_sniff_start(void)
{
    if (!s_i2_running) {
        s_i2_channels_saved = sniff_app_channels();
    }
    if (!storage_log_begin("I2CLOG.TXT")) {
        set_status("ошибка файла лога");
        return;
    }
    update_i2_labels();
    {
        char p[40];
        snprintf(p, sizeof(p), "filt=%s adr=%s", s_i2_filt_lbl, s_i2_adr_lbl);
        flog_begin_session("I2C", p);
    }
    sniff_queue_clear_stats();
    sniff_i2c_pins_to_exti();
    (void)sniff_i2c_init();
    sniff_app_set_channels(SNIFF_CH_I2C);
    sniff_i2c_set_frame_hook(on_i2_frame);
    s_i2_running = 1;
    s_i2_paused = 0;
    update_i2_labels();
}

static void i2_sniff_toggle(void)
{
    if (s_i2_running) {
        i2_sniff_stop();
        if (s_screen == UI_SNIFF_I2C) {
            redraw_sniff_i2c();
            set_status("остановлено");
        }
    } else {
        i2_log_clear();
        i2_sniff_start();
        if (s_screen == UI_SNIFF_I2C) {
            redraw_sniff_i2c();
        }
    }
}

static void i2_sniff_toggle_pause(void)
{
    if (!s_i2_running) {
        return;
    }
    s_i2_paused = s_i2_paused ? 0u : 1u;
    if (s_screen == UI_SNIFF_I2C) {
        draw_sniff_run_bar(s_i2_paused);
        sniff_set_run_status(s_i2_paused, s_i2_frame_count, "кадров");
    }
}

static void i2_sniff_clear_view(void)
{
    if (!s_i2_running) {
        return;
    }
    i2_log_clear();
    if (s_screen == UI_SNIFF_I2C) {
        i2_log_draw();
        sniff_set_run_status(s_i2_paused, s_i2_frame_count, "кадров");
    }
}

static uint8_t can_rate_index_of(uint32_t rate)
{
    for (uint8_t i = 0; i < CAN_RATE_COUNT; i++) {
        if (s_can_rates[i] == rate) {
            return i;
        }
    }
    return 1; /* 500k */
}

static void sync_can_settings_from_app(void)
{
    s_can_rate_idx = can_rate_index_of(sniff_app_can_bitrate());
}

static void apply_can_settings(void)
{
    sniff_app_set_can_bitrate(s_can_rates[s_can_rate_idx]);
}

static void update_can_labels(void)
{
    static const char *filt[] = { "все", "STD", "EXT" };
    uint32_t r = s_can_rates[s_can_rate_idx];
    if (r >= 1000000u) {
        snprintf(s_can_rate_lbl, sizeof(s_can_rate_lbl), "1M");
    } else {
        snprintf(s_can_rate_lbl, sizeof(s_can_rate_lbl), "%luk",
                 (unsigned long)(r / 1000u));
    }
    if (s_can_filt > 2) {
        s_can_filt = 0;
    }
    snprintf(s_can_filt_lbl, sizeof(s_can_filt_lbl), "%s", filt[s_can_filt]);
    snprintf(s_can_run_lbl, sizeof(s_can_run_lbl), "%s",
             s_can_running ? "Стоп" : "Старт");
}

static void can_log_clear(void) { sniff_ui_log_clear(&s_can_log, &s_can_frame_count); }
static void can_log_push(const char *line) { sniff_ui_log_push(&s_can_log, line); }
static void can_log_draw(void)
{
    uint16_t y0 = s_can_running ? SNIFF_LOG_RUN_Y0 : SNIFF_LOG_IDLE_Y0;
    uint8_t n = s_can_running ? SNIFF_LOG_RUN_LINES : SNIFF_LOG_IDLE_LINES;
    sniff_ui_log_draw(&s_can_log, SNIFF_LOG_STYLE_CYAN, y0, n);
}

static void on_can_frame(uint32_t id, bool ext, bool rtr, uint8_t dlc, const uint8_t *data)
{
    if (!s_can_running) {
        return;
    }
    if (s_can_filt == 1 && ext) {
        return;
    }
    if (s_can_filt == 2 && !ext) {
        return;
    }

    s_can_frame_count++;
    if (!s_can_paused) {
        char line[CAN_LOG_COLS];
        if (ext) {
            snprintf(line, sizeof(line), "RX %08lX %c%d",
                     (unsigned long)id, rtr ? 'R' : 'D', (int)dlc);
        } else {
            snprintf(line, sizeof(line), "RX %03lX %c%d",
                     (unsigned long)id, rtr ? 'R' : 'D', (int)dlc);
        }
        can_log_push(line);
    }

    if (!storage_log_is_open()) {
        return;
    }

    char file_line[192];
    char data_hex[24];
    uint8_t n = dlc > 8 ? 8 : dlc;
    data_hex[0] = 0;
    if (!rtr && n && data) {
        for (uint8_t i = 0; i < n; i++) {
            snprintf(&data_hex[i * 2u], 3, "%02X", data[i]);
        }
    }

    snprintf(file_line, sizeof(file_line),
             "RX ( id - 0x%lX, ext - %u, rtr - %u, datd - %s)\r\n",
             (unsigned long)id, ext ? 1u : 0u, rtr ? 1u : 0u,
             rtr ? "" : data_hex);
    flog_write_line(file_line);
}

static void can_sniff_stop(void)
{
    if (!s_can_running) {
        sniff_can_set_frame_hook(NULL);
        (void)storage_log_end();
        return;
    }
    s_can_running = 0;
    s_can_paused = 0;
    sniff_can_set_frame_hook(NULL);
    (void)storage_log_end();
    sniff_app_set_channels(s_can_channels_saved ? s_can_channels_saved : SNIFF_DEFAULT_CHANNELS);
    update_can_labels();
}

static void can_sniff_start(void)
{
    apply_can_settings();
    if (!sniff_can_init(s_can_rates[s_can_rate_idx])) {
        set_status("нет MCP2515");
        return;
    }
    if (!s_can_running) {
        s_can_channels_saved = sniff_app_channels();
    }
    if (!storage_log_begin("CANLOG.TXT")) {
        set_status("ошибка файла лога");
        return;
    }
    update_can_labels();
    {
        char p[40];
        snprintf(p, sizeof(p), "%s filt=%s", s_can_rate_lbl, s_can_filt_lbl);
        flog_begin_session("CAN", p);
    }
    sniff_queue_clear_stats();
    sniff_app_set_channels(SNIFF_CH_CAN);
    sniff_can_set_frame_hook(on_can_frame);
    s_can_running = 1;
    s_can_paused = 0;
    update_can_labels();
}

static void can_sniff_toggle(void)
{
    if (s_can_running) {
        can_sniff_stop();
        if (s_screen == UI_SNIFF_CAN) {
            redraw_sniff_can();
            set_status("остановлено");
        }
    } else {
        can_log_clear();
        can_sniff_start();
        if (s_screen == UI_SNIFF_CAN) {
            redraw_sniff_can();
        }
    }
}

static void can_sniff_toggle_pause(void)
{
    if (!s_can_running) {
        return;
    }
    s_can_paused = s_can_paused ? 0u : 1u;
    if (s_screen == UI_SNIFF_CAN) {
        draw_sniff_run_bar(s_can_paused);
        sniff_set_run_status(s_can_paused, s_can_frame_count, "кадров");
    }
}

static void can_sniff_clear_view(void)
{
    if (!s_can_running) {
        return;
    }
    can_log_clear();
    if (s_screen == UI_SNIFF_CAN) {
        can_log_draw();
        sniff_set_run_status(s_can_paused, s_can_frame_count, "кадров");
    }
}

static void cycle_can_rate(void)
{
    if (s_can_running) {
        set_status("сначала Стоп");
        return;
    }
    s_can_rate_idx = (uint8_t)((s_can_rate_idx + 1u) % CAN_RATE_COUNT);
    apply_can_settings();
    update_can_labels();
    draw_mb_setting_btn(&s_smb_baud, s_can_rate_lbl, COLOR_BLUE);
    set_status(s_can_rate_lbl);
}

static void cycle_can_filt(void)
{
    if (s_can_running) {
        set_status("сначала Стоп");
        return;
    }
    s_can_filt = (uint8_t)((s_can_filt + 1u) % 3u);
    update_can_labels();
    draw_mb_setting_btn(&s_smb_fmt, s_can_filt_lbl, COLOR_BLUE);
    set_status(s_can_filt_lbl);
}

static bool obd_id_match(uint32_t id)
{
    if (id == 0x7DFu) {
        return true;
    }
    return (id >= 0x7E0u && id <= 0x7EFu);
}

static bool obd_is_request(uint32_t id)
{
    return (id == 0x7DFu) || (id >= 0x7E0u && id <= 0x7E7u);
}

static void sync_obd_settings_from_app(void)
{
    s_obd_rate_idx = can_rate_index_of(sniff_app_can_bitrate());
    /* OBD обычно 500k */
    if (s_obd_rate_idx > CAN_RATE_COUNT) {
        s_obd_rate_idx = 1;
    }
}

static void apply_obd_settings(void)
{
    sniff_app_set_can_bitrate(s_can_rates[s_obd_rate_idx]);
}

static void update_obd_labels(void)
{
    uint32_t r = s_can_rates[s_obd_rate_idx];
    if (r >= 1000000u) {
        snprintf(s_obd_rate_lbl, sizeof(s_obd_rate_lbl), "1M");
    } else {
        snprintf(s_obd_rate_lbl, sizeof(s_obd_rate_lbl), "%luk",
                 (unsigned long)(r / 1000u));
    }
    snprintf(s_obd_filt_lbl, sizeof(s_obd_filt_lbl), "%s",
             s_obd_filt ? "все" : "OBD");
    snprintf(s_obd_run_lbl, sizeof(s_obd_run_lbl), "%s",
             s_obd_running ? "Стоп" : "Старт");
}

static void obd_log_clear(void) { sniff_ui_log_clear(&s_obd_log, &s_obd_frame_count); }
static void obd_log_push(const char *line) { sniff_ui_log_push(&s_obd_log, line); }
static void obd_log_draw(void)
{
    uint16_t y0 = s_obd_running ? SNIFF_LOG_RUN_Y0 : SNIFF_LOG_IDLE_Y0;
    uint8_t n = s_obd_running ? SNIFF_LOG_RUN_LINES : SNIFF_LOG_IDLE_LINES;
    sniff_ui_log_draw(&s_obd_log, SNIFF_LOG_STYLE_OBD, y0, n);
}

static void on_obd_frame(uint32_t id, bool ext, bool rtr, uint8_t dlc, const uint8_t *data)
{
    if (!s_obd_running || ext || rtr) {
        return;
    }
    if (!s_obd_filt && !obd_id_match(id)) {
        return;
    }

    uint8_t n = dlc > 8 ? 8 : dlc;
    obd_pdu_t pdu;
    bool ready = obd_isotp_feed(&s_obd_isotp, id, data, n, &pdu);

    if (!ready) {
        if (storage_log_is_open() && n && data) {
            uint8_t ft = (uint8_t)(data[0] >> 4);
            if (ft == 0x1u || ft == 0x2u) {
                char file_line[96];
                snprintf(file_line, sizeof(file_line),
                         "ISOTP ( id - 0x%lX, pci - %02X, n - %u)\r\n",
                         (unsigned long)id, data[0], (unsigned)n);
                flog_write_line(file_line);
            }
        }
        return;
    }

    s_obd_frame_count++;
    bool req = obd_is_request(id);
    if (pdu.is_neg || ((pdu.svc & 0x40u) != 0)) {
        req = false;
    }
    const char *tag = req ? "TX" : "RX";
    char mark = req ? '>' : '<';
    if (pdu.is_neg) {
        mark = '!';
    }

    char summary[36];
    summary[0] = 0;
    bool decoded = obd_uds_format(&pdu, summary, sizeof(summary));

    if (!s_obd_paused) {
        char line[OBD_LOG_COLS];
        if (decoded) {
            snprintf(line, sizeof(line), "%c%s %03lX %s%s",
                     mark, tag, (unsigned long)id, summary,
                     pdu.multi ? " MF" : "");
        } else if (pdu.has_did) {
            snprintf(line, sizeof(line), "%c%s %03lX %02X DID%04X",
                     mark, tag, (unsigned long)id, pdu.svc, (unsigned)pdu.did);
        } else if (pdu.has_pid) {
            snprintf(line, sizeof(line), "%c%s %03lX %02X/%02X%s",
                     mark, tag, (unsigned long)id, pdu.svc, pdu.pid,
                     pdu.multi ? " MF" : "");
        } else {
            snprintf(line, sizeof(line), "%c%s %03lX svc%02X n=%u",
                     mark, tag, (unsigned long)id, pdu.svc, (unsigned)pdu.pdu_len);
        }
        obd_log_push(line);
    }

    if (!storage_log_is_open()) {
        return;
    }

    char file_line[220];
    char data_hex[72];
    data_hex[0] = 0;
    uint16_t hx = pdu.pdu_len;
    if (hx > 24u) {
        hx = 24u;
    }
    for (uint16_t i = 0; i < hx; i++) {
        snprintf(&data_hex[i * 2u], 3, "%02X", pdu.pdu[i]);
    }

    if (pdu.is_neg) {
        const char *nr = uds_nrc_name(pdu.nrc);
        snprintf(file_line, sizeof(file_line),
                 "%s ( id - 0x%lX, NRC - %s/%02X, req_svc - %02X, datd - %s)%s\r\n",
                 tag, (unsigned long)id,
                 nr ? nr : "?",
                 pdu.nrc, pdu.pid, data_hex,
                 pdu.multi ? " MF" : "");
    } else if (decoded) {
        snprintf(file_line, sizeof(file_line),
                 "%s ( id - 0x%lX, %s, datd - %s)%s\r\n",
                 tag, (unsigned long)id, summary, data_hex,
                 pdu.multi ? " MF" : "");
    } else if (pdu.has_did) {
        snprintf(file_line, sizeof(file_line),
                 "%s ( id - 0x%lX, svc - %02X, DID - %04X, datd - %s)%s\r\n",
                 tag, (unsigned long)id, pdu.svc, (unsigned)pdu.did, data_hex,
                 pdu.multi ? " MF" : "");
    } else {
        snprintf(file_line, sizeof(file_line),
                 "%s ( id - 0x%lX, svc - %02X, datd - %s)%s\r\n",
                 tag, (unsigned long)id, pdu.svc, data_hex,
                 pdu.multi ? " MF" : "");
    }
    flog_write_line(file_line);
}

static void obd_sniff_stop(void)
{
    if (!s_obd_running) {
        sniff_can_set_frame_hook(NULL);
        (void)storage_log_end();
        return;
    }
    s_obd_running = 0;
    s_obd_paused = 0;
    sniff_can_set_frame_hook(NULL);
    (void)storage_log_end();
    sniff_app_set_channels(s_obd_channels_saved ? s_obd_channels_saved : SNIFF_DEFAULT_CHANNELS);
    update_obd_labels();
}

static void obd_sniff_start(void)
{
    apply_obd_settings();
    if (!sniff_can_init(s_can_rates[s_obd_rate_idx])) {
        set_status("нет MCP2515");
        return;
    }
    if (!s_obd_running) {
        s_obd_channels_saved = sniff_app_channels();
    }
    if (!storage_log_begin("OBDLOG.TXT")) {
        set_status("ошибка файла лога");
        return;
    }
    update_obd_labels();
    {
        char p[40];
        snprintf(p, sizeof(p), "%s filt=%s", s_obd_rate_lbl, s_obd_filt_lbl);
        flog_begin_session("OBD/UDS", p);
    }
    sniff_queue_clear_stats();
    obd_isotp_reset(&s_obd_isotp);
    sniff_app_set_channels(SNIFF_CH_CAN);
    sniff_can_set_frame_hook(on_obd_frame);
    s_obd_running = 1;
    s_obd_paused = 0;
    update_obd_labels();
}

static void obd_sniff_toggle(void)
{
    if (s_obd_running) {
        obd_sniff_stop();
        if (s_screen == UI_SNIFF_OBD) {
            redraw_sniff_obd();
            set_status("остановлено");
        }
    } else {
        obd_log_clear();
        obd_sniff_start();
        if (s_screen == UI_SNIFF_OBD) {
            redraw_sniff_obd();
        }
    }
}

static void obd_sniff_toggle_pause(void)
{
    if (!s_obd_running) {
        return;
    }
    s_obd_paused = s_obd_paused ? 0u : 1u;
    if (s_screen == UI_SNIFF_OBD) {
        draw_sniff_run_bar(s_obd_paused);
        sniff_set_run_status(s_obd_paused, s_obd_frame_count, "кадров");
    }
}

static void obd_sniff_clear_view(void)
{
    if (!s_obd_running) {
        return;
    }
    obd_log_clear();
    if (s_screen == UI_SNIFF_OBD) {
        obd_log_draw();
        sniff_set_run_status(s_obd_paused, s_obd_frame_count, "кадров");
    }
}

static void cycle_obd_rate(void)
{
    if (s_obd_running) {
        set_status("сначала Стоп");
        return;
    }
    s_obd_rate_idx = (uint8_t)((s_obd_rate_idx + 1u) % CAN_RATE_COUNT);
    apply_obd_settings();
    update_obd_labels();
    draw_mb_setting_btn(&s_smb_baud, s_obd_rate_lbl, COLOR_BLUE);
    set_status(s_obd_rate_lbl);
}

static void cycle_obd_filt(void)
{
    if (s_obd_running) {
        set_status("сначала Стоп");
        return;
    }
    s_obd_filt = s_obd_filt ? 0u : 1u;
    update_obd_labels();
    draw_mb_setting_btn(&s_smb_fmt, s_obd_filt_lbl, COLOR_BLUE);
    set_status(s_obd_filt_lbl);
}

static void cycle_i2_filter(void)
{
    if (s_i2_running) {
        set_status("сначала Стоп");
        return;
    }
    s_i2_filter = (uint8_t)((s_i2_filter + 1u) % 3u);
    update_i2_labels();
    draw_mb_setting_btn(&s_smb_baud, s_i2_filt_lbl, COLOR_BLUE);
    set_status(s_i2_filt_lbl);
}

static void cycle_i2_adr_fmt(void)
{
    if (s_i2_running) {
        set_status("сначала Стоп");
        return;
    }
    s_i2_adr_fmt = s_i2_adr_fmt ? 0u : 1u;
    update_i2_labels();
    draw_mb_setting_btn(&s_smb_fmt, s_i2_adr_lbl, COLOR_BLUE);
    set_status(s_i2_adr_lbl);
}

static void go_home(void)
{
    if (s_screen == UI_USB && usb_msc_is_active()) {
        usb_msc_stop();
    }
    if (s_screen == UI_SNIFF_MB) {
        mb_sniff_stop();
    }
    if (s_screen == UI_SNIFF_UART) {
        ua_sniff_stop();
    }
    if (s_screen == UI_SNIFF_I2C) {
        i2_sniff_stop();
    }
    if (s_screen == UI_SNIFF_CAN) {
        can_sniff_stop();
    }
    if (s_screen == UI_SNIFF_OBD) {
        obd_sniff_stop();
    }
    s_screen = UI_HOME;
    redraw_home();
}

static void go_sniff_menu(void)
{
    if (s_screen == UI_SNIFF_MB) {
        mb_sniff_stop();
    }
    if (s_screen == UI_SNIFF_UART) {
        ua_sniff_stop();
    }
    if (s_screen == UI_SNIFF_I2C) {
        i2_sniff_stop();
    }
    if (s_screen == UI_SNIFF_CAN) {
        can_sniff_stop();
    }
    if (s_screen == UI_SNIFF_OBD) {
        obd_sniff_stop();
    }
    s_screen = UI_SNIFF_MENU;
    redraw_sniff_menu();
}

static void go_sniff_iface(sniff_iface_t iface)
{
    s_sniff_sel = (uint8_t)iface;
    switch (iface) {
    case SNIFF_IF_MB:
        sync_mb_settings_from_app();
        mb_log_clear();
        s_screen = UI_SNIFF_MB;
        redraw_sniff_mb();
        break;
    case SNIFF_IF_UART:
        sync_ua_settings_from_app();
        ua_log_clear();
        s_screen = UI_SNIFF_UART;
        redraw_sniff_uart();
        break;
    case SNIFF_IF_I2C:
        i2_log_clear();
        s_screen = UI_SNIFF_I2C;
        redraw_sniff_i2c();
        break;
    case SNIFF_IF_CAN:
        sync_can_settings_from_app();
        can_log_clear();
        s_screen = UI_SNIFF_CAN;
        redraw_sniff_can();
        break;
    case SNIFF_IF_OBD:
        sync_obd_settings_from_app();
        s_obd_filt = 0; /* OBD IDs по умолчанию */
        obd_log_clear();
        s_screen = UI_SNIFF_OBD;
        redraw_sniff_obd();
        break;
    default:
        go_sniff_menu();
        break;
    }
}

static void go_scan_menu(void)
{
    s_screen = UI_SCAN_MENU;
    redraw_scan_menu();
}

static void go_scan_i2c(void)
{
    s_screen = UI_SCAN_I2C;
    snprintf(s_result, sizeof(s_result), "—");
    redraw_scan_i2c();
}

static void go_scan_mb(void)
{
    s_screen = UI_SCAN_MB;
    sync_mb_settings_from_app();
    snprintf(s_result, sizeof(s_result), "—");
    redraw_scan_mb();
}

static void go_usb(void)
{
    s_screen = UI_USB;
    s_usb_confirm = 0;
    if (!usb_msc_start()) {
        redraw_usb();
        set_status(usb_msc_diag());
        return;
    }
    redraw_usb();
    set_status(usb_msc_is_mounted() ? "USB: смонтирован" : "USB: ожидание ПК");
}

static void log_view_load(uint32_t start)
{
    uint8_t chunk[LOG_VIEW_CHUNK];
    uint16_t got = 0;
    memset(s_log_view_lines, 0, sizeof(s_log_view_lines));
    s_log_view_n = 0;
    s_log_view_off = start;
    s_log_view_next = start;
    s_log_at_end = 0;

    if (s_log_view_size == 0) {
        snprintf(s_log_view_lines[0], LOG_VIEW_COLS, "(файл пуст)");
        s_log_view_n = 1;
        s_log_at_end = 1;
        return;
    }
    if (start >= s_log_view_size) {
        snprintf(s_log_view_lines[0], LOG_VIEW_COLS, "(конец файла)");
        s_log_view_n = 1;
        s_log_at_end = 1;
        return;
    }
    if (!storage_log_read_at(s_log_view_name, start, chunk, (uint16_t)sizeof(chunk), &got) ||
        got == 0) {
        snprintf(s_log_view_lines[0], LOG_VIEW_COLS, "(ошибка чтения)");
        s_log_view_n = 1;
        s_log_at_end = 1;
        return;
    }

    uint16_t i = 0;
    if (start > 0u) {
        while (i < got && chunk[i] != '\n') {
            i++;
        }
        if (i < got) {
            i++;
        }
        s_log_view_off = start + i;
    }

    while (s_log_view_n < LOG_VIEW_LINES && i < got) {
        uint8_t col = 0;
        while (i < got && chunk[i] != '\n' && chunk[i] != '\r') {
            if (col + 1u < LOG_VIEW_COLS) {
                char c = (char)chunk[i];
                if ((uint8_t)c < 0x20u) {
                    c = '.';
                }
                s_log_view_lines[s_log_view_n][col++] = c;
            }
            i++;
        }
        s_log_view_lines[s_log_view_n][col] = '\0';
        s_log_view_n++;
        if (i < got && chunk[i] == '\r') {
            i++;
        }
        if (i < got && chunk[i] == '\n') {
            i++;
        }
        s_log_view_next = start + i;
    }

    if (s_log_view_next >= s_log_view_size ||
        (s_log_view_n < LOG_VIEW_LINES && i >= got)) {
        s_log_at_end = 1;
    }
}

static void log_view_goto_end(void)
{
    if (s_log_view_size == 0) {
        log_view_load(0);
        return;
    }
    uint32_t start = (s_log_view_size > 700u) ? (s_log_view_size - 700u) : 0u;
    for (uint8_t guard = 0; guard < 40u; guard++) {
        log_view_load(start);
        if (s_log_at_end) {
            break;
        }
        if (s_log_view_next <= start) {
            break;
        }
        start = s_log_view_next;
    }
}

static void log_view_page_down(void)
{
    if (s_log_at_end) {
        return;
    }
    log_view_load(s_log_view_next);
}

static void log_view_page_up(void)
{
    if (s_log_view_off == 0u) {
        return;
    }
    uint32_t target = s_log_view_off;
    uint32_t start = (target > 700u) ? (target - 700u) : 0u;
    uint32_t best = start;
    for (uint8_t guard = 0; guard < 40u; guard++) {
        log_view_load(start);
        if (s_log_view_next >= target || s_log_at_end) {
            break;
        }
        best = s_log_view_next;
        if (s_log_view_next == start) {
            break;
        }
        start = s_log_view_next;
    }
    log_view_load(best);
}

static void redraw_log_list(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header("Логи");
    for (uint8_t i = 0; i < (uint8_t)LOG_FILE_COUNT; i++) {
        uint32_t sz = 0;
        bool ok = storage_log_stat(s_log_names[i], &sz);
        if (ok && sz > 0) {
            if (sz >= 1024u) {
                snprintf(s_log_item_lbl[i], sizeof(s_log_item_lbl[i]),
                         "%s  %luK", s_log_names[i], (unsigned long)(sz / 1024u));
            } else {
                snprintf(s_log_item_lbl[i], sizeof(s_log_item_lbl[i]),
                         "%s  %luB", s_log_names[i], (unsigned long)sz);
            }
        } else {
            snprintf(s_log_item_lbl[i], sizeof(s_log_item_lbl[i]),
                     "%s  —", s_log_names[i]);
        }
        draw_mb_setting_btn(&s_log_items[i], s_log_item_lbl[i],
                            (s_log_list_sel == i) ? COLOR_ORANGE : COLOR_BLUE);
    }
    draw_button(&s_log_back, COLOR_DKGRAY, COLOR_WHITE);
}

static void redraw_log_view(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header(s_log_view_name);
    ili9341_fill_rect(8, 40, 304, (uint16_t)(LOG_VIEW_LINES * 15u), COLOR_BLACK);
    for (uint8_t i = 0; i < s_log_view_n; i++) {
        ili9341_draw_str(8, (uint16_t)(40u + i * 15u), s_log_view_lines[i],
                         COLOR_CYAN, COLOR_BLACK, 1);
    }
    if (s_log_view_n == 0) {
        ili9341_draw_str(8, 40, "(нет данных)", COLOR_GRAY, COLOR_BLACK, 1);
    }
    {
        char meta[40];
        snprintf(meta, sizeof(meta), "+%lu / %lu%s",
                 (unsigned long)s_log_view_off,
                 (unsigned long)s_log_view_size,
                 s_log_at_end ? " END" : "");
        ili9341_draw_str(8, 186, meta, COLOR_GRAY, COLOR_BLACK, 1);
    }
    draw_button(&s_log_up, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_log_dn, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_log_end, COLOR_ORANGE, COLOR_BLACK);
    draw_button(&s_log_vbk, COLOR_DKGRAY, COLOR_WHITE);
}

static void go_log_list(void)
{
    if (storage_log_is_open()) {
        (void)storage_log_end();
    }
    s_log_list_sel = 0;
    s_screen = UI_LOG_LIST;
    redraw_log_list();
}

static void go_log_view(uint8_t idx)
{
    if (idx >= (uint8_t)LOG_FILE_COUNT) {
        return;
    }
    s_log_file_idx = idx;
    snprintf(s_log_view_name, sizeof(s_log_view_name), "%s", s_log_names[idx]);
    if (!storage_log_stat(s_log_view_name, &s_log_view_size)) {
        s_log_view_size = 0;
    }
    s_screen = UI_LOG_VIEW;
    log_view_goto_end();
    redraw_log_view();
}

static void fmt_size(char *dst, size_t n, uint32_t bytes)
{
    if (bytes >= 1024u * 1024u) {
        uint32_t mb10 = (bytes * 10u) / (1024u * 1024u);
        snprintf(dst, n, "%lu.%lu МБ", (unsigned long)(mb10 / 10u), (unsigned long)(mb10 % 10u));
    } else {
        snprintf(dst, n, "%lu КБ", (unsigned long)(bytes / 1024u));
    }
}

static void redraw_usb_confirm(void)
{
    ili9341_fill(COLOR_BLACK);
    if (s_usb_confirm == 2) {
        draw_header("Очистка логов");
        ili9341_draw_str(16, 60, "Удалить все логи?", COLOR_WHITE, COLOR_BLACK, 2);
        ili9341_draw_str(16, 96, "MB/UART/I2C/CAN/OBD + ротации", COLOR_ORANGE, COLOR_BLACK, 1);
    } else {
        draw_header("Форматирование");
        ili9341_draw_str(16, 60, "Стереть все данные?", COLOR_WHITE, COLOR_BLACK, 2);
        ili9341_draw_str(16, 96, "Том будет пустым.", COLOR_ORANGE, COLOR_BLACK, 1);
    }
    draw_button(&s_btn_yes, COLOR_RED, COLOR_WHITE);
    draw_button(&s_btn_no, COLOR_DKGRAY, COLOR_WHITE);
    set_status("Подтвердите");
}

static void do_usb_format(void)
{
    set_status("Форматирование...");
    ili9341_fill_rect(10, 100, 300, 24, COLOR_BLACK);
    ili9341_draw_str(16, 104, "Подождите...", COLOR_YELLOW, COLOR_BLACK, 1);
    led_blink(1);
    bool ok = usb_msc_format_disk();
    s_usb_confirm = 0;
    redraw_usb();
    set_status(ok ? "Формат OK — переподключите USB" : "Ошибка формата");
    led_blink(ok ? 2 : 4);
}

static void do_usb_clear_logs(void)
{
    set_status("Очистка логов...");
    ili9341_fill_rect(10, 100, 300, 24, COLOR_BLACK);
    ili9341_draw_str(16, 104, "Подождите...", COLOR_YELLOW, COLOR_BLACK, 1);
    led_blink(1);
    bool ok = usb_msc_clear_logs();
    s_usb_confirm = 0;
    redraw_usb();
    set_status(ok ? "Логи удалены" : "Ошибка очистки");
    led_blink(ok ? 2 : 4);
}

static void sync_bl_idx(uint8_t pct)
{
    s_bl_idx = (uint8_t)(BL_LEVEL_COUNT - 1u);
    for (uint8_t i = 0; i < BL_LEVEL_COUNT; i++) {
        if (pct <= s_bl_levels[i]) {
            s_bl_idx = i;
            break;
        }
    }
}

static void update_bl_label(void)
{
    uint8_t pct = s_bl_levels[s_bl_idx];
    snprintf(s_bl_lbl, sizeof(s_bl_lbl), "Яркость %u%%", (unsigned)pct);
}

static void settings_persist(void)
{
    ui_settings_t st;
    st.brightness = ili9341_get_backlight();
    xpt2046_get_cal(&st.cal);
    (void)ui_settings_save(&st);
}

static void apply_bl_idx(void)
{
    uint8_t pct = s_bl_levels[s_bl_idx];
    ili9341_set_backlight(pct);
    update_bl_label();
}

static void bl_step(int delta)
{
    int idx = (int)s_bl_idx + delta;
    if (idx < 0) {
        idx = 0;
    }
    if (idx >= (int)BL_LEVEL_COUNT) {
        idx = (int)BL_LEVEL_COUNT - 1;
    }
    if ((uint8_t)idx == s_bl_idx) {
        return;
    }
    s_bl_idx = (uint8_t)idx;
    apply_bl_idx();
    redraw_settings();
    set_status(s_bl_lbl);
}

#define CAL_MARGIN  20u

static void draw_cross(uint16_t cx, uint16_t cy, uint16_t color)
{
    ili9341_fill_rect((uint16_t)(cx - 12u), (uint16_t)(cy - 1u), 25u, 3u, color);
    ili9341_fill_rect((uint16_t)(cx - 1u), (uint16_t)(cy - 12u), 3u, 25u, color);
}

static bool cal_axis_from_points(uint16_t r0, uint16_t r1,
                                 uint16_t s0, uint16_t s1,
                                 uint16_t out_max,
                                 bool invert,
                                 uint16_t *out_min, uint16_t *out_max_v)
{
    int32_t t0 = invert ? (int32_t)(out_max - s0) : (int32_t)s0;
    int32_t t1 = invert ? (int32_t)(out_max - s1) : (int32_t)s1;
    int32_t dt = t1 - t0;
    int32_t dr = (int32_t)r1 - (int32_t)r0;
    if (dt == 0) {
        return false;
    }
    int32_t span = (dr * (int32_t)out_max) / dt;
    if (span < 100) {
        return false;
    }
    int32_t xmin = (int32_t)r0 - (t0 * span) / (int32_t)out_max;
    int32_t xmax = xmin + span;
    if (xmin < 0) {
        xmin = 0;
    }
    if (xmax > 4095) {
        xmax = 4095;
    }
    if ((xmax - xmin) < 100) {
        return false;
    }
    *out_min = (uint16_t)xmin;
    *out_max_v = (uint16_t)xmax;
    return true;
}

static bool apply_cal_points(uint16_t rx0, uint16_t ry0, uint16_t rx1, uint16_t ry1)
{
    const uint16_t sx0 = CAL_MARGIN;
    const uint16_t sy0 = CAL_MARGIN;
    const uint16_t sx1 = (uint16_t)(TFT_WIDTH - 1u - CAL_MARGIN);
    const uint16_t sy1 = (uint16_t)(TFT_HEIGHT - 1u - CAL_MARGIN);
    xpt2046_cal_t cal;
    bool ok_x = cal_axis_from_points(rx0, rx1, sx0, sx1, TFT_WIDTH - 1u,
#if TOUCH_INVERT_X
                                     true,
#else
                                     false,
#endif
                                     &cal.x_min, &cal.x_max);
    bool ok_y = cal_axis_from_points(ry0, ry1, sy0, sy1, TFT_HEIGHT - 1u,
#if TOUCH_INVERT_Y
                                     true,
#else
                                     false,
#endif
                                     &cal.y_min, &cal.y_max);
    if (!ok_x || !ok_y) {
        return false;
    }
    xpt2046_set_cal(&cal);
    return true;
}

static void redraw_settings(void)
{
    update_bl_label();
    ili9341_fill(COLOR_BLACK);
    draw_header("Настройки");
    draw_button(&s_set_bl_m, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_set_bl_p, COLOR_BLUE, COLOR_WHITE);
    {
        uint16_t tw = ili9341_str_width(s_bl_lbl, 2);
        uint16_t tx = (uint16_t)((TFT_WIDTH - tw) / 2u);
        ili9341_draw_str(tx, 58, s_bl_lbl, COLOR_YELLOW, COLOR_BLACK, 2);
    }
    draw_button(&s_set_cal, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_set_reset, COLOR_ORANGE, COLOR_BLACK);
    draw_button(&s_set_back, COLOR_DKGRAY, COLOR_WHITE);
    set_status("яркость / калибровка тача");
}

static void redraw_cal(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header("Калибровка");
    if (s_cal_step == 0) {
        draw_cross(CAL_MARGIN, CAL_MARGIN, COLOR_WHITE);
        ili9341_draw_str(40, 100, "Нажмите крест", COLOR_YELLOW, COLOR_BLACK, 2);
        ili9341_draw_str(40, 130, "слева сверху", COLOR_CYAN, COLOR_BLACK, 2);
        set_status("точка 1/2");
    } else {
        draw_cross((uint16_t)(TFT_WIDTH - 1u - CAL_MARGIN),
                   (uint16_t)(TFT_HEIGHT - 1u - CAL_MARGIN), COLOR_WHITE);
        ili9341_draw_str(40, 100, "Нажмите крест", COLOR_YELLOW, COLOR_BLACK, 2);
        ili9341_draw_str(40, 130, "справа снизу", COLOR_CYAN, COLOR_BLACK, 2);
        set_status("точка 2/2");
    }
}

static void go_settings(void)
{
    sync_bl_idx(ili9341_get_backlight());
    s_screen = UI_SETTINGS;
    redraw_settings();
}

static void go_cal(void)
{
    s_cal_step = 0;
    s_screen = UI_CAL;
    redraw_cal();
}

static void leave_settings(void)
{
    settings_persist();
    go_home();
}

static void redraw_home(void)
{
    HAL_GPIO_WritePin(TOUCH_CS_PORT, TOUCH_CS_PIN, GPIO_PIN_SET);
    ili9341_fill(COLOR_BLACK);
    draw_header("СНИФФЕР F411");
    draw_button(&s_home_sniff, (s_home_sel == 0) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_scan,  (s_home_sel == 1) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_usb,   (s_home_sel == 2) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_logs,  (s_home_sel == 3) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_set,   (s_home_sel == 4) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
}

static void redraw_sniff_menu(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер");
    draw_button(&s_sniff_can,  (s_sniff_sel == 0) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_sniff_uart, (s_sniff_sel == 1) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_sniff_mb,   (s_sniff_sel == 2) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_sniff_i2c,  (s_sniff_sel == 3) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_sniff_obd,  (s_sniff_sel == 4) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_sniff_back, COLOR_DKGRAY, COLOR_WHITE);
    set_status("KEY: выбор / коротко: вход");
}

static void redraw_sniff_mb(void)
{
    update_mb_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер Modbus");
    if (s_mb_running) {
        draw_sniff_run_bar(s_mb_paused);
        mb_log_draw();
        sniff_set_run_status(s_mb_paused, s_mb_frame_count, "кадров");
    } else {
        draw_mb_setting_btn(&s_smb_baud, s_mb_baud_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_fmt, s_mb_fmt_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_run, s_smb_run_lbl, COLOR_GREEN);
        draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
        ili9341_draw_str(8, 122, "лог: MBLOG.TXT  >TX <RX", COLOR_GRAY, COLOR_BLACK, 1);
        mb_log_draw();
        set_status("настрой и Старт");
    }
}

static void redraw_sniff_uart(void)
{
    update_ua_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер UART");
    if (s_ua_running) {
        draw_sniff_run_bar(s_ua_paused);
        ua_log_draw();
        sniff_set_run_status(s_ua_paused, s_ua_frame_count, "чанков");
    } else {
        draw_mb_setting_btn(&s_smb_baud, s_ua_baud_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_fmt, s_ua_fmt_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_run, s_ua_run_lbl, COLOR_GREEN);
        draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
        ili9341_draw_str(8, 122, "лог: UARTLOG.TXT  PA3 RX", COLOR_GRAY, COLOR_BLACK, 1);
        ua_log_draw();
        set_status("настрой и Старт");
    }
}

static void redraw_sniff_i2c(void)
{
    update_i2_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер I2C");
    if (s_i2_running) {
        draw_sniff_run_bar(s_i2_paused);
        i2_log_draw();
        sniff_set_run_status(s_i2_paused, s_i2_frame_count, "кадров");
    } else {
        draw_mb_setting_btn(&s_smb_baud, s_i2_filt_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_fmt, s_i2_adr_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_run, s_i2_run_lbl, COLOR_GREEN);
        draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
        ili9341_draw_str(8, 122, "лог: I2CLOG.TXT  >TX <RX", COLOR_GRAY, COLOR_BLACK, 1);
        i2_log_draw();
        set_status("фильтр / adr / Старт");
    }
}

static void redraw_sniff_can(void)
{
    update_can_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер CAN");
    if (s_can_running) {
        draw_sniff_run_bar(s_can_paused);
        can_log_draw();
        sniff_set_run_status(s_can_paused, s_can_frame_count, "кадров");
    } else {
        draw_mb_setting_btn(&s_smb_baud, s_can_rate_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_fmt, s_can_filt_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_run, s_can_run_lbl, COLOR_GREEN);
        draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
        ili9341_draw_str(8, 122, "лог: CANLOG.TXT  MCP2515", COLOR_GRAY, COLOR_BLACK, 1);
        can_log_draw();
        set_status("bitrate / фильтр / Старт");
    }
}

static void redraw_sniff_obd(void)
{
    update_obd_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер OBD/UDS");
    if (s_obd_running) {
        draw_sniff_run_bar(s_obd_paused);
        obd_log_draw();
        sniff_set_run_status(s_obd_paused, s_obd_frame_count, "кадров");
    } else {
        draw_mb_setting_btn(&s_smb_baud, s_obd_rate_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_fmt, s_obd_filt_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_run, s_obd_run_lbl, COLOR_GREEN);
        draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
        ili9341_draw_str(8, 122, "лог: OBDLOG.TXT  ISO-TP+UDS", COLOR_GRAY, COLOR_BLACK, 1);
        obd_log_draw();
        set_status("bitrate / OBD|все / Старт");
    }
}

static void redraw_scan_menu(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header("Сканер");
    draw_button(&s_menu_i2c, (s_scan_sel == 0) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_menu_mb,  (s_scan_sel == 1) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_menu_back, COLOR_DKGRAY, COLOR_WHITE);
    set_status("KEY: выбор / коротко: вход");
}

static void redraw_scan_i2c(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header("Сканер I2C");
    draw_button(&s_i2c_scan, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_i2c_back, COLOR_DKGRAY, COLOR_WHITE);
    draw_result_area(148);
}

static void redraw_scan_mb(void)
{
    update_mb_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сканер Modbus");
    draw_mb_setting_btn(&s_mb_baud, s_mb_baud_lbl, COLOR_BLUE);
    draw_mb_setting_btn(&s_mb_fmt, s_mb_fmt_lbl, COLOR_BLUE);
    draw_button(&s_mb_scan, COLOR_ORANGE, COLOR_BLACK);
    draw_button(&s_mb_back, COLOR_DKGRAY, COLOR_WHITE);
    draw_result_area(176);
    set_status("тап: скорость / формат / скан");
}

static void draw_usb_space_lines(const storage_msc_space_t *sp)
{
    char line[48];
    char sz[24];

    ili9341_fill_rect(16, 74, 288, 56, COLOR_BLACK);
    if (sp && sp->ok && sp->total_bytes > 0u) {
        uint32_t used = sp->total_bytes - sp->free_bytes;
        uint8_t pct = (uint8_t)((used * 100u) / sp->total_bytes);
        if (pct > 100u) {
            pct = 100u;
        }

        fmt_size(sz, sizeof(sz), sp->total_bytes);
        snprintf(line, sizeof(line), "Том:  %s", sz);
        ili9341_draw_str(16, 74, line, COLOR_CYAN, COLOR_BLACK, 1);

        fmt_size(sz, sizeof(sz), sp->free_bytes);
        snprintf(line, sizeof(line), "Своб: %s  %u%%", sz, (unsigned)pct);
        ili9341_draw_str(16, 90, line, COLOR_GREEN, COLOR_BLACK, 1);

        /* полоска заполнения */
        const uint16_t bx = 16, by = 108, bw = 288, bh = 14;
        ili9341_fill_rect(bx, by, bw, bh, COLOR_DKGRAY);
        uint16_t fill_w = (uint16_t)(((uint32_t)bw * pct) / 100u);
        if (pct > 0u && fill_w < 2u) {
            fill_w = 2u;
        }
        uint16_t bar_c = COLOR_GREEN;
        if (pct >= 90u) {
            bar_c = COLOR_RED;
        } else if (pct >= 70u) {
            bar_c = COLOR_ORANGE;
        }
        if (fill_w > 0u) {
            ili9341_fill_rect(bx, by, fill_w, bh, bar_c);
        }
        ili9341_fill_rect(bx, by, bw, 1, COLOR_WHITE);
        ili9341_fill_rect(bx, (uint16_t)(by + bh - 1u), bw, 1, COLOR_WHITE);
        ili9341_fill_rect(bx, by, 1, bh, COLOR_WHITE);
        ili9341_fill_rect((uint16_t)(bx + bw - 1u), by, 1, bh, COLOR_WHITE);
    } else {
        ili9341_draw_str(16, 74, "Том:  нет FAT", COLOR_ORANGE, COLOR_BLACK, 1);
        ili9341_draw_str(16, 90, "Своб: —", COLOR_GRAY, COLOR_BLACK, 1);
    }
}

static void refresh_usb_stats(bool force)
{
    storage_msc_space_t sp;
    bool ok = storage_msc_get_space(&sp) && sp.ok;
    uint8_t mounted = usb_msc_is_mounted() ? 1u : 0u;

    bool space_changed = force
        || (ok != (bool)s_usb_space_ok)
        || (ok && (sp.total_bytes != s_usb_total_cached || sp.free_bytes != s_usb_free_cached));

    if (space_changed) {
        s_usb_space_ok = ok ? 1u : 0u;
        s_usb_total_cached = ok ? sp.total_bytes : 0;
        s_usb_free_cached = ok ? sp.free_bytes : 0;
        draw_usb_space_lines(ok ? &sp : NULL);
    }

    if (force || mounted != s_usb_mounted_cached) {
        s_usb_mounted_cached = mounted;
        set_status(mounted ? "USB: смонтирован" : "USB: ожидание ПК");
    }
}

static void redraw_usb(void)
{
    if (s_usb_confirm) {
        redraw_usb_confirm();
        return;
    }

    ili9341_fill(COLOR_BLACK);
    draw_header("USB-накопитель");

    char line[48];
    char sz[24];
    uint32_t flash_total = (uint32_t)W25Q_FLASH_SIZE;

    snprintf(line, sizeof(line), "JEDEC %06lX", (unsigned long)(w25q_jedec_id() & 0xFFFFFFu));
    ili9341_draw_str(16, 40, line, COLOR_YELLOW, COLOR_BLACK, 1);

    fmt_size(sz, sizeof(sz), flash_total);
    snprintf(line, sizeof(line), "Флеш: %s", sz);
    ili9341_draw_str(16, 56, line, COLOR_WHITE, COLOR_BLACK, 1);

    s_usb_space_ok = 0;
    s_usb_total_cached = 0;
    s_usb_free_cached = 0;
    s_usb_mounted_cached = 0xFFu; /* force status update */
    refresh_usb_stats(true);

    ili9341_draw_str(16, 126, usb_msc_diag(), COLOR_YELLOW, COLOR_BLACK, 1);

    draw_button(&s_btn_usb_clr, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_btn_usb_fmt, COLOR_ORANGE, COLOR_BLACK);
    draw_button(&s_btn_usb_back, COLOR_DKGRAY, COLOR_WHITE);
}

static void do_scan_i2c(void)
{
    led_blink(1);
    draw_button(&s_i2c_scan, COLOR_ORANGE, COLOR_BLACK);
    set_status("Скан I2C...");

    uint8_t found[32];
    uint8_t n = 0;
    if (scan_i2c_run(0x08, 0x77, found, &n, (uint8_t)sizeof(found))) {
        char list[96];
        format_addrs(list, sizeof(list), found, n, true);
        snprintf(s_result, sizeof(s_result), "n=%u: %s", (unsigned)n, list);
    } else {
        snprintf(s_result, sizeof(s_result), "ошибка");
    }
    draw_button(&s_i2c_scan, COLOR_BLUE, COLOR_WHITE);
    draw_result_area(148);
    set_status("готово");
    led_blink(2);
}

static void do_scan_modbus(void)
{
    led_blink(1);
    apply_mb_settings();
    draw_button(&s_mb_scan, COLOR_ORANGE, COLOR_BLACK);
    set_status("Скан Modbus...");

    uint8_t found[32];
    uint8_t n = 0;
    if (scan_modbus_run(1, 32, 50, found, &n, (uint8_t)sizeof(found))) {
        char list[96];
        format_addrs(list, sizeof(list), found, n, false);
        snprintf(s_result, sizeof(s_result), "n=%u: %s", (unsigned)n, list);
    } else {
        snprintf(s_result, sizeof(s_result), "ошибка");
    }
    sniff_app_uart_restart();
    draw_button(&s_mb_scan, COLOR_ORANGE, COLOR_BLACK);
    draw_result_area(176);
    set_status("готово");
    led_blink(2);
}

static void cycle_mb_baud(void)
{
    if (s_screen == UI_SNIFF_UART) {
        if (s_ua_running) {
            set_status("сначала Стоп");
            return;
        }
        /* 0..COUNT-1, затем AUTO */
        s_ua_baud_idx = (uint8_t)((s_ua_baud_idx + 1u) % (MB_BAUD_COUNT + 1u));
        if (!baud_is_auto(s_ua_baud_idx)) {
            apply_ua_settings();
        }
        update_ua_labels();
        draw_mb_setting_btn(&s_smb_baud, s_ua_baud_lbl, COLOR_BLUE);
        set_status(s_ua_baud_lbl);
        return;
    }
    if (s_mb_running) {
        set_status("сначала Стоп");
        return;
    }
    s_mb_baud_idx = (uint8_t)((s_mb_baud_idx + 1u) % (MB_BAUD_COUNT + 1u));
    if (!baud_is_auto(s_mb_baud_idx)) {
        apply_mb_settings();
    }
    update_mb_labels();
    if (s_screen == UI_SCAN_MB) {
        /* сканер без AUTO — откат */
        if (baud_is_auto(s_mb_baud_idx)) {
            s_mb_baud_idx = baud_index_of(SNIFF_RS485_BAUD);
            apply_mb_settings();
            update_mb_labels();
        }
        draw_mb_setting_btn(&s_mb_baud, s_mb_baud_lbl, COLOR_BLUE);
    } else if (s_screen == UI_SNIFF_MB) {
        draw_mb_setting_btn(&s_smb_baud, s_mb_baud_lbl, COLOR_BLUE);
    }
    set_status(s_mb_baud_lbl);
}

static void cycle_mb_fmt(void)
{
    if (s_screen == UI_SNIFF_UART) {
        if (s_ua_running) {
            set_status("сначала Стоп");
            return;
        }
        s_ua_fmt_idx = (uint8_t)((s_ua_fmt_idx + 1u) % 4u);
        apply_ua_settings();
        update_ua_labels();
        draw_mb_setting_btn(&s_smb_fmt, s_ua_fmt_lbl, COLOR_BLUE);
        set_status(s_ua_fmt_lbl);
        return;
    }
    if (s_mb_running) {
        set_status("сначала Стоп");
        return;
    }
    s_mb_fmt_idx = (uint8_t)((s_mb_fmt_idx + 1u) % 4u);
    apply_mb_settings();
    update_mb_labels();
    if (s_screen == UI_SCAN_MB) {
        draw_mb_setting_btn(&s_mb_fmt, s_mb_fmt_lbl, COLOR_BLUE);
    } else if (s_screen == UI_SNIFF_MB) {
        draw_mb_setting_btn(&s_smb_fmt, s_mb_fmt_lbl, COLOR_BLUE);
    }
    set_status(s_mb_fmt_lbl);
}

static void handle_key(void)
{
    static uint8_t prev = 1;
    static uint8_t cand = 1;
    static uint32_t cand_ms;
    uint8_t raw = (HAL_GPIO_ReadPin(SNIFF_KEY_PORT, SNIFF_KEY_PIN) == GPIO_PIN_SET) ? 1u : 0u;
    uint32_t t = HAL_GetTick();

    if (raw != cand) {
        cand = raw;
        cand_ms = t;
        return;
    }
    if ((t - cand_ms) < 25u) {
        return;
    }

    uint8_t now_lvl = cand;
    if (prev == now_lvl) {
        return;
    }

    if (prev == 1 && now_lvl == 0) {
        s_last_key_ms = t;
    } else if (prev == 0 && now_lvl == 1) {
        uint32_t held = t - s_last_key_ms;
        if (held > 40 && held < 800) {
            led_blink(1);
            if (s_screen == UI_HOME) {
                if (s_home_sel == 0) {
                    go_sniff_menu();
                } else if (s_home_sel == 1) {
                    go_scan_menu();
                } else if (s_home_sel == 2) {
                    go_usb();
                } else if (s_home_sel == 3) {
                    go_log_list();
                } else {
                    go_settings();
                }
            } else if (s_screen == UI_LOG_LIST) {
                go_log_view(s_log_list_sel);
            } else if (s_screen == UI_LOG_VIEW) {
                log_view_page_down();
                redraw_log_view();
            } else if (s_screen == UI_SETTINGS) {
                leave_settings();
            } else if (s_screen == UI_CAL) {
                go_settings();
            } else if (s_screen == UI_SNIFF_MENU) {
                go_sniff_iface((sniff_iface_t)s_sniff_sel);
            } else if (s_screen == UI_SNIFF_MB) {
                mb_sniff_toggle();
            } else if (s_screen == UI_SNIFF_UART) {
                ua_sniff_toggle();
            } else if (s_screen == UI_SNIFF_I2C) {
                i2_sniff_toggle();
            } else if (s_screen == UI_SNIFF_CAN) {
                can_sniff_toggle();
            } else if (s_screen == UI_SNIFF_OBD) {
                obd_sniff_toggle();
            } else if (s_screen == UI_USB) {
                if (s_usb_confirm) {
                    s_usb_confirm = 0;
                    redraw_usb();
                } else {
                    go_home();
                }
            } else if (s_screen == UI_SCAN_MENU) {
                if (s_scan_sel == 0) {
                    go_scan_i2c();
                } else {
                    go_scan_mb();
                }
            } else if (s_screen == UI_SCAN_I2C) {
                do_scan_i2c();
            } else if (s_screen == UI_SCAN_MB) {
                do_scan_modbus();
            }
        } else if (held >= 800) {
            if (s_screen == UI_HOME) {
                s_home_sel = (uint8_t)((s_home_sel + 1u) % 5u);
                redraw_home();
                led_blink(3);
            } else if (s_screen == UI_LOG_LIST) {
                s_log_list_sel = (uint8_t)((s_log_list_sel + 1u) % (uint8_t)LOG_FILE_COUNT);
                redraw_log_list();
                led_blink(3);
            } else if (s_screen == UI_LOG_VIEW) {
                go_log_list();
                led_blink(2);
            } else if (s_screen == UI_SETTINGS || s_screen == UI_CAL) {
                leave_settings();
                led_blink(2);
            } else if (s_screen == UI_SNIFF_MENU) {
                s_sniff_sel = (uint8_t)((s_sniff_sel + 1u) % 5u);
                redraw_sniff_menu();
                led_blink(3);
            } else if (s_screen == UI_SNIFF_MB ||
                       s_screen == UI_SNIFF_UART || s_screen == UI_SNIFF_I2C ||
                       s_screen == UI_SNIFF_CAN || s_screen == UI_SNIFF_OBD) {
                go_sniff_menu();
                led_blink(2);
            } else if (s_screen == UI_SCAN_MENU) {
                s_scan_sel = (uint8_t)((s_scan_sel + 1u) % 2u);
                redraw_scan_menu();
                led_blink(3);
            } else if (s_screen == UI_SCAN_I2C || s_screen == UI_SCAN_MB) {
                go_scan_menu();
                led_blink(2);
            } else {
                go_home();
                led_blink(2);
            }
        }
    }
    prev = now_lvl;
}

static void handle_touch(uint16_t x, uint16_t y)
{
    if (s_screen == UI_HOME) {
        if (hit(&s_home_sniff, x, y)) {
            s_home_sel = 0;
            go_sniff_menu();
        } else if (hit(&s_home_scan, x, y)) {
            s_home_sel = 1;
            go_scan_menu();
        } else if (hit(&s_home_usb, x, y)) {
            s_home_sel = 2;
            go_usb();
        } else if (hit(&s_home_logs, x, y)) {
            s_home_sel = 3;
            go_log_list();
        } else if (hit(&s_home_set, x, y)) {
            s_home_sel = 4;
            go_settings();
        }
        return;
    }

    if (s_screen == UI_LOG_LIST) {
        for (uint8_t i = 0; i < (uint8_t)LOG_FILE_COUNT; i++) {
            if (hit(&s_log_items[i], x, y)) {
                s_log_list_sel = i;
                go_log_view(i);
                return;
            }
        }
        if (hit(&s_log_back, x, y)) {
            go_home();
        }
        return;
    }

    if (s_screen == UI_LOG_VIEW) {
        if (hit(&s_log_up, x, y)) {
            log_view_page_up();
            redraw_log_view();
        } else if (hit(&s_log_dn, x, y)) {
            log_view_page_down();
            redraw_log_view();
        } else if (hit(&s_log_end, x, y)) {
            log_view_goto_end();
            redraw_log_view();
        } else if (hit(&s_log_vbk, x, y)) {
            go_log_list();
        }
        return;
    }

    if (s_screen == UI_SETTINGS) {
        if (hit(&s_set_bl_m, x, y)) {
            bl_step(-1);
        } else if (hit(&s_set_bl_p, x, y)) {
            bl_step(1);
        } else if (hit(&s_set_cal, x, y)) {
            go_cal();
        } else if (hit(&s_set_reset, x, y)) {
            xpt2046_reset_cal();
            set_status("калибровка сброшена");
            led_blink(2);
        } else if (hit(&s_set_back, x, y)) {
            leave_settings();
        }
        return;
    }

    if (s_screen == UI_SNIFF_MENU) {
        if (hit(&s_sniff_can, x, y)) {
            go_sniff_iface(SNIFF_IF_CAN);
        } else if (hit(&s_sniff_uart, x, y)) {
            go_sniff_iface(SNIFF_IF_UART);
        } else if (hit(&s_sniff_mb, x, y)) {
            go_sniff_iface(SNIFF_IF_MB);
        } else if (hit(&s_sniff_i2c, x, y)) {
            go_sniff_iface(SNIFF_IF_I2C);
        } else if (hit(&s_sniff_obd, x, y)) {
            go_sniff_iface(SNIFF_IF_OBD);
        } else if (hit(&s_sniff_back, x, y)) {
            go_home();
        }
        return;
    }

    if (s_screen == UI_SNIFF_MB) {
        if (s_mb_running) {
            if (hit(&s_run_stop, x, y)) {
                mb_sniff_toggle();
            } else if (hit(&s_run_pause, x, y)) {
                mb_sniff_toggle_pause();
            } else if (hit(&s_run_clear, x, y)) {
                mb_sniff_clear_view();
            }
        } else if (hit(&s_smb_baud, x, y)) {
            cycle_mb_baud();
        } else if (hit(&s_smb_fmt, x, y)) {
            cycle_mb_fmt();
        } else if (hit(&s_smb_run, x, y)) {
            mb_sniff_toggle();
        } else if (hit(&s_smb_back, x, y)) {
            go_sniff_menu();
        }
        return;
    }

    if (s_screen == UI_SNIFF_UART) {
        if (s_ua_running) {
            if (hit(&s_run_stop, x, y)) {
                ua_sniff_toggle();
            } else if (hit(&s_run_pause, x, y)) {
                ua_sniff_toggle_pause();
            } else if (hit(&s_run_clear, x, y)) {
                ua_sniff_clear_view();
            }
        } else if (hit(&s_smb_baud, x, y)) {
            cycle_mb_baud();
        } else if (hit(&s_smb_fmt, x, y)) {
            cycle_mb_fmt();
        } else if (hit(&s_smb_run, x, y)) {
            ua_sniff_toggle();
        } else if (hit(&s_smb_back, x, y)) {
            go_sniff_menu();
        }
        return;
    }

    if (s_screen == UI_SNIFF_I2C) {
        if (s_i2_running) {
            if (hit(&s_run_stop, x, y)) {
                i2_sniff_toggle();
            } else if (hit(&s_run_pause, x, y)) {
                i2_sniff_toggle_pause();
            } else if (hit(&s_run_clear, x, y)) {
                i2_sniff_clear_view();
            }
        } else if (hit(&s_smb_baud, x, y)) {
            cycle_i2_filter();
        } else if (hit(&s_smb_fmt, x, y)) {
            cycle_i2_adr_fmt();
        } else if (hit(&s_smb_run, x, y)) {
            i2_sniff_toggle();
        } else if (hit(&s_smb_back, x, y)) {
            go_sniff_menu();
        }
        return;
    }

    if (s_screen == UI_SNIFF_CAN) {
        if (s_can_running) {
            if (hit(&s_run_stop, x, y)) {
                can_sniff_toggle();
            } else if (hit(&s_run_pause, x, y)) {
                can_sniff_toggle_pause();
            } else if (hit(&s_run_clear, x, y)) {
                can_sniff_clear_view();
            }
        } else if (hit(&s_smb_baud, x, y)) {
            cycle_can_rate();
        } else if (hit(&s_smb_fmt, x, y)) {
            cycle_can_filt();
        } else if (hit(&s_smb_run, x, y)) {
            can_sniff_toggle();
        } else if (hit(&s_smb_back, x, y)) {
            go_sniff_menu();
        }
        return;
    }

    if (s_screen == UI_SNIFF_OBD) {
        if (s_obd_running) {
            if (hit(&s_run_stop, x, y)) {
                obd_sniff_toggle();
            } else if (hit(&s_run_pause, x, y)) {
                obd_sniff_toggle_pause();
            } else if (hit(&s_run_clear, x, y)) {
                obd_sniff_clear_view();
            }
        } else if (hit(&s_smb_baud, x, y)) {
            cycle_obd_rate();
        } else if (hit(&s_smb_fmt, x, y)) {
            cycle_obd_filt();
        } else if (hit(&s_smb_run, x, y)) {
            obd_sniff_toggle();
        } else if (hit(&s_smb_back, x, y)) {
            go_sniff_menu();
        }
        return;
    }

    if (s_screen == UI_USB) {
        if (s_usb_confirm) {
            if (hit(&s_btn_yes, x, y)) {
                if (s_usb_confirm == 2) {
                    do_usb_clear_logs();
                } else {
                    do_usb_format();
                }
            } else if (hit(&s_btn_no, x, y)) {
                s_usb_confirm = 0;
                redraw_usb();
            }
            return;
        }
        if (hit(&s_btn_usb_clr, x, y)) {
            s_usb_confirm = 2;
            redraw_usb_confirm();
        } else if (hit(&s_btn_usb_fmt, x, y)) {
            s_usb_confirm = 1;
            redraw_usb_confirm();
        } else if (hit(&s_btn_usb_back, x, y)) {
            go_home();
        }
        return;
    }

    if (s_screen == UI_SCAN_MENU) {
        if (hit(&s_menu_i2c, x, y)) {
            s_scan_sel = 0;
            go_scan_i2c();
        } else if (hit(&s_menu_mb, x, y)) {
            s_scan_sel = 1;
            go_scan_mb();
        } else if (hit(&s_menu_back, x, y)) {
            go_home();
        }
        return;
    }

    if (s_screen == UI_SCAN_I2C) {
        if (hit(&s_i2c_scan, x, y)) {
            do_scan_i2c();
        } else if (hit(&s_i2c_back, x, y)) {
            go_scan_menu();
        }
        return;
    }

    if (s_screen == UI_SCAN_MB) {
        if (hit(&s_mb_baud, x, y)) {
            cycle_mb_baud();
        } else if (hit(&s_mb_fmt, x, y)) {
            cycle_mb_fmt();
        } else if (hit(&s_mb_scan, x, y)) {
            do_scan_modbus();
        } else if (hit(&s_mb_back, x, y)) {
            go_scan_menu();
        }
    }
}

bool ui_init(void)
{
    SNIFF_LED_OFF();
    HAL_GPIO_WritePin(TOUCH_CS_PORT, TOUCH_CS_PIN, GPIO_PIN_SET);

    if (!ili9341_init()) {
        return false;
    }

    s_screen = UI_HOME;
    s_home_sel = 0;
    s_scan_sel = 0;
    s_sniff_sel = 0;
    s_usb_confirm = 0;
    s_mb_baud_idx = baud_index_of(SNIFF_RS485_BAUD);
    s_mb_fmt_idx = (uint8_t)SNIFF_UART_8N1;
    s_mb_running = 0;
    s_mb_paused = 0;
    s_mb_channels_saved = 0;
    mb_log_clear();
    s_ua_baud_idx = baud_index_of(SNIFF_USART_BAUD);
    s_ua_fmt_idx = (uint8_t)SNIFF_UART_8N1;
    s_ua_running = 0;
    s_ua_paused = 0;
    s_ua_channels_saved = 0;
    ua_log_clear();
    s_i2_filter = 0;
    s_i2_adr_fmt = 0;
    s_i2_running = 0;
    s_i2_paused = 0;
    s_i2_channels_saved = 0;
    i2_log_clear();
    s_can_rate_idx = can_rate_index_of(SNIFF_CAN_BITRATE);
    s_can_filt = 0;
    s_can_running = 0;
    s_can_paused = 0;
    s_can_channels_saved = 0;
    can_log_clear();
    s_obd_rate_idx = 1; /* 500k */
    s_obd_filt = 0;
    s_obd_running = 0;
    s_obd_paused = 0;
    s_obd_channels_saved = 0;
    obd_log_clear();
    s_last_touch_ms = 0;
    s_last_status_ms = 0;
    s_last_key_ms = 0;
    snprintf(s_result, sizeof(s_result), "—");

    {
        ui_settings_t st;
        (void)ui_settings_load(&st);
        ili9341_set_backlight(st.brightness);
        sync_bl_idx(st.brightness);
        (void)xpt2046_init();
        xpt2046_set_cal(&st.cal);
        xpt2046_enable(true);
    }

    redraw_home();
    led_blink(2);
    return true;
}

void ui_poll(void)
{
    uint32_t now = HAL_GetTick();

    if (s_screen == UI_USB) {
        usb_msc_poll();
        if (now - s_last_status_ms > 2500 && !s_usb_confirm && usb_msc_is_active()) {
            s_last_status_ms = now;
            refresh_usb_stats(false);
        }
    }

    /* Авто baud: смена скорости пока не lock */
    if (s_mb_running && baud_is_auto(s_mb_baud_idx) && !auto_baud_locked(&s_mb_auto)) {
        if (auto_baud_poll(&s_mb_auto, now)) {
            apply_mb_settings();
            update_mb_labels();
        }
    }
    if (s_ua_running && baud_is_auto(s_ua_baud_idx) && !auto_baud_locked(&s_ua_auto)) {
        if (auto_baud_poll(&s_ua_auto, now)) {
            apply_ua_settings();
            update_ua_labels();
        }
    }

    handle_key();

    /* Обновление лога и статуса сниффера */
    if (s_screen == UI_SNIFF_MB && s_mb_running) {
        bool need_st = (now - s_last_status_ms > 1000u);
        if (s_mb_log.dirty) {
            mb_log_draw();
            need_st = true;
        }
        if (need_st) {
            s_last_status_ms = now;
            sniff_set_run_status(s_mb_paused, s_mb_frame_count, "кадров");
        }
    }
    if (s_screen == UI_SNIFF_UART && s_ua_running) {
        bool need_st = (now - s_last_status_ms > 1000u);
        if (s_ua_log.dirty) {
            ua_log_draw();
            need_st = true;
        }
        if (need_st) {
            s_last_status_ms = now;
            sniff_set_run_status(s_ua_paused, s_ua_frame_count, "чанков");
        }
    }
    if (s_screen == UI_SNIFF_I2C && s_i2_running) {
        bool need_st = (now - s_last_status_ms > 1000u);
        if (s_i2_log.dirty) {
            i2_log_draw();
            need_st = true;
        }
        if (need_st) {
            s_last_status_ms = now;
            sniff_set_run_status(s_i2_paused, s_i2_frame_count, "кадров");
        }
    }
    if (s_screen == UI_SNIFF_CAN && s_can_running) {
        bool need_st = (now - s_last_status_ms > 1000u);
        if (s_can_log.dirty) {
            can_log_draw();
            need_st = true;
        }
        if (need_st) {
            s_last_status_ms = now;
            sniff_set_run_status(s_can_paused, s_can_frame_count, "кадров");
        }
    }
    if (s_screen == UI_SNIFF_OBD && s_obd_running) {
        bool need_st = (now - s_last_status_ms > 1000u);
        if (s_obd_log.dirty) {
            obd_log_draw();
            need_st = true;
        }
        if (need_st) {
            s_last_status_ms = now;
            sniff_set_run_status(s_obd_paused, s_obd_frame_count, "кадров");
        }
    }

    static uint32_t s_last_poll_ms;
    static uint8_t s_touch_held;

    if (now - s_last_poll_ms < 40) {
        return;
    }
    s_last_poll_ms = now;

    if (s_screen == UI_CAL) {
        uint16_t rx = 0, ry = 0;
        if (!xpt2046_read_raw(&rx, &ry)) {
            s_touch_held = 0;
            return;
        }
        if (s_touch_held) {
            return;
        }
        if (now - s_last_touch_ms < 350) {
            return;
        }
        s_touch_held = 1;
        s_last_touch_ms = now;
        if (s_cal_step == 0) {
            s_cal_rx0 = rx;
            s_cal_ry0 = ry;
            s_cal_step = 1;
            redraw_cal();
            led_blink(1);
        } else {
            if (apply_cal_points(s_cal_rx0, s_cal_ry0, rx, ry)) {
                settings_persist();
                go_settings();
                set_status("калибровка OK");
                led_blink(2);
            } else {
                s_cal_step = 0;
                redraw_cal();
                set_status("ошибка — повторите");
                led_blink(4);
            }
        }
        return;
    }

    uint16_t x = 0, y = 0;
    if (!xpt2046_read(&x, &y)) {
        s_touch_held = 0;
        return;
    }

    /* Только фронт касания — удержание / шум не кликают повторно */
    if (s_touch_held) {
        return;
    }
    if (now - s_last_touch_ms < 200) {
        return;
    }

    s_touch_held = 1;
    s_last_touch_ms = now;
    handle_touch(x, y);
}
