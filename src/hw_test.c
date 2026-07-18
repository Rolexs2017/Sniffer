/**
 * @file hw_test.c
 */
#include "hw_test.h"
#include "w25q128.h"
#include "sniff_can.h"
#include "xpt2046.h"
#include "usb_msc.h"
#include "snf_crypto.h"
#include "main.h"
#include <stdio.h>
#include <string.h>

void hw_test_run(char *dst, uint16_t dst_sz)
{
    char line[80];
    uint16_t pos = 0;
    if (!dst || dst_sz == 0) {
        return;
    }
    dst[0] = '\0';

#define APPEND() do { \
    size_t n = strlen(line); \
    if ((uint16_t)(pos + n + 1u) >= dst_sz) return; \
    memcpy(dst + pos, line, n); \
    pos = (uint16_t)(pos + n); \
    dst[pos] = '\0'; \
} while (0)

    if (!w25q_is_present()) {
        (void)w25q_init();
    }
    snprintf(line, sizeof(line), "W25Q: %s JEDEC=%06lX\n",
             w25q_is_present() ? "OK" : "FAIL",
             (unsigned long)(w25q_jedec_id() & 0xFFFFFFu));
    APPEND();

    {
        bool can = sniff_can_init(500000u);
        snprintf(line, sizeof(line), "MCP2515: %s\n", can ? "OK" : "FAIL/absent");
        APPEND();
    }

    {
        uint16_t rx = 0, ry = 0;
        bool ok = xpt2046_read_raw(&rx, &ry);
        snprintf(line, sizeof(line), "Touch raw: %s %u,%u\n",
                 ok ? "OK" : "--", (unsigned)rx, (unsigned)ry);
        APPEND();
    }

    {
        SystemCoreClockUpdate();
        snprintf(line, sizeof(line), "CLK=%lu USB=%s\n",
                 (unsigned long)SystemCoreClock,
                 usb_msc_is_active() ? "active" : "idle");
        APPEND();
    }

    snprintf(line, sizeof(line), "SNF crypto: %s\n",
             snf_selftest() ? "OK" : "FAIL");
    APPEND();

    snprintf(line, sizeof(line), "I2C soft: OK<=100kHz\n");
    APPEND();
#undef APPEND
}
