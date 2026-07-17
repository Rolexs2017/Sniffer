/**
 * @file sniff_queue.h
 * @brief Внутренняя очередь кадров сниффера (drain в sniff_app_poll).
 */
#ifndef SNIFF_QUEUE_H
#define SNIFF_QUEUE_H

#include "frame_proto.h"
#include "sniffer_config.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void sniff_queue_init(void);
bool sniff_queue_push(uint8_t type, uint8_t flags, const uint8_t *payload, uint16_t len);
bool sniff_queue_pop(fp_frame_t *out);

/** Число кадров, отброшенных из‑за переполнения / слишком длинного payload. */
uint32_t sniff_queue_dropped(void);
/** Сброс счётчика потерь (вызывать при Старт сниффера). */
void sniff_queue_clear_stats(void);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_QUEUE_H */
