/**
 * @file auto_baud.h
 * @brief Автоподбор UART/RS485 скорости по «хорошим» кадрам.
 */
#ifndef AUTO_BAUD_H
#define AUTO_BAUD_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    const uint32_t *rates;
    uint8_t  rate_count;
    uint8_t  idx;
    uint8_t  locked;
    uint8_t  good;
    uint32_t since_ms;
    uint32_t probe_ms;   /* сколько держать скорость без lock */
    uint8_t  need_good;  /* сколько валидных кадров для lock */
} auto_baud_t;

void auto_baud_begin(auto_baud_t *ab, const uint32_t *rates, uint8_t n,
                     uint32_t probe_ms, uint8_t need_good);
/** Текущая скорость для применения к UART. */
uint32_t auto_baud_rate(const auto_baud_t *ab);
bool auto_baud_locked(const auto_baud_t *ab);
/** Сообщить о валидном кадре (CRC OK / ASCII / …). */
void auto_baud_on_good(auto_baud_t *ab);
/**
 * Тик: при отсутствии lock и истечении probe_ms — следующая скорость.
 * @return true, если нужно переключить UART на auto_baud_rate().
 */
bool auto_baud_poll(auto_baud_t *ab, uint32_t now_ms);

#ifdef __cplusplus
}
#endif

#endif /* AUTO_BAUD_H */
