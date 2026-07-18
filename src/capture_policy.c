/**
 * @file capture_policy.c
 */
#include "capture_policy.h"
#include "main.h"
#include <string.h>

static cap_filter_t s_filt;
static cap_trigger_cfg_t s_trig;
static cap_trig_state_t s_st;
static cap_stats_t s_stats;
static uint32_t s_post_frames;

void cap_policy_reset(void)
{
    memset(&s_filt, 0, sizeof(s_filt));
    memset(&s_trig, 0, sizeof(s_trig));
    s_filt.mode = CAP_FILT_ALL;
    s_filt.can_mask = 0x7FFu;
    s_filt.mb_fc = 0xFFu;
    s_st = CAP_TRIG_OFF;
    memset(&s_stats, 0, sizeof(s_stats));
    s_post_frames = 0;
}

cap_filter_t *cap_filter(void) { return &s_filt; }
cap_trigger_cfg_t *cap_trigger_cfg(void) { return &s_trig; }
cap_trig_state_t cap_trig_state(void) { return s_st; }
const cap_stats_t *cap_stats(void) { return &s_stats; }

void cap_session_begin(void)
{
    memset(&s_stats, 0, sizeof(s_stats));
    s_stats.t0_ms = HAL_GetTick();
    s_post_frames = 0;
    if (s_trig.enabled) {
        s_st = CAP_TRIG_ARMED;
    } else {
        s_st = CAP_TRIG_OFF;
    }
}

void cap_arm(void)
{
    s_trig.enabled = 1;
    s_st = CAP_TRIG_ARMED;
    s_post_frames = 0;
}

void cap_force_run(void)
{
    if (s_st == CAP_TRIG_ARMED) {
        s_st = CAP_TRIG_RUN;
        s_stats.trigger_ms = HAL_GetTick();
        s_post_frames = 0;
    } else if (s_st == CAP_TRIG_OFF || s_st == CAP_TRIG_DONE) {
        s_st = CAP_TRIG_OFF;
    }
}

void cap_disarm(void)
{
    s_trig.enabled = 0;
    s_st = CAP_TRIG_OFF;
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
    if (s_st == CAP_TRIG_ARMED) {
        if (match && s_trig.enabled) {
            s_st = CAP_TRIG_RUN;
            s_stats.trigger_ms = HAL_GetTick();
            s_post_frames = 0;
            return true; /* пишем кадр-триггер */
        }
        return false;
    }
    if (s_st == CAP_TRIG_DONE) {
        return false;
    }
    /* OFF или RUN */
    if (!filt_pass(match)) {
        cap_note_filtered();
        return false;
    }
    return true;
}

void cap_note_ui_frame(void)
{
    s_stats.frames_ui++;
    if (s_st == CAP_TRIG_RUN) {
        s_post_frames++;
    }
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

bool cap_should_autostop(void)
{
    if (s_st != CAP_TRIG_RUN) {
        return false;
    }
    if (s_trig.stop_frames && s_post_frames >= s_trig.stop_frames) {
        s_st = CAP_TRIG_DONE;
        return true;
    }
    if (s_trig.stop_ms &&
        (HAL_GetTick() - s_stats.trigger_ms) >= s_trig.stop_ms) {
        s_st = CAP_TRIG_DONE;
        return true;
    }
    return false;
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

const char *cap_trig_state_label(void)
{
    switch (s_st) {
    case CAP_TRIG_ARMED: return "ARMED";
    case CAP_TRIG_RUN: return "TRIG-RUN";
    case CAP_TRIG_DONE: return "TRIG-DONE";
    default: return s_trig.enabled ? "TRIG-ON" : "";
    }
}
