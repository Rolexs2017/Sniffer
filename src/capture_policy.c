/**
 * @file capture_policy.c
 */
#include "capture_policy.h"
#include "main.h"
#include <string.h>

static cap_filter_t s_filt;
static cap_stats_t s_stats;

void cap_policy_reset(void)
{
    memset(&s_filt, 0, sizeof(s_filt));
    s_filt.mode = CAP_FILT_ALL;
    s_filt.can_mask = 0x7FFu;
    s_filt.mb_fc = 0xFFu;
    memset(&s_stats, 0, sizeof(s_stats));
}

cap_filter_t *cap_filter(void) { return &s_filt; }
const cap_stats_t *cap_stats(void) { return &s_stats; }

void cap_session_begin(void)
{
    memset(&s_stats, 0, sizeof(s_stats));
    s_stats.t0_ms = HAL_GetTick();
}

static bool filt_pass(bool match)
{
    if (s_filt.mode == CAP_FILT_ALL) {
        return true;
    }
    if (s_filt.mode == CAP_FILT_MATCH) {
        return match;
    }
    return !match;
}

bool cap_should_log(bool match)
{
    if (!filt_pass(match)) {
        cap_note_filtered();
        return false;
    }
    return true;
}

void cap_note_ui_frame(void)
{
    s_stats.frames_ui++;
}

void cap_note_file_bytes(uint16_t n)
{
    s_stats.frames_file++;
    s_stats.bytes_file += n;
}

void cap_note_filtered(void)
{
    s_stats.filtered++;
}

void cap_filter_cycle_mode(void)
{
    s_filt.mode = (cap_filt_mode_t)(((unsigned)s_filt.mode + 1u) % 3u);
}

const char *cap_filter_mode_label(void)
{
    switch (s_filt.mode) {
    case CAP_FILT_MATCH: return "FILT:match";
    case CAP_FILT_EXCEPT: return "FILT:excl";
    default: return "FILT:all";
    }
}
