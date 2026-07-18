/**
 * @file wall_time.c
 */
#include "wall_time.h"
#include "main.h"
#include <stdio.h>

static uint32_t s_unix0;
static uint32_t s_tick0;
static uint8_t  s_set;

void wall_time_init(void)
{
    s_unix0 = 0;
    s_tick0 = 0;
    s_set = 0;
}

void wall_time_set_unix(uint32_t unix_sec)
{
    s_unix0 = unix_sec;
    s_tick0 = HAL_GetTick();
    s_set = 1;
}

bool wall_time_is_set(void)
{
    return s_set != 0;
}

uint32_t wall_time_unix_now(void)
{
    if (!s_set) {
        return 0;
    }
    return s_unix0 + (HAL_GetTick() - s_tick0) / 1000u;
}

static void fmt_parts(uint32_t unix_sec, char *dst, uint16_t dst_sz, int iso)
{
    /* Упрощённый UTC без TZ: дни с 1970-01-01 */
    static const uint16_t mdays_n[] = {31,28,31,30,31,30,31,31,30,31,30,31};
    static const uint16_t mdays_l[] = {31,29,31,30,31,30,31,31,30,31,30,31};
    uint32_t days = unix_sec / 86400u;
    uint32_t rem = unix_sec % 86400u;
    uint32_t hh = rem / 3600u;
    uint32_t mm = (rem % 3600u) / 60u;
    uint32_t ss = rem % 60u;
    uint32_t y = 1970;
    for (;;) {
        uint32_t diy = ((y % 4u == 0u && y % 100u != 0u) || (y % 400u == 0u)) ? 366u : 365u;
        if (days < diy) {
            break;
        }
        days -= diy;
        y++;
    }
    const uint16_t *md = ((y % 4u == 0u && y % 100u != 0u) || (y % 400u == 0u)) ? mdays_l : mdays_n;
    uint32_t mo = 1;
    for (; mo <= 12u; mo++) {
        if (days < md[mo - 1u]) {
            break;
        }
        days -= md[mo - 1u];
    }
    uint32_t dd = days + 1u;
    if (iso) {
        snprintf(dst, dst_sz, "%04lu-%02lu-%02luT%02lu:%02lu:%02lu",
                 (unsigned long)y, (unsigned long)mo, (unsigned long)dd,
                 (unsigned long)hh, (unsigned long)mm, (unsigned long)ss);
    } else {
        snprintf(dst, dst_sz, "%04lu-%02lu-%02lu %02lu:%02lu:%02lu",
                 (unsigned long)y, (unsigned long)mo, (unsigned long)dd,
                 (unsigned long)hh, (unsigned long)mm, (unsigned long)ss);
    }
}

void wall_time_format(char *dst, uint16_t dst_sz)
{
    if (!dst || dst_sz == 0) {
        return;
    }
    if (!s_set) {
        snprintf(dst, dst_sz, "----/--/-- --:--:--");
        return;
    }
    fmt_parts(wall_time_unix_now(), dst, dst_sz, 0);
}

void wall_time_format_iso(char *dst, uint16_t dst_sz)
{
    if (!dst || dst_sz == 0) {
        return;
    }
    if (!s_set) {
        dst[0] = '\0';
        return;
    }
    fmt_parts(wall_time_unix_now(), dst, dst_sz, 1);
}
