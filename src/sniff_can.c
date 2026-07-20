/**
 * @file sniff_can.c
 * @brief CAN через MCP2515: listen-only (сниффер) или normal + TX (сканер).
 */
#include "sniff_can.h"
#include "sniffer_config.h"
#include "spi1_bus.h"
#include "main.h"
#include <string.h>

extern SPI_HandleTypeDef hspi1;

static void sniff_can_on_rx(uint32_t id, bool ext, bool rtr, uint8_t dlc, const uint8_t *data);

/* MCP2515 instructions / regs */
#define MCP_RESET       0xC0
#define MCP_READ        0x03
#define MCP_WRITE       0x02
#define MCP_READ_STATUS 0xA0
#define MCP_BITMOD      0x05
#define MCP_RTS_TX0     0x81
#define MCP_LOAD_TX0    0x40 /* TXB0 SIDH */

#define MCP_CANSTAT     0x0E
#define MCP_CANCTRL     0x0F
#define MCP_CNF1        0x2A
#define MCP_CNF2        0x29
#define MCP_CNF3        0x28
#define MCP_CANINTE     0x2B
#define MCP_CANINTF     0x2C
#define MCP_EFLG        0x2D
#define MCP_TXB0CTRL    0x30
#define MCP_TXB0SIDH    0x31
#define MCP_RXB0CTRL    0x60
#define MCP_RXB0SIDH    0x61

#define MCP_REQOP_MASK  0xE0
#define MCP_REQOP_NORMAL 0x00
#define MCP_REQOP_CONFIG 0x80
#define MCP_REQOP_LISTEN 0x60
#define MCP_RX0IF       0x01
#define MCP_RX1IF       0x02
#define MCP_TX0IF       0x04
#define MCP_EFLG_RX0OVR 0x40
#define MCP_EFLG_RX1OVR 0x80
#define MCP_TXREQ       0x08

static bool s_enabled = true;
static bool s_present;
static uint32_t s_bitrate = SNIFF_CAN_BITRATE;
static sniff_can_frame_fn s_frame_hook;
static volatile uint8_t s_int_pending;
static uint32_t s_next_recover_ms;
static uint8_t s_fail_streak;
static sniff_can_opmode_t s_opmode = SNIFF_CAN_MODE_LISTEN;

#define CAN_RING_N  SNIFF_CAN_RING_N
typedef struct {
    uint32_t id;
    uint8_t  dlc;
    uint8_t  flags; /* bit0=ext bit1=rtr */
    uint8_t  data[8];
} can_ring_t;
static can_ring_t s_ring[CAN_RING_N];
static volatile uint8_t s_ring_w;
static volatile uint8_t s_ring_r;
static volatile uint32_t s_ring_dropped;
static volatile uint32_t s_hw_overflow;
static uint32_t s_bits_acc;
static uint32_t s_load_t0;
static uint8_t  s_bus_load_pct;

static void cs_low(void)
{
    HAL_GPIO_WritePin(W25Q_CS_PORT, W25Q_CS_PIN, GPIO_PIN_SET);
    spi1_claim_mcp();
    HAL_GPIO_WritePin(MCP2515_CS_PORT, MCP2515_CS_PIN, GPIO_PIN_RESET);
}

static void cs_high(void)
{
    HAL_GPIO_WritePin(MCP2515_CS_PORT, MCP2515_CS_PIN, GPIO_PIN_SET);
}

static uint8_t spi_txrx(uint8_t v)
{
    uint8_t r = 0;
    (void)HAL_SPI_TransmitReceive(&hspi1, &v, &r, 1, 50);
    return r;
}

static bool spi_tx(const uint8_t *p, uint16_t n)
{
    return HAL_SPI_Transmit(&hspi1, (uint8_t *)p, n, 50) == HAL_OK;
}

static bool spi_rx(uint8_t *p, uint16_t n)
{
    return HAL_SPI_Receive(&hspi1, p, n, 50) == HAL_OK;
}

static void mcp_write(uint8_t reg, uint8_t val)
{
    cs_low();
    (void)spi_txrx(MCP_WRITE);
    (void)spi_txrx(reg);
    (void)spi_txrx(val);
    cs_high();
}

static uint8_t mcp_read(uint8_t reg)
{
    cs_low();
    (void)spi_txrx(MCP_READ);
    (void)spi_txrx(reg);
    uint8_t v = spi_txrx(0xFF);
    cs_high();
    return v;
}

static void mcp_bitmod(uint8_t reg, uint8_t mask, uint8_t data)
{
    cs_low();
    (void)spi_txrx(MCP_BITMOD);
    (void)spi_txrx(reg);
    (void)spi_txrx(mask);
    (void)spi_txrx(data);
    cs_high();
}

static void mcp_reset(void)
{
    cs_low();
    (void)spi_txrx(MCP_RESET);
    cs_high();
    HAL_Delay(10);
}

static uint8_t mcp_reqop_for(sniff_can_opmode_t mode)
{
    return (mode == SNIFF_CAN_MODE_NORMAL) ? MCP_REQOP_NORMAL : MCP_REQOP_LISTEN;
}

/**
 * CNF для 8 MHz OSC (типичный модуль). Для 16 MHz — удвой BRP.
 * Sample point ~75%.
 */
static bool mcp_set_bitrate(uint32_t bitrate)
{
    uint8_t cnf1, cnf2, cnf3;
    uint32_t osc = MCP2515_OSC_HZ;
    uint8_t brp_scale = (osc >= 16000000u) ? 2u : 1u;

    /* Values for 8 MHz; scale BRP for 16 MHz */
    switch (bitrate) {
    case 1000000:
        cnf1 = 0x00; cnf2 = 0x91; cnf3 = 0x01; break; /* BRP=0 */
    case 500000:
        cnf1 = 0x00; cnf2 = 0xB1; cnf3 = 0x05; break;
    case 250000:
        cnf1 = 0x01; cnf2 = 0xB1; cnf3 = 0x05; break;
    case 125000:
        cnf1 = 0x03; cnf2 = 0xB1; cnf3 = 0x05; break;
    case 100000:
        cnf1 = 0x04; cnf2 = 0xB1; cnf3 = 0x05; break;
    default:
        cnf1 = 0x00; cnf2 = 0xB1; cnf3 = 0x05; bitrate = 500000; break;
    }

    if (brp_scale > 1) {
        uint8_t brp = (uint8_t)((cnf1 & 0x3Fu) * brp_scale + (brp_scale - 1u));
        cnf1 = (uint8_t)((cnf1 & 0xC0u) | (brp & 0x3Fu));
    }

    mcp_bitmod(MCP_CANCTRL, MCP_REQOP_MASK, MCP_REQOP_CONFIG);
    HAL_Delay(1);
    mcp_write(MCP_CNF1, cnf1);
    mcp_write(MCP_CNF2, cnf2);
    mcp_write(MCP_CNF3, cnf3);
    s_bitrate = bitrate;
    return true;
}

static void mcp_read_rx_frame(uint8_t base)
{
    uint8_t buf[13];
    uint8_t hdr[2] = { MCP_READ, base }; /* SIDH */
    cs_low();
    if (!spi_tx(hdr, 2) || !spi_rx(buf, 13)) {
        cs_high();
        return;
    }
    cs_high();

    bool ext = (buf[1] & 0x08u) != 0;
    bool rtr;
    uint32_t id;
    uint8_t dlc;

    if (ext) {
        id = ((uint32_t)buf[0] << 21) |
             (((uint32_t)buf[1] & 0xE0u) << 13) |
             (((uint32_t)buf[1] & 0x03u) << 16) |
             ((uint32_t)buf[2] << 8) |
             (uint32_t)buf[3];
        rtr = (buf[4] & 0x40u) != 0;
        dlc = buf[4] & 0x0Fu;
        sniff_can_on_rx(id, true, rtr, dlc, &buf[5]);
    } else {
        id = ((uint32_t)buf[0] << 3) | ((uint32_t)buf[1] >> 5);
        rtr = (buf[1] & 0x10u) != 0;
        dlc = buf[4] & 0x0Fu;
        sniff_can_on_rx(id, false, rtr, dlc, &buf[5]);
    }
}

bool sniff_can_init(uint32_t bitrate)
{
    HAL_GPIO_WritePin(W25Q_CS_PORT, W25Q_CS_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(MCP2515_CS_PORT, MCP2515_CS_PIN, GPIO_PIN_SET);
    /* После W25Q SPI мог остаться в ERROR/BUSY — иначе «нет MCP2515». */
    if (hspi1.State != HAL_SPI_STATE_READY) {
        (void)HAL_SPI_Abort(&hspi1);
    }
    spi1_claim_mcp();
    mcp_reset();

    /* After reset should be in config mode */
    uint8_t stat = mcp_read(MCP_CANSTAT);
    if ((stat & MCP_REQOP_MASK) != MCP_REQOP_CONFIG) {
        /* retry once */
        if (hspi1.State != HAL_SPI_STATE_READY) {
            (void)HAL_SPI_Abort(&hspi1);
        }
        mcp_reset();
        stat = mcp_read(MCP_CANSTAT);
        if ((stat & MCP_REQOP_MASK) != MCP_REQOP_CONFIG) {
            s_present = false;
            s_enabled = false;
            return false;
        }
    }
    s_present = true;
    s_fail_streak = 0;
    s_ring_w = s_ring_r = 0;
    s_ring_dropped = 0;
    s_hw_overflow = 0;
    s_bits_acc = 0;
    s_load_t0 = HAL_GetTick();
    s_bus_load_pct = 0;

    mcp_set_bitrate(bitrate);

    /* Accept all, rollover RXB0→RXB1 */
    mcp_write(MCP_RXB0CTRL, 0x64);
    mcp_write(0x70, 0x60); /* RXB1CTRL */

    /* RX interrupts */
    mcp_write(MCP_CANINTE, MCP_RX0IF | MCP_RX1IF);
    mcp_write(MCP_CANINTF, 0x00);

    /* Сохраняем желаемый режим (init может быть recover) */
    mcp_bitmod(MCP_CANCTRL, MCP_REQOP_MASK, mcp_reqop_for(s_opmode));
    HAL_Delay(1);

    s_enabled = true;
    return true;
}

bool sniff_can_set_opmode(sniff_can_opmode_t mode)
{
    if (!s_present) {
        return false;
    }
    s_opmode = mode;
    mcp_bitmod(MCP_CANCTRL, MCP_REQOP_MASK, mcp_reqop_for(mode));
    HAL_Delay(2);
    {
        uint8_t m = (uint8_t)(mcp_read(MCP_CANSTAT) & MCP_REQOP_MASK);
        if (m == mcp_reqop_for(mode)) {
            return true;
        }
        /* Повтор: после W25Q/SPI иногда первая запись «глохнет» */
        mcp_bitmod(MCP_CANCTRL, MCP_REQOP_MASK, mcp_reqop_for(mode));
        HAL_Delay(2);
        m = (uint8_t)(mcp_read(MCP_CANSTAT) & MCP_REQOP_MASK);
        return m == mcp_reqop_for(mode);
    }
}

sniff_can_opmode_t sniff_can_get_opmode(void)
{
    return s_opmode;
}

bool sniff_can_send(uint32_t id, bool ext, uint8_t dlc, const uint8_t *data)
{
    uint8_t buf[14];
    uint8_t n;
    uint32_t t0;

    if (!s_present || !s_enabled || s_opmode != SNIFF_CAN_MODE_NORMAL) {
        return false;
    }
    if (dlc > 8u) {
        dlc = 8u;
    }
    /* Ждём свободный TXB0 */
    t0 = HAL_GetTick();
    while (mcp_read(MCP_TXB0CTRL) & MCP_TXREQ) {
        if ((HAL_GetTick() - t0) > 20u) {
            return false;
        }
    }

    memset(buf, 0, sizeof(buf));
    if (ext) {
        buf[0] = (uint8_t)(id >> 21);
        buf[1] = (uint8_t)(((id >> 13) & 0xE0u) | 0x08u | ((id >> 16) & 0x03u));
        buf[2] = (uint8_t)(id >> 8);
        buf[3] = (uint8_t)id;
        buf[4] = dlc & 0x0Fu;
    } else {
        buf[0] = (uint8_t)(id >> 3);
        buf[1] = (uint8_t)((id & 0x07u) << 5);
        buf[2] = 0;
        buf[3] = 0;
        buf[4] = dlc & 0x0Fu;
    }
    n = dlc;
    if (n && data) {
        memcpy(&buf[5], data, n);
    }

    cs_low();
    (void)spi_txrx(MCP_LOAD_TX0);
    (void)spi_tx(buf, (uint16_t)(5u + n));
    cs_high();

    cs_low();
    (void)spi_txrx(MCP_RTS_TX0);
    cs_high();
    return true;
}

void sniff_can_set_bitrate(uint32_t bitrate)
{
    if (!s_present) {
        s_bitrate = bitrate;
        return;
    }
    mcp_set_bitrate(bitrate);
    mcp_bitmod(MCP_CANCTRL, MCP_REQOP_MASK, mcp_reqop_for(s_opmode));
}

void sniff_can_set_frame_hook(sniff_can_frame_fn fn)
{
    s_frame_hook = fn;
}

void sniff_can_enable(bool on)
{
    s_enabled = on && s_present;
}

static void ring_push(uint32_t id, bool ext, bool rtr, uint8_t dlc, const uint8_t *data)
{
    uint8_t next = (uint8_t)((s_ring_w + 1u) % CAN_RING_N);
    if (next == s_ring_r) {
        s_ring_dropped++;
        return;
    }
    can_ring_t *f = &s_ring[s_ring_w];
    f->id = id;
    f->dlc = dlc > 8 ? 8 : dlc;
    f->flags = 0;
    if (ext) {
        f->flags |= 1u;
    }
    if (rtr) {
        f->flags |= 2u;
    }
    if (f->dlc && data) {
        memcpy(f->data, data, f->dlc);
    }
    s_ring_w = next; /* publish after payload copy */
}

static void drain_hooks(void)
{
    while (s_ring_r != s_ring_w) {
        can_ring_t f = s_ring[s_ring_r];
        s_ring_r = (uint8_t)((s_ring_r + 1u) % CAN_RING_N);
        if (s_frame_hook) {
            s_frame_hook(f.id, (f.flags & 1u) != 0, (f.flags & 2u) != 0,
                         f.dlc, f.data);
        }
    }
}

static void sniff_can_on_rx(uint32_t id, bool ext, bool rtr, uint8_t dlc, const uint8_t *data)
{
    if (!s_enabled) {
        return;
    }
    uint8_t n = dlc > 8 ? 8 : dlc;
    /* грубая оценка бит кадра (std/ext) для bus load */
    {
        uint32_t bits = ext ? 67u : 47u;
        bits += (uint32_t)n * 8u;
        s_bits_acc += bits;
    }
    if (s_frame_hook) {
        ring_push(id, ext, rtr, n, data);
    }
}

static void poll_hw(void)
{
    if (!s_enabled || !s_present) {
        return;
    }
    uint8_t flags = mcp_read(MCP_CANINTF);
    if (flags & MCP_RX0IF) {
        mcp_read_rx_frame(MCP_RXB0SIDH);
        mcp_bitmod(MCP_CANINTF, MCP_RX0IF, 0);
    }
    if (flags & MCP_RX1IF) {
        mcp_read_rx_frame(0x71); /* RXB1SIDH */
        mcp_bitmod(MCP_CANINTF, MCP_RX1IF, 0);
    }
}

void sniff_can_poll(void)
{
    uint32_t now = HAL_GetTick();

    if (s_int_pending) {
        s_int_pending = 0;
    }
    poll_hw();
    drain_hooks();

    /* Здоровье MCP: режим / overflow / «мертвый» SPI */
    if (!s_enabled && s_present) {
        return;
    }

    if (!s_present) {
        if (now >= s_next_recover_ms) {
            uint32_t backoff = SNIFF_CAN_RECOVER_INITIAL_MS <<
                               (s_fail_streak > 4u ? 4u : s_fail_streak);
            if (backoff > SNIFF_CAN_RECOVER_MAX_MS) {
                backoff = SNIFF_CAN_RECOVER_MAX_MS;
            }
            s_next_recover_ms = now + backoff;
            if (sniff_can_init(s_bitrate)) {
                s_fail_streak = 0;
            } else if (s_fail_streak < 8u) {
                s_fail_streak++;
            }
        }
        return;
    }

    uint8_t eflg = mcp_read(MCP_EFLG);
    uint8_t stat = mcp_read(MCP_CANSTAT);
    uint8_t mode = (uint8_t)(stat & MCP_REQOP_MASK);

    if (eflg == 0xFFu && stat == 0xFFu) {
        s_present = false;
        s_enabled = false;
        s_next_recover_ms = now + SNIFF_CAN_RECOVER_INITIAL_MS;
        return;
    }

    if (eflg & (MCP_EFLG_RX0OVR | MCP_EFLG_RX1OVR)) {
        s_hw_overflow++;
        mcp_bitmod(MCP_EFLG, (uint8_t)(MCP_EFLG_RX0OVR | MCP_EFLG_RX1OVR), 0);
        mcp_write(MCP_CANINTF, 0x00);
    }

    if ((now - s_load_t0) >= 1000u) {
        uint32_t bits = s_bits_acc;
        s_bits_acc = 0;
        s_load_t0 = now;
        if (s_bitrate > 0) {
            uint32_t pct = (bits * 100u) / s_bitrate;
            if (pct > 100u) {
                pct = 100u;
            }
            s_bus_load_pct = (uint8_t)pct;
        }
    }

    /* Ушли из желаемого режима — вернуть без полного reset (TX-сканер) */
    if (mode != mcp_reqop_for(s_opmode) && now >= s_next_recover_ms) {
        s_next_recover_ms = now + SNIFF_CAN_MODE_RETRY_MS;
        mcp_bitmod(MCP_CANCTRL, MCP_REQOP_MASK, mcp_reqop_for(s_opmode));
        {
            uint8_t m2 = (uint8_t)(mcp_read(MCP_CANSTAT) & MCP_REQOP_MASK);
            if (m2 != mcp_reqop_for(s_opmode)) {
                if (!sniff_can_init(s_bitrate)) {
                    if (s_fail_streak < 8u) {
                        s_fail_streak++;
                    }
                } else {
                    (void)sniff_can_set_opmode(s_opmode);
                    s_fail_streak = 0;
                }
            } else {
                s_fail_streak = 0;
            }
        }
    }
}

/* EXTI: только флаг — SPI в poll (без гонки с W25Q) */
void sniff_can_on_int(void)
{
    s_int_pending = 1;
}

uint32_t sniff_can_ring_dropped(void)
{
    return s_ring_dropped;
}

uint32_t sniff_can_hw_overflow(void)
{
    return s_hw_overflow;
}

uint8_t sniff_can_bus_load_pct(void)
{
    return s_bus_load_pct;
}
