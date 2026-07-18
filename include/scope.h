/**
 * @file scope.h
 * @brief Одноканальный осциллограф на PA2 (ADC1_IN2).
 */
#ifndef SCOPE_H
#define SCOPE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SCOPE_PLOT_W   304u

bool        scope_init(void);
bool        scope_start(void);
void        scope_stop(void);
bool        scope_active(void);
bool        scope_is_run(void);

void        scope_poll(void);
bool        scope_take_frame(uint16_t *dst_plot_w);

void        scope_run_toggle(void);
void        scope_single(void);
void        scope_timebase_step(int dir);
void        scope_vscale_step(int dir);
void        scope_trig_step(void);

const char *scope_timebase_label(void);
const char *scope_vscale_label(void);
const char *scope_trig_label(void);
uint32_t    scope_sample_rate_hz(void);
uint16_t    scope_vpp_mv(void);
uint32_t    scope_est_freq_hz(void);

/** y: 0 = верх плота, plot_h-1 = низ; adc 0..4095 с учётом V/div */
uint16_t    scope_map_y(uint16_t adc, uint16_t plot_h);

#ifdef __cplusplus
}
#endif

#endif /* SCOPE_H */
