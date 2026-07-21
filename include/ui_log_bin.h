/**
 * @file ui_log_bin.h
 * @brief Развёртка bin1-лога (0xA5) в текстовые строки для LCD.
 */
#ifndef UI_LOG_BIN_H
#define UI_LOG_BIN_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UI_LOG_BIN_COLS  40u
#define UI_LOG_BIN_MAGIC 0xA5u

/** Есть ли в начале файла маркер "# FMT bin1". */
bool ui_log_bin_probe(const char *name_8_3);

/**
 * Заполнить до max_lines строк из расшифрованного куска plain-текста.
 * start — смещение куска в plaintext; out_next — следующее смещение для page down.
 */
uint8_t ui_log_bin_fill_lines(const uint8_t *chunk, uint16_t got,
                              uint32_t start, uint32_t file_size,
                              char lines[][UI_LOG_BIN_COLS], uint8_t max_lines,
                              uint32_t *out_off, uint32_t *out_next,
                              uint8_t *at_end);

#ifdef __cplusplus
}
#endif

#endif /* UI_LOG_BIN_H */
