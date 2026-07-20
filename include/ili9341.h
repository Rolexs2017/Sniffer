/**
 * @file ili9341.h
 * @brief ILI9341 320x240 SPI (landscape).
 */
#ifndef ILI9341_H
#define ILI9341_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define COLOR_BLACK     0x0000u
#define COLOR_WHITE     0xFFFFu
#define COLOR_RED       0xF800u
#define COLOR_GREEN     0x07E0u
#define COLOR_BLUE      0x001Fu
#define COLOR_CYAN      0x07FFu
#define COLOR_YELLOW    0xFFE0u
#define COLOR_ORANGE    0xFD20u
#define COLOR_GRAY      0x8410u
#define COLOR_DKGRAY    0x4208u
#define COLOR_NAVY      0x18E3u

bool ili9341_init(void);
void ili9341_fill(uint16_t color);
void ili9341_fill_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color);
void ili9341_draw_pixel(uint16_t x, uint16_t y, uint16_t color);
void ili9341_draw_str(uint16_t x, uint16_t y, const char *s, uint16_t fg, uint16_t bg, uint8_t scale);
uint16_t ili9341_str_width(const char *s, uint8_t scale);
/** Яркость подсветки 0…100 % (PWM на PA8 / TIM1_CH1). */
void ili9341_set_backlight(uint8_t percent);
uint8_t ili9341_get_backlight(void);

/** TIM1 общий: подсветка CH1 (PA8) + генератор CH3N (PB15) */
bool     ili9341_pwm_ready(void);
uint32_t ili9341_pwm_get_hz(void);
bool     ili9341_pwm_set_hz(uint32_t hz);
void     ili9341_pwm_set_ch3_duty(uint8_t pct);
void     ili9341_pwm_ch3_enable(bool on);

#ifdef __cplusplus
}
#endif

#endif /* ILI9341_H */
