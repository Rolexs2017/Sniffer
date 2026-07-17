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
#include "w25q128.h"
#include "main.h"
#include <stdio.h>
#include <string.h>

typedef enum {
    UI_HOME = 0,
    UI_SNIFF_MENU,
    UI_SNIFF_IFACE,
    UI_SNIFF_MB,
    UI_SNIFF_UART,
    UI_SNIFF_I2C,
    UI_SNIFF_CAN,
    UI_SNIFF_OBD,
    UI_SCAN_MENU,
    UI_SCAN_I2C,
    UI_SCAN_MB,
    UI_USB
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

static const btn_t s_home_sniff = { 10,  48, 300, 44, "Сниффер" };
static const btn_t s_home_scan  = { 10, 100, 300, 44, "Сканер" };
static const btn_t s_home_usb   = { 10, 152, 300, 44, "USB-накопитель" };

static const btn_t s_sniff_can  = { 10,  40, 145, 36, "CAN" };
static const btn_t s_sniff_uart = { 165, 40, 145, 36, "UART" };
static const btn_t s_sniff_mb   = { 10,  80, 145, 36, "Modbus" };
static const btn_t s_sniff_i2c  = { 165, 80, 145, 36, "I2C" };
static const btn_t s_sniff_obd  = { 10, 120, 300, 36, "OBD (CAN)" };
static const btn_t s_sniff_back = { 10, 160, 300, 36, "Назад" };

/* Сниффер Modbus */
static const btn_t s_smb_baud = { 10,  40, 145, 32, NULL };
static const btn_t s_smb_fmt  = { 165, 40, 145, 32, NULL };
static const btn_t s_smb_run  = { 10,  80, 145, 36, NULL };
static const btn_t s_smb_back = { 165, 80, 145, 36, "Назад" };

static const btn_t s_menu_i2c = { 10,  48, 300, 44, "I2C" };
static const btn_t s_menu_mb  = { 10, 100, 300, 44, "Modbus RTU" };
static const btn_t s_menu_back = { 10, 152, 300, 36, "Назад" };

static const btn_t s_i2c_scan = { 10,  88, 300, 40, "Сканировать" };
static const btn_t s_i2c_back = { 10, 136, 300, 36, "Назад" };

static const btn_t s_mb_baud = { 10,  44, 300, 36, NULL }; /* label dynamic */
static const btn_t s_mb_fmt  = { 10,  88, 300, 36, NULL };
static const btn_t s_mb_scan = { 10, 132, 145, 36, "Скан" };
static const btn_t s_mb_back = { 165, 132, 145, 36, "Назад" };

static const btn_t s_btn_back = { 10, 168, 300, 36, "Назад" };

static const btn_t s_btn_usb_fmt  = { 10,  152, 145, 36, "Формат" };
static const btn_t s_btn_usb_back = { 165, 152, 145, 36, "Назад" };
static const btn_t s_btn_yes = { 10,  130, 145, 40, "Да" };
static const btn_t s_btn_no  = { 165, 130, 145, 40, "Нет" };

static const uint32_t s_mb_bauds[] = { 9600u, 19200u, 38400u, 57600u, 115200u };
#define MB_BAUD_COUNT  (sizeof(s_mb_bauds) / sizeof(s_mb_bauds[0]))

static const uint32_t s_can_rates[] = { 1000000u, 500000u, 250000u, 125000u, 100000u };
#define CAN_RATE_COUNT (sizeof(s_can_rates) / sizeof(s_can_rates[0]))

static ui_screen_t s_screen;
static uint8_t s_home_sel; /* KEY highlight 0..2 */
static uint8_t s_scan_sel; /* KEY: 0=I2C 1=MB на меню сканера */
static uint8_t s_sniff_sel; /* KEY: 0..4 CAN/UART/Modbus/I2C/OBD */
static sniff_iface_t s_sniff_iface;
static uint8_t s_usb_confirm;
static uint8_t s_mb_baud_idx;
static uint8_t s_mb_fmt_idx;
static uint8_t s_mb_running;
static uint8_t s_mb_channels_saved;
static uint16_t s_mb_frame_count;
static uint8_t s_mb_log_dirty;

static uint8_t s_ua_baud_idx;
static uint8_t s_ua_fmt_idx;
static uint8_t s_ua_running;
static uint8_t s_ua_channels_saved;
static uint16_t s_ua_frame_count;
static uint8_t s_ua_log_dirty;
#define UA_LOG_LINES 4
#define UA_LOG_COLS  40
static char s_ua_log[UA_LOG_LINES][UA_LOG_COLS];
static uint8_t s_ua_log_count;
static char s_ua_baud_lbl[28];
static char s_ua_fmt_lbl[20];
static char s_ua_run_lbl[12];

/* Сниффер I2C */
static uint8_t s_i2_filter;   /* 0=все 1=W 2=R */
static uint8_t s_i2_adr_fmt;  /* 0=HEX 1=DEC */
static uint8_t s_i2_running;
static uint8_t s_i2_channels_saved;
static uint16_t s_i2_frame_count;
static uint8_t s_i2_log_dirty;
#define I2_LOG_LINES 4
#define I2_LOG_COLS  40
static char s_i2_log[I2_LOG_LINES][I2_LOG_COLS];
static uint8_t s_i2_log_count;
static char s_i2_filt_lbl[20];
static char s_i2_adr_lbl[16];
static char s_i2_run_lbl[12];

/* Сниффер CAN */
static uint8_t s_can_rate_idx;
static uint8_t s_can_filt; /* 0=все 1=STD 2=EXT */
static uint8_t s_can_running;
static uint8_t s_can_channels_saved;
static uint16_t s_can_frame_count;
static uint8_t s_can_log_dirty;
#define CAN_LOG_LINES 4
#define CAN_LOG_COLS  40
static char s_can_log[CAN_LOG_LINES][CAN_LOG_COLS];
static uint8_t s_can_log_count;
static char s_can_rate_lbl[24];
static char s_can_filt_lbl[16];
static char s_can_run_lbl[12];

/* Сниффер OBD (CAN) */
static uint8_t s_obd_rate_idx;
static uint8_t s_obd_filt; /* 0=OBD IDs 1=все */
static uint8_t s_obd_running;
static uint8_t s_obd_channels_saved;
static uint16_t s_obd_frame_count;
static uint8_t s_obd_log_dirty;
#define OBD_LOG_LINES 4
#define OBD_LOG_COLS  40
static char s_obd_log[OBD_LOG_LINES][OBD_LOG_COLS];
static uint8_t s_obd_log_count;
static char s_obd_rate_lbl[24];
static char s_obd_filt_lbl[16];
static char s_obd_run_lbl[12];

#define MB_LOG_LINES 4
#define MB_LOG_COLS  40
static char s_mb_log[MB_LOG_LINES][MB_LOG_COLS];
static uint8_t s_mb_log_count;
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

static void draw_footer(void)
{
    ili9341_fill_rect(0, 210, TFT_WIDTH, 30, COLOR_DKGRAY);
    ili9341_draw_str(8, 218, s_status, COLOR_CYAN, COLOR_DKGRAY, 1);
}

static void set_status(const char *s)
{
    char next[sizeof(s_status)];
    snprintf(next, sizeof(next), "%s", s ? s : "");
    if (strcmp(s_status, next) == 0) {
        return;
    }
    memcpy(s_status, next, sizeof(s_status));
    draw_footer();
}

static void draw_result_area(uint16_t y)
{
    ili9341_fill_rect(10, y, 300, 40, COLOR_BLACK);
    ili9341_draw_str(10, y, "Результат:", COLOR_GRAY, COLOR_BLACK, 1);
    ili9341_draw_str(10, (uint16_t)(y + 16), s_result, COLOR_YELLOW, COLOR_BLACK, 1);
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
static void redraw_sniff_iface(void);
static void redraw_sniff_mb(void);
static void redraw_sniff_uart(void);
static void redraw_sniff_i2c(void);
static void redraw_sniff_can(void);
static void redraw_sniff_obd(void);
static void redraw_scan_menu(void);
static void redraw_scan_i2c(void);
static void redraw_scan_mb(void);
static void redraw_usb(void);
static void mb_sniff_stop(void);
static void ua_sniff_stop(void);
static void i2_sniff_stop(void);
static void can_sniff_stop(void);
static void obd_sniff_stop(void);

static const char *sniff_iface_title(sniff_iface_t iface)
{
    switch (iface) {
    case SNIFF_IF_CAN:  return "CAN";
    case SNIFF_IF_UART: return "UART";
    case SNIFF_IF_MB:   return "Modbus";
    case SNIFF_IF_I2C:  return "I2C";
    case SNIFF_IF_OBD:  return "OBD";
    default:            return "Сниффер";
    }
}

static const char *sniff_iface_hint(sniff_iface_t iface)
{
    switch (iface) {
    case SNIFF_IF_CAN:  return "MCP2515 SPI1";
    case SNIFF_IF_UART: return "USART2";
    case SNIFF_IF_MB:   return "RS485 USART6";
    case SNIFF_IF_I2C:  return "PB6 SCL / PB7 SDA";
    case SNIFF_IF_OBD:  return "ISO15765 CAN 7E0-7EF";
    default:            return "";
    }
}

static uint8_t baud_index_of(uint32_t baud)
{
    for (uint8_t i = 0; i < MB_BAUD_COUNT; i++) {
        if (s_mb_bauds[i] == baud) {
            return i;
        }
    }
    return (uint8_t)(MB_BAUD_COUNT - 1u); /* 115200 */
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
    sniff_app_set_rs485_config(s_mb_bauds[s_mb_baud_idx], s_mb_fmt_idx);
}

static void apply_ua_settings(void)
{
    sniff_app_set_usart_config(s_mb_bauds[s_ua_baud_idx], s_ua_fmt_idx);
}

static void update_mb_labels(void)
{
    snprintf(s_mb_baud_lbl, sizeof(s_mb_baud_lbl), "%lu бод",
             (unsigned long)s_mb_bauds[s_mb_baud_idx]);
    snprintf(s_mb_fmt_lbl, sizeof(s_mb_fmt_lbl), "%s",
             sniff_uart_format_name((sniff_uart_format_t)s_mb_fmt_idx));
    snprintf(s_smb_run_lbl, sizeof(s_smb_run_lbl), "%s",
             s_mb_running ? "Стоп" : "Старт");
}

static void update_ua_labels(void)
{
    snprintf(s_ua_baud_lbl, sizeof(s_ua_baud_lbl), "%lu бод",
             (unsigned long)s_mb_bauds[s_ua_baud_idx]);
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

static void mb_log_clear(void)
{
    memset(s_mb_log, 0, sizeof(s_mb_log));
    s_mb_log_count = 0;
    s_mb_frame_count = 0;
    s_mb_log_dirty = 1;
}

static void mb_log_push(const char *line)
{
    if (s_mb_log_count < MB_LOG_LINES) {
        snprintf(s_mb_log[s_mb_log_count], MB_LOG_COLS, "%s", line);
        s_mb_log_count++;
    } else {
        for (uint8_t i = 1; i < MB_LOG_LINES; i++) {
            memcpy(s_mb_log[i - 1], s_mb_log[i], MB_LOG_COLS);
        }
        snprintf(s_mb_log[MB_LOG_LINES - 1], MB_LOG_COLS, "%s", line);
    }
    s_mb_log_dirty = 1;
}

static void mb_log_draw(void)
{
    ili9341_fill_rect(8, 136, 304, 68, COLOR_BLACK);
    for (uint8_t i = 0; i < s_mb_log_count; i++) {
        uint16_t color = COLOR_GRAY;
        if (s_mb_log[i][0] == '>') {
            color = COLOR_CYAN;
        } else if (s_mb_log[i][0] == '<') {
            color = COLOR_GREEN;
        } else if (s_mb_log[i][0] == '!') {
            color = COLOR_RED;
        }
        ili9341_draw_str(8, (uint16_t)(136 + i * 16), s_mb_log[i], color, COLOR_BLACK, 1);
    }
    s_mb_log_dirty = 0;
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

    /* Экран: кратко */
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

    if (len >= 2) {
        snprintf(line, sizeof(line), "%c%s %02X FC%02X n=%u",
                 mark, tag, info.addr, info.fc, (unsigned)info.len);
    } else {
        snprintf(line, sizeof(line), "%c%s n=%u", mark, tag, (unsigned)len);
    }
    mb_log_push(line);

    /* Файл: только валидные REQ/RSP */
    if ((info.dir != MB_DIR_REQ && info.dir != MB_DIR_RSP) || len < 4 || !storage_log_is_open()) {
        return;
    }

    char file_line[192];
    char data_hex[128];
    uint16_t dlen = (uint16_t)(len - 4u); /* без addr, cmd, crc */
    uint16_t max_d = (uint16_t)((sizeof(data_hex) - 1u) / 2u);
    if (dlen > max_d) {
        dlen = max_d;
    }
    data_hex[0] = 0;
    for (uint16_t i = 0; i < dlen; i++) {
        snprintf(&data_hex[i * 2u], 3, "%02X", data[2u + i]);
    }

    snprintf(file_line, sizeof(file_line),
             "%s ( adr - %03u, cmd -%02X, datd - %s, CRC - %02X%02X)\r\n",
             tag,
             (unsigned)info.addr,
             info.fc,
             data_hex,
             data[len - 2u],
             data[len - 1u]);
    (void)storage_log_write(file_line, (uint16_t)strlen(file_line));
}

static void mb_sniff_stop(void)
{
    if (!s_mb_running) {
        sniff_rs485_set_frame_hook(NULL);
        (void)storage_log_end();
        return;
    }
    s_mb_running = 0;
    sniff_rs485_set_frame_hook(NULL);
    (void)storage_log_end();
    sniff_app_set_channels(s_mb_channels_saved ? s_mb_channels_saved : SNIFF_DEFAULT_CHANNELS);
    update_mb_labels();
}

static void mb_sniff_start(void)
{
    apply_mb_settings();
    mb_rtu_reset();
    if (!s_mb_running) {
        s_mb_channels_saved = sniff_app_channels();
    }
    if (!storage_log_begin("MBLOG.TXT")) {
        set_status("ошибка файла лога");
        return;
    }
    sniff_app_set_channels(SNIFF_CH_RS485);
    sniff_rs485_set_frame_hook(on_mb_rs485_frame);
    s_mb_running = 1;
    update_mb_labels();
}

static void mb_sniff_toggle(void)
{
    if (s_mb_running) {
        mb_sniff_stop();
        if (s_screen == UI_SNIFF_MB) {
            draw_mb_setting_btn(&s_smb_run, s_smb_run_lbl, COLOR_GREEN);
            set_status("остановлено");
        }
    } else {
        mb_log_clear();
        mb_sniff_start();
        if (s_screen == UI_SNIFF_MB) {
            draw_mb_setting_btn(&s_smb_run, s_smb_run_lbl, COLOR_RED);
            mb_log_draw();
            set_status("слушаю RS485...");
        }
    }
}

static void ua_log_clear(void)
{
    memset(s_ua_log, 0, sizeof(s_ua_log));
    s_ua_log_count = 0;
    s_ua_frame_count = 0;
    s_ua_log_dirty = 1;
}

static void ua_log_push(const char *line)
{
    if (s_ua_log_count < UA_LOG_LINES) {
        snprintf(s_ua_log[s_ua_log_count], UA_LOG_COLS, "%s", line);
        s_ua_log_count++;
    } else {
        for (uint8_t i = 1; i < UA_LOG_LINES; i++) {
            memcpy(s_ua_log[i - 1], s_ua_log[i], UA_LOG_COLS);
        }
        snprintf(s_ua_log[UA_LOG_LINES - 1], UA_LOG_COLS, "%s", line);
    }
    s_ua_log_dirty = 1;
}

static void ua_log_draw(void)
{
    ili9341_fill_rect(8, 136, 304, 68, COLOR_BLACK);
    for (uint8_t i = 0; i < s_ua_log_count; i++) {
        ili9341_draw_str(8, (uint16_t)(136 + i * 16), s_ua_log[i], COLOR_CYAN, COLOR_BLACK, 1);
    }
    s_ua_log_dirty = 0;
}

static void on_ua_frame(const uint8_t *data, uint16_t len)
{
    if (!s_ua_running || !data || len == 0) {
        return;
    }

    s_ua_frame_count++;

    char line[UA_LOG_COLS];
    snprintf(line, sizeof(line), "RX n=%u", (unsigned)len);
    if (len >= 1) {
        snprintf(line, sizeof(line), "RX n=%u %02X%s",
                 (unsigned)len, data[0], (len > 1) ? ".." : "");
    }
    ua_log_push(line);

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
    (void)storage_log_write(file_line, (uint16_t)strlen(file_line));
}

static void ua_sniff_stop(void)
{
    if (!s_ua_running) {
        sniff_usart_set_frame_hook(NULL);
        (void)storage_log_end();
        return;
    }
    s_ua_running = 0;
    sniff_usart_set_frame_hook(NULL);
    (void)storage_log_end();
    sniff_app_set_channels(s_ua_channels_saved ? s_ua_channels_saved : SNIFF_DEFAULT_CHANNELS);
    update_ua_labels();
}

static void ua_sniff_start(void)
{
    apply_ua_settings();
    if (!s_ua_running) {
        s_ua_channels_saved = sniff_app_channels();
    }
    if (!storage_log_begin("UARTLOG.TXT")) {
        set_status("ошибка файла лога");
        return;
    }
    sniff_app_set_channels(SNIFF_CH_USART);
    sniff_usart_set_frame_hook(on_ua_frame);
    s_ua_running = 1;
    update_ua_labels();
}

static void ua_sniff_toggle(void)
{
    if (s_ua_running) {
        ua_sniff_stop();
        if (s_screen == UI_SNIFF_UART) {
            draw_mb_setting_btn(&s_smb_run, s_ua_run_lbl, COLOR_GREEN);
            set_status("остановлено");
        }
    } else {
        ua_log_clear();
        ua_sniff_start();
        if (s_screen == UI_SNIFF_UART) {
            draw_mb_setting_btn(&s_smb_run, s_ua_run_lbl, COLOR_RED);
            ua_log_draw();
            set_status("слушаю UART...");
        }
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

static void i2_log_clear(void)
{
    memset(s_i2_log, 0, sizeof(s_i2_log));
    s_i2_log_count = 0;
    s_i2_frame_count = 0;
    s_i2_log_dirty = 1;
}

static void i2_log_push(const char *line)
{
    if (s_i2_log_count < I2_LOG_LINES) {
        snprintf(s_i2_log[s_i2_log_count], I2_LOG_COLS, "%s", line);
        s_i2_log_count++;
    } else {
        for (uint8_t i = 1; i < I2_LOG_LINES; i++) {
            memcpy(s_i2_log[i - 1], s_i2_log[i], I2_LOG_COLS);
        }
        snprintf(s_i2_log[I2_LOG_LINES - 1], I2_LOG_COLS, "%s", line);
    }
    s_i2_log_dirty = 1;
}

static void i2_log_draw(void)
{
    ili9341_fill_rect(8, 136, 304, 68, COLOR_BLACK);
    for (uint8_t i = 0; i < s_i2_log_count; i++) {
        uint16_t color = COLOR_GRAY;
        if (s_i2_log[i][0] == '>') {
            color = COLOR_CYAN;
        } else if (s_i2_log[i][0] == '<') {
            color = COLOR_GREEN;
        }
        ili9341_draw_str(8, (uint16_t)(136 + i * 16), s_i2_log[i], color, COLOR_BLACK, 1);
    }
    s_i2_log_dirty = 0;
}

static void on_i2_frame(uint8_t addr, bool is_read, const uint8_t *data, uint16_t len, uint8_t flags)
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

    char line[I2_LOG_COLS];
    if (s_i2_adr_fmt) {
        snprintf(line, sizeof(line), "%c%s %u %c n=%u",
                 mark, tag, (unsigned)addr, is_read ? 'R' : 'W', (unsigned)len);
    } else {
        snprintf(line, sizeof(line), "%c%s %02X %c n=%u",
                 mark, tag, addr, is_read ? 'R' : 'W', (unsigned)len);
    }
    if (flags & FP_I2C_FLAG_NACK) {
        /* keep short */
    }
    i2_log_push(line);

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
             "%s ( adr - %s, cmd - %c, datd - %s)%s\r\n",
             tag, adr_s, is_read ? 'R' : 'W', data_hex,
             (flags & FP_I2C_FLAG_NACK) ? " NACK" : "");
    (void)storage_log_write(file_line, (uint16_t)strlen(file_line));
}

static void i2_sniff_stop(void)
{
    if (!s_i2_running) {
        sniff_i2c_set_frame_hook(NULL);
        (void)storage_log_end();
        return;
    }
    s_i2_running = 0;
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
    sniff_i2c_pins_to_exti();
    (void)sniff_i2c_init();
    sniff_app_set_channels(SNIFF_CH_I2C);
    sniff_i2c_set_frame_hook(on_i2_frame);
    s_i2_running = 1;
    update_i2_labels();
}

static void i2_sniff_toggle(void)
{
    if (s_i2_running) {
        i2_sniff_stop();
        if (s_screen == UI_SNIFF_I2C) {
            draw_mb_setting_btn(&s_smb_run, s_i2_run_lbl, COLOR_GREEN);
            set_status("остановлено");
        }
    } else {
        i2_log_clear();
        i2_sniff_start();
        if (s_screen == UI_SNIFF_I2C) {
            draw_mb_setting_btn(&s_smb_run, s_i2_run_lbl, COLOR_RED);
            i2_log_draw();
            set_status("слушаю I2C...");
        }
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

static void can_log_clear(void)
{
    memset(s_can_log, 0, sizeof(s_can_log));
    s_can_log_count = 0;
    s_can_frame_count = 0;
    s_can_log_dirty = 1;
}

static void can_log_push(const char *line)
{
    if (s_can_log_count < CAN_LOG_LINES) {
        snprintf(s_can_log[s_can_log_count], CAN_LOG_COLS, "%s", line);
        s_can_log_count++;
    } else {
        for (uint8_t i = 1; i < CAN_LOG_LINES; i++) {
            memcpy(s_can_log[i - 1], s_can_log[i], CAN_LOG_COLS);
        }
        snprintf(s_can_log[CAN_LOG_LINES - 1], CAN_LOG_COLS, "%s", line);
    }
    s_can_log_dirty = 1;
}

static void can_log_draw(void)
{
    ili9341_fill_rect(8, 136, 304, 68, COLOR_BLACK);
    for (uint8_t i = 0; i < s_can_log_count; i++) {
        ili9341_draw_str(8, (uint16_t)(136 + i * 16), s_can_log[i], COLOR_CYAN, COLOR_BLACK, 1);
    }
    s_can_log_dirty = 0;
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
    char line[CAN_LOG_COLS];
    if (ext) {
        snprintf(line, sizeof(line), "RX %08lX %c%d",
                 (unsigned long)id, rtr ? 'R' : 'D', (int)dlc);
    } else {
        snprintf(line, sizeof(line), "RX %03lX %c%d",
                 (unsigned long)id, rtr ? 'R' : 'D', (int)dlc);
    }
    can_log_push(line);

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
    (void)storage_log_write(file_line, (uint16_t)strlen(file_line));
}

static void can_sniff_stop(void)
{
    if (!s_can_running) {
        sniff_can_set_frame_hook(NULL);
        (void)storage_log_end();
        return;
    }
    s_can_running = 0;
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
    sniff_app_set_channels(SNIFF_CH_CAN);
    sniff_can_set_frame_hook(on_can_frame);
    s_can_running = 1;
    update_can_labels();
}

static void can_sniff_toggle(void)
{
    if (s_can_running) {
        can_sniff_stop();
        if (s_screen == UI_SNIFF_CAN) {
            draw_mb_setting_btn(&s_smb_run, s_can_run_lbl, COLOR_GREEN);
            set_status("остановлено");
        }
    } else {
        can_log_clear();
        can_sniff_start();
        if (s_screen == UI_SNIFF_CAN && s_can_running) {
            draw_mb_setting_btn(&s_smb_run, s_can_run_lbl, COLOR_RED);
            can_log_draw();
            set_status("слушаю CAN...");
        } else if (s_screen == UI_SNIFF_CAN) {
            update_can_labels();
            draw_mb_setting_btn(&s_smb_run, s_can_run_lbl, COLOR_GREEN);
        }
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

static void obd_log_clear(void)
{
    memset(s_obd_log, 0, sizeof(s_obd_log));
    s_obd_log_count = 0;
    s_obd_frame_count = 0;
    s_obd_log_dirty = 1;
}

static void obd_log_push(const char *line)
{
    if (s_obd_log_count < OBD_LOG_LINES) {
        snprintf(s_obd_log[s_obd_log_count], OBD_LOG_COLS, "%s", line);
        s_obd_log_count++;
    } else {
        for (uint8_t i = 1; i < OBD_LOG_LINES; i++) {
            memcpy(s_obd_log[i - 1], s_obd_log[i], OBD_LOG_COLS);
        }
        snprintf(s_obd_log[OBD_LOG_LINES - 1], OBD_LOG_COLS, "%s", line);
    }
    s_obd_log_dirty = 1;
}

static void obd_log_draw(void)
{
    ili9341_fill_rect(8, 136, 304, 68, COLOR_BLACK);
    for (uint8_t i = 0; i < s_obd_log_count; i++) {
        uint16_t color = COLOR_CYAN;
        if (s_obd_log[i][0] == '<') {
            color = COLOR_GREEN;
        }
        ili9341_draw_str(8, (uint16_t)(136 + i * 16), s_obd_log[i], color, COLOR_BLACK, 1);
    }
    s_obd_log_dirty = 0;
}

static void on_obd_frame(uint32_t id, bool ext, bool rtr, uint8_t dlc, const uint8_t *data)
{
    if (!s_obd_running || ext || rtr) {
        return;
    }
    if (!s_obd_filt && !obd_id_match(id)) {
        return;
    }

    s_obd_frame_count++;
    bool req = obd_is_request(id);
    const char *tag = req ? "TX" : "RX";
    char mark = req ? '>' : '<';

    uint8_t n = dlc > 8 ? 8 : dlc;
    uint8_t svc = 0, pid = 0;
    bool has_pid = false;
    /* ISO-TP single frame: PCI=0x0L, then service [,pid] */
    if (n >= 2 && data && ((data[0] & 0xF0u) == 0x00u)) {
        uint8_t plen = (uint8_t)(data[0] & 0x0Fu);
        if (plen >= 1 && n >= 2) {
            svc = data[1];
            if (plen >= 2 && n >= 3) {
                pid = data[2];
                has_pid = true;
            }
        }
    }

    char line[OBD_LOG_COLS];
    if (has_pid) {
        snprintf(line, sizeof(line), "%c%s %03lX %02X/%02X",
                 mark, tag, (unsigned long)id, svc, pid);
    } else {
        snprintf(line, sizeof(line), "%c%s %03lX n=%u",
                 mark, tag, (unsigned long)id, (unsigned)n);
    }
    obd_log_push(line);

    if (!storage_log_is_open()) {
        return;
    }

    char file_line[192];
    char data_hex[24];
    data_hex[0] = 0;
    if (n && data) {
        for (uint8_t i = 0; i < n; i++) {
            snprintf(&data_hex[i * 2u], 3, "%02X", data[i]);
        }
    }

    if (has_pid) {
        snprintf(file_line, sizeof(file_line),
                 "%s ( id - 0x%lX, svc - %02X, pid - %02X, datd - %s)\r\n",
                 tag, (unsigned long)id, svc, pid, data_hex);
    } else {
        snprintf(file_line, sizeof(file_line),
                 "%s ( id - 0x%lX, datd - %s)\r\n",
                 tag, (unsigned long)id, data_hex);
    }
    (void)storage_log_write(file_line, (uint16_t)strlen(file_line));
}

static void obd_sniff_stop(void)
{
    if (!s_obd_running) {
        sniff_can_set_frame_hook(NULL);
        (void)storage_log_end();
        return;
    }
    s_obd_running = 0;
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
    sniff_app_set_channels(SNIFF_CH_CAN);
    sniff_can_set_frame_hook(on_obd_frame);
    s_obd_running = 1;
    update_obd_labels();
}

static void obd_sniff_toggle(void)
{
    if (s_obd_running) {
        obd_sniff_stop();
        if (s_screen == UI_SNIFF_OBD) {
            draw_mb_setting_btn(&s_smb_run, s_obd_run_lbl, COLOR_GREEN);
            set_status("остановлено");
        }
    } else {
        obd_log_clear();
        obd_sniff_start();
        if (s_screen == UI_SNIFF_OBD && s_obd_running) {
            draw_mb_setting_btn(&s_smb_run, s_obd_run_lbl, COLOR_RED);
            obd_log_draw();
            set_status("слушаю OBD...");
        } else if (s_screen == UI_SNIFF_OBD) {
            update_obd_labels();
            draw_mb_setting_btn(&s_smb_run, s_obd_run_lbl, COLOR_GREEN);
        }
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
    if (iface == SNIFF_IF_MB) {
        s_sniff_iface = iface;
        s_sniff_sel = (uint8_t)iface;
        sync_mb_settings_from_app();
        mb_log_clear();
        s_screen = UI_SNIFF_MB;
        redraw_sniff_mb();
        return;
    }
    if (iface == SNIFF_IF_UART) {
        s_sniff_iface = iface;
        s_sniff_sel = (uint8_t)iface;
        sync_ua_settings_from_app();
        ua_log_clear();
        s_screen = UI_SNIFF_UART;
        redraw_sniff_uart();
        return;
    }
    if (iface == SNIFF_IF_I2C) {
        s_sniff_iface = iface;
        s_sniff_sel = (uint8_t)iface;
        i2_log_clear();
        s_screen = UI_SNIFF_I2C;
        redraw_sniff_i2c();
        return;
    }
    if (iface == SNIFF_IF_CAN) {
        s_sniff_iface = iface;
        s_sniff_sel = (uint8_t)iface;
        sync_can_settings_from_app();
        can_log_clear();
        s_screen = UI_SNIFF_CAN;
        redraw_sniff_can();
        return;
    }
    if (iface == SNIFF_IF_OBD) {
        s_sniff_iface = iface;
        s_sniff_sel = (uint8_t)iface;
        sync_obd_settings_from_app();
        s_obd_filt = 0; /* OBD IDs по умолчанию */
        obd_log_clear();
        s_screen = UI_SNIFF_OBD;
        redraw_sniff_obd();
        return;
    }
    s_sniff_iface = iface;
    s_sniff_sel = (uint8_t)iface;
    s_screen = UI_SNIFF_IFACE;
    redraw_sniff_iface();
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
    draw_header("Форматирование");
    ili9341_draw_str(16, 60, "Стереть все данные?", COLOR_WHITE, COLOR_BLACK, 2);
    ili9341_draw_str(16, 96, "Том будет пустым.", COLOR_ORANGE, COLOR_BLACK, 1);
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

static void redraw_home(void)
{
    HAL_GPIO_WritePin(TOUCH_CS_PORT, TOUCH_CS_PIN, GPIO_PIN_SET);
    ili9341_fill(COLOR_BLACK);
    draw_header("СНИФФЕР F411");
    draw_button(&s_home_sniff, (s_home_sel == 0) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_scan,  (s_home_sel == 1) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_usb,   (s_home_sel == 2) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    set_status("KEY: выбор / коротко: вход");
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

static void redraw_sniff_iface(void)
{
    char title[32];
    snprintf(title, sizeof(title), "Сниффер %s", sniff_iface_title(s_sniff_iface));
    ili9341_fill(COLOR_BLACK);
    draw_header(title);
    ili9341_draw_str(16, 70, sniff_iface_hint(s_sniff_iface), COLOR_CYAN, COLOR_BLACK, 1);
    ili9341_draw_str(16, 100, "Экран в разработке", COLOR_WHITE, COLOR_BLACK, 2);
    draw_button(&s_btn_back, COLOR_DKGRAY, COLOR_WHITE);
    set_status("Назад — в меню интерфейсов");
}

static void redraw_sniff_mb(void)
{
    update_mb_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер Modbus");
    draw_mb_setting_btn(&s_smb_baud, s_mb_baud_lbl, s_mb_running ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_smb_fmt, s_mb_fmt_lbl, s_mb_running ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_smb_run, s_smb_run_lbl, s_mb_running ? COLOR_RED : COLOR_GREEN);
    draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
    ili9341_draw_str(8, 122, "лог: MBLOG.TXT  >TX <RX", COLOR_GRAY, COLOR_BLACK, 1);
    mb_log_draw();
    set_status(s_mb_running ? "слушаю RS485..." : "настрой и Старт");
}

static void redraw_sniff_uart(void)
{
    update_ua_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер UART");
    draw_mb_setting_btn(&s_smb_baud, s_ua_baud_lbl, s_ua_running ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_smb_fmt, s_ua_fmt_lbl, s_ua_running ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_smb_run, s_ua_run_lbl, s_ua_running ? COLOR_RED : COLOR_GREEN);
    draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
    ili9341_draw_str(8, 122, "лог: UARTLOG.TXT  PA3 RX", COLOR_GRAY, COLOR_BLACK, 1);
    ua_log_draw();
    set_status(s_ua_running ? "слушаю UART..." : "настрой и Старт");
}

static void redraw_sniff_i2c(void)
{
    update_i2_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер I2C");
    draw_mb_setting_btn(&s_smb_baud, s_i2_filt_lbl, s_i2_running ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_smb_fmt, s_i2_adr_lbl, s_i2_running ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_smb_run, s_i2_run_lbl, s_i2_running ? COLOR_RED : COLOR_GREEN);
    draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
    ili9341_draw_str(8, 122, "лог: I2CLOG.TXT  >TX <RX", COLOR_GRAY, COLOR_BLACK, 1);
    i2_log_draw();
    set_status(s_i2_running ? "слушаю I2C..." : "фильтр / adr / Старт");
}

static void redraw_sniff_can(void)
{
    update_can_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер CAN");
    draw_mb_setting_btn(&s_smb_baud, s_can_rate_lbl, s_can_running ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_smb_fmt, s_can_filt_lbl, s_can_running ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_smb_run, s_can_run_lbl, s_can_running ? COLOR_RED : COLOR_GREEN);
    draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
    ili9341_draw_str(8, 122, "лог: CANLOG.TXT  MCP2515", COLOR_GRAY, COLOR_BLACK, 1);
    can_log_draw();
    set_status(s_can_running ? "слушаю CAN..." : "bitrate / фильтр / Старт");
}

static void redraw_sniff_obd(void)
{
    update_obd_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер OBD");
    draw_mb_setting_btn(&s_smb_baud, s_obd_rate_lbl, s_obd_running ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_smb_fmt, s_obd_filt_lbl, s_obd_running ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_smb_run, s_obd_run_lbl, s_obd_running ? COLOR_RED : COLOR_GREEN);
    draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
    ili9341_draw_str(8, 122, "лог: OBDLOG.TXT  7DF/7Ex", COLOR_GRAY, COLOR_BLACK, 1);
    obd_log_draw();
    set_status(s_obd_running ? "слушаю OBD..." : "bitrate / OBD|все / Старт");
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
    ili9341_draw_str(16, 48, "PB6/PB7  100 кГц  0x08..0x77", COLOR_GRAY, COLOR_BLACK, 1);
    draw_button(&s_i2c_scan, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_i2c_back, COLOR_DKGRAY, COLOR_WHITE);
    draw_result_area(176);
    set_status("тап или KEY: скан");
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

    /* заливка только после готовых строк — без «чёрного окна» на время чтения FAT */
    ili9341_fill_rect(16, 80, 280, 36, COLOR_BLACK);
    if (sp && sp->ok) {
        fmt_size(sz, sizeof(sz), sp->total_bytes);
        snprintf(line, sizeof(line), "Том:  %s", sz);
        ili9341_draw_str(16, 80, line, COLOR_CYAN, COLOR_BLACK, 1);
        fmt_size(sz, sizeof(sz), sp->free_bytes);
        snprintf(line, sizeof(line), "Своб: %s", sz);
        ili9341_draw_str(16, 98, line, COLOR_GREEN, COLOR_BLACK, 1);
    } else {
        ili9341_draw_str(16, 80, "Том:  нет FAT", COLOR_ORANGE, COLOR_BLACK, 1);
        ili9341_draw_str(16, 98, "Своб: —", COLOR_GRAY, COLOR_BLACK, 1);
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
    ili9341_draw_str(16, 44, line, COLOR_YELLOW, COLOR_BLACK, 1);

    fmt_size(sz, sizeof(sz), flash_total);
    snprintf(line, sizeof(line), "Флеш: %s", sz);
    ili9341_draw_str(16, 62, line, COLOR_WHITE, COLOR_BLACK, 1);

    s_usb_space_ok = 0;
    s_usb_total_cached = 0;
    s_usb_free_cached = 0;
    s_usb_mounted_cached = 0xFFu; /* force status update */
    refresh_usb_stats(true);

    ili9341_draw_str(16, 118, "Кабель в USB платы", COLOR_GRAY, COLOR_BLACK, 1);
    ili9341_draw_str(16, 134, usb_msc_diag(), COLOR_YELLOW, COLOR_BLACK, 1);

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
    draw_result_area(176);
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
        s_ua_baud_idx = (uint8_t)((s_ua_baud_idx + 1u) % MB_BAUD_COUNT);
        apply_ua_settings();
        update_ua_labels();
        draw_mb_setting_btn(&s_smb_baud, s_ua_baud_lbl, COLOR_BLUE);
        set_status(s_ua_baud_lbl);
        return;
    }
    if (s_mb_running) {
        set_status("сначала Стоп");
        return;
    }
    s_mb_baud_idx = (uint8_t)((s_mb_baud_idx + 1u) % MB_BAUD_COUNT);
    apply_mb_settings();
    update_mb_labels();
    if (s_screen == UI_SCAN_MB) {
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
    uint8_t now_lvl = (HAL_GPIO_ReadPin(SNIFF_KEY_PORT, SNIFF_KEY_PIN) == GPIO_PIN_SET) ? 1u : 0u;
    uint32_t t = HAL_GetTick();

    if (prev == 1 && now_lvl == 0) {
        s_last_key_ms = t;
    } else if (prev == 0 && now_lvl == 1) {
        uint32_t held = t - s_last_key_ms;
        if (held > 30 && held < 800) {
            led_blink(1);
            if (s_screen == UI_HOME) {
                if (s_home_sel == 0) {
                    go_sniff_menu();
                } else if (s_home_sel == 1) {
                    go_scan_menu();
                } else {
                    go_usb();
                }
            } else if (s_screen == UI_SNIFF_MENU) {
                go_sniff_iface((sniff_iface_t)s_sniff_sel);
            } else if (s_screen == UI_SNIFF_IFACE) {
                go_sniff_menu();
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
                s_home_sel = (uint8_t)((s_home_sel + 1u) % 3u);
                redraw_home();
                led_blink(3);
            } else if (s_screen == UI_SNIFF_MENU) {
                s_sniff_sel = (uint8_t)((s_sniff_sel + 1u) % 5u);
                redraw_sniff_menu();
                led_blink(3);
            } else if (s_screen == UI_SNIFF_IFACE || s_screen == UI_SNIFF_MB ||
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

    if (s_screen == UI_SNIFF_IFACE) {
        if (hit(&s_btn_back, x, y)) {
            go_sniff_menu();
        }
        return;
    }

    if (s_screen == UI_SNIFF_MB) {
        if (hit(&s_smb_baud, x, y)) {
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
        if (hit(&s_smb_baud, x, y)) {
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
        if (hit(&s_smb_baud, x, y)) {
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
        if (hit(&s_smb_baud, x, y)) {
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
        if (hit(&s_smb_baud, x, y)) {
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
                do_usb_format();
            } else if (hit(&s_btn_no, x, y)) {
                s_usb_confirm = 0;
                redraw_usb();
            }
            return;
        }
        if (hit(&s_btn_usb_fmt, x, y)) {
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
    s_sniff_iface = SNIFF_IF_CAN;
    s_usb_confirm = 0;
    s_mb_baud_idx = baud_index_of(SNIFF_RS485_BAUD);
    s_mb_fmt_idx = (uint8_t)SNIFF_UART_8N1;
    s_mb_running = 0;
    s_mb_channels_saved = 0;
    mb_log_clear();
    s_ua_baud_idx = baud_index_of(SNIFF_USART_BAUD);
    s_ua_fmt_idx = (uint8_t)SNIFF_UART_8N1;
    s_ua_running = 0;
    s_ua_channels_saved = 0;
    ua_log_clear();
    s_i2_filter = 0;
    s_i2_adr_fmt = 0;
    s_i2_running = 0;
    s_i2_channels_saved = 0;
    i2_log_clear();
    s_can_rate_idx = can_rate_index_of(SNIFF_CAN_BITRATE);
    s_can_filt = 0;
    s_can_running = 0;
    s_can_channels_saved = 0;
    can_log_clear();
    s_obd_rate_idx = 1; /* 500k */
    s_obd_filt = 0;
    s_obd_running = 0;
    s_obd_channels_saved = 0;
    obd_log_clear();
    s_last_touch_ms = 0;
    s_last_status_ms = 0;
    s_last_key_ms = 0;
    snprintf(s_result, sizeof(s_result), "—");

    redraw_home();
    led_blink(2);

    (void)xpt2046_init();
    (void)xpt2046_probe();
    xpt2046_enable(true);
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

    handle_key();

    if (s_screen == UI_SNIFF_MB && s_mb_log_dirty) {
        mb_log_draw();
        char st[48];
        snprintf(st, sizeof(st), "кадров: %u", (unsigned)s_mb_frame_count);
        set_status(st);
    }
    if (s_screen == UI_SNIFF_UART && s_ua_log_dirty) {
        ua_log_draw();
        char st[48];
        snprintf(st, sizeof(st), "чанков: %u", (unsigned)s_ua_frame_count);
        set_status(st);
    }
    if (s_screen == UI_SNIFF_I2C && s_i2_log_dirty) {
        i2_log_draw();
        char st[48];
        snprintf(st, sizeof(st), "кадров: %u", (unsigned)s_i2_frame_count);
        set_status(st);
    }
    if (s_screen == UI_SNIFF_CAN && s_can_log_dirty) {
        can_log_draw();
        char st[48];
        snprintf(st, sizeof(st), "кадров: %u", (unsigned)s_can_frame_count);
        set_status(st);
    }
    if (s_screen == UI_SNIFF_OBD && s_obd_log_dirty) {
        obd_log_draw();
        char st[48];
        snprintf(st, sizeof(st), "кадров: %u", (unsigned)s_obd_frame_count);
        set_status(st);
    }

    static uint32_t s_last_poll_ms;
    if (now - s_last_poll_ms < 40) {
        return;
    }
    s_last_poll_ms = now;

    if (now - s_last_touch_ms < 250) {
        return;
    }

    uint16_t x = 0, y = 0;
    if (!xpt2046_read(&x, &y)) {
        return;
    }
    s_last_touch_ms = now;
    handle_touch(x, y);
}
