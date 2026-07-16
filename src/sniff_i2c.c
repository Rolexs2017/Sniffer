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

static uint8_t read_sda(void)
{
    return (uint8_t)HAL_GPIO_ReadPin(SNIFF_I2C_SDA_PORT, SNIFF_I2C_SDA_PIN);
}

static void emit_frame(void)
{
    if (s_len == 0 && !(s_flags & FP_I2C_FLAG_ERR)) {
        return;
    }
    /* payload: addr(1) | data... */
    uint8_t out[1 + SNIFF_I2C_MAX_BYTES];
    out[0] = s_addr;
    if (s_len) {
        memcpy(&out[1], s_buf, s_len);
    }
    uint8_t flags = s_flags;
    if (s_read) {
        flags |= FP_I2C_FLAG_READ;
    }
    (void)sniff_queue_push(FP_TYPE_I2C, flags, out, (uint16_t)(1u + s_len));
}

bool sniff_i2c_init(void)
{
    s_st = I2C_IDLE;
    s_len = 0;
    s_bit = 0;
    s_busy = false;
    s_enabled = true;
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
    /* START: SDA ↓ while SCL high */
    if (!sda_now) {
        s_st = I2C_ADDR;
        s_bit = 0;
        s_shift = 0;
        s_len = 0;
        s_flags = 0;
        s_busy = true;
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
    /* START/STOP and bits handled in EXTI */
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
