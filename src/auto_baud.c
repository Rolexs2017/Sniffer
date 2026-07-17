/**
 * @file auto_baud.c
 */
#include "auto_baud.h"

void auto_baud_begin(auto_baud_t *ab, const uint32_t *rates, uint8_t n,
                     uint32_t probe_ms, uint8_t need_good)
{
    if (!ab) {
        return;
    }
    ab->rates = rates;
    ab->rate_count = n ? n : 1u;
    ab->idx = 0;
    ab->locked = 0;
    ab->good = 0;
    ab->since_ms = 0;
    ab->probe_ms = probe_ms ? probe_ms : 800u;
    ab->need_good = need_good ? need_good : 3u;
}

uint32_t auto_baud_rate(const auto_baud_t *ab)
{
    if (!ab || !ab->rates || ab->rate_count == 0) {
        return 115200u;
    }
    return ab->rates[ab->idx % ab->rate_count];
}

bool auto_baud_locked(const auto_baud_t *ab)
{
    return ab && ab->locked;
}

void auto_baud_on_good(auto_baud_t *ab)
{
    if (!ab || ab->locked) {
        return;
    }
    ab->good++;
    if (ab->good >= ab->need_good) {
        ab->locked = 1;
    }
}

bool auto_baud_poll(auto_baud_t *ab, uint32_t now_ms)
{
    if (!ab || ab->locked || !ab->rates || ab->rate_count == 0) {
        return false;
    }
    if (ab->since_ms == 0) {
        ab->since_ms = now_ms ? now_ms : 1u;
        return false;
    }
    if ((now_ms - ab->since_ms) < ab->probe_ms) {
        return false;
    }
    ab->idx = (uint8_t)((ab->idx + 1u) % ab->rate_count);
    ab->good = 0;
    ab->since_ms = now_ms ? now_ms : 1u;
    return true;
}
