/**
 * @file sniff_queue.c
 */
#include "sniff_queue.h"
#include <string.h>

static fp_frame_t s_q[SNIFF_FRAME_QUEUE];
static volatile uint16_t s_head;
static volatile uint16_t s_tail;
static volatile uint32_t s_dropped;

void sniff_queue_init(void)
{
    s_head = s_tail = 0;
    s_dropped = 0;
    memset(s_q, 0, sizeof(s_q));
}

bool sniff_queue_push(uint8_t type, uint8_t flags, const uint8_t *payload, uint16_t len)
{
    uint32_t primask;
    if (len > FP_MAX_PAYLOAD) {
        s_dropped++;
        return false;
    }
    primask = __get_PRIMASK();
    __disable_irq();
    uint16_t next = (uint16_t)((s_head + 1u) % SNIFF_FRAME_QUEUE);
    if (next == s_tail) {
        s_dropped++;
        __set_PRIMASK(primask);
        return false; /* drop */
    }

    fp_frame_t *f = &s_q[s_head];
    f->type  = type;
    f->flags = flags;
    f->len   = len;
    if (len && payload) {
        memcpy(f->payload, payload, len);
    }

    s_head = next; /* publish only after the payload copy */
    __set_PRIMASK(primask);
    return true;
}

bool sniff_queue_pop(fp_frame_t *out)
{
    uint32_t primask;
    if (!out) {
        return false;
    }
    primask = __get_PRIMASK();
    __disable_irq();
    if (s_tail == s_head) {
        __set_PRIMASK(primask);
        return false;
    }
    *out = s_q[s_tail];
    s_tail = (uint16_t)((s_tail + 1u) % SNIFF_FRAME_QUEUE);
    __set_PRIMASK(primask);
    return true;
}

uint32_t sniff_queue_dropped(void)
{
    return s_dropped;
}

void sniff_queue_clear_stats(void)
{
    s_dropped = 0;
}
