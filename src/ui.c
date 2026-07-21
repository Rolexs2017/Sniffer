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
#include "scan_obd.h"
#include "scan_can.h"
#include "mb_rtu.h"
#include "usb_msc.h"
#include "storage_msc.h"
#include "auto_baud.h"
#include "obd_decode.h"
#include "obd_can.h"
#include "ui_sniff_log.h"
#include "ui_settings.h"
#include "ui_session.h"
#include "ui_log_bin.h"
#include "snf_crypto.h"
#include "capture_policy.h"
#include "sys_status.h"
#include "hw_test.h"
#include "mb_decode.h"
#include "storage_log_queue.h"
#include "storage_owner.h"
#include "w25q128.h"
#include "watchdog.h"
#include "scope.h"
#include "siggen.h"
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
    UI_SCAN_I2C_LIST,
    UI_SCAN_I2C_MAP,
    UI_SCAN_MB,
    UI_SCAN_MB_LIST,
    UI_SCAN_MB_MAP,
    UI_SCAN_OBD,
    UI_SCAN_CAN,
    UI_SCAN_CAN_LIST,
    UI_USB,
    UI_SETTINGS,
    UI_CAL,
    UI_DIAG,
    UI_SELFTEST,
    UI_LOG_LIST,
    UI_LOG_VIEW,
    UI_SCOPE,
    UI_GEN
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

/* Главный экран:
 * [Сниффер] [Сканер]
 * [Осц.]    [Ген.]
 * [Логи]    [USB]
 * [Настройки]
 */
static const btn_t s_home_sniff = { 10,  40, 145, 36, "Сниффер" };
static const btn_t s_home_scan  = { 165, 40, 145, 36, "Сканер" };
static const btn_t s_home_scope = { 10,  84, 145, 36, "Осц." };
static const btn_t s_home_gen   = { 165, 84, 145, 36, "Ген." };
static const btn_t s_home_logs  = { 10, 128, 145, 36, "Логи" };
static const btn_t s_home_usb   = { 165, 128, 145, 36, "USB" };
static const btn_t s_home_set   = { 10, 172, 300, 36, "Настройки" };

/* Осциллограф: управление */
static const btn_t s_sc_run  = { 8,   178, 58, 28, NULL };
static const btn_t s_sc_tb_m = { 70,  178, 46, 28, "T-" };
static const btn_t s_sc_tb_p = { 120, 178, 46, 28, "T+" };
static const btn_t s_sc_vs_m = { 170, 178, 46, 28, "V-" };
static const btn_t s_sc_vs_p = { 220, 178, 46, 28, "V+" };
static const btn_t s_sc_trig = { 270, 178, 42, 28, NULL };
static const btn_t s_sc_one  = { 8,   210, 70, 26, "1кадр" };
static const btn_t s_sc_back = { 84,  210, 228, 26, "Назад" };

/* Генератор: частота / заполнение / скважность */
static const btn_t s_gn_fm   = { 10,  120, 70, 36, "F-" };
static const btn_t s_gn_fp   = { 88,  120, 70, 36, "F+" };
static const btn_t s_gn_dm   = { 166, 120, 70, 36, "%-" };
static const btn_t s_gn_dp   = { 244, 120, 70, 36, "%+" };
static const btn_t s_gn_run  = { 10,  164, 145, 36, NULL };
static const btn_t s_gn_preset = { 165, 164, 145, 36, "1кГц 50%" };
static const btn_t s_gn_back = { 10,  208, 300, 28, "Назад" };

static const btn_t s_set_bl_m   = { 10,  52, 56, 28, "-" };
static const btn_t s_set_bl_p   = { 254, 52, 56, 28, "+" };
static const btn_t s_set_cal    = { 10, 88, 145, 28, "Тач" };
static const btn_t s_set_back   = { 10, 216, 300, 20, "Назад" };
static const btn_t s_set_diag   = { 165, 88, 145, 28, "Статус" };
static const btn_t s_set_test   = { 10, 120, 145, 28, "Тест" };
static const btn_t s_set_idle   = { 165, 120, 145, 28, NULL };
static const btn_t s_set_scan   = { 10, 152, 145, 28, NULL };
static const btn_t s_set_usb_ro = { 165, 152, 145, 28, NULL };
static const btn_t s_aux_back   = { 10, 200, 300, 32, "Назад" };

static const btn_t s_sniff_can  = { 10,  40, 145, 36, "CAN" };
static const btn_t s_sniff_uart = { 165, 40, 145, 36, "UART" };
static const btn_t s_sniff_mb   = { 10,  80, 145, 36, "Modbus" };
static const btn_t s_sniff_i2c  = { 165, 80, 145, 36, "I2C" };
static const btn_t s_sniff_obd  = { 10, 120, 300, 36, "OBD/UDS" };
static const btn_t s_sniff_back = { 10, 160, 300, 36, "Назад" };

/* Сниффер Modbus / UART / I2C / CAN / OBD — idle */
static const btn_t s_smb_baud = { 10,  40, 145, 32, NULL };
static const btn_t s_smb_fmt  = { 165, 40, 145, 32, NULL };
static const btn_t s_smb_run  = { 10,  80, 95, 36, NULL };
static const btn_t s_smb_filt = { 112, 80, 95, 36, NULL };
static const btn_t s_smb_back = { 214, 80, 96, 36, "Назад" };

/* Режим прослушивания: Стоп | Пауза | Метка | Сброс */
static const btn_t s_run_stop  = { 10,  40, 72, 32, "Стоп" };
static const btn_t s_run_pause = { 86, 40, 72, 32, NULL };
static const btn_t s_run_mark  = { 162, 40, 72, 32, "Мет" };
static const btn_t s_run_clear = { 238, 40, 72, 32, "Сбр" };

#define SNIFF_LOG_Y0     140u
#define SNIFF_LOG_LINES_SHOW  3u

static const btn_t s_menu_i2c = { 10,  40, 300, 32, "I2C" };
static const btn_t s_menu_mb  = { 10,  76, 300, 32, "Modbus RTU" };
static const btn_t s_menu_can = { 10, 112, 300, 32, "CAN" };
static const btn_t s_menu_obd = { 10, 148, 300, 32, "OBD" };
static const btn_t s_menu_back = { 10, 188, 300, 28, "Назад" };

/* Сканер CAN (пассивный ID) */
static const btn_t s_scan_can_rate = { 10,  40, 300, 28, NULL };
static const btn_t s_scan_can_dur  = { 10,  72, 300, 28, NULL };
static const btn_t s_scan_can_run  = { 10, 108, 145, 28, NULL };
static const btn_t s_scan_can_back = { 165, 108, 145, 28, "Назад" };

/* Сканер OBD */
static const btn_t s_sobd_rate = { 10,  40, 300, 28, NULL };
static const btn_t s_sobd_m01  = { 10,  72, 56, 28, "01" };
static const btn_t s_sobd_m03  = { 70,  72, 56, 28, "03" };
static const btn_t s_sobd_m07  = { 130, 72, 56, 28, "07" };
static const btn_t s_sobd_m0a  = { 190, 72, 56, 28, "0A" };
static const btn_t s_sobd_m09  = { 250, 72, 60, 28, "09" };
static const btn_t s_sobd_run  = { 10, 104, 145, 28, NULL };
static const btn_t s_sobd_back = { 165, 104, 145, 28, "Назад" };
static const btn_t s_sobd_clr  = { 10, 136, 300, 28, "Очист.DTC" };

static const btn_t s_i2c_scan = { 10,  48, 300, 40, NULL };
static const btn_t s_i2c_back = { 10, 118, 300, 36, "Назад" };

static const btn_t s_mb_baud = { 10,  44, 300, 36, NULL }; /* label dynamic */
static const btn_t s_mb_fmt  = { 10,  88, 300, 36, NULL };
static const btn_t s_mb_scan = { 10, 132, 145, 36, NULL };
static const btn_t s_mb_back = { 165, 132, 145, 36, "Назад" };

/* Список устройств после скана */
static const btn_t s_dev_rows[5] = {
    { 10,  40, 300, 28, NULL },
    { 10,  72, 300, 28, NULL },
    { 10, 104, 300, 28, NULL },
    { 10, 136, 300, 28, NULL },
    { 10, 168, 300, 28, NULL },
};
static const btn_t s_dev_up   = { 10,  200, 70, 32, "▲" };
static const btn_t s_dev_dn   = { 86,  200, 70, 32, "▼" };
static const btn_t s_dev_back = { 162, 200, 148, 32, "Назад" };

/* Экран карты регистров */
static const btn_t s_map_p0   = { 10,  40, 95, 28, NULL }; /* width/type */
static const btn_t s_map_p1   = { 112, 40, 95, 28, NULL }; /* start */
static const btn_t s_map_p2   = { 214, 40, 96, 28, NULL }; /* len/qty */
static const btn_t s_map_read  = { 10,  72, 64, 28, "Читать" };
static const btn_t s_map_sniff = { 80,  72, 100, 28, NULL }; /* Sniff / Стоп */
static const btn_t s_map_back  = { 186, 72, 124, 28, "Назад" };
static const btn_t s_map_up   = { 10,  200, 70, 32, "▲" };
static const btn_t s_map_dn   = { 86,  200, 70, 32, "▼" };
static const btn_t s_map_home = { 162, 200, 148, 32, "Список" };

static const btn_t s_btn_usb_clr  = { 10,  138, 300, 32, "Очистить логи" };
static const btn_t s_btn_usb_ro   = { 10,  174, 95, 32, NULL };
static const btn_t s_btn_usb_fmt  = { 110, 174, 95, 32, "Формат" };
static const btn_t s_btn_usb_back = { 210, 174, 100, 32, "Назад" };
static const btn_t s_btn_yes = { 10,  130, 145, 40, "Да" };
static const btn_t s_btn_no  = { 165, 130, 145, 40, "Нет" };

/* Список логов: ▲ ▼ Назад; просмотр: ▲ ▼ Кон Сес Назад */
static const btn_t s_log_list_up   = { 10,  200, 70, 32, "▲" };
static const btn_t s_log_list_dn   = { 86,  200, 70, 32, "▼" };
static const btn_t s_log_list_back = { 162, 200, 148, 32, "Назад" };
static const btn_t s_log_up   = { 10,  200, 48, 32, "▲" };
static const btn_t s_log_dn   = { 62,  200, 48, 32, "▼" };
static const btn_t s_log_end  = { 114, 200, 56, 32, "Кон" };
static const btn_t s_log_sess = { 174, 200, 56, 32, "Сес" };
static const btn_t s_log_back = { 234, 200, 76, 32, "Назад" };

#define LOG_VIEW_LINES  10
#define LOG_VIEW_COLS   40
#define LOG_VIEW_CHUNK  768u

static uint8_t s_log_view_chunk[LOG_VIEW_CHUNK];

static const char *const s_log_names[] = {
    "MB.SNF",
    "MB2.SNF",
    "UART.SNF",
    "UART2.SNF",
    "I2C.SNF",
    "I2C2.SNF",
    "CAN.SNF",
    "CAN2.SNF",
    "OBD.SNF",
    "OBD2.SNF",
    "OBDMAP.SNF",
    "OBDMAP2.SNF",
    "CANMAP.SNF",
    "I2CMAP.SNF",
    "MBMAP.SNF",
};
#define LOG_FILE_COUNT  (sizeof(s_log_names) / sizeof(s_log_names[0]))

static const btn_t s_log_items[5] = {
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
static uint8_t s_home_sel; /* KEY highlight 0..6 */
static char s_sc_run_lbl[12];
static char s_sc_trig_lbl[12];
static char s_gn_run_lbl[12];
static uint32_t s_scope_last_draw_ms;
static uint8_t s_scan_sel; /* KEY: 0=I2C 1=MB 2=CAN 3=OBD */
static uint8_t s_sniff_sel; /* KEY: 0..4 CAN/UART/Modbus/I2C/OBD */
static uint8_t s_usb_confirm; /* 0=нет 1=формат 2=очистка логов */
static uint8_t s_sobd_confirm; /* 1=очистка DTC */
static uint8_t s_sobd_modes;   /* SCAN_OBD_MODE_* без 04 */
static uint8_t s_sobd_active;  /* сессия скана открыта */
static char    s_sobd_rate_lbl[16];
static char    s_sobd_prog[40];
static uint8_t s_log_list_sel;
static uint8_t s_log_list_page;
static uint8_t s_log_file_idx;
static char s_log_view_name[13];
static uint32_t s_log_view_size;
static uint32_t s_log_view_off;
static uint32_t s_log_view_next;
static uint8_t s_log_view_n;
static uint8_t s_log_at_end;
static uint8_t s_log_view_bin1;
static char s_log_view_lines[LOG_VIEW_LINES][LOG_VIEW_COLS];
static char s_log_item_lbl[5][28];
static uint32_t s_log_size_cache[LOG_FILE_COUNT];
static uint8_t  s_log_exist_cache[LOG_FILE_COUNT];
static uint8_t  s_log_cache_ready;

#define SCAN_DEV_MAX  16u
static uint8_t s_scan_found[SCAN_DEV_MAX];
static uint8_t s_scan_found_n;
static uint8_t s_scan_list_page;
static uint8_t s_scan_dev_sel;
static char    s_dev_lbl[5][28];

static uint8_t s_scan_can_active;
static uint8_t s_scan_can_rate_idx;
static uint8_t s_scan_can_dur_idx; /* 0=5s 1=15s 2=30s 3=∞ */
static uint8_t s_scan_can_list_page;
static char    s_scan_can_rate_lbl[24];
static char    s_scan_can_dur_lbl[24];
static char    s_scan_can_prog[48];

#define SCAN_LIVE_Y_I2C   92u
#define SCAN_LIVE_Y_MB    174u
#define SCAN_LIVE_Y_CAN   168u
#define SCAN_LIVE_Y_OBD   152u

static char s_scan_live_line[36];
static char s_mb_scan_lbl[12];
static char s_i2c_scan_lbl[12];
static char s_scan_can_lbl[12];
static char s_sobd_scan_lbl[12];

static uint8_t           s_mb_scan_active;
static scan_modbus_sess_t s_mb_scan_sess;
static uint16_t          s_mb_scan_cur;
static uint8_t           s_mb_scan_end;
static uint16_t          s_mb_scan_timeout;

static uint8_t       s_i2c_scan_active;
static scan_i2c_sess_t s_i2c_scan_sess;
static uint8_t       s_i2c_scan_cur;
static uint8_t       s_i2c_scan_end;

static const uint32_t s_scan_can_durs_ms[] = { 5000u, 15000u, 30000u, 0u };
#define SCAN_CAN_DUR_COUNT  4u

static uint8_t  s_map_i2c_width8;   /* 1=8bit 0=16bit */
static uint8_t  s_map_i2c_start_i;  /* index into starts */
static uint8_t  s_map_i2c_len_i;    /* 0=16 1=64 2=256 */
static uint8_t  s_map_mb_type;      /* scan_mb_map_type_t */
static const uint16_t s_map_mb_starts[] = {
    0u, 1u, 100u, 400u, 1000u, 2000u, 4096u, 8192u, 8448u, 10000u
};
#define MAP_MB_START_COUNT  (sizeof(s_map_mb_starts) / sizeof(s_map_mb_starts[0]))

static const uint16_t s_map_mb_qtys[] = { 8u, 16u, 32u, 64u, 128u };
#define MAP_MB_QTY_COUNT    (sizeof(s_map_mb_qtys) / sizeof(s_map_mb_qtys[0]))

static uint8_t  s_map_mb_start_i;
static uint8_t  s_map_mb_qty_i;
static union {
    uint8_t  bytes[256];
    uint16_t words[128];
} s_map_data;
static uint16_t s_map_len;          /* bytes or regs/coils count */
static uint8_t  s_map_have;
static uint8_t  s_map_scroll;
static char     s_map_lbl0[16];
static char     s_map_lbl1[16];
static char     s_map_lbl2[16];
static char     s_map_sniff_lbl[12];

static uint8_t s_bl_idx; /* 0..4 → 20/40/60/80/100 */
static uint8_t s_cal_step; /* 0=TL 1=BR */
static uint16_t s_cal_rx0, s_cal_ry0;
static char s_bl_lbl[24];
static char s_set_idle_lbl[24];
static char s_set_scan_lbl[24];
static char s_set_usb_lbl[24];
static char s_obd_live[40];
static ui_settings_t s_settings;

/** Имя лога/карты 8.3 — всегда .SNF. */
static void log_name_active(char out[13], const char *stem)
{
    snf_build_name(out, stem, false);
}

static const uint8_t s_bl_levels[] = { 20u, 40u, 60u, 80u, 100u };
#define BL_LEVEL_COUNT  (sizeof(s_bl_levels) / sizeof(s_bl_levels[0]))
static uint8_t s_mb_baud_idx;
static uint8_t s_mb_fmt_idx;
static uint8_t s_mb_running;
static uint8_t s_mb_paused;
static uint16_t s_mb_frame_count;
static auto_baud_t s_mb_auto;

static uint8_t s_ua_baud_idx;
static uint8_t s_ua_fmt_idx;
static uint8_t s_ua_running;
static uint8_t s_ua_paused;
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
static uint16_t s_i2_frame_count;
static char s_i2_filt_lbl[20];
static char s_i2_adr_lbl[16];
static char s_i2_run_lbl[12];

/* Сниффер CAN */
static uint8_t s_can_rate_idx;
static uint8_t s_can_filt; /* 0=все 1=STD 2=EXT */
static uint8_t s_can_running;
static uint8_t s_can_paused;
static uint16_t s_can_frame_count;
static char s_can_rate_lbl[24];
static char s_can_filt_lbl[16];
static char s_can_run_lbl[12];

/* Сниффер OBD (CAN) */
static uint8_t s_obd_rate_idx;
static uint8_t s_obd_filt; /* 0=OBD IDs 1=все */
static uint8_t s_obd_running;
static uint8_t s_obd_paused;
static uint16_t s_obd_frame_count;
static char s_obd_rate_lbl[24];
static char s_obd_filt_lbl[16];
static char s_obd_run_lbl[12];
static char s_pause_lbl[20];
static obd_isotp_t s_obd_isotp;

#define SNIFF_LOG_COLS  UI_SNIFF_LOG_COLS
#define SNIFF_LOG_LINES UI_SNIFF_LOG_LINES
#define MB_LOG_COLS     SNIFF_LOG_COLS
#define UA_LOG_COLS     SNIFF_LOG_COLS
#define I2_LOG_COLS     SNIFF_LOG_COLS
#define CAN_LOG_COLS    SNIFF_LOG_COLS
#define OBD_LOG_COLS    SNIFF_LOG_COLS

/* Экраны сниффа взаимоисключающие — один буфер */
static sniff_ui_log_t s_sniff_log;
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
    uint8_t scale = 2;
    uint16_t tw;
    uint16_t max_w = (b->w > 8u) ? (uint16_t)(b->w - 8u) : b->w;

    ili9341_fill_rect(b->x, b->y, b->w, b->h, fill);
    ili9341_fill_rect(b->x, b->y, b->w, 2, COLOR_WHITE);
    ili9341_fill_rect(b->x, (uint16_t)(b->y + b->h - 2), b->w, 2, COLOR_WHITE);
    ili9341_fill_rect(b->x, b->y, 2, b->h, COLOR_WHITE);
    ili9341_fill_rect((uint16_t)(b->x + b->w - 2), b->y, 2, b->h, COLOR_WHITE);

    tw = ili9341_str_width(label, scale);
    if (tw > max_w) {
        scale = 1;
        tw = ili9341_str_width(label, scale);
    }
    {
        uint16_t tx = (uint16_t)(b->x + (b->w > tw ? (b->w - tw) / 2 : 4));
        uint16_t ty = (uint16_t)(b->y + (b->h / 2) - (scale == 2 ? 8 : 4));
        ili9341_draw_str(tx, ty, label, text, fill, scale);
    }
}

static bool hit(const btn_t *b, uint16_t x, uint16_t y)
{
    return x >= b->x && x < (b->x + b->w) && y >= b->y && y < (b->y + b->h);
}

static void paint_status_in_header(void)
{
    ili9341_fill_rect(4, 26, 312, 9, COLOR_NAVY);
    if (s_status[0]) {
        ili9341_draw_str(4, 26, s_status, COLOR_YELLOW, COLOR_NAVY, 1);
    }
}

static void draw_header(const char *title)
{
    ili9341_fill_rect(0, 0, TFT_WIDTH, 36, COLOR_NAVY);
    ili9341_draw_str(8, 4, title, COLOR_WHITE, COLOR_NAVY, 2);
    paint_status_in_header();
}

static void set_status(const char *s)
{
    char next[sizeof(s_status)];
    snprintf(next, sizeof(next), "%s", s ? s : "");
    if (strcmp(s_status, next) == 0) {
        return;
    }
    memcpy(s_status, next, sizeof(s_status));
    paint_status_in_header();
}

static void redraw_scan_can(void);
static void redraw_scan_obd(void);
static void scan_obd_ui_stop(void);
static bool scan_obd_ui_start(uint8_t mask);
static void scan_can_ui_stop(void);
static bool scan_can_ui_start(void);
static void scan_can_ui_finish_if_done(void);
static void sniff_ui_stop_all(void);
static void apply_mb_scan_settings(void);
static void sync_mb_settings_from_app(void);
static void go_scan_i2c_list(void);
static void go_scan_mb_list(void);

static void scan_live_set(const char *line)
{
    snprintf(s_scan_live_line, sizeof(s_scan_live_line), "%s",
             line ? line : "addr --  -");
}

static void scan_live_reset(void)
{
    scan_live_set("addr --  -");
}

static void scan_live_summary(uint8_t n, bool stopped)
{
    if (stopped) {
        snprintf(s_scan_live_line, sizeof(s_scan_live_line), "n=%u  стоп", (unsigned)n);
    } else {
        snprintf(s_scan_live_line, sizeof(s_scan_live_line), "n=%u", (unsigned)n);
    }
}

static void scan_live_paint(uint16_t y)
{
    ili9341_fill_rect(8, y, 304, 20, COLOR_BLACK);
    ili9341_draw_str(8, y, s_scan_live_line, COLOR_CYAN, COLOR_BLACK, 2);
}

static void scan_mb_progress_cb(uint8_t addr, bool found, void *ctx)
{
    char line[32];
    (void)ctx;
    snprintf(line, sizeof(line), "addr %u  %s", (unsigned)addr, found ? "OK" : "-");
    scan_live_set(line);
    scan_live_paint(SCAN_LIVE_Y_MB);
}

static void scan_i2c_progress_cb(uint8_t addr, bool found, void *ctx)
{
    char line[32];
    (void)ctx;
    snprintf(line, sizeof(line), "addr %02X  %s", (unsigned)addr, found ? "OK" : "-");
    scan_live_set(line);
    scan_live_paint(SCAN_LIVE_Y_I2C);
}

static void scan_mb_scan_btn_draw(void)
{
    btn_t b = s_mb_scan;
    uint16_t fill = s_mb_scan_active ? COLOR_ORANGE : COLOR_GREEN;
    uint16_t text = s_mb_scan_active ? COLOR_WHITE : COLOR_BLACK;
    snprintf(s_mb_scan_lbl, sizeof(s_mb_scan_lbl), "%s",
             s_mb_scan_active ? "Стоп" : "Скан");
    b.label = s_mb_scan_lbl;
    draw_button(&b, fill, text);
}

static void scan_i2c_scan_btn_draw(void)
{
    btn_t b = s_i2c_scan;
    uint16_t fill = s_i2c_scan_active ? COLOR_ORANGE : COLOR_BLUE;
    uint16_t text = COLOR_WHITE;
    snprintf(s_i2c_scan_lbl, sizeof(s_i2c_scan_lbl), "%s",
             s_i2c_scan_active ? "Стоп" : "Скан");
    b.label = s_i2c_scan_lbl;
    draw_button(&b, fill, text);
}

static void scan_can_scan_btn_draw(void)
{
    btn_t b = s_scan_can_run;
    uint16_t fill = s_scan_can_active ? COLOR_ORANGE : COLOR_GREEN;
    uint16_t text = s_scan_can_active ? COLOR_WHITE : COLOR_WHITE;
    snprintf(s_scan_can_lbl, sizeof(s_scan_can_lbl), "%s",
             s_scan_can_active ? "Стоп" : "Скан");
    b.label = s_scan_can_lbl;
    draw_button(&b, fill, text);
}

static void scan_obd_scan_btn_draw(void)
{
    btn_t b = s_sobd_run;
    uint16_t fill = s_sobd_active ? COLOR_ORANGE : COLOR_GREEN;
    uint16_t text = s_sobd_active ? COLOR_WHITE : COLOR_WHITE;
    snprintf(s_sobd_scan_lbl, sizeof(s_sobd_scan_lbl), "%s",
             s_sobd_active ? "Стоп" : "Скан");
    b.label = s_sobd_scan_lbl;
    draw_button(&b, fill, text);
}

static void scan_can_ui_toggle(void)
{
    if (s_scan_can_active) {
        scan_can_stop();
        scan_can_ui_finish_if_done();
    } else if (scan_can_ui_start()) {
        redraw_scan_can();
    }
}
static void scan_obd_ui_toggle(void)
{
    if (s_sobd_active) {
        scan_obd_ui_stop();
        redraw_scan_obd();
        set_status("остановлено");
    } else if (scan_obd_ui_start(s_sobd_modes)) {
        redraw_scan_obd();
    }
}

static void scan_mb_ui_finish(bool stopped)
{
    scan_modbus_sess_end(&s_mb_scan_sess);
    s_mb_scan_active = 0;
    sniff_app_uart_restart();
    scan_live_summary(s_scan_found_n, stopped);
    scan_live_paint(SCAN_LIVE_Y_MB);
    scan_mb_scan_btn_draw();
    led_blink(2);
    if (s_scan_found_n > 0) {
        go_scan_mb_list();
        set_status("выберите устройство");
    } else {
        set_status(stopped ? "остановлено" : "ничего не найдено");
    }
}

static void scan_mb_ui_stop(void)
{
    if (!s_mb_scan_active) {
        return;
    }
    scan_modbus_sess_abort(&s_mb_scan_sess);
    scan_mb_ui_finish(true);
}

static void scan_mb_ui_step(void)
{
    scan_mb_tick_t st;

    if (!s_mb_scan_active) {
        return;
    }
    st = scan_modbus_sess_tick(&s_mb_scan_sess);
    if (st == SCAN_MB_TICK_BUSY) {
        return;
    }
    if (st == SCAN_MB_TICK_ABORT) {
        scan_mb_ui_finish(true);
        return;
    }

    {
        bool hit = (st == SCAN_MB_TICK_FOUND);
        scan_mb_progress_cb((uint8_t)s_mb_scan_cur, hit, NULL);
        if (hit && s_scan_found_n < SCAN_DEV_MAX) {
            s_scan_found[s_scan_found_n++] = (uint8_t)s_mb_scan_cur;
        }
    }

    if (s_mb_scan_cur >= s_mb_scan_end) {
        scan_mb_ui_finish(false);
        return;
    }
    s_mb_scan_cur++;
    scan_modbus_sess_addr_begin(&s_mb_scan_sess, (uint8_t)s_mb_scan_cur, s_mb_scan_timeout);
}

static bool scan_mb_ui_start(void)
{
    if (usb_msc_is_active()) {
        set_status("сначала выйди из USB");
        return false;
    }
    sniff_ui_stop_all();
    sync_mb_settings_from_app();
    apply_mb_scan_settings();
    s_scan_found_n = 0;
    s_mb_scan_cur = s_settings.mb_scan_from;
    s_mb_scan_end = s_settings.mb_scan_to;
    if (s_mb_scan_cur < SCAN_MB_ADDR_MIN) {
        s_mb_scan_cur = SCAN_MB_ADDR_MIN;
    }
    if (s_mb_scan_end > SCAN_MB_ADDR_MAX) {
        s_mb_scan_end = SCAN_MB_ADDR_MAX;
    }
    if (s_mb_scan_cur > s_mb_scan_end) {
        set_status("неверный диапазон");
        return false;
    }
    s_mb_scan_timeout = 120u;
    if (!scan_modbus_sess_begin(&s_mb_scan_sess)) {
        set_status("ошибка шины");
        return false;
    }
    scan_modbus_sess_addr_begin(&s_mb_scan_sess, (uint8_t)s_mb_scan_cur, s_mb_scan_timeout);
    s_mb_scan_active = 1;
    scan_live_reset();
    scan_live_paint(SCAN_LIVE_Y_MB);
    scan_mb_scan_btn_draw();
    set_status("Скан Modbus...");
    led_blink(1);
    return true;
}

static void scan_mb_ui_toggle(void)
{
    if (s_mb_scan_active) {
        scan_mb_ui_stop();
    } else {
        (void)scan_mb_ui_start();
    }
}

static void scan_i2c_ui_finish(bool stopped)
{
    scan_i2c_sess_end(&s_i2c_scan_sess);
    s_i2c_scan_active = 0;
    scan_live_summary(s_scan_found_n, stopped);
    scan_live_paint(SCAN_LIVE_Y_I2C);
    scan_i2c_scan_btn_draw();
    led_blink(2);
    if (s_scan_found_n > 0) {
        go_scan_i2c_list();
        set_status("выберите устройство");
    } else {
        set_status(stopped ? "остановлено" : "ничего не найдено");
    }
}

static void scan_i2c_ui_stop(void)
{
    if (!s_i2c_scan_active) {
        return;
    }
    scan_i2c_ui_finish(true);
}

static void scan_i2c_ui_step(void)
{
    bool hit;

    if (!s_i2c_scan_active) {
        return;
    }
    hit = scan_i2c_sess_probe(&s_i2c_scan_sess, s_i2c_scan_cur);
    scan_i2c_progress_cb(s_i2c_scan_cur, hit, NULL);
    if (hit && s_scan_found_n < SCAN_DEV_MAX) {
        s_scan_found[s_scan_found_n++] = s_i2c_scan_cur;
    }
    if (s_i2c_scan_cur >= s_i2c_scan_end) {
        scan_i2c_ui_finish(false);
        return;
    }
    s_i2c_scan_cur++;
}

static bool scan_i2c_ui_start(void)
{
    s_scan_found_n = 0;
    s_i2c_scan_cur = 0x08u;
    s_i2c_scan_end = 0x77u;
    if (!scan_i2c_sess_begin(&s_i2c_scan_sess)) {
        set_status("ошибка I2C");
        return false;
    }
    s_i2c_scan_active = 1;
    scan_live_reset();
    scan_live_paint(SCAN_LIVE_Y_I2C);
    scan_i2c_scan_btn_draw();
    set_status("Скан I2C...");
    led_blink(1);
    return true;
}

static void scan_i2c_ui_toggle(void)
{
    if (s_i2c_scan_active) {
        scan_i2c_ui_stop();
    } else {
        (void)scan_i2c_ui_start();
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
static void redraw_scan_obd(void);
static void redraw_scan_can(void);
static void redraw_scan_can_list(void);
static void scan_can_ui_stop(void);
static void redraw_scan_dev_list(bool i2c);
static void redraw_scan_map(bool i2c);
static void redraw_usb(void);
static void redraw_usb_confirm(void);
static void do_usb_format(void);
static void do_usb_clear_logs(void);
static void redraw_settings(void);
static void redraw_cal(void);
static void redraw_diag(void);
static void redraw_selftest(void);
static void redraw_log_list(void);
static void redraw_log_view(void);
static void redraw_scope(void);
static void redraw_gen(void);
static void go_settings(void);
static void go_cal(void);
static void go_log_list(void);
static void go_log_view(uint8_t idx);
static void go_scope(void);
static void go_gen(void);
static void leave_scope(void);
static void leave_settings(void);
static void settings_persist(void);
static void settings_apply(void);
static void mb_sniff_stop(void);
static void ua_sniff_stop(void);
static void i2_sniff_stop(void);
static void can_sniff_stop(void);
static void obd_sniff_stop(void);

/** Остановить любой активный sniff — одновременно только один протокол. */
static void sniff_ui_stop_all(void)
{
    if (s_mb_running) {
        mb_sniff_stop();
    }
    if (s_ua_running) {
        ua_sniff_stop();
    }
    if (s_i2_running) {
        i2_sniff_stop();
    }
    if (s_can_running) {
        can_sniff_stop();
    }
    if (s_obd_running) {
        obd_sniff_stop();
    }
    if (s_sobd_active) {
        scan_obd_ui_stop();
    }
    if (s_scan_can_active) {
        scan_can_ui_stop();
    }
    if (s_mb_scan_active) {
        scan_mb_ui_stop();
    }
    if (s_i2c_scan_active) {
        scan_i2c_ui_stop();
    }
    sniff_app_set_channels(0);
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

/** Сканер: baud как на работающем сниффере, если AUTO не залочен. */
static void apply_mb_scan_settings(void)
{
    uint32_t baud;
    if (baud_is_auto(s_mb_baud_idx) && auto_baud_locked(&s_mb_auto)) {
        baud = auto_baud_rate(&s_mb_auto);
    } else if (!baud_is_auto(s_mb_baud_idx)) {
        baud = s_mb_bauds[s_mb_baud_idx];
    } else {
        baud = sniff_app_rs485_baud();
    }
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

static bool data_contains_ascii(const uint8_t *data, uint16_t len, const char *needle)
{
    size_t n = needle ? strlen(needle) : 0u;
    if (!data || n == 0u || len < n) {
        return false;
    }
    for (uint16_t i = 0; i <= (uint16_t)(len - n); i++) {
        if (memcmp(data + i, needle, n) == 0) {
            return true;
        }
    }
    return false;
}

static void sniff_set_run_status(uint8_t paused, uint16_t frames, const char *unit)
{
    char stats[64];
    char extra[48] = "";
    char st[128];
    ui_session_format_stats(stats, sizeof(stats));
    if (s_screen == UI_SNIFF_CAN) {
        snprintf(extra, sizeof(extra), " bus%u d%lu/%lu",
                 (unsigned)sniff_can_bus_load_pct(),
                 (unsigned long)sniff_can_ring_dropped(),
                 (unsigned long)sniff_can_hw_overflow());
    } else if (s_screen == UI_SNIFF_I2C) {
        snprintf(extra, sizeof(extra), " i2d%lu o%lu %uk",
                 (unsigned long)sniff_i2c_ring_dropped(),
                 (unsigned long)sniff_i2c_overload_count(),
                 (unsigned)sniff_i2c_last_scl_khz());
    }
    if (paused) {
        snprintf(st, sizeof(st), "ПАУЗА %s %s logQ%lu%s",
                 stats, cap_filter_mode_label(),
                 (unsigned long)storage_log_q_dropped(), extra);
    } else {
        snprintf(st, sizeof(st), "%s %s logQ%lu%s",
                 stats, cap_filter_mode_label(),
                 (unsigned long)storage_log_q_dropped(), extra);
    }
    (void)frames;
    (void)unit;
    set_status(st);
    ili9341_fill_rect(4, 208, 312, 16, COLOR_BLACK);
    ili9341_draw_str(4, 208, st, COLOR_GRAY, COLOR_BLACK, 1);
}

static void update_pause_label(uint8_t paused)
{
    snprintf(s_pause_lbl, sizeof(s_pause_lbl), "%s", paused ? "Далее" : "Пауза");
}

static void draw_sniff_run_bar(uint8_t paused)
{
    update_pause_label(paused);
    draw_button(&s_run_stop, COLOR_RED, COLOR_WHITE);
    draw_mb_setting_btn(&s_run_pause, s_pause_lbl, paused ? COLOR_ORANGE : COLOR_BLUE);
    draw_button(&s_run_mark, COLOR_ORANGE, COLOR_BLACK);
    draw_button(&s_run_clear, COLOR_DKGRAY, COLOR_WHITE);
}

static void mb_log_clear(void) { sniff_ui_log_clear(&s_sniff_log, &s_mb_frame_count); }
static void mb_log_push(const char *line) { sniff_ui_log_push(&s_sniff_log, line); }
static void mb_log_draw(void)
{
    sniff_ui_log_draw(&s_sniff_log, SNIFF_LOG_STYLE_MARK, SNIFF_LOG_Y0, SNIFF_LOG_LINES_SHOW);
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
    cap_note_ui_frame();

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
        bool show = true;
        if (s_screen == UI_SCAN_MB_MAP) {
            show = (info.addr == s_scan_found[s_scan_dev_sel]);
        }
        if (show && ui_session_ui_log_ok(50u)) {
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

        char brief[48];
        mb_decode_brief(data, len, &info, brief, sizeof(brief));
        snprintf(line, sizeof(line), "%c%s %s", mark, tag, brief);
        mb_log_push(line);
        }
    }

    /* Файл: валидные и BAD (с пометкой CRC) */
    if (s_mb_paused || len < 4 || !storage_log_is_open()) {
        return;
    }
    if (info.dir != MB_DIR_REQ && info.dir != MB_DIR_RSP && info.dir != MB_DIR_BAD) {
        return;
    }

    {
        uint8_t meta[4] = {
            (uint8_t)info.dir,
            info.addr,
            info.fc,
            info.crc_ok ? 1u : 0u
        };
        cap_filter_t *f = cap_filter();
        bool match = !f->mb_use ||
                     (info.addr == f->mb_addr && (f->mb_fc == 0xFFu || info.fc == f->mb_fc));
        (void)ui_session_flog_bin(2u, meta, 4u, data, len, match);
    }
}

static void mb_log_close(void)
{
    uint32_t t0 = HAL_GetTick();
    while (storage_log_q_pending() && (HAL_GetTick() - t0) < 3000u) {
        storage_log_q_poll();
        watchdog_kick();
    }
    if (!storage_log_end()) {
        storage_log_q_reset_error();
        if (storage_owner_current() == STORAGE_OWNER_LOGGING) {
            storage_owner_release(STORAGE_OWNER_LOGGING);
        }
        set_status("log sync err");
        return;
    }
    storage_log_q_reset_error();
}

static void mb_sniff_stop(void)
{
    if (!s_mb_running) {
        sniff_rs485_set_frame_hook(NULL);
        mb_log_close();
        return;
    }
    s_mb_running = 0;
    s_mb_paused = 0;
    sniff_rs485_set_frame_hook(NULL);
    mb_log_close();
    sniff_app_set_channels(0);
    update_mb_labels();
    if (s_screen == UI_SCAN_MB_MAP) {
        redraw_scan_map(false);
        set_status("sniff стоп");
    }
}

static void mb_sniff_start(void)
{
    char p[56];

    settings_apply();
    if (baud_is_auto(s_mb_baud_idx)) {
        auto_baud_begin(&s_mb_auto, s_mb_bauds, (uint8_t)MB_BAUD_COUNT, 700u, 1u);
        s_mb_auto.since_ms = HAL_GetTick();
    }
    if (usb_msc_is_active()) {
        set_status("сначала выйди из USB");
        return;
    }
    sniff_ui_stop_all();
    apply_mb_settings();
    mb_rtu_reset();
    update_mb_labels();

    {
        cap_filter_t *f = cap_filter();
        if (f->mb_use && f->mode == CAP_FILT_MATCH) {
            snprintf(p, sizeof(p), "%s %s filt=%u", s_mb_baud_lbl, s_mb_fmt_lbl,
                     (unsigned)f->mb_addr);
        } else {
            snprintf(p, sizeof(p), "%s %s", s_mb_baud_lbl, s_mb_fmt_lbl);
        }
        {
            char logn[13];
            log_name_active(logn, "MB");
            if (!ui_session_begin(logn, "Modbus", p)) {
                cap_session_begin();
                {
                    char st[40];
                    snprintf(st, sizeof(st), "live! %s", storage_log_last_error());
                    set_status(st);
                }
            }
        }
    }
    sniff_app_set_channels(SNIFF_CH_RS485);
    sniff_rs485_bus_reset();
    sniff_app_uart_restart();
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
        char err_keep[96];
        err_keep[0] = 0;
        mb_log_clear();
        mb_sniff_start();
        if (!s_mb_running) {
            snprintf(err_keep, sizeof(err_keep), "%s", s_status);
        }
        if (s_screen == UI_SNIFF_MB) {
            redraw_sniff_mb();
            if (err_keep[0]) {
                set_status(err_keep);
            }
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

static void ua_log_clear(void) { sniff_ui_log_clear(&s_sniff_log, &s_ua_frame_count); }
static void ua_log_push(const char *line) { sniff_ui_log_push(&s_sniff_log, line); }
static void ua_log_draw(void)
{
    sniff_ui_log_draw(&s_sniff_log, SNIFF_LOG_STYLE_CYAN, SNIFF_LOG_Y0, SNIFF_LOG_LINES_SHOW);
}

static void on_ua_frame(const uint8_t *data, uint16_t len)
{
    if (!s_ua_running || !data || len == 0) {
        return;
    }

    s_ua_frame_count++;
    cap_note_ui_frame();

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

    if (!s_ua_paused && ui_session_ui_log_ok(50u)) {
        char line[UA_LOG_COLS];
        snprintf(line, sizeof(line), "RX n=%u", (unsigned)len);
        if (len >= 1) {
            snprintf(line, sizeof(line), "RX n=%u %02X%s",
                     (unsigned)len, data[0], (len > 1) ? ".." : "");
        }
        ua_log_push(line);
    }

    if (s_ua_paused || !storage_log_is_open()) {
        return;
    }

    {
        cap_filter_t *f = cap_filter();
        bool match = !f->uart_use || !f->uart_sub[0] ||
                     data_contains_ascii(data, len, f->uart_sub);
        (void)ui_session_flog_bin(1u, NULL, 0u, data, len, match);
    }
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
    sniff_app_set_channels(0);
    update_ua_labels();
}

static void ua_sniff_start(void)
{
    settings_apply();
    if (baud_is_auto(s_ua_baud_idx)) {
        auto_baud_begin(&s_ua_auto, s_mb_bauds, (uint8_t)MB_BAUD_COUNT, 700u, 3u);
        s_ua_auto.since_ms = HAL_GetTick();
    }
    apply_ua_settings();
    update_ua_labels();
    {
        char p[48];
        snprintf(p, sizeof(p), "%s %s", s_ua_baud_lbl, s_ua_fmt_lbl);
        if (usb_msc_is_active()) {
            set_status("сначала выйди из USB");
            return;
        }
        sniff_ui_stop_all();
        {
            char logn[13];
            log_name_active(logn, "UART");
            if (!ui_session_begin(logn, "UART", p)) {
                set_status("ошибка файла лога");
                return;
            }
        }
    }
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
        char err_keep[96];
        err_keep[0] = 0;
        ua_log_clear();
        ua_sniff_start();
        if (!s_ua_running) {
            snprintf(err_keep, sizeof(err_keep), "%s", s_status);
        }
        if (s_screen == UI_SNIFF_UART) {
            redraw_sniff_uart();
            if (err_keep[0]) {
                set_status(err_keep);
            }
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

static void i2_log_clear(void) { sniff_ui_log_clear(&s_sniff_log, &s_i2_frame_count); }
static void i2_log_push(const char *line) { sniff_ui_log_push(&s_sniff_log, line); }
static void i2_log_draw(void)
{
    sniff_ui_log_draw(&s_sniff_log, SNIFF_LOG_STYLE_MARK, SNIFF_LOG_Y0, SNIFF_LOG_LINES_SHOW);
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
    cap_note_ui_frame();
    const char *tag = is_read ? "RX" : "TX";
    char mark = is_read ? '<' : '>';
    const char *ack = (flags & SNIFF_I2C_FLAG_NACK) ? "NACK" : "ACK";

    if (!s_i2_paused) {
        bool show = true;
        if (s_screen == UI_SCAN_I2C_MAP && addr != s_scan_found[s_scan_dev_sel]) {
            show = false; /* UI только выбранный адрес; файл — cap_policy */
        }
        if (show && ui_session_ui_log_ok(50u)) {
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
    }

    if (s_i2_paused || !storage_log_is_open()) {
        return;
    }

    {
        uint8_t meta[2] = { addr, flags };
        cap_filter_t *f = cap_filter();
        bool match = !f->i2c_use || addr == f->i2c_addr;
        (void)ui_session_flog_bin(3u, meta, 2u, data, len, match);
    }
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
    sniff_app_set_channels(0);
    update_i2_labels();
    if (s_screen == UI_SCAN_I2C_MAP) {
        redraw_scan_map(true);
        set_status("sniff стоп");
    }
}

static void i2_sniff_start(void)
{
    settings_apply();
    update_i2_labels();
    {
        char p[48];
        cap_filter_t *f = cap_filter();
        if (f->i2c_use && f->mode == CAP_FILT_MATCH) {
            snprintf(p, sizeof(p), "filt=0x%02X adr=%s", f->i2c_addr, s_i2_adr_lbl);
        } else {
            snprintf(p, sizeof(p), "filt=%s adr=%s", s_i2_filt_lbl, s_i2_adr_lbl);
        }
        if (usb_msc_is_active()) {
            set_status("сначала выйди из USB");
            return;
        }
        sniff_ui_stop_all();
        {
            char logn[13];
            log_name_active(logn, "I2C");
            if (!ui_session_begin(logn, "I2C", p)) {
                /* Живой экран без файла — опрос шины не нужен для старта */
                cap_session_begin();
                {
                    char st[40];
                    snprintf(st, sizeof(st), "live! %s", storage_log_last_error());
                    set_status(st);
                }
            }
        }
    }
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
        char err_keep[96];
        err_keep[0] = 0;
        i2_log_clear();
        i2_sniff_start();
        if (!s_i2_running) {
            snprintf(err_keep, sizeof(err_keep), "%s", s_status);
        }
        if (s_screen == UI_SNIFF_I2C) {
            redraw_sniff_i2c();
            if (err_keep[0]) {
                set_status(err_keep);
            }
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

static void can_log_clear(void) { sniff_ui_log_clear(&s_sniff_log, &s_can_frame_count); }
static void can_log_push(const char *line) { sniff_ui_log_push(&s_sniff_log, line); }
static void can_log_draw(void)
{
    sniff_ui_log_draw(&s_sniff_log, SNIFF_LOG_STYLE_CYAN, SNIFF_LOG_Y0, SNIFF_LOG_LINES_SHOW);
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
    cap_note_ui_frame();
    if (!s_can_paused && ui_session_ui_log_ok(50u)) {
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

    if (s_can_paused || !storage_log_is_open()) {
        return;
    }

    {
        uint8_t meta[6];
        uint8_t n = dlc > 8 ? 8 : dlc;
        meta[0] = (uint8_t)(id & 0xFFu);
        meta[1] = (uint8_t)((id >> 8) & 0xFFu);
        meta[2] = (uint8_t)((id >> 16) & 0xFFu);
        meta[3] = (uint8_t)((id >> 24) & 0xFFu);
        meta[4] = (uint8_t)((ext ? 1u : 0u) | (rtr ? 2u : 0u));
        meta[5] = n;
        cap_filter_t *f = cap_filter();
        uint32_t mask = f->can_mask ? f->can_mask : 0x1FFFFFFFu;
        bool match = !f->can_use || ((id & mask) == (f->can_id & mask));
        (void)ui_session_flog_bin(4u, meta, 6u, rtr ? NULL : data, rtr ? 0u : n, match);
    }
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
    sniff_app_set_channels(0);
    update_can_labels();
}

static void can_sniff_start(void)
{
    settings_apply();
    apply_can_settings();
    if (!sniff_can_init(s_can_rates[s_can_rate_idx])) {
        set_status("нет MCP2515");
        return;
    }
    if (usb_msc_is_active()) {
        set_status("сначала выйди из USB");
        return;
    }
    sniff_ui_stop_all();
    update_can_labels();
    {
        char p[40];
        char logn[13];
        snprintf(p, sizeof(p), "%s filt=%s", s_can_rate_lbl, s_can_filt_lbl);
        log_name_active(logn, "CAN");
        if (!ui_session_begin(logn, "CAN", p)) {
            set_status("ошибка файла лога");
            return;
        }
    }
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
        char err_keep[96];
        err_keep[0] = 0;
        can_log_clear();
        can_sniff_start();
        if (!s_can_running) {
            snprintf(err_keep, sizeof(err_keep), "%s", s_status);
        }
        if (s_screen == UI_SNIFF_CAN) {
            redraw_sniff_can();
            if (err_keep[0]) {
                set_status(err_keep);
            }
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
    return obd_can_is_req(id) || obd_can_is_rsp(id);
}

static bool obd_is_request(uint32_t id)
{
    return obd_can_is_req(id);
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

static void obd_log_clear(void) { sniff_ui_log_clear(&s_sniff_log, &s_obd_frame_count); }
static void obd_log_push(const char *line) { sniff_ui_log_push(&s_sniff_log, line); }
static void obd_log_draw(void)
{
    sniff_ui_log_draw(&s_sniff_log, SNIFF_LOG_STYLE_OBD, SNIFF_LOG_Y0, SNIFF_LOG_LINES_SHOW);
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
        if (!s_obd_paused && storage_log_is_open() && n && data) {
            uint8_t ft = (uint8_t)(data[0] >> 4);
            if (ft == 0x1u || ft == 0x2u) {
                char file_line[96];
                snprintf(file_line, sizeof(file_line),
                         "ISOTP (id-0x%lX, pci-%02X, n-%u)\r\n",
                         (unsigned long)id, data[0], (unsigned)n);
                (void)ui_session_flog_line_ex(file_line, !cap_filter()->can_use ||
                    id == cap_filter()->can_id);
            }
        }
        return;
    }

    s_obd_frame_count++;
    cap_note_ui_frame();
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
    if (decoded) {
        snprintf(s_obd_live, sizeof(s_obd_live), "%s", summary);
    }

    if (!s_obd_paused && ui_session_ui_log_ok(50u)) {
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

    if (s_obd_paused || !storage_log_is_open()) {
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
                 "%s (id-0x%lX, NRC-%s/%02X, req_svc-%02X, datd-%s)%s\r\n",
                 tag, (unsigned long)id,
                 nr ? nr : "?",
                 pdu.nrc, pdu.pid, data_hex,
                 pdu.multi ? " MF" : "");
    } else if (decoded) {
        snprintf(file_line, sizeof(file_line),
                 "%s (id-0x%lX, %s, datd-%s)%s\r\n",
                 tag, (unsigned long)id, summary, data_hex,
                 pdu.multi ? " MF" : "");
    } else if (pdu.has_did) {
        snprintf(file_line, sizeof(file_line),
                 "%s (id-0x%lX, svc-%02X, DID-%04X, datd-%s)%s\r\n",
                 tag, (unsigned long)id, pdu.svc, (unsigned)pdu.did, data_hex,
                 pdu.multi ? " MF" : "");
    } else {
        snprintf(file_line, sizeof(file_line),
                 "%s (id-0x%lX, svc-%02X, datd-%s)%s\r\n",
                 tag, (unsigned long)id, pdu.svc, data_hex,
                 pdu.multi ? " MF" : "");
    }
    (void)ui_session_flog_line_ex(file_line, !cap_filter()->can_use ||
        id == cap_filter()->can_id);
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
    sniff_app_set_channels(0);
    update_obd_labels();
}

static void obd_sniff_start(void)
{
    settings_apply();
    apply_obd_settings();
    if (!sniff_can_init(s_can_rates[s_obd_rate_idx])) {
        set_status("нет MCP2515");
        return;
    }
    if (usb_msc_is_active()) {
        set_status("сначала выйди из USB");
        return;
    }
    sniff_ui_stop_all();
    update_obd_labels();
    {
        char p[40];
        char logn[13];
        snprintf(p, sizeof(p), "%s filt=%s", s_obd_rate_lbl, s_obd_filt_lbl);
        log_name_active(logn, "OBD");
        if (!ui_session_begin(logn, "OBD/UDS", p)) {
            set_status("ошибка файла лога");
            return;
        }
    }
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
        char err_keep[96];
        err_keep[0] = 0;
        obd_log_clear();
        obd_sniff_start();
        if (!s_obd_running) {
            snprintf(err_keep, sizeof(err_keep), "%s", s_status);
        }
        if (s_screen == UI_SNIFF_OBD) {
            redraw_sniff_obd();
            if (err_keep[0]) {
                set_status(err_keep);
            }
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

static void cycle_capture_filter(void)
{
    cap_filter_t *f = cap_filter();
    cap_filter_cycle_mode();
    if (s_screen == UI_SNIFF_CAN || s_screen == UI_SNIFF_OBD) {
        f->can_use = 1u;
        f->can_id = OBD_CAN_REQ_ID;
        f->can_mask = 0x7FFu;
    } else if (s_screen == UI_SNIFF_MB) {
        f->mb_use = 1u;
        f->mb_addr = f->mb_addr ? f->mb_addr : 1u;
        f->mb_fc = 0xFFu;
    } else if (s_screen == UI_SNIFF_I2C) {
        f->i2c_use = 1u;
        f->i2c_addr = f->i2c_addr ? f->i2c_addr : 0x50u;
    } else if (s_screen == UI_SNIFF_UART) {
        f->uart_use = 1u;
        snprintf(f->uart_sub, sizeof(f->uart_sub), "ERR");
    }
    set_status(cap_filter_mode_label());
}

static void go_home(void)
{
    if (s_screen == UI_SCOPE) {
        leave_scope();
    }
    if (s_screen == UI_USB && usb_msc_is_active()) {
        usb_msc_stop();
    }
    s_screen = UI_HOME; /* до stop_all — иначе map перерисуется */
    sniff_ui_stop_all();
    redraw_home();
}

static void go_sniff_menu(void)
{
    sniff_ui_stop_all();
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
    if (s_sobd_active) {
        scan_obd_ui_stop();
    }
    if (s_scan_can_active) {
        scan_can_ui_stop();
    }
    if (s_mb_scan_active) {
        scan_mb_ui_stop();
    }
    if (s_i2c_scan_active) {
        scan_i2c_ui_stop();
    }
    s_screen = UI_SCAN_MENU;
    redraw_scan_menu();
}

static void go_scan_i2c(void)
{
    s_screen = UI_SCAN_I2C;
    redraw_scan_i2c();
}

static void go_scan_mb(void)
{
    s_screen = UI_SCAN_MB;
    sync_mb_settings_from_app();
    apply_mb_scan_settings();
    redraw_scan_mb();
}

static void update_sobd_rate_lbl(void)
{
    uint32_t r = s_can_rates[s_obd_rate_idx];
    if (r >= 1000000u) {
        snprintf(s_sobd_rate_lbl, sizeof(s_sobd_rate_lbl), "bitrate 1M");
    } else {
        snprintf(s_sobd_rate_lbl, sizeof(s_sobd_rate_lbl), "bitrate %luk",
                 (unsigned long)(r / 1000u));
    }
}

static void scan_obd_line_cb(const char *line)
{
    char live[SNIFF_LOG_COLS];
    if (!line) {
        return;
    }
    snprintf(live, sizeof(live), "%s", line);
    sniff_ui_log_push(&s_sniff_log, live);
    if (storage_log_is_open()) {
        char body[160];
        snprintf(body, sizeof(body), "%s\r\n", line);
        ui_session_flog_line(body);
    }
}

static void scan_obd_ui_stop(void)
{
    scan_obd_stop();
    sniff_can_set_frame_hook(NULL);
    (void)sniff_can_set_opmode(SNIFF_CAN_MODE_LISTEN);
    (void)storage_log_end();
    sniff_app_set_channels(0);
    s_sobd_active = 0;
    s_sobd_confirm = 0;
}

static void scan_obd_ui_finish_if_done(void)
{
    scan_obd_state_t st = scan_obd_state();
    if (!s_sobd_active) {
        return;
    }
    if (st == SCAN_OBD_RUNNING) {
        return;
    }
    (void)storage_log_end();
    sniff_app_set_channels(0);
    (void)sniff_can_set_opmode(SNIFF_CAN_MODE_LISTEN);
    sniff_can_set_frame_hook(NULL);
    s_sobd_active = 0;
    if (s_screen == UI_SCAN_OBD) {
        redraw_scan_obd();
        if (st == SCAN_OBD_DONE) {
            set_status(scan_obd_progress_pct() ? "скан завершён" : "скан завершён");
        } else if (st == SCAN_OBD_ERROR) {
            set_status("ошибка скана");
        } else {
            set_status("остановлено");
        }
    }
}

static bool scan_obd_ui_start(uint8_t mask)
{
    char p[40];
    char logn[13];

    if (usb_msc_is_active()) {
        set_status("сначала выйди из USB");
        return false;
    }
    if (mask == 0) {
        set_status("выберите Mode");
        return false;
    }
    sniff_ui_stop_all();
    settings_apply();
    apply_obd_settings();
    update_sobd_rate_lbl();
    sniff_ui_log_clear(&s_sniff_log, NULL);
    /* Как у сниффера: сначала MCP, потом лог на W25Q (общий SPI1). */
    if (!sniff_can_init(s_can_rates[s_obd_rate_idx])) {
        set_status("нет MCP2515");
        return false;
    }
    {
        char rs[12];
        uint32_t r = s_can_rates[s_obd_rate_idx];
        if (r >= 1000000u) {
            snprintf(rs, sizeof(rs), "1M");
        } else {
            snprintf(rs, sizeof(rs), "%luk", (unsigned long)(r / 1000u));
        }
        snprintf(p, sizeof(p), "%s scan", rs);
    }
    log_name_active(logn, "OBDMAP");
    if (!ui_session_begin(logn, "OBD/UDS", p)) {
        set_status("ошибка файла лога");
        return false;
    }
    scan_obd_set_line_fn(scan_obd_line_cb);
    sniff_app_set_channels(SNIFF_CH_CAN);
    if (!scan_obd_begin(mask, s_can_rates[s_obd_rate_idx])) {
        (void)storage_log_end();
        sniff_app_set_channels(0);
        char st[40];
        scan_obd_status_text(st, sizeof(st));
        set_status(st[0] ? st : "старт OBD fail");
        return false;
    }
    s_sobd_active = 1;
    return true;
}

static void go_scan_obd(void)
{
    s_screen = UI_SCAN_OBD;
    s_sobd_confirm = 0;
    if (s_sobd_modes == 0) {
        s_sobd_modes = (uint8_t)(SCAN_OBD_MODE_01 | SCAN_OBD_MODE_03 | SCAN_OBD_MODE_09);
    }
    if (s_obd_rate_idx >= CAN_RATE_COUNT) {
        s_obd_rate_idx = 1;
    }
    update_sobd_rate_lbl();
    redraw_scan_obd();
}

static void update_scan_can_labels(void)
{
    uint32_t r = s_can_rates[s_scan_can_rate_idx % CAN_RATE_COUNT];
    uint32_t dur = s_scan_can_durs_ms[s_scan_can_dur_idx % SCAN_CAN_DUR_COUNT];
    if (r >= 1000000u) {
        snprintf(s_scan_can_rate_lbl, sizeof(s_scan_can_rate_lbl), "bitrate 1M");
    } else {
        snprintf(s_scan_can_rate_lbl, sizeof(s_scan_can_rate_lbl), "bitrate %luk",
                 (unsigned long)(r / 1000u));
    }
    if (dur == 0u) {
        snprintf(s_scan_can_dur_lbl, sizeof(s_scan_can_dur_lbl), "время ∞");
    } else {
        snprintf(s_scan_can_dur_lbl, sizeof(s_scan_can_dur_lbl), "время %lus",
                 (unsigned long)(dur / 1000u));
    }
}

static void scan_can_write_map_log(void)
{
    const scan_can_entry_t *e = scan_can_entries();
    uint16_t n = scan_can_count();
    char line[128];
    uint16_t i;

    if (!storage_log_is_open() || !e) {
        return;
    }
    snprintf(line, sizeof(line), "# MAP CAN rate=%s ids=%u%s\r\n",
             s_scan_can_rate_lbl, (unsigned)n,
             scan_can_overflow() ? " FULL" : "");
    ui_session_flog_line(line);
    for (i = 0; i < n; i++) {
        char hex[24];
        uint8_t d = e[i].dlc;
        uint8_t k;
        hex[0] = 0;
        if (d > 8u) {
            d = 8u;
        }
        for (k = 0; k < d; k++) {
            snprintf(&hex[k * 2u], 3, "%02X", e[i].data[k]);
        }
        if (e[i].ext) {
            snprintf(line, sizeof(line),
                     "ID 0x%lX ext=1 rtr=%u n=%lu dlc=%u datd-%s\r\n",
                     (unsigned long)e[i].id, (unsigned)e[i].rtr,
                     (unsigned long)e[i].count, (unsigned)e[i].dlc, hex);
        } else {
            snprintf(line, sizeof(line),
                     "ID 0x%lX ext=0 rtr=%u n=%lu dlc=%u datd-%s\r\n",
                     (unsigned long)e[i].id, (unsigned)e[i].rtr,
                     (unsigned long)e[i].count, (unsigned)e[i].dlc, hex);
        }
        ui_session_flog_line(line);
    }
}

static void scan_can_ui_stop(void)
{
    scan_can_stop();
    sniff_can_set_frame_hook(NULL);
    (void)sniff_can_set_opmode(SNIFF_CAN_MODE_LISTEN);
    (void)storage_log_end();
    sniff_app_set_channels(0);
    s_scan_can_active = 0;
}

static void go_scan_can_list(void)
{
    s_screen = UI_SCAN_CAN_LIST;
    s_scan_can_list_page = 0;
    redraw_scan_can_list();
}

static void scan_can_ui_finish_if_done(void)
{
    scan_can_state_t st = scan_can_state();
    if (!s_scan_can_active) {
        return;
    }
    if (st == SCAN_CAN_RUNNING) {
        return;
    }
    scan_can_write_map_log();
    (void)storage_log_end();
    sniff_app_set_channels(0);
    sniff_can_set_frame_hook(NULL);
    (void)sniff_can_set_opmode(SNIFF_CAN_MODE_LISTEN);
    s_scan_can_active = 0;
    go_scan_can_list();
    if (st == SCAN_CAN_DONE) {
        set_status(scan_can_overflow() ? "готово (таблица полна)" : "скан завершён");
    } else if (st == SCAN_CAN_ERROR) {
        set_status("ошибка скана");
    } else {
        set_status("остановлено");
    }
}

static bool scan_can_ui_start(void)
{
    char p[40];
    char logn[13];
    uint32_t dur;

    if (usb_msc_is_active()) {
        set_status("сначала выйди из USB");
        return false;
    }
    sniff_ui_stop_all();
    settings_apply();
    update_scan_can_labels();
    dur = s_scan_can_durs_ms[s_scan_can_dur_idx % SCAN_CAN_DUR_COUNT];

    if (!sniff_can_init(s_can_rates[s_scan_can_rate_idx % CAN_RATE_COUNT])) {
        set_status("нет MCP2515");
        return false;
    }
    snprintf(p, sizeof(p), "%s %s", s_scan_can_rate_lbl, s_scan_can_dur_lbl);
    log_name_active(logn, "CANMAP");
    if (!ui_session_begin(logn, "CAN", p)) {
        set_status("ошибка файла лога");
        return false;
    }
    sniff_app_set_channels(SNIFF_CH_CAN);
    if (!scan_can_begin(s_can_rates[s_scan_can_rate_idx % CAN_RATE_COUNT], dur)) {
        char st[40];
        (void)storage_log_end();
        sniff_app_set_channels(0);
        scan_can_status_text(st, sizeof(st));
        set_status(st[0] ? st : "ошибка скана");
        return false;
    }
    s_scan_can_active = 1;
    return true;
}

static void go_scan_can(void)
{
    if (s_scan_can_rate_idx >= CAN_RATE_COUNT) {
        s_scan_can_rate_idx = 1;
    }
    update_scan_can_labels();
    s_screen = UI_SCAN_CAN;
    redraw_scan_can();
}

static void scan_can_open_sniff(uint16_t idx)
{
    const scan_can_entry_t *e = scan_can_entries();
    cap_filter_t *f;

    if (!e || idx >= scan_can_count()) {
        return;
    }
    f = cap_filter();
    f->mode = CAP_FILT_ALL;
    f->can_use = 1u;
    f->can_id = e[idx].id;
    f->can_mask = e[idx].ext ? 0x1FFFFFFFu : 0x7FFu;
    f->i2c_use = 0u;
    f->mb_use = 0u;
    f->uart_use = 0u;

    s_can_rate_idx = s_scan_can_rate_idx % CAN_RATE_COUNT;
    s_screen = UI_SNIFF_CAN;
    can_log_clear();
    can_sniff_start();
    redraw_sniff_can();
    if (s_can_running) {
        set_status(storage_log_is_open() ? "sniff → CAN id" : "sniff live");
    }
}

static void go_scan_i2c_list(void)
{
    if (s_i2_running) {
        i2_sniff_stop();
    }
    s_screen = UI_SCAN_I2C_LIST;
    s_scan_list_page = 0;
    redraw_scan_dev_list(true);
}

static void go_scan_mb_list(void)
{
    if (s_mb_running) {
        mb_sniff_stop();
    }
    s_screen = UI_SCAN_MB_LIST;
    s_scan_list_page = 0;
    redraw_scan_dev_list(false);
}

static void go_scan_i2c_map(uint8_t idx)
{
    if (idx >= s_scan_found_n) {
        return;
    }
    if (s_i2_running) {
        i2_sniff_stop();
    }
    s_scan_dev_sel = idx;
    s_map_i2c_width8 = 1;
    s_map_i2c_start_i = 0;
    s_map_i2c_len_i = 1; /* 64 */
    s_map_have = 0;
    s_map_scroll = 0;
    s_screen = UI_SCAN_I2C_MAP;
    redraw_scan_map(true);
}

static void go_scan_mb_map(uint8_t idx)
{
    if (idx >= s_scan_found_n) {
        return;
    }
    if (s_mb_running) {
        mb_sniff_stop();
    }
    s_scan_dev_sel = idx;
    s_map_mb_type = (uint8_t)SCAN_MB_MAP_HOLDING;
    s_map_mb_start_i = 0;
    s_map_mb_qty_i = 1; /* 16 */
    s_map_have = 0;
    s_map_scroll = 0;
    s_screen = UI_SCAN_MB_MAP;
    redraw_scan_map(false);
}

static void map_apply_addr_filter(bool i2c)
{
    cap_filter_t *f = cap_filter();
    f->mode = CAP_FILT_MATCH;
    if (i2c) {
        f->i2c_use = 1u;
        f->i2c_addr = s_scan_found[s_scan_dev_sel];
        f->mb_use = 0u;
        f->can_use = 0u;
        f->uart_use = 0u;
    } else {
        f->mb_use = 1u;
        f->mb_addr = s_scan_found[s_scan_dev_sel];
        f->mb_fc = 0xFFu;
        f->i2c_use = 0u;
        f->can_use = 0u;
        f->uart_use = 0u;
    }
}

/** Лог на карте: scale=1, до 3 строк (размер кольца). */
static void map_draw_sniff_log(void)
{
    const uint16_t y0 = 104;
    const uint8_t max_lines = SNIFF_LOG_LINES_SHOW;
    const uint16_t line_h = 14;
    ili9341_fill_rect(8, y0, 304, (uint16_t)(max_lines * line_h), COLOR_BLACK);
    if (s_sniff_log.count == 0) {
        ili9341_draw_str(10, y0, "(sniff: ожидание кадров...)", COLOR_GRAY, COLOR_BLACK, 1);
        s_sniff_log.dirty = 0;
        return;
    }
    uint8_t n = s_sniff_log.count;
    if (n > max_lines) {
        n = max_lines;
    }
    uint8_t first = (uint8_t)((s_sniff_log.head + SNIFF_LOG_LINES - n) % SNIFF_LOG_LINES);
    for (uint8_t i = 0; i < n; i++) {
        const char *text = s_sniff_log.lines[(first + i) % SNIFF_LOG_LINES];
        uint16_t color = COLOR_CYAN;
        char c0 = text[0];
        if (c0 == '>') {
            color = COLOR_CYAN;
        } else if (c0 == '<') {
            color = COLOR_GREEN;
        } else if (c0 == '!') {
            color = COLOR_RED;
        } else {
            color = COLOR_YELLOW;
        }
        ili9341_draw_str(8, (uint16_t)(y0 + i * line_h), text, color, COLOR_BLACK, 1);
    }
    s_sniff_log.dirty = 0;
}

static void map_sniff_toggle(bool i2c)
{
    if (i2c) {
        if (s_i2_running) {
            i2_sniff_stop();
            return;
        }
        map_apply_addr_filter(true);
        i2_log_clear();
        i2_sniff_start();
        redraw_scan_map(true);
        if (s_i2_running) {
            set_status(storage_log_is_open() ? "sniff → I2C" : "sniff live");
        }
        /* иначе оставляем статус из i2_sniff_start (USB / ошибка файла) */
    } else {
        if (s_mb_running) {
            mb_sniff_stop();
            return;
        }
        map_apply_addr_filter(false);
        mb_log_clear();
        mb_sniff_start();
        redraw_scan_map(false);
        if (s_mb_running) {
            set_status(storage_log_is_open() ? "sniff → MB" : "sniff live");
        }
    }
}

static void go_usb(void)
{
    s_screen = UI_USB;
    s_usb_confirm = 0;
    usb_msc_set_readonly(s_settings.usb_readonly != 0u);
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
    watchdog_kick();
    if (!storage_log_read_at(s_log_view_name, start, s_log_view_chunk,
                             (uint16_t)sizeof(s_log_view_chunk), &got)) {
        snprintf(s_log_view_lines[0], LOG_VIEW_COLS, "(ошибка чтения)");
        s_log_view_n = 1;
        s_log_at_end = 1;
        return;
    }
    if (got == 0) {
        snprintf(s_log_view_lines[0], LOG_VIEW_COLS, "(конец файла)");
        s_log_view_n = 1;
        s_log_at_end = 1;
        return;
    }

    if (s_log_view_bin1) {
        uint8_t at_end = 0;
        s_log_view_n = ui_log_bin_fill_lines(s_log_view_chunk, got, start,
                                             s_log_view_size,
                                             s_log_view_lines, LOG_VIEW_LINES,
                                             &s_log_view_off, &s_log_view_next,
                                             &at_end);
        s_log_at_end = at_end;
        if (s_log_view_n == 0u) {
            snprintf(s_log_view_lines[0], LOG_VIEW_COLS, "(нет строк)");
            s_log_view_n = 1;
        }
        return;
    }

    uint16_t i = 0;
    /* Выровнять на начало строки (\n или \r\n). Нет разделителя — показать сырой кусок. */
    if (start > 0u) {
        uint16_t j = 0;
        while (j < got && s_log_view_chunk[j] != '\n' && s_log_view_chunk[j] != '\r') {
            j++;
        }
        if (j < got) {
            if (s_log_view_chunk[j] == '\r') {
                j++;
            }
            if (j < got && s_log_view_chunk[j] == '\n') {
                j++;
            }
            i = j;
            s_log_view_off = start + i;
        } else {
            i = 0;
            s_log_view_off = start;
        }
    }

    while (s_log_view_n < LOG_VIEW_LINES && i < got) {
        /* Пустые строки (\r\n\r\n в сэмплах) не занимают ряды экрана */
        while (i < got &&
               (s_log_view_chunk[i] == '\r' || s_log_view_chunk[i] == '\n')) {
            i++;
        }
        if (i >= got) {
            break;
        }

        uint8_t col = 0;
        while (i < got && col + 1u < LOG_VIEW_COLS) {
            uint8_t b = s_log_view_chunk[i];
            if (b == '\n' || b == '\r') {
                break;
            }
            char c = (char)b;
            if (b < 0x20u || b == 0x7Fu) {
                c = '.';
            }
            s_log_view_lines[s_log_view_n][col++] = c;
            i++;
        }
        s_log_view_lines[s_log_view_n][col] = '\0';
        if (col > 0u) {
            s_log_view_n++;
        }

        if (i < got && (s_log_view_chunk[i] == '\r' || s_log_view_chunk[i] == '\n')) {
            if (s_log_view_chunk[i] == '\r') {
                i++;
            }
            if (i < got && s_log_view_chunk[i] == '\n') {
                i++;
            }
        } else if (i < got && col + 1u >= LOG_VIEW_COLS) {
            /* Перенос длинной строки — следующий ряд без сдвига i уже на месте */
        }
        s_log_view_next = start + i;
    }

    if (s_log_view_n == 0u) {
        /* Кусок без печатных символов — показать как есть по ширине */
        i = 0;
        while (s_log_view_n < LOG_VIEW_LINES && i < got) {
            uint8_t col = 0;
            while (i < got && col + 1u < LOG_VIEW_COLS) {
                uint8_t b = s_log_view_chunk[i++];
                char c = (char)b;
                if (b == '\r' || b == '\n') {
                    c = ' ';
                } else if (b < 0x20u || b >= 0x7Fu) {
                    c = '.';
                }
                s_log_view_lines[s_log_view_n][col++] = c;
            }
            s_log_view_lines[s_log_view_n][col] = '\0';
            s_log_view_n++;
            s_log_view_next = start + i;
        }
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
    uint32_t start = (s_log_view_size > 800u) ? (s_log_view_size - 800u) : 0u;
    log_view_load(start);
    /* Если хвост «пустой» (паддинг/без текста) — показать начало файла */
    if (s_log_view_n == 0u ||
        (s_log_view_n == 1u && s_log_view_lines[0][0] == '(')) {
        log_view_load(0);
        return;
    }
    if (!s_log_at_end && s_log_view_next > start &&
        s_log_view_next < s_log_view_size) {
        watchdog_kick();
        log_view_load(s_log_view_next);
        if (s_log_view_n == 0u) {
            log_view_load(start);
        }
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
    for (uint8_t guard = 0; guard < 24u; guard++) {
        watchdog_kick();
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

static void log_view_prev_session(void)
{
    uint16_t got;
    uint32_t pos = s_log_view_off;
    while (pos > 0u) {
        uint32_t start = pos > LOG_VIEW_CHUNK ? pos - LOG_VIEW_CHUNK : 0u;
        got = 0;
        watchdog_kick();
        if (!storage_log_read_at(s_log_view_name, start, s_log_view_chunk,
                                 (uint16_t)sizeof(s_log_view_chunk), &got)) {
            break;
        }
        for (int32_t i = (int32_t)got - 10; i >= 0; i--) {
            if (memcmp(&s_log_view_chunk[i], "# SESSION", 9u) == 0) {
                log_view_load(start + (uint32_t)i);
                return;
            }
        }
        if (start == 0u) {
            break;
        }
        pos = start;
    }
}

static void log_list_sync_page(void)
{
    s_log_list_page = (uint8_t)(s_log_list_sel / 5u);
}

static void log_list_refresh_cache(void)
{
    for (uint8_t i = 0; i < (uint8_t)LOG_FILE_COUNT; i++) {
        uint32_t sz = 0;
        s_log_exist_cache[i] = storage_log_stat(s_log_names[i], &sz) ? 1u : 0u;
        s_log_size_cache[i] = sz;
    }
    s_log_cache_ready = 1;
}

static void log_list_format_row(uint8_t slot, uint8_t idx)
{
    if (slot >= 5u || idx >= (uint8_t)LOG_FILE_COUNT) {
        return;
    }
    if (s_log_exist_cache[idx]) {
        uint32_t sz = s_log_size_cache[idx];
        const char *mark = snf_name_is_snf(s_log_names[idx]) ? "*" : " ";
        if (sz >= 1024u) {
            snprintf(s_log_item_lbl[slot], sizeof(s_log_item_lbl[slot]),
                     "%s%s %luK", mark, s_log_names[idx], (unsigned long)(sz / 1024u));
        } else {
            snprintf(s_log_item_lbl[slot], sizeof(s_log_item_lbl[slot]),
                     "%s%s %luB", mark, s_log_names[idx], (unsigned long)sz);
        }
    } else {
        const char *mark = snf_name_is_snf(s_log_names[idx]) ? "*" : " ";
        snprintf(s_log_item_lbl[slot], sizeof(s_log_item_lbl[slot]),
                 "%s%s —", mark, s_log_names[idx]);
    }
}

static void log_list_draw_row(uint8_t slot, uint8_t idx, uint8_t selected)
{
    if (slot >= 5u || idx >= (uint8_t)LOG_FILE_COUNT) {
        return;
    }
    log_list_format_row(slot, idx);
    draw_mb_setting_btn(&s_log_items[slot], s_log_item_lbl[slot],
                        selected ? COLOR_ORANGE : COLOR_BLUE);
}

static void log_list_draw_rows(void)
{
    for (uint8_t i = 0; i < 5u; i++) {
        uint8_t idx = (uint8_t)(s_log_list_page * 5u + i);
        if (idx >= (uint8_t)LOG_FILE_COUNT) {
            ili9341_fill_rect(s_log_items[i].x, s_log_items[i].y,
                              s_log_items[i].w, s_log_items[i].h, COLOR_BLACK);
            continue;
        }
        log_list_draw_row(i, idx, s_log_list_sel == idx);
    }
}

static void log_list_step(int delta)
{
    uint8_t old_sel = s_log_list_sel;
    uint8_t old_page = s_log_list_page;
    int n = (int)LOG_FILE_COUNT;
    int sel = ((int)s_log_list_sel + delta) % n;
    if (sel < 0) {
        sel += n;
    }
    s_log_list_sel = (uint8_t)sel;
    log_list_sync_page();

    if (!s_log_cache_ready) {
        log_list_refresh_cache();
    }

    if (s_log_list_page == old_page) {
        /* Та же страница — только снять/поставить подсветку, без flash и без fill */
        uint8_t old_slot = (uint8_t)(old_sel % 5u);
        uint8_t new_slot = (uint8_t)(s_log_list_sel % 5u);
        log_list_draw_row(old_slot, old_sel, 0);
        log_list_draw_row(new_slot, s_log_list_sel, 1);
    } else {
        log_list_draw_rows();
    }
}

static void redraw_log_list(void)
{
    if (!s_log_cache_ready) {
        log_list_refresh_cache();
    }
    ili9341_fill(COLOR_BLACK);
    draw_header("Логи");
    log_list_draw_rows();
    draw_button(&s_log_list_up, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_log_list_dn, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_log_list_back, COLOR_DKGRAY, COLOR_WHITE);
}

static void redraw_log_view(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header(s_log_view_name);
    ili9341_fill_rect(8, 40, 304, (uint16_t)(LOG_VIEW_LINES * 15u), COLOR_BLACK);
    for (uint8_t i = 0; i < s_log_view_n; i++) {
        if (s_log_view_lines[i][0] == '\0') {
            continue;
        }
        ili9341_draw_str(8, (uint16_t)(40u + i * 15u), s_log_view_lines[i],
                         COLOR_WHITE, COLOR_BLACK, 1);
    }
    if (s_log_view_n == 0) {
        ili9341_draw_str(8, 40, "(нет данных)", COLOR_YELLOW, COLOR_BLACK, 1);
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
    draw_button(&s_log_sess, COLOR_DKGRAY, COLOR_WHITE);
    draw_button(&s_log_back, COLOR_RED, COLOR_WHITE);
}

static void go_log_list(void)
{
    if (storage_log_is_open()) {
        (void)storage_log_end();
    }
    s_log_list_sel = 0;
    s_log_list_page = 0;
    s_log_cache_ready = 0; /* размеры могли измениться после USB/сниффа */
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
    s_log_view_bin1 = ui_log_bin_probe(s_log_view_name) ? 1u : 0u;
    s_screen = UI_LOG_VIEW;
    /* Открывать с начала — хвост по кнопке «Кон» */
    log_view_load(0);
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
        ili9341_draw_str(16, 96, "MB/UART/I2C/CAN/OBD (по 1 МБ)", COLOR_ORANGE, COLOR_BLACK, 1);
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
    bool snf_ok = snf_selftest();
    s_usb_confirm = 0;
    redraw_usb();
    if (!ok) {
        set_status("Ошибка формата");
    } else if (!snf_ok) {
        set_status("Формат OK, SNF FAIL");
    } else {
        set_status("Формат OK, SNF OK");
    }
    led_blink(ok && snf_ok ? 2 : 4);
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
    s_settings.brightness = ili9341_get_backlight();
    xpt2046_get_cal(&s_settings.cal);
    s_settings.usb_readonly = usb_msc_is_readonly() ? 1u : 0u;
    (void)ui_settings_save(&s_settings);
}

static void settings_apply(void)
{
    sniff_usart_set_idle_ms(s_settings.uart_idle_ms);
    /* Modbus RTU: пауза T3.5 от baud, не фиксированный Idle из настроек */
    sniff_rs485_set_idle_ms(0);
    usb_msc_set_readonly(s_settings.usb_readonly != 0u);
}

static void update_settings_labels(void)
{
    snprintf(s_set_idle_lbl, sizeof(s_set_idle_lbl), "Idle %u",
             (unsigned)s_settings.uart_idle_ms);
    snprintf(s_set_scan_lbl, sizeof(s_set_scan_lbl), "MB %u-%u",
             (unsigned)s_settings.mb_scan_from, (unsigned)s_settings.mb_scan_to);
    snprintf(s_set_usb_lbl, sizeof(s_set_usb_lbl), "USB %s",
             s_settings.usb_readonly ? "RO" : "RW");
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
    update_settings_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Настройки");
    draw_button(&s_set_bl_m, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_set_bl_p, COLOR_BLUE, COLOR_WHITE);
    {
        uint16_t tw = ili9341_str_width(s_bl_lbl, 2);
        uint16_t tx = (uint16_t)((TFT_WIDTH - tw) / 2u);
        ili9341_draw_str(tx, 56, s_bl_lbl, COLOR_YELLOW, COLOR_BLACK, 2);
    }
    draw_button(&s_set_cal, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_set_diag, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_set_test, COLOR_ORANGE, COLOR_BLACK);
    draw_mb_setting_btn(&s_set_idle, s_set_idle_lbl, COLOR_BLUE);
    draw_mb_setting_btn(&s_set_scan, s_set_scan_lbl, COLOR_BLUE);
    draw_mb_setting_btn(&s_set_usb_ro, s_set_usb_lbl, COLOR_BLUE);
    draw_button(&s_set_back, COLOR_DKGRAY, COLOR_WHITE);
    set_status("настройки сохраняются при выходе");
}

static void redraw_diag(void)
{
    char diag[256];
    ili9341_fill(COLOR_BLACK);
    draw_header("Диагностика");
    sys_status_format_diag(diag, sizeof(diag));
    ili9341_draw_str(8, 44, diag, COLOR_CYAN, COLOR_BLACK, 1);
    draw_button(&s_aux_back, COLOR_DKGRAY, COLOR_WHITE);
}

static void redraw_selftest(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header("Self-test");
    ili9341_draw_str(8, 44, s_result, COLOR_YELLOW, COLOR_BLACK, 1);
    draw_button(&s_aux_back, COLOR_DKGRAY, COLOR_WHITE);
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
    settings_apply();
    settings_persist();
    go_home();
}

static void cycle_idle_ms(void)
{
    static const uint16_t values[] = { 3u, 5u, 10u, 20u, 50u };
    for (uint8_t i = 0; i < 5u; i++) {
        if (s_settings.uart_idle_ms == values[i]) {
            s_settings.uart_idle_ms = values[(i + 1u) % 5u];
            settings_apply();
            redraw_settings();
            return;
        }
    }
    s_settings.uart_idle_ms = values[0];
    settings_apply();
    redraw_settings();
}

static void cycle_mb_scan_range(void)
{
    static const uint8_t ranges[][2] = { {1u, 32u}, {1u, 64u}, {1u, 127u}, {1u, 247u} };
    for (uint8_t i = 0; i < 4u; i++) {
        if (s_settings.mb_scan_from == ranges[i][0] && s_settings.mb_scan_to == ranges[i][1]) {
            s_settings.mb_scan_from = ranges[(i + 1u) % 4u][0];
            s_settings.mb_scan_to = ranges[(i + 1u) % 4u][1];
            redraw_settings();
            return;
        }
    }
    s_settings.mb_scan_from = 1u;
    s_settings.mb_scan_to = 32u;
    redraw_settings();
}

static void redraw_home(void)
{
    HAL_GPIO_WritePin(TOUCH_CS_PORT, TOUCH_CS_PIN, GPIO_PIN_SET);
    ili9341_fill(COLOR_BLACK);
    draw_header("универсальный сканнер");
    draw_button(&s_home_sniff, (s_home_sel == 0) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_scan,  (s_home_sel == 1) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_scope, (s_home_sel == 2) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_gen,   (s_home_sel == 3) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_logs,  (s_home_sel == 4) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_usb,   (s_home_sel == 5) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_home_set,   (s_home_sel == 6) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
}

#define SCOPE_PLOT_X  8u
#define SCOPE_PLOT_Y  40u
#define SCOPE_PLOT_H  118u

static void scope_draw_wave(void)
{
    uint16_t frame[SCOPE_PLOT_W];
    (void)scope_take_frame(frame);

    ili9341_fill_rect(SCOPE_PLOT_X, SCOPE_PLOT_Y, SCOPE_PLOT_W, SCOPE_PLOT_H, COLOR_BLACK);
    /* сетка 10×4 */
    for (uint8_t i = 0; i <= 10u; i++) {
        uint16_t x = (uint16_t)(SCOPE_PLOT_X + ((uint32_t)SCOPE_PLOT_W * i) / 10u);
        ili9341_fill_rect(x, SCOPE_PLOT_Y, 1, SCOPE_PLOT_H, COLOR_DKGRAY);
    }
    for (uint8_t i = 0; i <= 4u; i++) {
        uint16_t y = (uint16_t)(SCOPE_PLOT_Y + ((uint32_t)SCOPE_PLOT_H * i) / 4u);
        ili9341_fill_rect(SCOPE_PLOT_X, y, SCOPE_PLOT_W, 1, COLOR_DKGRAY);
    }

    uint16_t prev = (uint16_t)(SCOPE_PLOT_Y + scope_map_y(frame[0], SCOPE_PLOT_H));
    for (uint16_t i = 1; i < SCOPE_PLOT_W; i++) {
        uint16_t y = (uint16_t)(SCOPE_PLOT_Y + scope_map_y(frame[i], SCOPE_PLOT_H));
        uint16_t x = (uint16_t)(SCOPE_PLOT_X + i);
        uint16_t y0 = (prev < y) ? prev : y;
        uint16_t h = (uint16_t)((prev > y ? prev - y : y - prev) + 1u);
        ili9341_fill_rect(x, y0, 1, h, COLOR_GREEN);
        prev = y;
    }
}

static void scope_draw_info(void)
{
    char line[48];
    ili9341_fill_rect(8, 160, 304, 14, COLOR_BLACK);
    snprintf(line, sizeof(line), "%s %s %s Vpp=%umV",
             scope_timebase_label(), scope_vscale_label(), scope_trig_label(),
             (unsigned)scope_vpp_mv());
    ili9341_draw_str(8, 160, line, COLOR_CYAN, COLOR_BLACK, 1);
    {
        uint32_t f = scope_est_freq_hz();
        uint32_t fs = scope_sample_rate_hz();
        if (f > 0u) {
            snprintf(line, sizeof(line), "f~%luHz fs=%lu",
                     (unsigned long)f, (unsigned long)fs);
        } else {
            snprintf(line, sizeof(line), "fs=%luHz PA2 0..3.3V",
                     (unsigned long)fs);
        }
        ili9341_draw_str(8, 168, line, COLOR_GRAY, COLOR_BLACK, 1);
    }
}

static void scope_draw_controls(void)
{
    snprintf(s_sc_run_lbl, sizeof(s_sc_run_lbl), "%s",
             scope_is_run() ? "Стоп" : "Пуск");
    snprintf(s_sc_trig_lbl, sizeof(s_sc_trig_lbl), "%s", scope_trig_label());
    draw_mb_setting_btn(&s_sc_run, s_sc_run_lbl,
                        scope_is_run() ? COLOR_RED : COLOR_GREEN);
    draw_button(&s_sc_tb_m, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_sc_tb_p, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_sc_vs_m, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_sc_vs_p, COLOR_BLUE, COLOR_WHITE);
    draw_mb_setting_btn(&s_sc_trig, s_sc_trig_lbl, COLOR_ORANGE);
    draw_button(&s_sc_one, COLOR_DKGRAY, COLOR_WHITE);
    draw_button(&s_sc_back, COLOR_RED, COLOR_WHITE);
}

static void redraw_scope(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header("Осциллограф PA2");
    scope_draw_wave();
    scope_draw_info();
    scope_draw_controls();
    set_status(scope_is_run()
                   ? (siggen_is_run() ? "ген→PA2" : "RUN PA2")
                   : "STOP");
    s_scope_last_draw_ms = HAL_GetTick();
}

static void leave_scope(void)
{
    scope_stop();
}

static void go_scope(void)
{
    sniff_ui_stop_all();
    if (usb_msc_is_active()) {
        usb_msc_stop();
    }
    if (!scope_start()) {
        set_status("ADC init fail");
        return;
    }
    s_screen = UI_SCOPE;
    redraw_scope();
}

static void gen_format_freq(char *buf, size_t n, uint32_t hz)
{
    if (hz >= 1000u && (hz % 1000u) == 0u) {
        snprintf(buf, n, "%lu кГц", (unsigned long)(hz / 1000u));
    } else if (hz >= 1000u) {
        snprintf(buf, n, "%lu.%lu кГц",
                 (unsigned long)(hz / 1000u),
                 (unsigned long)((hz % 1000u) / 100u));
    } else {
        snprintf(buf, n, "%lu Гц", (unsigned long)hz);
    }
}

static void gen_draw_params(void)
{
    char line[48];
    char fbuf[24];
    uint8_t d = siggen_duty_pct();
    uint32_t sk = siggen_skvazh_x100();

    ili9341_fill_rect(8, 44, 304, 68, COLOR_BLACK);
    gen_format_freq(fbuf, sizeof(fbuf), siggen_freq_hz());
    snprintf(line, sizeof(line), "F = %s", fbuf);
    ili9341_draw_str(16, 48, line, COLOR_CYAN, COLOR_BLACK, 2);

    snprintf(line, sizeof(line), "заполнение %u%%", (unsigned)d);
    ili9341_draw_str(16, 78, line, COLOR_WHITE, COLOR_BLACK, 1);

    snprintf(line, sizeof(line), "скважность %lu.%02lu",
             (unsigned long)(sk / 100u), (unsigned long)(sk % 100u));
    ili9341_draw_str(16, 94, line, COLOR_GRAY, COLOR_BLACK, 1);
}

static void gen_draw_controls(void)
{
    snprintf(s_gn_run_lbl, sizeof(s_gn_run_lbl), "%s",
             siggen_is_run() ? "Стоп" : "Пуск");
    draw_button(&s_gn_fm, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_gn_fp, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_gn_dm, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_gn_dp, COLOR_BLUE, COLOR_WHITE);
    draw_mb_setting_btn(&s_gn_run, s_gn_run_lbl,
                        siggen_is_run() ? COLOR_RED : COLOR_GREEN);
    draw_button(&s_gn_preset, COLOR_DKGRAY, COLOR_WHITE);
    draw_button(&s_gn_back, COLOR_RED, COLOR_WHITE);
}

static void redraw_gen(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header("Генератор PB15");
    gen_draw_params();
    gen_draw_controls();
    set_status(siggen_is_run() ? "выход PB15 RUN" : "выход PB15 STOP");
}

static void go_gen(void)
{
    sniff_ui_stop_all();
    if (usb_msc_is_active()) {
        usb_msc_stop();
    }
    if (scope_active()) {
        leave_scope();
    }
    s_screen = UI_GEN;
    redraw_gen();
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
        draw_mb_setting_btn(&s_smb_filt, cap_filter_mode_label(), COLOR_ORANGE);
        draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
        ili9341_draw_str(8, 122, "лог: MB.SNF  >TX <RX", COLOR_GRAY, COLOR_BLACK, 1);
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
        draw_mb_setting_btn(&s_smb_filt, cap_filter_mode_label(), COLOR_ORANGE);
        draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
        ili9341_draw_str(8, 122, "лог: UART.SNF  PA3 RX", COLOR_GRAY, COLOR_BLACK, 1);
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
        draw_mb_setting_btn(&s_smb_filt, cap_filter_mode_label(), COLOR_ORANGE);
        draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
        ili9341_draw_str(8, 122, "лог: I2C.SNF  >TX <RX", COLOR_GRAY, COLOR_BLACK, 1);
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
        draw_mb_setting_btn(&s_smb_filt, cap_filter_mode_label(), COLOR_ORANGE);
        draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
        ili9341_draw_str(8, 122, "лог: CAN.SNF  MCP2515", COLOR_GRAY, COLOR_BLACK, 1);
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
        ili9341_draw_str(8, 78, "PID:", COLOR_GRAY, COLOR_BLACK, 1);
        ili9341_draw_str(8, 92, s_obd_live[0] ? s_obd_live : "ожидание PID", COLOR_YELLOW, COLOR_BLACK, 1);
        obd_log_draw();
        sniff_set_run_status(s_obd_paused, s_obd_frame_count, "кадров");
    } else {
        draw_mb_setting_btn(&s_smb_baud, s_obd_rate_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_fmt, s_obd_filt_lbl, COLOR_BLUE);
        draw_mb_setting_btn(&s_smb_run, s_obd_run_lbl, COLOR_GREEN);
        draw_mb_setting_btn(&s_smb_filt, cap_filter_mode_label(), COLOR_ORANGE);
        draw_button(&s_smb_back, COLOR_DKGRAY, COLOR_WHITE);
        ili9341_draw_str(8, 122, "лог: OBD.SNF  ISO-TP+UDS", COLOR_GRAY, COLOR_BLACK, 1);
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
    draw_button(&s_menu_can, (s_scan_sel == 2) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_menu_obd, (s_scan_sel == 3) ? COLOR_ORANGE : COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_menu_back, COLOR_DKGRAY, COLOR_WHITE);
    set_status("KEY: выбор / коротко: вход");
}

static void redraw_scan_can(void)
{
    update_scan_can_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сканер CAN");
    draw_mb_setting_btn(&s_scan_can_rate, s_scan_can_rate_lbl,
                        s_scan_can_active ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_scan_can_dur, s_scan_can_dur_lbl,
                        s_scan_can_active ? COLOR_DKGRAY : COLOR_BLUE);
    scan_can_scan_btn_draw();
    draw_button(&s_scan_can_back, COLOR_DKGRAY, COLOR_WHITE);
    {
        char st[40];
        uint8_t pct = scan_can_progress_pct();
        scan_can_status_text(st, sizeof(st));
        if (s_scan_can_active) {
            snprintf(s_scan_can_prog, sizeof(s_scan_can_prog),
                     "%u%% IDs=%u load=%u%% %s",
                     (unsigned)pct, (unsigned)scan_can_count(),
                     (unsigned)sniff_can_bus_load_pct(),
                     st[0] ? st : "");
        } else {
            snprintf(s_scan_can_prog, sizeof(s_scan_can_prog),
                     "лог: CANMAP  listen-only");
        }
        ili9341_draw_str(8, 184, s_scan_can_prog, COLOR_YELLOW, COLOR_BLACK, 1);
        scan_can_live_text(s_scan_live_line, sizeof(s_scan_live_line));
        scan_live_paint(SCAN_LIVE_Y_CAN);
    }
    set_status(s_scan_can_active ? "скан…" : "bitrate / время / Скан");
}

static void redraw_scan_can_list(void)
{
    uint16_t n = scan_can_count();
    const scan_can_entry_t *e = scan_can_entries();

    ili9341_fill(COLOR_BLACK);
    draw_header("CAN ID");
    if (n == 0 || !e) {
        ili9341_draw_str(16, 80, "(нет ID)", COLOR_GRAY, COLOR_BLACK, 1);
    } else {
        for (uint8_t i = 0; i < 5u; i++) {
            uint16_t idx = (uint16_t)(s_scan_can_list_page * 5u + i);
            if (idx >= n) {
                ili9341_fill_rect(s_dev_rows[i].x, s_dev_rows[i].y,
                                  s_dev_rows[i].w, s_dev_rows[i].h, COLOR_BLACK);
                continue;
            }
            if (e[idx].ext) {
                snprintf(s_dev_lbl[i], sizeof(s_dev_lbl[i]),
                         "x%lX n=%lu d=%u",
                         (unsigned long)e[idx].id,
                         (unsigned long)e[idx].count,
                         (unsigned)e[idx].dlc);
            } else {
                snprintf(s_dev_lbl[i], sizeof(s_dev_lbl[i]),
                         "%03lX n=%lu d=%u",
                         (unsigned long)e[idx].id,
                         (unsigned long)e[idx].count,
                         (unsigned)e[idx].dlc);
            }
            draw_mb_setting_btn(&s_dev_rows[i], s_dev_lbl[i], COLOR_BLUE);
        }
    }
    draw_button(&s_dev_up, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_dev_dn, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_dev_back, COLOR_DKGRAY, COLOR_WHITE);
    set_status("тап: sniff с фильтром ID");
}

static void draw_sobd_mode_btn(const btn_t *b, uint8_t bit)
{
    bool on = (s_sobd_modes & bit) != 0;
    draw_button(b, on ? COLOR_ORANGE : COLOR_DKGRAY, COLOR_WHITE);
}

static void redraw_scan_obd(void)
{
    update_sobd_rate_lbl();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сканер OBD");

    if (s_sobd_confirm) {
        ili9341_draw_str(16, 60, "Очистить DTC (Mode 04)?", COLOR_YELLOW, COLOR_BLACK, 1);
        ili9341_draw_str(16, 80, "Необратимо для ECU", COLOR_GRAY, COLOR_BLACK, 1);
        draw_button(&s_btn_yes, COLOR_RED, COLOR_WHITE);
        draw_button(&s_btn_no, COLOR_DKGRAY, COLOR_WHITE);
        set_status("Да = Mode04 / Нет = отмена");
        return;
    }

    draw_mb_setting_btn(&s_sobd_rate, s_sobd_rate_lbl,
                        s_sobd_active ? COLOR_DKGRAY : COLOR_BLUE);
    draw_sobd_mode_btn(&s_sobd_m01, SCAN_OBD_MODE_01);
    draw_sobd_mode_btn(&s_sobd_m03, SCAN_OBD_MODE_03);
    draw_sobd_mode_btn(&s_sobd_m07, SCAN_OBD_MODE_07);
    draw_sobd_mode_btn(&s_sobd_m0a, SCAN_OBD_MODE_0A);
    draw_sobd_mode_btn(&s_sobd_m09, SCAN_OBD_MODE_09);
    scan_obd_scan_btn_draw();
    draw_button(&s_sobd_back, COLOR_DKGRAY, COLOR_WHITE);
    draw_button(&s_sobd_clr, s_sobd_active ? COLOR_DKGRAY : COLOR_RED, COLOR_WHITE);

    {
        char st[40];
        uint8_t pct = scan_obd_progress_pct();
        scan_obd_status_text(st, sizeof(st));
        if (s_sobd_active) {
            snprintf(s_sobd_prog, sizeof(s_sobd_prog), "%u%% %s",
                     (unsigned)pct, st[0] ? st : "");
        } else {
            snprintf(s_sobd_prog, sizeof(s_sobd_prog), "лог: OBDMAP  Mode галочки");
        }
        ili9341_draw_str(8, 168, s_sobd_prog, COLOR_YELLOW, COLOR_BLACK, 1);
        scan_obd_live_text(s_scan_live_line, sizeof(s_scan_live_line));
        scan_live_paint(SCAN_LIVE_Y_OBD);
    }
    sniff_ui_log_draw(&s_sniff_log, SNIFF_LOG_STYLE_OBD, 184u, 2u);
    set_status(s_sobd_active ? "скан…" : "Mode / Скан / Очист.DTC");
}

static void redraw_scan_i2c(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header("Сканер I2C");
    scan_i2c_scan_btn_draw();
    draw_button(&s_i2c_back, COLOR_DKGRAY, COLOR_WHITE);
    if (!s_i2c_scan_active) {
        scan_live_reset();
    }
    scan_live_paint(SCAN_LIVE_Y_I2C);
}

static void redraw_scan_mb(void)
{
    update_mb_labels();
    ili9341_fill(COLOR_BLACK);
    draw_header("Сканер Modbus");
    draw_mb_setting_btn(&s_mb_baud, s_mb_baud_lbl,
                        s_mb_scan_active ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_mb_fmt, s_mb_fmt_lbl,
                        s_mb_scan_active ? COLOR_DKGRAY : COLOR_BLUE);
    scan_mb_scan_btn_draw();
    draw_button(&s_mb_back, COLOR_DKGRAY, COLOR_WHITE);
    if (!s_mb_scan_active) {
        scan_live_reset();
    }
    scan_live_paint(SCAN_LIVE_Y_MB);
    set_status(s_mb_scan_active ? "скан…" : "тап: скорость / формат / скан");
}

static void redraw_scan_dev_list(bool i2c)
{
    ili9341_fill(COLOR_BLACK);
    draw_header(i2c ? "I2C устройства" : "MB устройства");
    if (s_scan_found_n == 0) {
        ili9341_draw_str(16, 80, "(нет устройств)", COLOR_GRAY, COLOR_BLACK, 1);
    } else {
        for (uint8_t i = 0; i < 5u; i++) {
            uint8_t idx = (uint8_t)(s_scan_list_page * 5u + i);
            if (idx >= s_scan_found_n) {
                ili9341_fill_rect(s_dev_rows[i].x, s_dev_rows[i].y,
                                  s_dev_rows[i].w, s_dev_rows[i].h, COLOR_BLACK);
                continue;
            }
            if (i2c) {
                snprintf(s_dev_lbl[i], sizeof(s_dev_lbl[i]),
                         "0x%02X", s_scan_found[idx]);
            } else {
                snprintf(s_dev_lbl[i], sizeof(s_dev_lbl[i]),
                         "Slave %u", (unsigned)s_scan_found[idx]);
            }
            draw_mb_setting_btn(&s_dev_rows[i], s_dev_lbl[i], COLOR_BLUE);
        }
    }
    draw_button(&s_dev_up, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_dev_dn, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_dev_back, COLOR_DKGRAY, COLOR_WHITE);
    set_status("тап: карта регистров");
}

static uint16_t map_i2c_start(void)
{
    static const uint16_t s8[] = { 0u, 0x40u, 0x80u, 0xC0u };
    static const uint16_t s16[] = { 0u, 0x100u, 0x200u, 0x1000u };
    uint8_t i = s_map_i2c_start_i & 3u;
    return s_map_i2c_width8 ? s8[i] : s16[i];
}

static uint16_t map_i2c_len(void)
{
    static const uint16_t L[] = { 16u, 64u, 256u };
    return L[s_map_i2c_len_i % 3u];
}

static uint16_t map_mb_start(void)
{
    return s_map_mb_starts[s_map_mb_start_i % MAP_MB_START_COUNT];
}

static uint16_t map_mb_qty(void)
{
    return s_map_mb_qtys[s_map_mb_qty_i % MAP_MB_QTY_COUNT];
}

static void map_update_labels(bool i2c)
{
    if (i2c) {
        snprintf(s_map_lbl0, sizeof(s_map_lbl0), "%s",
                 s_map_i2c_width8 ? "8-bit" : "16-bit");
        if (s_map_i2c_width8) {
            snprintf(s_map_lbl1, sizeof(s_map_lbl1), "@%02X", (unsigned)map_i2c_start());
        } else {
            snprintf(s_map_lbl1, sizeof(s_map_lbl1), "@%04X", (unsigned)map_i2c_start());
        }
        snprintf(s_map_lbl2, sizeof(s_map_lbl2), "n=%u", (unsigned)map_i2c_len());
    } else {
        const char *t = "H";
        if (s_map_mb_type == (uint8_t)SCAN_MB_MAP_INPUT) {
            t = "I";
        } else if (s_map_mb_type == (uint8_t)SCAN_MB_MAP_COILS) {
            t = "C";
        }
        uint16_t st = map_mb_start();
        snprintf(s_map_lbl0, sizeof(s_map_lbl0), "type=%s", t);
        if (st >= 4096u) {
            snprintf(s_map_lbl1, sizeof(s_map_lbl1), "st=0x%X", (unsigned)st);
        } else {
            snprintf(s_map_lbl1, sizeof(s_map_lbl1), "st=%u", (unsigned)st);
        }
        snprintf(s_map_lbl2, sizeof(s_map_lbl2), "q=%u", (unsigned)map_mb_qty());
    }
}

static char map_ascii_ch(uint8_t b)
{
    return (b >= 32u && b < 127u) ? (char)b : '.';
}

static void map_draw_dump(bool i2c)
{
    const uint16_t y0 = 108;
    const uint8_t lines = 5;
    ili9341_fill_rect(8, y0, 304, (uint16_t)(lines * 16u), COLOR_BLACK);
    if (!s_map_have) {
        ili9341_draw_str(10, y0, "нет данных — Читать", COLOR_GRAY, COLOR_BLACK, 1);
        return;
    }
    char line[48];
    if (i2c) {
        /* 8 байт/строка + ASCII, чтобы влезло на LCD */
        uint16_t start = map_i2c_start();
        uint16_t max_row = (uint16_t)((s_map_len + 7u) / 8u);
        for (uint8_t r = 0; r < lines; r++) {
            uint16_t row = (uint16_t)(s_map_scroll + r);
            if (row >= max_row) {
                break;
            }
            uint16_t off = (uint16_t)(row * 8u);
            uint16_t n = (uint16_t)(s_map_len - off);
            if (n > 8u) {
                n = 8u;
            }
            int pos;
            if (s_map_i2c_width8) {
                pos = snprintf(line, sizeof(line), "%02X:", (unsigned)((start + off) & 0xFFu));
            } else {
                pos = snprintf(line, sizeof(line), "%04X:", (unsigned)(start + off));
            }
            for (uint16_t i = 0; i < n && pos > 0 && (size_t)pos + 3 < sizeof(line); i++) {
                int w = snprintf(line + pos, sizeof(line) - (size_t)pos, "%02X", s_map_data.bytes[off + i]);
                if (w < 0) {
                    break;
                }
                pos += w;
            }
            if (pos > 0 && (size_t)pos + n + 3u < sizeof(line)) {
                line[pos++] = ' ';
                line[pos++] = '|';
                for (uint16_t i = 0; i < n; i++) {
                    line[pos++] = map_ascii_ch(s_map_data.bytes[off + i]);
                }
                line[pos++] = '|';
                line[pos] = '\0';
            }
            ili9341_draw_str(8, (uint16_t)(y0 + r * 16u), line, COLOR_YELLOW, COLOR_BLACK, 1);
        }
    } else if (s_map_mb_type == (uint8_t)SCAN_MB_MAP_COILS) {
        uint16_t start = map_mb_start();
        for (uint8_t r = 0; r < lines; r++) {
            uint16_t i = (uint16_t)(s_map_scroll + r);
            if (i >= s_map_len) {
                break;
            }
            uint8_t bit = (s_map_data.bytes[i / 8u] >> (i % 8u)) & 1u;
            snprintf(line, sizeof(line), "C%04u: %u %s",
                     (unsigned)(start + i), (unsigned)bit, bit ? "ON" : "OFF");
            ili9341_draw_str(8, (uint16_t)(y0 + r * 16u), line, COLOR_YELLOW, COLOR_BLACK, 1);
        }
    } else {
        uint16_t start = map_mb_start();
        for (uint8_t r = 0; r < lines; r++) {
            uint16_t i = (uint16_t)(s_map_scroll + r);
            if (i >= s_map_len) {
                break;
            }
            uint16_t v = s_map_data.words[i];
            snprintf(line, sizeof(line), "R%04u:%04X=%u(%d)",
                     (unsigned)(start + i), (unsigned)v, (unsigned)v, (int)(int16_t)v);
            ili9341_draw_str(8, (uint16_t)(y0 + r * 16u), line, COLOR_YELLOW, COLOR_BLACK, 1);
        }
    }
}

static void redraw_scan_map(bool i2c)
{
    char title[28];
    uint8_t sniffing = i2c ? s_i2_running : s_mb_running;
    map_update_labels(i2c);
    snprintf(s_map_sniff_lbl, sizeof(s_map_sniff_lbl), "%s", sniffing ? "Стоп" : "Sniff");
    ili9341_fill(COLOR_BLACK);
    if (i2c) {
        snprintf(title, sizeof(title), "I2C 0x%02X%s",
                 s_scan_found[s_scan_dev_sel], sniffing ? " *" : "");
    } else {
        snprintf(title, sizeof(title), "MB #%u%s",
                 (unsigned)s_scan_found[s_scan_dev_sel], sniffing ? " *" : "");
    }
    draw_header(title);
    draw_mb_setting_btn(&s_map_p0, s_map_lbl0, sniffing ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_map_p1, s_map_lbl1, sniffing ? COLOR_DKGRAY : COLOR_BLUE);
    draw_mb_setting_btn(&s_map_p2, s_map_lbl2, sniffing ? COLOR_DKGRAY : COLOR_BLUE);
    draw_button(&s_map_read, sniffing ? COLOR_DKGRAY : COLOR_ORANGE,
                sniffing ? COLOR_GRAY : COLOR_BLACK);
    draw_mb_setting_btn(&s_map_sniff, s_map_sniff_lbl,
                        sniffing ? COLOR_RED : COLOR_GREEN);
    draw_button(&s_map_back, COLOR_DKGRAY, COLOR_WHITE);
    if (sniffing) {
        map_draw_sniff_log();
    } else {
        map_draw_dump(i2c);
    }
    draw_button(&s_map_up, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_map_dn, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_map_home, COLOR_DKGRAY, COLOR_WHITE);
}

static bool map_save_i2c(void)
{
    char line[128];
    char logn[13];
    uint16_t start = map_i2c_start();
    log_name_active(logn, "I2CMAP");
    if (!storage_log_begin(logn)) {
        return false;
    }
    snprintf(line, sizeof(line),
             "# MAP I2C adr=0x%02X width=%u start=0x%X len=%u\r\n",
             s_scan_found[s_scan_dev_sel],
             s_map_i2c_width8 ? 8u : 16u,
             (unsigned)start,
             (unsigned)s_map_len);
    (void)storage_log_write(line, (uint16_t)strlen(line));
    for (uint16_t off = 0; off < s_map_len; off = (uint16_t)(off + 16u)) {
        uint16_t n = (uint16_t)(s_map_len - off);
        if (n > 16u) {
            n = 16u;
        }
        int pos;
        if (s_map_i2c_width8) {
            pos = snprintf(line, sizeof(line), "%02X:", (unsigned)((start + off) & 0xFFu));
        } else {
            pos = snprintf(line, sizeof(line), "%04X:", (unsigned)(start + off));
        }
        for (uint16_t i = 0; i < n && pos > 0 && (size_t)pos + 3 < sizeof(line); i++) {
            int w = snprintf(line + pos, sizeof(line) - (size_t)pos, " %02X", s_map_data.bytes[off + i]);
            if (w < 0) {
                break;
            }
            pos += w;
        }
        /* pad missing bytes so ASCII column aligns */
        for (uint16_t i = n; i < 16u && pos > 0 && (size_t)pos + 3 < sizeof(line); i++) {
            int w = snprintf(line + pos, sizeof(line) - (size_t)pos, "   ");
            if (w < 0) {
                break;
            }
            pos += w;
        }
        if (pos > 0 && (size_t)pos + 19u < sizeof(line)) {
            line[pos++] = ' ';
            line[pos++] = '|';
            for (uint16_t i = 0; i < n; i++) {
                line[pos++] = map_ascii_ch(s_map_data.bytes[off + i]);
            }
            line[pos++] = '|';
            line[pos++] = '\r';
            line[pos++] = '\n';
            line[pos] = '\0';
        }
        (void)storage_log_write(line, (uint16_t)strlen(line));
    }
    return storage_log_end();
}

static bool map_save_mb(void)
{
    char line[96];
    char logn[13];
    const char *t = "H";
    if (s_map_mb_type == (uint8_t)SCAN_MB_MAP_INPUT) {
        t = "I";
    } else if (s_map_mb_type == (uint8_t)SCAN_MB_MAP_COILS) {
        t = "C";
    }
    uint16_t start = map_mb_start();
    log_name_active(logn, "MBMAP");
    if (!storage_log_begin(logn)) {
        return false;
    }
    snprintf(line, sizeof(line),
             "# MAP MB slave=%u type=%s start=%u qty=%u\r\n",
             (unsigned)s_scan_found[s_scan_dev_sel], t,
             (unsigned)start, (unsigned)s_map_len);
    (void)storage_log_write(line, (uint16_t)strlen(line));

    if (s_map_mb_type == (uint8_t)SCAN_MB_MAP_COILS) {
        for (uint16_t i = 0; i < s_map_len; i++) {
            uint8_t bit = (s_map_data.bytes[i / 8u] >> (i % 8u)) & 1u;
            snprintf(line, sizeof(line),
                     "C%04u: %u %s\r\n",
                     (unsigned)(start + i),
                     (unsigned)bit,
                     bit ? "ON" : "OFF");
            (void)storage_log_write(line, (uint16_t)strlen(line));
        }
    } else {
        for (uint16_t i = 0; i < s_map_len; i++) {
            uint16_t v = s_map_data.words[i];
            char a0 = map_ascii_ch((uint8_t)(v >> 8));
            char a1 = map_ascii_ch((uint8_t)(v & 0xFFu));
            snprintf(line, sizeof(line),
                     "R%04u: 0x%04X = %u (%d) \"%c%c\"\r\n",
                     (unsigned)(start + i),
                     (unsigned)v,
                     (unsigned)v,
                     (int)(int16_t)v,
                     a0, a1);
            (void)storage_log_write(line, (uint16_t)strlen(line));
        }
    }
    return storage_log_end();
}

static void do_map_read_i2c(void)
{
    if (s_i2_running) {
        set_status("сначала Стоп sniff");
        return;
    }
    uint16_t len = map_i2c_len();
    uint16_t start = map_i2c_start();
    uint8_t width = s_map_i2c_width8 ? SCAN_I2C_REG_WIDTH_8 : SCAN_I2C_REG_WIDTH_16;
    if (s_map_i2c_width8 && (uint32_t)start + len > 256u) {
        len = (uint16_t)(256u - start);
    }
    set_status("чтение I2C...");
    s_map_have = 0;
    s_map_scroll = 0;
    if (scan_i2c_read_regs(s_scan_found[s_scan_dev_sel], width, start, s_map_data.bytes, len)) {
        s_map_len = len;
        s_map_have = 1;
        if (map_save_i2c()) {
            set_status("сохранено I2CMAP.SNF");
        } else {
            set_status("дамп OK, файл FAIL");
        }
    } else {
        set_status("ошибка чтения");
    }
    map_draw_dump(true);
}

static void do_map_read_mb(void)
{
    if (s_mb_running) {
        set_status("сначала Стоп sniff");
        return;
    }
    uint16_t qty = map_mb_qty();
    uint16_t start = map_mb_start();
    scan_mb_map_type_t type = (scan_mb_map_type_t)s_map_mb_type;
    set_status("чтение Modbus...");
    s_map_have = 0;
    s_map_scroll = 0;
    apply_mb_settings();
    bool ok;
    if (type == SCAN_MB_MAP_COILS) {
        ok = scan_mb_read_map(s_scan_found[s_scan_dev_sel], type, start, qty,
                              s_map_data.bytes, (uint16_t)sizeof(s_map_data.bytes), 80);
    } else {
        ok = scan_mb_read_map(s_scan_found[s_scan_dev_sel], type, start, qty,
                              s_map_data.words, (uint16_t)sizeof(s_map_data.words), 80);
    }
    sniff_app_uart_restart();
    if (ok) {
        s_map_len = qty;
        s_map_have = 1;
        if (map_save_mb()) {
            set_status("сохранено MBMAP.SNF");
        } else {
            set_status("дамп OK, файл FAIL");
        }
    } else {
        set_status("ошибка чтения");
    }
    map_draw_dump(false);
}

static uint8_t map_max_scroll(bool i2c)
{
    uint16_t rows;
    if (!s_map_have) {
        return 0;
    }
    if (i2c) {
        rows = (uint16_t)((s_map_len + 7u) / 8u);
    } else {
        rows = s_map_len; /* 1 регистр/coil на строку */
    }
    if (rows <= 5u) {
        return 0;
    }
    return (uint8_t)(rows - 5u);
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
    draw_mb_setting_btn(&s_btn_usb_ro, usb_msc_is_readonly() ? "RO" : "RW", COLOR_BLUE);
    draw_button(&s_btn_usb_fmt, COLOR_ORANGE, COLOR_BLACK);
    draw_button(&s_btn_usb_back, COLOR_DKGRAY, COLOR_WHITE);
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
            s_mb_baud_idx = baud_index_of(sniff_app_rs485_baud());
            apply_mb_scan_settings();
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
                    go_scope();
                } else if (s_home_sel == 3) {
                    go_gen();
                } else if (s_home_sel == 4) {
                    go_log_list();
                } else if (s_home_sel == 5) {
                    go_usb();
                } else {
                    go_settings();
                }
            } else if (s_screen == UI_SCOPE) {
                scope_run_toggle();
                scope_draw_controls();
                set_status(scope_is_run() ? "RUN" : "STOP");
            } else if (s_screen == UI_GEN) {
                siggen_toggle();
                gen_draw_controls();
                set_status(siggen_is_run() ? "выход PB15 RUN" : "выход PB15 STOP");
            } else if (s_screen == UI_LOG_LIST) {
                go_log_view(s_log_list_sel);
            } else if (s_screen == UI_LOG_VIEW) {
                log_view_page_down();
                redraw_log_view();
            } else if (s_screen == UI_SETTINGS) {
                leave_settings();
            } else if (s_screen == UI_DIAG || s_screen == UI_SELFTEST) {
                go_settings();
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
                } else if (s_scan_sel == 1) {
                    go_scan_mb();
                } else if (s_scan_sel == 2) {
                    go_scan_can();
                } else {
                    go_scan_obd();
                }
            } else if (s_screen == UI_SCAN_I2C) {
                scan_i2c_ui_toggle();
            } else if (s_screen == UI_SCAN_MB) {
                scan_mb_ui_toggle();
            } else if (s_screen == UI_SCAN_CAN) {
                scan_can_ui_toggle();
            } else if (s_screen == UI_SCAN_OBD) {
                if (s_sobd_confirm) {
                    if (scan_obd_ui_start(SCAN_OBD_MODE_04)) {
                        s_sobd_confirm = 0;
                        redraw_scan_obd();
                    }
                } else {
                    scan_obd_ui_toggle();
                }
            } else if (s_screen == UI_SCAN_I2C_LIST || s_screen == UI_SCAN_MB_LIST) {
                uint8_t idx = (uint8_t)(s_scan_list_page * 5u);
                if (idx < s_scan_found_n) {
                    if (s_screen == UI_SCAN_I2C_LIST) {
                        go_scan_i2c_map(idx);
                    } else {
                        go_scan_mb_map(idx);
                    }
                }
            } else if (s_screen == UI_SCAN_CAN_LIST) {
                uint16_t idx = (uint16_t)(s_scan_can_list_page * 5u);
                if (idx < scan_can_count()) {
                    scan_can_open_sniff(idx);
                }
            } else if (s_screen == UI_SCAN_I2C_MAP) {
                map_sniff_toggle(true);
            } else if (s_screen == UI_SCAN_MB_MAP) {
                map_sniff_toggle(false);
            }
        } else if (held >= 800) {
            if (s_screen == UI_HOME) {
                s_home_sel = (uint8_t)((s_home_sel + 1u) % 7u);
                redraw_home();
                led_blink(3);
            } else if (s_screen == UI_SCOPE || s_screen == UI_GEN) {
                go_home();
                led_blink(2);
            } else if (s_screen == UI_LOG_LIST) {
                log_list_step(1);
                led_blink(3);
            } else if (s_screen == UI_LOG_VIEW) {
                go_log_list();
                led_blink(2);
            } else if (s_screen == UI_SETTINGS || s_screen == UI_CAL ||
                       s_screen == UI_DIAG || s_screen == UI_SELFTEST) {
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
                s_scan_sel = (uint8_t)((s_scan_sel + 1u) % 4u);
                redraw_scan_menu();
                led_blink(3);
            } else if (s_screen == UI_SCAN_I2C || s_screen == UI_SCAN_MB ||
                       s_screen == UI_SCAN_OBD || s_screen == UI_SCAN_CAN) {
                go_scan_menu();
                led_blink(2);
            } else if (s_screen == UI_SCAN_CAN_LIST) {
                go_scan_can();
                led_blink(2);
            } else if (s_screen == UI_SCAN_I2C_MAP) {
                go_scan_i2c_list(); /* stop sniff, как тач «Список» */
                led_blink(2);
            } else if (s_screen == UI_SCAN_I2C_LIST) {
                go_scan_i2c();
                led_blink(2);
            } else if (s_screen == UI_SCAN_MB_MAP) {
                go_scan_mb_list();
                led_blink(2);
            } else if (s_screen == UI_SCAN_MB_LIST) {
                go_scan_mb();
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
        } else if (hit(&s_home_scope, x, y)) {
            s_home_sel = 2;
            go_scope();
        } else if (hit(&s_home_gen, x, y)) {
            s_home_sel = 3;
            go_gen();
        } else if (hit(&s_home_logs, x, y)) {
            s_home_sel = 4;
            go_log_list();
        } else if (hit(&s_home_usb, x, y)) {
            s_home_sel = 5;
            go_usb();
        } else if (hit(&s_home_set, x, y)) {
            s_home_sel = 6;
            go_settings();
        }
        return;
    }

    if (s_screen == UI_SCOPE) {
        if (hit(&s_sc_back, x, y)) {
            go_home();
        } else if (hit(&s_sc_run, x, y)) {
            scope_run_toggle();
            scope_draw_controls();
            set_status(scope_is_run() ? "RUN" : "STOP");
        } else if (hit(&s_sc_tb_m, x, y)) {
            scope_timebase_step(-1);
            scope_draw_info();
            set_status(scope_timebase_label());
        } else if (hit(&s_sc_tb_p, x, y)) {
            scope_timebase_step(1);
            scope_draw_info();
            set_status(scope_timebase_label());
        } else if (hit(&s_sc_vs_m, x, y)) {
            scope_vscale_step(-1);
            scope_draw_wave();
            scope_draw_info();
            set_status(scope_vscale_label());
        } else if (hit(&s_sc_vs_p, x, y)) {
            scope_vscale_step(1);
            scope_draw_wave();
            scope_draw_info();
            set_status(scope_vscale_label());
        } else if (hit(&s_sc_trig, x, y)) {
            scope_trig_step();
            scope_draw_controls();
            scope_draw_info();
            set_status(scope_trig_label());
        } else if (hit(&s_sc_one, x, y)) {
            scope_single();
            scope_draw_controls();
            set_status("1 кадр");
        }
        return;
    }

    if (s_screen == UI_GEN) {
        if (hit(&s_gn_back, x, y)) {
            go_home();
        } else if (hit(&s_gn_run, x, y)) {
            siggen_toggle();
            gen_draw_controls();
            set_status(siggen_is_run() ? "выход PB15 RUN" : "выход PB15 STOP");
        } else if (hit(&s_gn_fm, x, y)) {
            siggen_freq_step(-1);
            gen_draw_params();
        } else if (hit(&s_gn_fp, x, y)) {
            siggen_freq_step(1);
            gen_draw_params();
        } else if (hit(&s_gn_dm, x, y)) {
            siggen_duty_step(-1);
            gen_draw_params();
        } else if (hit(&s_gn_dp, x, y)) {
            siggen_duty_step(1);
            gen_draw_params();
        } else if (hit(&s_gn_preset, x, y)) {
            siggen_set_freq_hz(1000u);
            siggen_set_duty_pct(50u);
            gen_draw_params();
            set_status("пресет 1кГц 50%");
        }
        return;
    }

    if (s_screen == UI_LOG_LIST) {
        for (uint8_t i = 0; i < 5u; i++) {
            if (hit(&s_log_items[i], x, y)) {
                uint8_t idx = (uint8_t)(s_log_list_page * 5u + i);
                if (idx >= (uint8_t)LOG_FILE_COUNT) {
                    return;
                }
                s_log_list_sel = idx;
                go_log_view(idx);
                return;
            }
        }
        if (hit(&s_log_list_up, x, y)) {
            log_list_step(-1);
        } else if (hit(&s_log_list_dn, x, y)) {
            log_list_step(1);
        } else if (hit(&s_log_list_back, x, y)) {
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
        } else if (hit(&s_log_sess, x, y)) {
            log_view_prev_session();
            redraw_log_view();
        } else if (hit(&s_log_back, x, y)) {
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
        } else if (hit(&s_set_diag, x, y)) {
            s_screen = UI_DIAG;
            redraw_diag();
        } else if (hit(&s_set_test, x, y)) {
            hw_test_run(s_result, sizeof(s_result));
            s_screen = UI_SELFTEST;
            redraw_selftest();
        } else if (hit(&s_set_idle, x, y)) {
            cycle_idle_ms();
        } else if (hit(&s_set_scan, x, y)) {
            cycle_mb_scan_range();
        } else if (hit(&s_set_usb_ro, x, y)) {
            s_settings.usb_readonly = s_settings.usb_readonly ? 0u : 1u;
            settings_apply();
            redraw_settings();
        } else if (hit(&s_set_back, x, y)) {
            leave_settings();
        }
        return;
    }

    if (s_screen == UI_DIAG || s_screen == UI_SELFTEST) {
        if (hit(&s_aux_back, x, y)) {
            go_settings();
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
            } else if (hit(&s_run_mark, x, y)) {
                ui_session_mark("user");
            } else if (hit(&s_run_clear, x, y)) {
                mb_sniff_clear_view();
            }
        } else if (hit(&s_smb_baud, x, y)) {
            cycle_mb_baud();
        } else if (hit(&s_smb_fmt, x, y)) {
            cycle_mb_fmt();
        } else if (hit(&s_smb_run, x, y)) {
            mb_sniff_toggle();
        } else if (hit(&s_smb_filt, x, y)) {
            cycle_capture_filter();
            redraw_sniff_mb();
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
            } else if (hit(&s_run_mark, x, y)) {
                ui_session_mark("user");
            } else if (hit(&s_run_clear, x, y)) {
                ua_sniff_clear_view();
            }
        } else if (hit(&s_smb_baud, x, y)) {
            cycle_mb_baud();
        } else if (hit(&s_smb_fmt, x, y)) {
            cycle_mb_fmt();
        } else if (hit(&s_smb_run, x, y)) {
            ua_sniff_toggle();
        } else if (hit(&s_smb_filt, x, y)) {
            cycle_capture_filter();
            redraw_sniff_uart();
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
            } else if (hit(&s_run_mark, x, y)) {
                ui_session_mark("user");
            } else if (hit(&s_run_clear, x, y)) {
                i2_sniff_clear_view();
            }
        } else if (hit(&s_smb_baud, x, y)) {
            cycle_i2_filter();
        } else if (hit(&s_smb_fmt, x, y)) {
            cycle_i2_adr_fmt();
        } else if (hit(&s_smb_run, x, y)) {
            i2_sniff_toggle();
        } else if (hit(&s_smb_filt, x, y)) {
            cycle_capture_filter();
            redraw_sniff_i2c();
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
            } else if (hit(&s_run_mark, x, y)) {
                ui_session_mark("user");
            } else if (hit(&s_run_clear, x, y)) {
                can_sniff_clear_view();
            }
        } else if (hit(&s_smb_baud, x, y)) {
            cycle_can_rate();
        } else if (hit(&s_smb_fmt, x, y)) {
            cycle_can_filt();
        } else if (hit(&s_smb_run, x, y)) {
            can_sniff_toggle();
        } else if (hit(&s_smb_filt, x, y)) {
            cycle_capture_filter();
            redraw_sniff_can();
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
            } else if (hit(&s_run_mark, x, y)) {
                ui_session_mark("user");
            } else if (hit(&s_run_clear, x, y)) {
                obd_sniff_clear_view();
            }
        } else if (hit(&s_smb_baud, x, y)) {
            cycle_obd_rate();
        } else if (hit(&s_smb_fmt, x, y)) {
            cycle_obd_filt();
        } else if (hit(&s_smb_run, x, y)) {
            obd_sniff_toggle();
        } else if (hit(&s_smb_filt, x, y)) {
            cycle_capture_filter();
            redraw_sniff_obd();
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
        } else if (hit(&s_btn_usb_ro, x, y)) {
            s_settings.usb_readonly = usb_msc_is_readonly() ? 0u : 1u;
            usb_msc_set_readonly(s_settings.usb_readonly != 0u);
            redraw_usb();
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
        } else if (hit(&s_menu_can, x, y)) {
            s_scan_sel = 2;
            go_scan_can();
        } else if (hit(&s_menu_obd, x, y)) {
            s_scan_sel = 3;
            go_scan_obd();
        } else if (hit(&s_menu_back, x, y)) {
            go_home();
        }
        return;
    }

    if (s_screen == UI_SCAN_CAN) {
        if (hit(&s_scan_can_rate, x, y)) {
            if (!s_scan_can_active) {
                s_scan_can_rate_idx = (uint8_t)((s_scan_can_rate_idx + 1u) % CAN_RATE_COUNT);
                update_scan_can_labels();
                redraw_scan_can();
            }
        } else if (hit(&s_scan_can_dur, x, y)) {
            if (!s_scan_can_active) {
                s_scan_can_dur_idx = (uint8_t)((s_scan_can_dur_idx + 1u) % SCAN_CAN_DUR_COUNT);
                update_scan_can_labels();
                redraw_scan_can();
            }
        } else if (hit(&s_scan_can_run, x, y)) {
            scan_can_ui_toggle();
        } else if (hit(&s_scan_can_back, x, y)) {
            if (s_scan_can_active) {
                scan_can_ui_stop();
            }
            go_scan_menu();
        }
        return;
    }

    if (s_screen == UI_SCAN_CAN_LIST) {
        uint16_t n = scan_can_count();
        for (uint8_t i = 0; i < 5u; i++) {
            if (hit(&s_dev_rows[i], x, y)) {
                uint16_t idx = (uint16_t)(s_scan_can_list_page * 5u + i);
                if (idx >= n) {
                    return;
                }
                scan_can_open_sniff(idx);
                return;
            }
        }
        if (hit(&s_dev_up, x, y)) {
            if (s_scan_can_list_page > 0) {
                s_scan_can_list_page--;
                redraw_scan_can_list();
            }
        } else if (hit(&s_dev_dn, x, y)) {
            uint16_t max_page = (uint16_t)((n + 4u) / 5u);
            if (max_page > 0) {
                max_page--;
            }
            if (s_scan_can_list_page < max_page) {
                s_scan_can_list_page++;
                redraw_scan_can_list();
            }
        } else if (hit(&s_dev_back, x, y)) {
            go_scan_can();
        }
        return;
    }

    if (s_screen == UI_SCAN_OBD) {
        if (s_sobd_confirm) {
            if (hit(&s_btn_yes, x, y)) {
                if (scan_obd_ui_start(SCAN_OBD_MODE_04)) {
                    s_sobd_confirm = 0;
                    redraw_scan_obd();
                }
            } else if (hit(&s_btn_no, x, y)) {
                s_sobd_confirm = 0;
                redraw_scan_obd();
            }
            return;
        }
        if (s_sobd_active) {
            if (hit(&s_sobd_run, x, y)) {
                scan_obd_ui_toggle();
            } else if (hit(&s_sobd_back, x, y)) {
                scan_obd_ui_stop();
                go_scan_menu();
            }
            return;
        }
        if (hit(&s_sobd_rate, x, y)) {
            s_obd_rate_idx = (uint8_t)((s_obd_rate_idx + 1u) % CAN_RATE_COUNT);
            update_sobd_rate_lbl();
            draw_mb_setting_btn(&s_sobd_rate, s_sobd_rate_lbl, COLOR_BLUE);
            set_status(s_sobd_rate_lbl);
            return;
        }
        if (hit(&s_sobd_m01, x, y)) {
            s_sobd_modes ^= SCAN_OBD_MODE_01;
            redraw_scan_obd();
            return;
        }
        if (hit(&s_sobd_m03, x, y)) {
            s_sobd_modes ^= SCAN_OBD_MODE_03;
            redraw_scan_obd();
            return;
        }
        if (hit(&s_sobd_m07, x, y)) {
            s_sobd_modes ^= SCAN_OBD_MODE_07;
            redraw_scan_obd();
            return;
        }
        if (hit(&s_sobd_m0a, x, y)) {
            s_sobd_modes ^= SCAN_OBD_MODE_0A;
            redraw_scan_obd();
            return;
        }
        if (hit(&s_sobd_m09, x, y)) {
            s_sobd_modes ^= SCAN_OBD_MODE_09;
            redraw_scan_obd();
            return;
        }
        if (hit(&s_sobd_run, x, y)) {
            scan_obd_ui_toggle();
            return;
        }
        if (hit(&s_sobd_clr, x, y)) {
            s_sobd_confirm = 1;
            redraw_scan_obd();
            return;
        }
        if (hit(&s_sobd_back, x, y)) {
            go_scan_menu();
            return;
        }
        return;
    }

    if (s_screen == UI_SCAN_I2C) {
        if (hit(&s_i2c_scan, x, y)) {
            scan_i2c_ui_toggle();
        } else if (hit(&s_i2c_back, x, y)) {
            go_scan_menu();
        }
        return;
    }

    if (s_screen == UI_SCAN_MB) {
        if (hit(&s_mb_baud, x, y)) {
            if (!s_mb_scan_active) {
                cycle_mb_baud();
            }
        } else if (hit(&s_mb_fmt, x, y)) {
            if (!s_mb_scan_active) {
                cycle_mb_fmt();
            }
        } else if (hit(&s_mb_scan, x, y)) {
            scan_mb_ui_toggle();
        } else if (hit(&s_mb_back, x, y)) {
            go_scan_menu();
        }
        return;
    }

    if (s_screen == UI_SCAN_I2C_LIST || s_screen == UI_SCAN_MB_LIST) {
        bool i2c = (s_screen == UI_SCAN_I2C_LIST);
        for (uint8_t i = 0; i < 5u; i++) {
            if (hit(&s_dev_rows[i], x, y)) {
                uint8_t idx = (uint8_t)(s_scan_list_page * 5u + i);
                if (idx >= s_scan_found_n) {
                    return;
                }
                if (i2c) {
                    go_scan_i2c_map(idx);
                } else {
                    go_scan_mb_map(idx);
                }
                return;
            }
        }
        if (hit(&s_dev_up, x, y)) {
            if (s_scan_list_page > 0) {
                s_scan_list_page--;
                redraw_scan_dev_list(i2c);
            }
        } else if (hit(&s_dev_dn, x, y)) {
            uint8_t max_page = (uint8_t)((s_scan_found_n + 4u) / 5u);
            if (max_page > 0) {
                max_page--;
            }
            if (s_scan_list_page < max_page) {
                s_scan_list_page++;
                redraw_scan_dev_list(i2c);
            }
        } else if (hit(&s_dev_back, x, y)) {
            if (i2c) {
                go_scan_i2c();
            } else {
                go_scan_mb();
            }
        }
        return;
    }

    if (s_screen == UI_SCAN_I2C_MAP || s_screen == UI_SCAN_MB_MAP) {
        bool i2c = (s_screen == UI_SCAN_I2C_MAP);
        uint8_t sniffing = i2c ? s_i2_running : s_mb_running;
        if (hit(&s_map_sniff, x, y)) {
            map_sniff_toggle(i2c);
            return;
        }
        if (hit(&s_map_p0, x, y)) {
            if (sniffing) {
                set_status("сначала Стоп sniff");
                return;
            }
            if (i2c) {
                s_map_i2c_width8 ^= 1u;
            } else {
                s_map_mb_type = (uint8_t)((s_map_mb_type + 1u) % 3u);
            }
            s_map_have = 0;
            redraw_scan_map(i2c);
        } else if (hit(&s_map_p1, x, y)) {
            if (sniffing) {
                set_status("сначала Стоп sniff");
                return;
            }
            if (i2c) {
                s_map_i2c_start_i = (uint8_t)((s_map_i2c_start_i + 1u) % 4u);
            } else {
                s_map_mb_start_i = (uint8_t)((s_map_mb_start_i + 1u) % MAP_MB_START_COUNT);
            }
            s_map_have = 0;
            redraw_scan_map(i2c);
        } else if (hit(&s_map_p2, x, y)) {
            if (sniffing) {
                set_status("сначала Стоп sniff");
                return;
            }
            if (i2c) {
                s_map_i2c_len_i = (uint8_t)((s_map_i2c_len_i + 1u) % 3u);
            } else {
                s_map_mb_qty_i = (uint8_t)((s_map_mb_qty_i + 1u) % MAP_MB_QTY_COUNT);
            }
            s_map_have = 0;
            redraw_scan_map(i2c);
        } else if (hit(&s_map_read, x, y)) {
            if (i2c) {
                do_map_read_i2c();
            } else {
                do_map_read_mb();
            }
        } else if (hit(&s_map_back, x, y) || hit(&s_map_home, x, y)) {
            if (i2c) {
                go_scan_i2c_list();
            } else {
                go_scan_mb_list();
            }
        } else if (hit(&s_map_up, x, y)) {
            if (sniffing) {
                return;
            }
            if (s_map_scroll > 0) {
                s_map_scroll--;
                map_draw_dump(i2c);
            }
        } else if (hit(&s_map_dn, x, y)) {
            if (sniffing) {
                return;
            }
            uint8_t mx = map_max_scroll(i2c);
            if (s_map_scroll < mx) {
                s_map_scroll++;
                map_draw_dump(i2c);
            }
        }
        return;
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
    s_sobd_confirm = 0;
    s_sobd_active = 0;
    s_sobd_modes = (uint8_t)(SCAN_OBD_MODE_01 | SCAN_OBD_MODE_03 | SCAN_OBD_MODE_09);
    s_mb_baud_idx = baud_index_of(SNIFF_RS485_BAUD);
    s_mb_fmt_idx = (uint8_t)SNIFF_UART_8N1;
    s_mb_running = 0;
    s_mb_paused = 0;
    mb_log_clear();
    s_ua_baud_idx = baud_index_of(SNIFF_USART_BAUD);
    s_ua_fmt_idx = (uint8_t)SNIFF_UART_8N1;
    s_ua_running = 0;
    s_ua_paused = 0;
    ua_log_clear();
    s_i2_filter = 0;
    s_i2_adr_fmt = 0;
    s_i2_running = 0;
    s_i2_paused = 0;
    i2_log_clear();
    s_can_rate_idx = can_rate_index_of(SNIFF_CAN_BITRATE);
    s_can_filt = 0;
    s_can_running = 0;
    s_can_paused = 0;
    can_log_clear();
    s_scan_can_active = 0;
    s_scan_can_rate_idx = 1; /* 500k */
    s_scan_can_dur_idx = 1;  /* 15s */
    s_scan_can_list_page = 0;
    s_obd_rate_idx = 1; /* 500k */
    s_obd_filt = 0;
    s_obd_running = 0;
    s_obd_paused = 0;
    obd_log_clear();
    s_last_touch_ms = 0;
    s_last_status_ms = 0;
    s_last_key_ms = 0;
    snprintf(s_result, sizeof(s_result), "—");

    {
        (void)ui_settings_load(&s_settings);
        ili9341_set_backlight(s_settings.brightness);
        sync_bl_idx(s_settings.brightness);
        (void)xpt2046_init();
        xpt2046_set_cal(&s_settings.cal);
        xpt2046_enable(true);
        cap_policy_reset();
        settings_apply();
    }

    redraw_home();
    led_blink(2);
    return true;
}

void ui_poll(void)
{
    uint32_t now = HAL_GetTick();

    if (s_screen == UI_SCOPE) {
        scope_poll();
        if (now - s_scope_last_draw_ms >= 80u) {
            s_scope_last_draw_ms = now;
            scope_draw_wave();
            scope_draw_info();
        }
    }

    if (s_screen == UI_USB) {
        usb_msc_poll();
        if (now - s_last_status_ms > 2500 && !s_usb_confirm && usb_msc_is_active()) {
            s_last_status_ms = now;
            refresh_usb_stats(false);
        }
    }

    if (s_screen == UI_DIAG && now - s_last_status_ms > 1000u) {
        s_last_status_ms = now;
        redraw_diag();
    }

    /* Авто baud: смена скорости пока не lock */
    if (s_mb_running && baud_is_auto(s_mb_baud_idx) && !auto_baud_locked(&s_mb_auto)) {
        if (auto_baud_poll(&s_mb_auto, now) && s_mb_frame_count == 0u) {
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
    {
        uint8_t running = 0;
        uint8_t paused = 0;
        uint16_t frames = 0;
        void (*draw_fn)(void) = NULL;
        if (s_screen == UI_SNIFF_MB && s_mb_running) {
            running = 1; paused = s_mb_paused; frames = s_mb_frame_count; draw_fn = mb_log_draw;
        } else if (s_screen == UI_SNIFF_UART && s_ua_running) {
            running = 1; paused = s_ua_paused; frames = s_ua_frame_count; draw_fn = ua_log_draw;
        } else if (s_screen == UI_SNIFF_I2C && s_i2_running) {
            running = 1; paused = s_i2_paused; frames = s_i2_frame_count; draw_fn = i2_log_draw;
        } else if (s_screen == UI_SNIFF_CAN && s_can_running) {
            running = 1; paused = s_can_paused; frames = s_can_frame_count; draw_fn = can_log_draw;
        } else if (s_screen == UI_SNIFF_OBD && s_obd_running) {
            running = 1; paused = s_obd_paused; frames = s_obd_frame_count; draw_fn = obd_log_draw;
        }
        if (running) {
            bool need_st = (now - s_last_status_ms > 1000u);
            /* Throttle LCD ~4 Hz при записи — иначе SPI3 душит logQ/CAN */
            static uint32_t s_last_log_draw_ms;
            uint32_t draw_ms = storage_log_is_open() ? 250u : 80u;
            if (s_sniff_log.dirty && (now - s_last_log_draw_ms) >= draw_ms) {
                s_last_log_draw_ms = now;
                draw_fn();
                need_st = true;
            }
            if (need_st) {
                s_last_status_ms = now;
                sniff_set_run_status(paused, frames, "кадров");
            }
        } else if ((s_screen == UI_SCAN_I2C_MAP && s_i2_running) ||
                   (s_screen == UI_SCAN_MB_MAP && s_mb_running)) {
            /* Не вызывать sniff_set_run_status — он затирает кнопки ▲▼ на y=200 */
            static uint32_t s_last_map_draw_ms;
            if (s_sniff_log.dirty && (now - s_last_map_draw_ms) >= 80u) {
                s_last_map_draw_ms = now;
                map_draw_sniff_log();
            }
        } else if (s_screen == UI_SCAN_MB && s_mb_scan_active) {
            scan_mb_ui_step();
        } else if (s_screen == UI_SCAN_I2C && s_i2c_scan_active) {
            scan_i2c_ui_step();
        } else if (s_screen == UI_SCAN_OBD && s_sobd_active) {
            scan_obd_poll();
            static uint32_t s_last_sobd_draw_ms;
            if (s_sniff_log.dirty && (now - s_last_sobd_draw_ms) >= 80u) {
                s_last_sobd_draw_ms = now;
                sniff_ui_log_draw(&s_sniff_log, SNIFF_LOG_STYLE_OBD, 184u, 2u);
            }
            if (now - s_last_status_ms > 400u) {
                s_last_status_ms = now;
                {
                    char st[40];
                    uint8_t pct = scan_obd_progress_pct();
                    scan_obd_status_text(st, sizeof(st));
                    if (s_sobd_active) {
                        snprintf(s_sobd_prog, sizeof(s_sobd_prog), "%u%% %s",
                                 (unsigned)pct, st[0] ? st : "");
                    } else {
                        snprintf(s_sobd_prog, sizeof(s_sobd_prog), "лог: OBDMAP  Mode галочки");
                    }
                    ili9341_fill_rect(8, 168, 304, 14, COLOR_BLACK);
                    ili9341_draw_str(8, 168, s_sobd_prog, COLOR_YELLOW, COLOR_BLACK, 1);
                    scan_obd_live_text(s_scan_live_line, sizeof(s_scan_live_line));
                    scan_live_paint(SCAN_LIVE_Y_OBD);
                }
            }
            scan_obd_ui_finish_if_done();
        } else if (s_screen == UI_SCAN_CAN && s_scan_can_active) {
            scan_can_poll();
            if (now - s_last_status_ms > 400u) {
                s_last_status_ms = now;
                {
                    char st[40];
                    uint8_t pct = scan_can_progress_pct();
                    scan_can_status_text(st, sizeof(st));
                    if (s_scan_can_active) {
                        snprintf(s_scan_can_prog, sizeof(s_scan_can_prog),
                                 "%u%% IDs=%u load=%u%% %s",
                                 (unsigned)pct, (unsigned)scan_can_count(),
                                 (unsigned)sniff_can_bus_load_pct(),
                                 st[0] ? st : "");
                    } else {
                        snprintf(s_scan_can_prog, sizeof(s_scan_can_prog),
                                 "лог: CANMAP  listen-only");
                    }
                    ili9341_fill_rect(8, 184, 304, 14, COLOR_BLACK);
                    ili9341_draw_str(8, 184, s_scan_can_prog, COLOR_YELLOW, COLOR_BLACK, 1);
                    scan_can_live_text(s_scan_live_line, sizeof(s_scan_live_line));
                    scan_live_paint(SCAN_LIVE_Y_CAN);
                }
            }
            scan_can_ui_finish_if_done();
        }
    }

    static uint32_t s_last_poll_ms;
    static uint8_t s_touch_held;

    if (now - s_last_poll_ms < 40) {
        bool scan_fast = (s_screen == UI_SCAN_MB && s_mb_scan_active) ||
                         (s_screen == UI_SCAN_I2C && s_i2c_scan_active);
        if (!scan_fast) {
            return;
        }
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
