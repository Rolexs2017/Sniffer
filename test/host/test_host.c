/**
 * Host-side unit tests (no MCU / HAL).
 * Build: bash scripts/run_host_tests.sh
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>

static int fails;

static void expect(int cond, const char *msg)
{
    if (!cond) {
        fprintf(stderr, "FAIL: %s\n", msg);
        fails++;
    }
}

uint32_t HAL_GetTick(void)
{
    return 0;
}

#include "../../src/mb_rtu.c"
#include "../../src/mb_decode.c"

#define QN 8
static uint8_t q[QN];
static volatile uint8_t qh, qt;

static bool q_push(uint8_t v)
{
    uint8_t next = (uint8_t)((qh + 1u) % QN);
    if (next == qt) {
        return false;
    }
    q[qh] = v;
    qh = next;
    return true;
}

static bool q_pop(uint8_t *out)
{
    if (qt == qh) {
        return false;
    }
    *out = q[qt];
    qt = (uint8_t)((qt + 1u) % QN);
    return true;
}

static void test_mb_crc(void)
{
    const uint8_t req[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01, 0x84, 0x0A};
    uint16_t crc = mb_rtu_crc16(req, 6);
    expect(crc == 0x0A84, "CRC of FC03 read one reg");
    mb_frame_info_t info;
    expect(mb_rtu_classify(req, 8, &info), "classify ok");
    expect(info.crc_ok, "crc_ok");
    expect(info.dir == MB_DIR_REQ, "dir REQ");
    expect(info.addr == 1 && info.fc == 3, "addr/fc");
}

static void test_ring(void)
{
    uint8_t v;
    qh = qt = 0;
    expect(q_pop(&v) == false, "empty pop");
    for (uint8_t i = 0; i < QN - 1; i++) {
        expect(q_push(i), "fill");
    }
    expect(q_push(0xFF) == false, "full push");
    for (uint8_t i = 0; i < QN - 1; i++) {
        expect(q_pop(&v) && v == i, "ordered pop");
    }
    expect(q_pop(&v) == false, "empty again");
    for (int n = 0; n < 20; n++) {
        expect(q_push((uint8_t)n), "wrap push");
        expect(q_pop(&v) && v == (uint8_t)n, "wrap pop");
    }
}

static void test_msc_bounds_math(void)
{
    const uint32_t max = 100;
    const uint32_t lba = 99;
    const uint32_t offset = 400;
    const uint32_t len = 200;
    uint32_t avail = (max - lba) * 512u;
    expect(offset < avail, "offset in range");
    expect(len <= (avail - offset), "len fits remaining");
    expect(!(400u >= avail || 113u > (avail - 400u)), "reject oversize");
}

static void test_mb_decode(void)
{
    const uint8_t req[] = {0x01, 0x03, 0x00, 0x00, 0x00, 0x01, 0x84, 0x0A};
    mb_frame_info_t info;
    char brief[64];
    expect(mb_rtu_classify(req, 8, &info), "classify for decode");
    mb_decode_brief(req, 8, &info, brief, sizeof(brief));
    expect(strstr(brief, "RD_Hld") != NULL, "decode has RD_Hld");
    expect(strstr(brief, "qty=") != NULL, "decode has qty");
}

int main(void)
{
    test_mb_crc();
    test_mb_decode();
    test_ring();
    test_msc_bounds_math();
    if (fails) {
        fprintf(stderr, "%d test(s) failed\n", fails);
        return 1;
    }
    puts("host tests OK");
    return 0;
}
