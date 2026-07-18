/**
 * @file sys_status.c
 */
#include "sys_status.h"
#include "sniff_queue.h"
#include "storage_log_queue.h"
#include "sniff_can.h"
#include "sniff_i2c.h"
#include "w25q128.h"
#include "main.h"
#include <stdio.h>

static char s_reset[24];

void sys_status_init(void)
{
    uint32_t csr = RCC->CSR;
    if (csr & RCC_CSR_IWDGRSTF) {
        snprintf(s_reset, sizeof(s_reset), "IWDG");
    } else if (csr & RCC_CSR_SFTRSTF) {
        snprintf(s_reset, sizeof(s_reset), "SOFT");
    } else if (csr & RCC_CSR_PORRSTF) {
        snprintf(s_reset, sizeof(s_reset), "POR/PDR");
    } else if (csr & RCC_CSR_PINRSTF) {
        snprintf(s_reset, sizeof(s_reset), "PIN");
    } else if (csr & RCC_CSR_LPWRRSTF) {
        snprintf(s_reset, sizeof(s_reset), "LPWR");
    } else {
        snprintf(s_reset, sizeof(s_reset), "UNK");
    }
    __HAL_RCC_CLEAR_RESET_FLAGS();
}

const char *sys_status_reset_cause(void)
{
    return s_reset;
}

void sys_status_format_diag(char *dst, uint16_t dst_sz)
{
    snprintf(dst, dst_sz,
             "rst=%s Qdrop=%lu logQ=%lu\r\n"
             "CANring=%lu ovf=%lu load=%u%%\r\n"
             "I2Cring=%lu ovld=%lu scl=%uk\r\n"
             "W25Q=%s id=%06lX",
             s_reset,
             (unsigned long)sniff_queue_dropped(),
             (unsigned long)storage_log_q_dropped(),
             (unsigned long)sniff_can_ring_dropped(),
             (unsigned long)sniff_can_hw_overflow(),
             (unsigned)sniff_can_bus_load_pct(),
             (unsigned long)sniff_i2c_ring_dropped(),
             (unsigned long)sniff_i2c_overload_count(),
             (unsigned)sniff_i2c_last_scl_khz(),
             w25q_is_present() ? "OK" : "NO",
             (unsigned long)(w25q_jedec_id() & 0xFFFFFFu));
}
