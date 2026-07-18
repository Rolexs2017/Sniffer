/**
 * @file sys_status.h
 * @brief Причина reset и сводка диагностики.
 */
#ifndef SYS_STATUS_H
#define SYS_STATUS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void sys_status_init(void);
const char *sys_status_reset_cause(void);
void sys_status_format_diag(char *dst, uint16_t dst_sz);

#ifdef __cplusplus
}
#endif

#endif
