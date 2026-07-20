#ifndef STORAGE_LOG_QUEUE_H
#define STORAGE_LOG_QUEUE_H

#include <stdbool.h>
#include <stdint.h>

bool storage_log_q_push(const void *data, uint16_t len);
void storage_log_q_poll(void);
bool storage_log_q_flush(void);
void storage_log_q_reset_error(void);
bool storage_log_q_pending(void);
uint32_t storage_log_q_dropped(void);

/* Реальная запись на носитель; вызывает только очередь. */
bool storage_log_write_direct(const void *data, uint16_t len);

#endif /* STORAGE_LOG_QUEUE_H */
