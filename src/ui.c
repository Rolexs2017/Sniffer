/**
 * @file ui.c
 * @brief Главный экран режимов + Сканер / Сниффер(заглушка) / USB MSC.
 */
#include "ui.h"
#include "ili9341.h"
#include "xpt2046.h"
#include "sniffer_config.h"
#include "sniff_app.h"
#include "scan_i2c.h"
#include "scan_modbus.h"
#include "usb_msc.h"
#include "storage_msc.h"
#include "w25q128.h"
#include "main.h"
#include <stdio.h>
#include <string.h>

typedef enum {
    UI_HOME = 0,
    UI_SNIFFER,
    UI_SCANNER,
    UI_USB
} ui_screen_t;

typedef struct {
    uint16_t x, y, w, h;
    const char *label;
} btn_t;

static const btn_t s_home_sniff = { 10,  48, 300, 44, "Сниффер" };
static const btn_t s_home_scan  = { 10, 100, 300, 44, "Сканер" };
static const btn_t s_home_usb   = { 10, 152, 300, 44, "USB-накопитель" };

static const btn_t s_btn_i2c = { 10,  48, 145, 40, "Скан I2C" };
static const btn_t s_btn_mb  = { 165, 48, 145, 40, "Скан MB" };
static const btn_t s_btn_ref = { 10,  96, 145, 36, "Обновить" };
static const btn_t s_btn_back_sc = { 165, 96, 145, 36, "Назад" };

static const btn_t s_btn_back = { 10, 168, 300, 36, "Назад" };

static const btn_t s_btn_usb_fmt  = { 10,  152, 145, 36, "Формат" };
static const btn_t s_btn_usb_back = { 165, 152, 145, 36, "Назад" };
static const btn_t s_btn_yes = { 10,  130, 145, 40, "Да" };
static const btn_t s_btn_no  = { 165, 130, 145, 40, "Нет" };

static ui_screen_t s_screen;
static uint8_t s_home_sel; /* KEY highlight 0..2 */
static uint8_t s_usb_confirm; /* 1 = диалог форматирования */
static char s_status[96];
static char s_result[128];
static uint32_t s_last_touch_ms;
static uint32_t s_last_status_ms;
static uint32_t s_last_key_ms;
static uint8_t  s_key_action; /* scanner KEY: 0=I2C 1=MB 2=REF */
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
    ili9341_fill_rect(b->x, b->y, b->w, b->h, fill);
    ili9341_fill_rect(b->x, b->y, b->w, 2, COLOR_WHITE);
    ili9341_fill_rect(b->x, (uint16_t)(b->y + b->h - 2), b->w, 2, COLOR_WHITE);
    ili9341_fill_rect(b->x, b->y, 2, b->h, COLOR_WHITE);
    ili9341_fill_rect((uint16_t)(b->x + b->w - 2), b->y, 2, b->h, COLOR_WHITE);

    uint16_t tw = ili9341_str_width(b->label, 2);
    uint16_t tx = (uint16_t)(b->x + (b->w > tw ? (b->w - tw) / 2 : 4));
    uint16_t ty = (uint16_t)(b->y + (b->h / 2) - 8);
    ili9341_draw_str(tx, ty, b->label, text, fill, 2);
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

static void draw_result_area(void)
{
    ili9341_fill_rect(10, 140, 300, 44, COLOR_BLACK);
    ili9341_draw_str(10, 142, "Результат:", COLOR_GRAY, COLOR_BLACK, 1);
    ili9341_draw_str(10, 158, s_result, COLOR_YELLOW, COLOR_BLACK, 1);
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
static void redraw_sniffer(void);
static void redraw_scanner(void);
static void redraw_usb(void);

static void go_home(void)
{
    if (s_screen == UI_USB && usb_msc_is_active()) {
        usb_msc_stop();
    }
    s_screen = UI_HOME;
    redraw_home();
}

static void go_sniffer(void)
{
    s_screen = UI_SNIFFER;
    redraw_sniffer();
}

static void go_scanner(void)
{
    s_screen = UI_SCANNER;
    redraw_scanner();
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

static void redraw_sniffer(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header("Сниффер");
    ili9341_draw_str(16, 70, "Режим в следующей", COLOR_WHITE, COLOR_BLACK, 2);
    ili9341_draw_str(16, 100, "версии.", COLOR_WHITE, COLOR_BLACK, 2);
    draw_button(&s_btn_back, COLOR_DKGRAY, COLOR_WHITE);
    set_status("заглушка");
}

static void refresh_scanner_status(void)
{
    uint8_t ch = sniff_app_channels();
    const char *ka = (s_key_action == 0) ? "I2C" : (s_key_action == 1) ? "MB" : "ОБН";
    snprintf(s_status, sizeof(s_status), "готово KEY=%s %c%c%c%c%c",
             ka,
             (ch & SNIFF_CH_CAN) ? 'C' : '-',
             (ch & SNIFF_CH_USART) ? 'U' : '-',
             (ch & SNIFF_CH_SPI) ? 'S' : '-',
             (ch & SNIFF_CH_I2C) ? 'I' : '-',
             (ch & SNIFF_CH_RS485) ? 'R' : '-');
    draw_footer();
}

static void redraw_scanner(void)
{
    ili9341_fill(COLOR_BLACK);
    draw_header("Сканер");
    draw_button(&s_btn_i2c, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_btn_mb, COLOR_BLUE, COLOR_WHITE);
    draw_button(&s_btn_ref, COLOR_DKGRAY, COLOR_WHITE);
    draw_button(&s_btn_back_sc, COLOR_DKGRAY, COLOR_WHITE);
    snprintf(s_result, sizeof(s_result), "Кнопки или KEY");
    draw_result_area();
    refresh_scanner_status();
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
    draw_button(&s_btn_i2c, COLOR_ORANGE, COLOR_BLACK);
    ili9341_draw_str(10, 158, "Скан I2C...", COLOR_WHITE, COLOR_BLACK, 1);

    uint8_t found[32];
    uint8_t n = 0;
    if (scan_i2c_run(0x08, 0x77, found, &n, (uint8_t)sizeof(found))) {
        char list[96];
        format_addrs(list, sizeof(list), found, n, true);
        snprintf(s_result, sizeof(s_result), "I2C n=%u: %s", (unsigned)n, list);
    } else {
        snprintf(s_result, sizeof(s_result), "I2C: ошибка");
    }
    draw_button(&s_btn_i2c, COLOR_BLUE, COLOR_WHITE);
    draw_result_area();
    refresh_scanner_status();
    led_blink(2);
}

static void do_scan_modbus(void)
{
    led_blink(1);
    draw_button(&s_btn_mb, COLOR_ORANGE, COLOR_BLACK);
    ili9341_draw_str(10, 158, "Скан Modbus...", COLOR_WHITE, COLOR_BLACK, 1);

    uint8_t found[32];
    uint8_t n = 0;
    if (scan_modbus_run(1, 32, 50, found, &n, (uint8_t)sizeof(found))) {
        char list[96];
        format_addrs(list, sizeof(list), found, n, false);
        snprintf(s_result, sizeof(s_result), "MB n=%u: %s", (unsigned)n, list);
    } else {
        snprintf(s_result, sizeof(s_result), "MB: ошибка");
    }
    sniff_app_uart_restart();
    draw_button(&s_btn_mb, COLOR_BLUE, COLOR_WHITE);
    draw_result_area();
    refresh_scanner_status();
    led_blink(2);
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
                    go_sniffer();
                } else if (s_home_sel == 1) {
                    go_scanner();
                } else {
                    go_usb();
                }
            } else if (s_screen == UI_SNIFFER) {
                go_home();
            } else if (s_screen == UI_USB) {
                if (s_usb_confirm) {
                    s_usb_confirm = 0;
                    redraw_usb();
                } else {
                    go_home();
                }
            } else if (s_screen == UI_SCANNER) {
                if (s_key_action == 0) {
                    do_scan_i2c();
                } else if (s_key_action == 1) {
                    do_scan_modbus();
                } else {
                    xpt2046_enable(false);
                    ili9341_recover();
                    redraw_scanner();
                    xpt2046_enable(true);
                }
            }
        } else if (held >= 800) {
            if (s_screen == UI_HOME) {
                s_home_sel = (uint8_t)((s_home_sel + 1u) % 3u);
                redraw_home();
                led_blink(3);
            } else if (s_screen == UI_SCANNER) {
                s_key_action = (uint8_t)((s_key_action + 1u) % 3u);
                refresh_scanner_status();
                led_blink(3);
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
            go_sniffer();
        } else if (hit(&s_home_scan, x, y)) {
            s_home_sel = 1;
            go_scanner();
        } else if (hit(&s_home_usb, x, y)) {
            s_home_sel = 2;
            go_usb();
        }
        return;
    }

    if (s_screen == UI_SNIFFER) {
        if (hit(&s_btn_back, x, y)) {
            go_home();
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

    /* scanner */
    if (hit(&s_btn_i2c, x, y)) {
        do_scan_i2c();
    } else if (hit(&s_btn_mb, x, y)) {
        do_scan_modbus();
    } else if (hit(&s_btn_ref, x, y)) {
        xpt2046_enable(false);
        ili9341_recover();
        redraw_scanner();
        xpt2046_enable(true);
    } else if (hit(&s_btn_back_sc, x, y)) {
        go_home();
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
    s_usb_confirm = 0;
    s_last_touch_ms = 0;
    s_last_status_ms = 0;
    s_last_key_ms = 0;
    s_key_action = 0;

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

    if (s_screen == UI_SCANNER && now - s_last_status_ms > 3000) {
        s_last_status_ms = now;
        refresh_scanner_status();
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
