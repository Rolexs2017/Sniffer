/**
 * @file sniff_uart_cap.c
 */
#include "sniff_uart_cap.h"
#include "main.h"
#include <string.h>

#define EVT_BREAK  0x0100u

static void dwt_ensure(sniff_uart_cap_t *c)
{
    if (c->dwt_ok) {
        return;
    }
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    c->dwt_ok = 1;
}

static uint32_t cyc_elapsed(uint32_t from)
{
    return DWT->CYCCNT - from;
}

static bool evt_push(sniff_byte_ring_t *r, uint16_t e)
{
    uint16_t next = (uint16_t)((r->w + 1u) % SNIFF_UART_BYTE_RING);
    if (next == r->r) {
        r->drop_bytes++;
        return false;
    }
    r->evt[r->w] = e;
    r->w = next;
    return true;
}

static bool evt_pop(sniff_byte_ring_t *r, uint16_t *e)
{
    if (r->r == r->w) {
        return false;
    }
    *e = r->evt[r->r];
    r->r = (uint16_t)((r->r + 1u) % SNIFF_UART_BYTE_RING);
    return true;
}

static bool frame_push(sniff_frame_ring_t *fr, const uint8_t *data, uint16_t len)
{
    uint8_t next = (uint8_t)((fr->w + 1u) % SNIFF_UART_FRAME_RING);
    if (next == fr->r) {
        fr->drop_frames++;
        return false;
    }
    if (len > SNIFF_UART_RX_BUF) {
        len = SNIFF_UART_RX_BUF;
    }
    fr->slot[fr->w].len = len;
    if (len) {
        memcpy(fr->slot[fr->w].data, data, len);
    }
    fr->w = next;
    return true;
}

static void flush_asm(sniff_uart_cap_t *c)
{
    if (c->asm_len == 0) {
        return;
    }
    (void)frame_push(&c->frames, c->asm_buf, c->asm_len);
    c->asm_len = 0;
}

void sniff_uart_cap_init(sniff_uart_cap_t *c)
{
    memset(c, 0, sizeof(*c));
    c->idle_cyc = 28000u;
    dwt_ensure(c);
}

void sniff_uart_cap_reset(sniff_uart_cap_t *c)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    c->rx.w = c->rx.r = 0;
    c->frames.w = c->frames.r = 0;
    c->asm_len = 0;
    c->last_cyc = 0;
    __set_PRIMASK(primask);
}

void sniff_uart_cap_set_idle_cyc(sniff_uart_cap_t *c, uint32_t idle_cyc)
{
    if (idle_cyc < 2000u) {
        idle_cyc = 2000u;
    }
    c->idle_cyc = idle_cyc;
}

void sniff_uart_cap_on_byte(sniff_uart_cap_t *c, uint8_t b)
{
    uint32_t now;

    dwt_ensure(c);
    now = DWT->CYCCNT;
    if (c->last_cyc != 0u && cyc_elapsed(c->last_cyc) >= c->idle_cyc) {
        (void)evt_push(&c->rx, EVT_BREAK);
    }
    (void)evt_push(&c->rx, (uint16_t)b);
    c->last_cyc = now;
}

uint8_t sniff_uart_cap_assemble(sniff_uart_cap_t *c)
{
    uint16_t e;
    uint8_t nready = 0;
    uint16_t guard = 512;
    uint8_t r;

    dwt_ensure(c);

    while (guard-- && evt_pop(&c->rx, &e)) {
        if (e == EVT_BREAK) {
            flush_asm(c);
            continue;
        }
        if (c->asm_len >= SNIFF_UART_RX_BUF) {
            flush_asm(c);
        }
        c->asm_buf[c->asm_len++] = (uint8_t)(e & 0xFFu);
    }

    if (c->asm_len > 0 && c->last_cyc != 0u &&
        cyc_elapsed(c->last_cyc) >= c->idle_cyc) {
        flush_asm(c);
    }

    r = c->frames.r;
    while (r != c->frames.w) {
        nready++;
        r = (uint8_t)((r + 1u) % SNIFF_UART_FRAME_RING);
    }
    return nready;
}

bool sniff_uart_cap_pop_frame(sniff_uart_cap_t *c, uint8_t *out, uint16_t *len,
                              uint16_t out_max)
{
    uint16_t n;

    if (c->frames.r == c->frames.w) {
        return false;
    }
    n = c->frames.slot[c->frames.r].len;
    if (n > out_max) {
        n = out_max;
    }
    if (out && n) {
        memcpy(out, c->frames.slot[c->frames.r].data, n);
    }
    if (len) {
        *len = n;
    }
    c->frames.r = (uint8_t)((c->frames.r + 1u) % SNIFF_UART_FRAME_RING);
    return true;
}

uint32_t sniff_uart_cap_drop_bytes(const sniff_uart_cap_t *c)
{
    return c->rx.drop_bytes;
}

uint32_t sniff_uart_cap_drop_frames(const sniff_uart_cap_t *c)
{
    return c->frames.drop_frames;
}
