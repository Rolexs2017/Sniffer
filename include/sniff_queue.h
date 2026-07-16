/**
 * @file sniff_queue.h
 * @brief Очередь готовых кадров для отправки по USB.
 */
#ifndef SNIFF_QUEUE_H
#define SNIFF_QUEUE_H

#include "frame_proto.h"
#include "sniffer_config.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

void sniff_queue_init(void);
bool sniff_queue_push(uint8_t type, uint8_t flags, const uint8_t *payload, uint16_t len);
bool sniff_queue_pop(fp_frame_t *out);
uint16_t sniff_queue_count(void);

#ifdef __cplusplus
}
#endif

#endif /* SNIFF_QUEUE_H */
