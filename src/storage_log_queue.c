#include "storage_log_queue.h"
#include "main.h"

#include <string.h>

/* Плотный поток: больше слотов + крупнее chunk + батч в poll */
#define STORAGE_LOG_Q_SLOTS  32u
#define STORAGE_LOG_Q_BYTES  512u
#define STORAGE_LOG_Q_BATCH  16u
#define STORAGE_LOG_COALESCE 2048u

typedef struct {
    uint16_t len;
    uint8_t data[STORAGE_LOG_Q_BYTES];
} log_slot_t;

static log_slot_t s_slots[STORAGE_LOG_Q_SLOTS];
static volatile uint8_t s_head;
static volatile uint8_t s_tail;
static volatile uint32_t s_dropped;
static volatile uint8_t s_write_failed;

static uint8_t s_coal[STORAGE_LOG_COALESCE];
static uint16_t s_coal_len;

static uint8_t next_slot(uint8_t slot)
{
    return (uint8_t)((slot + 1u) % STORAGE_LOG_Q_SLOTS);
}

static bool coal_flush(void)
{
    if (s_coal_len == 0) {
        return true;
    }
    if (!storage_log_write_direct(s_coal, s_coal_len)) {
        s_dropped++;
        s_write_failed = 1;
        s_coal_len = 0;
        return false;
    }
    s_coal_len = 0;
    return true;
}

bool storage_log_q_push(const void *data, uint16_t len)
{
    const uint8_t *src = (const uint8_t *)data;
    uint32_t primask;

    if (!src || len == 0) {
        s_dropped++;
        return false;
    }

    primask = __get_PRIMASK();
    __disable_irq();
    uint8_t head = s_head;
    uint16_t remaining = len;
    while (remaining > 0) {
        head = next_slot(head);
        if (head == s_tail) {
            s_dropped++;
            __set_PRIMASK(primask);
            return false;
        }
        remaining = (remaining > STORAGE_LOG_Q_BYTES) ?
                    (uint16_t)(remaining - STORAGE_LOG_Q_BYTES) : 0;
    }

    remaining = len;
    while (remaining > 0) {
        uint16_t chunk = remaining > STORAGE_LOG_Q_BYTES ? STORAGE_LOG_Q_BYTES : remaining;
        memcpy(s_slots[s_head].data, src, chunk);
        s_slots[s_head].len = chunk;
        src += chunk;
        remaining = (uint16_t)(remaining - chunk);
        s_head = next_slot(s_head);
    }
    __set_PRIMASK(primask);
    return true;
}

void storage_log_q_poll(void)
{
    for (uint8_t batch = 0; batch < STORAGE_LOG_Q_BATCH; batch++) {
        log_slot_t slot;
        uint32_t primask = __get_PRIMASK();

        __disable_irq();
        if (s_tail == s_head) {
            __set_PRIMASK(primask);
            (void)coal_flush();
            return;
        }
        slot = s_slots[s_tail];
        s_tail = next_slot(s_tail);
        __set_PRIMASK(primask);

        /* Коалесцировать мелкие записи до STORAGE_LOG_COALESCE */
        {
            const uint8_t *p = slot.data;
            uint16_t left = slot.len;
            while (left > 0) {
                uint16_t room = (uint16_t)(STORAGE_LOG_COALESCE - s_coal_len);
                uint16_t n = left > room ? room : left;
                memcpy(&s_coal[s_coal_len], p, n);
                s_coal_len = (uint16_t)(s_coal_len + n);
                p += n;
                left = (uint16_t)(left - n);
                if (s_coal_len >= STORAGE_LOG_COALESCE) {
                    if (!coal_flush()) {
                        return;
                    }
                }
            }
        }
    }
    /* Хвост батча — сбросить, чтобы не держать данные слишком долго */
    (void)coal_flush();
}

bool storage_log_q_flush(void)
{
    uint8_t start;

    for (;;) {
        uint32_t primask = __get_PRIMASK();
        __disable_irq();
        start = s_tail;
        __set_PRIMASK(primask);
        if (start == s_head) {
            (void)coal_flush();
            return s_write_failed == 0;
        }
        storage_log_q_poll();
        if (start == s_tail) {
            return false;
        }
    }
}

void storage_log_q_reset_error(void)
{
    s_write_failed = 0;
    s_coal_len = 0;
}

bool storage_log_q_pending(void)
{
    return (s_tail != s_head) || (s_coal_len != 0);
}

uint32_t storage_log_q_dropped(void)
{
    return s_dropped;
}
