/**
 * @file sniff_i2c.c
 * @brief Software I2C sniffer via EXTI on SCL/SDA.
 *
 * Подключи в stm32f4xx_it.c / EXTI callback:
 *   - SCL rising  → sniff_i2c_on_scl_rise()
 *   - SDA change  → sniff_i2c_on_sda_edge(sda, scl)
 */
#include "sniff_i2c.h"
#include "sniff_queue.h"
#include "frame_proto.h"
#include "sniffer_config.h"
#include "main.h"
#include <string.h>

typedef enum {
    I2C_IDLE = 0,
    I2C_ADDR,
    I2C_ACK_ADDR,
    I2C_DATA,
    I2C_ACK_DATA
} i2c_st_t;

static bool     s_enabled = true;
static i2c_st_t s_st;
static uint8_t  s_shift;
static uint8_t  s_bit;
static uint8_t  s_addr;
static bool     s_read;
static uint8_t  s_buf[SNIFF_I2C_MAX_BYTES];
static uint16_t s_len;
static uint8_t  s_flags;
static bool     s_busy;
static sniff_i2c_frame_fn s_frame_hook;
static volatile uint32_t s_last_edge_ms;

static uint32_t s_start_cyc;
static uint16_t s_scl_edges;
static uint8_t  s_dwt_ok;

#define I2C_RING_N  8u
typedef struct {
    uint8_t  addr;
    uint8_t  flags;
    uint8_t  len;
    uint16_t scl_khz;
    uint8_t  data[SNIFF_I2C_MAX_BYTES];
} i2c_ring_t;
static i2c_ring_t s_ring[I2C_RING_N];
static volatile uint8_t s_ring_w;
static volatile uint8_t s_ring_r;
static volatile uint32_t s_ring_dropped;
static volatile uint32_t s_overload;
static uint16_t s_last_scl_khz;

static void dwt_init_once(void)
{
    if (s_dwt_ok) {
        return;
    }
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0;
    DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    s_dwt_ok = 1;
}

static uint8_t read_sda(void)
{
    return (uint8_t)HAL_GPIO_ReadPin(SNIFF_I2C_SDA_PORT, SNIFF_I2C_SDA_PIN);
}

static uint16_t calc_scl_khz(void)
{
    if (!s_dwt_ok || s_scl_edges < 8u) {
        return 0;
    }
    uint32_t dt = DWT->CYCCNT - s_start_cyc;
    if (dt < 100u) {
        return 0;
    }
    /* edges ≈ SCL cycles; f = edges * SystemCoreClock / dt */
    uint32_t hz = (uint32_t)(((uint64_t)s_scl_edges * (uint64_t)SystemCoreClock) / (uint64_t)dt);
    uint32_t khz = hz / 1000u;
    if (khz > 1000u) {
        khz = 1000u;
    }
    return (uint16_t)khz;
}

static void ring_push(uint8_t addr, uint8_t flags, const uint8_t *data, uint8_t len,
                      uint16_t scl_khz)
{
    uint8_t next = (uint8_t)((s_ring_w + 1u) % I2C_RING_N);
    if (next == s_ring_r) {
        s_ring_dropped++;
        s_overload++;
        return; /* drop */
    }
    i2c_ring_t *f = &s_ring[s_ring_w];
    f->addr = addr;
    f->flags = flags;
    f->len = len;
    f->scl_khz = scl_khz;
    if (len) {
        memcpy(f->data, data, len);
    }
    s_ring_w = next; /* publish after payload copy */
}

static void emit_frame(void)
{
    uint8_t flags = s_flags;
    flags |= SNIFF_I2C_EV_START | SNIFF_I2C_EV_STOP;
    if (s_read) {
        flags |= FP_I2C_FLAG_READ;
    }
    if (!(flags & FP_I2C_FLAG_NACK)) {
        flags |= SNIFF_I2C_EV_ADDR_ACK;
    }

    uint16_t khz = calc_scl_khz();
    s_last_scl_khz = khz;
    if (khz > 150u) {
        s_overload++; /* выше софт-декода ~100–150 kHz */
    }

    if (s_len > 0 || (flags & FP_I2C_FLAG_NACK)) {
        uint8_t out[1 + SNIFF_I2C_MAX_BYTES];
        out[0] = s_addr;
        if (s_len) {
            memcpy(&out[1], s_buf, s_len);
        }
        (void)sniff_queue_push(FP_TYPE_I2C, flags, out, (uint16_t)(1u + s_len));
        ring_push(s_addr, flags, s_buf, (uint8_t)s_len, khz);
    }
}

void sniff_i2c_set_frame_hook(sniff_i2c_frame_fn fn)
{
    s_frame_hook = fn;
}

bool sniff_i2c_init(void)
{
    dwt_init_once();
    s_st = I2C_IDLE;
    s_len = 0;
    s_bit = 0;
    s_busy = false;
    s_enabled = true;
    s_scl_edges = 0;
    s_ring_w = s_ring_r = 0;
    s_ring_dropped = 0;
    s_overload = 0;
    s_last_scl_khz = 0;
    return true;
}

void sniff_i2c_enable(bool on)
{
    s_enabled = on;
}

void sniff_i2c_on_sda_edge(bool sda_now, bool scl_high)
{
    if (!s_enabled || !scl_high) {
        return;
    }
    s_last_edge_ms = HAL_GetTick();
    /* START: SDA ↓ while SCL high */
    if (!sda_now) {
        dwt_init_once();
        s_st = I2C_ADDR;
        s_bit = 0;
        s_shift = 0;
        s_len = 0;
        s_flags = 0;
        s_busy = true;
        s_scl_edges = 0;
        s_start_cyc = DWT->CYCCNT;
        return;
    }
    /* STOP: SDA ↑ while SCL high */
    if (sda_now && s_busy) {
        emit_frame();
        s_st = I2C_IDLE;
        s_busy = false;
    }
}

void sniff_i2c_on_scl_rise(void)
{
    if (!s_enabled || !s_busy) {
        return;
    }
    s_last_edge_ms = HAL_GetTick();
    if (s_scl_edges < 0xFFFEu) {
        s_scl_edges++;
    }
    uint8_t sda = read_sda();

    switch (s_st) {
    case I2C_ADDR:
        s_shift = (uint8_t)((s_shift << 1) | (sda & 1u));
        s_bit++;
        if (s_bit >= 8) {
            s_addr = (uint8_t)(s_shift >> 1);
            s_read = (s_shift & 1u) != 0;
            s_st = I2C_ACK_ADDR;
            s_bit = 0;
        }
        break;

    case I2C_ACK_ADDR:
        if (sda) {
            s_flags |= FP_I2C_FLAG_NACK;
        }
        s_st = I2C_DATA;
        s_shift = 0;
        s_bit = 0;
        break;

    case I2C_DATA:
        s_shift = (uint8_t)((s_shift << 1) | (sda & 1u));
        s_bit++;
        if (s_bit >= 8) {
            if (s_len < SNIFF_I2C_MAX_BYTES) {
                s_buf[s_len++] = s_shift;
            }
            s_st = I2C_ACK_DATA;
            s_bit = 0;
        }
        break;

    case I2C_ACK_DATA:
        if (sda) {
            s_flags |= FP_I2C_FLAG_NACK;
        }
        s_st = I2C_DATA;
        s_shift = 0;
        s_bit = 0;
        break;

    default:
        break;
    }
}

void sniff_i2c_poll(void)
{
    /* Обрыв транзакции без STOP — сброс парсера */
    if (s_busy) {
        uint32_t now = HAL_GetTick();
        if ((now - s_last_edge_ms) > SNIFF_I2C_BUSY_TIMEOUT_MS) {
            s_st = I2C_IDLE;
            s_busy = false;
            s_len = 0;
            s_bit = 0;
        }
    }

    for (;;) {
        i2c_ring_t f;
        uint32_t primask = __get_PRIMASK();
        __disable_irq();
        if (s_ring_r == s_ring_w) {
            __set_PRIMASK(primask);
            break;
        }
        f = s_ring[s_ring_r];
        s_ring_r = (uint8_t)((s_ring_r + 1u) % I2C_RING_N);
        __set_PRIMASK(primask);
        if (s_frame_hook) {
            bool is_read = (f.flags & FP_I2C_FLAG_READ) != 0;
            s_frame_hook(f.addr, is_read, f.data, f.len, f.flags, f.scl_khz);
        }
    }
}

void sniff_i2c_pins_to_idle(void)
{
    HAL_NVIC_DisableIRQ(EXTI9_5_IRQn);
    HAL_GPIO_DeInit(SNIFF_I2C_SCL_PORT, SNIFF_I2C_SCL_PIN);
    HAL_GPIO_DeInit(SNIFF_I2C_SDA_PORT, SNIFF_I2C_SDA_PIN);
    s_st = I2C_IDLE;
    s_busy = false;
}

void sniff_i2c_pins_to_exti(void)
{
    GPIO_InitTypeDef gpio = {0};
    __HAL_RCC_GPIOB_CLK_ENABLE();

    gpio.Pin = SNIFF_I2C_SCL_PIN;
    gpio.Mode = GPIO_MODE_IT_RISING;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(SNIFF_I2C_SCL_PORT, &gpio);

    gpio.Pin = SNIFF_I2C_SDA_PIN;
    gpio.Mode = GPIO_MODE_IT_RISING_FALLING;
    gpio.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(SNIFF_I2C_SDA_PORT, &gpio);

    HAL_NVIC_SetPriority(EXTI9_5_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(EXTI9_5_IRQn);
    s_st = I2C_IDLE;
    s_busy = false;
}

uint32_t sniff_i2c_ring_dropped(void)
{
    return s_ring_dropped;
}

uint32_t sniff_i2c_overload_count(void)
{
    return s_overload;
}

uint16_t sniff_i2c_last_scl_khz(void)
{
    return s_last_scl_khz;
}
