/**
 * @file sniff_app.c
 */
#include "sniff_app.h"
#include "sniffer_config.h"
#include "sniff_can.h"
#include "sniff_usart.h"
#include "sniff_rs485.h"
#include "sniff_i2c.h"
#include "storage_log_queue.h"
#include "main.h"
#include <string.h>

extern UART_HandleTypeDef huart2;
extern UART_HandleTypeDef huart1;

static uint8_t s_channels = SNIFF_DEFAULT_CHANNELS;
static uint32_t s_usart_baud = SNIFF_USART_BAUD;
static sniff_uart_format_t s_usart_fmt = SNIFF_UART_8N1;
static uint32_t s_rs485_baud = SNIFF_RS485_BAUD;
static sniff_uart_format_t s_rs485_fmt = SNIFF_UART_8N1;
static uint32_t s_can_bitrate = SNIFF_CAN_BITRATE;
static uint8_t s_rs485_paused;
static uint8_t s_rs485_pwr_hold;

static uint8_t s_u2;
static uint8_t s_u1;

static volatile uint8_t s_u2_need_recover;
static volatile uint8_t s_u1_need_recover;
static uint32_t s_u2_next_ms;
static uint32_t s_u1_next_ms;

static void apply_channels(void)
{
    sniff_can_enable((s_channels & SNIFF_CH_CAN) != 0);
    sniff_usart_enable((s_channels & SNIFF_CH_USART) != 0);
    sniff_i2c_enable((s_channels & SNIFF_CH_I2C) != 0);
    sniff_rs485_enable((s_channels & SNIFF_CH_RS485) != 0);
}

static void uart_clear_errors(UART_HandleTypeDef *huart)
{
    __HAL_UART_CLEAR_PEFLAG(huart);
    __HAL_UART_CLEAR_FEFLAG(huart);
    __HAL_UART_CLEAR_NEFLAG(huart);
    __HAL_UART_CLEAR_OREFLAG(huart);
    huart->ErrorCode = HAL_UART_ERROR_NONE;
}

static void uart_start_it(void)
{
    if (s_channels & SNIFF_CH_USART) {
        uart_clear_errors(&huart2);
        (void)HAL_UART_Receive_IT(&huart2, &s_u2, 1);
    }
    if (!s_rs485_paused && (s_channels & SNIFF_CH_RS485) && s_rs485_pwr_hold > 0u) {
        uart_clear_errors(&huart1);
        (void)HAL_UART_Receive_IT(&huart1, &s_u1, 1);
    }
}

static void recover_usart2(void)
{
    uint32_t now = HAL_GetTick();
    if (now < s_u2_next_ms) {
        return;
    }
    s_u2_next_ms = now + SNIFF_UART_RECOVER_DELAY_MS;
    s_u2_need_recover = 0;
    (void)HAL_UART_AbortReceive_IT(&huart2);
    uart_clear_errors(&huart2);
    sniff_usart_set_config(s_usart_baud, s_usart_fmt);
    if (!sniff_usart_init(s_usart_baud)) {
        s_u2_need_recover = 1;
        return;
    }
    sniff_usart_enable((s_channels & SNIFF_CH_USART) != 0);
    if (HAL_UART_Receive_IT(&huart2, &s_u2, 1) != HAL_OK) {
        s_u2_need_recover = 1;
    }
}

static void recover_usart6(void)
{
    uint32_t now = HAL_GetTick();
    if (s_rs485_paused) {
        s_u1_need_recover = 0;
        return;
    }
    if (now < s_u1_next_ms) {
        return;
    }
    s_u1_next_ms = now + SNIFF_UART_RECOVER_DELAY_MS;
    s_u1_need_recover = 0;
    sniff_app_rs485_bus_recover();
    if (HAL_UART_Receive_IT(&huart1, &s_u1, 1) != HAL_OK) {
        s_u1_need_recover = 1;
    }
}

static void uart_health_check(void)
{
    if ((s_channels & SNIFF_CH_USART) != 0) {
        if (s_u2_need_recover || huart2.RxState != HAL_UART_STATE_BUSY_RX) {
            recover_usart2();
        }
    }
    if (!s_rs485_paused && (s_channels & SNIFF_CH_RS485) != 0) {
        if (s_u1_need_recover || huart1.RxState != HAL_UART_STATE_BUSY_RX) {
            recover_usart6();
        }
    }
}

void sniff_app_init(void)
{
    sniff_rs485_set_hw_apply(false);
    if (s_channels & SNIFF_CH_CAN) {
        (void)sniff_can_init(s_can_bitrate);
    }
    if (s_channels & SNIFF_CH_USART) {
        sniff_usart_set_config(s_usart_baud, s_usart_fmt);
        (void)sniff_usart_init(s_usart_baud);
    }
    if (s_channels & SNIFF_CH_RS485) {
        sniff_rs485_set_config(s_rs485_baud, s_rs485_fmt);
        (void)sniff_rs485_init(s_rs485_baud);
    }
    if (s_channels & SNIFF_CH_I2C) {
        (void)sniff_i2c_init();
    }
    apply_channels();
    uart_start_it();
}

void sniff_app_poll(void)
{
    uart_health_check();
    storage_log_q_poll();

    if (s_channels & SNIFF_CH_USART) {
        sniff_usart_poll();
    }
    if (!s_rs485_paused && (s_channels & SNIFF_CH_RS485)) {
        sniff_rs485_poll();
    }
    if (s_channels & SNIFF_CH_I2C) {
        sniff_i2c_poll();
    }
    if (s_channels & SNIFF_CH_CAN) {
        sniff_can_poll();
    }
}

void sniff_app_rs485_pwr_hold(void)
{
    uint8_t was_off = (s_rs485_pwr_hold == 0u);

    if (s_rs485_pwr_hold < 255u) {
        s_rs485_pwr_hold++;
    }
    if (s_rs485_pwr_hold == 1u) {
        SNIFF_RS485_PWR_ON();
        if (was_off) {
            HAL_Delay(50);
            sniff_rs485_set_hw_apply(true);
            sniff_rs485_bus_reset();
        }
    }
}

void sniff_app_rs485_pwr_unhold(void)
{
    if (s_rs485_pwr_hold > 0u) {
        s_rs485_pwr_hold--;
    }
    if (s_rs485_pwr_hold == 0u) {
        sniff_rs485_enable(false);
        (void)HAL_UART_AbortReceive_IT(&huart1);
        sniff_rs485_clear_buffer();
        sniff_rs485_set_hw_apply(false);
        SNIFF_RS485_PWR_OFF();
    }
}

void sniff_app_rs485_pwr_cut(void)
{
    s_rs485_pwr_hold = 0u;
    sniff_rs485_enable(false);
    (void)HAL_UART_AbortReceive_IT(&huart1);
    sniff_rs485_clear_buffer();
    sniff_rs485_set_hw_apply(false);
    SNIFF_RS485_PWR_OFF();
}

void sniff_app_rs485_bus_recover(void)
{
    if (s_rs485_paused || s_rs485_pwr_hold == 0u) {
        return;
    }
    sniff_rs485_set_config(s_rs485_baud, s_rs485_fmt);
    sniff_rs485_bus_reset();
    sniff_rs485_enable((s_channels & SNIFF_CH_RS485) != 0u);
}

void sniff_app_rs485_listen_resume(void)
{
    if (s_rs485_paused || !(s_channels & SNIFF_CH_RS485) || s_rs485_pwr_hold == 0u) {
        return;
    }
    sniff_app_rs485_bus_recover();
    uart_clear_errors(&huart1);
    (void)HAL_UART_Receive_IT(&huart1, &s_u1, 1);
}

void sniff_app_pause_rs485(void)
{
    sniff_app_rs485_pwr_cut();
    s_rs485_paused = 1;
    sniff_rs485_enable(false);
    (void)HAL_UART_AbortReceive_IT(&huart1);
}

void sniff_app_resume_rs485(void)
{
    s_rs485_paused = 0;
    sniff_app_rs485_listen_resume();
}

void sniff_app_set_rs485_config(uint32_t baud, uint8_t format)
{
    s_rs485_baud = baud ? baud : SNIFF_RS485_BAUD;
    if (format > (uint8_t)SNIFF_UART_8N2) {
        format = (uint8_t)SNIFF_UART_8N1;
    }
    s_rs485_fmt = (sniff_uart_format_t)format;
    sniff_rs485_set_config(s_rs485_baud, s_rs485_fmt);
    if (!s_rs485_paused && s_rs485_pwr_hold > 0u) {
        uart_start_it();
    }
}

uint32_t sniff_app_rs485_baud(void)
{
    return s_rs485_baud;
}

uint8_t sniff_app_rs485_format(void)
{
    return (uint8_t)s_rs485_fmt;
}

void sniff_app_set_usart_config(uint32_t baud, uint8_t format)
{
    s_usart_baud = baud ? baud : SNIFF_USART_BAUD;
    if (format > (uint8_t)SNIFF_UART_8N2) {
        format = (uint8_t)SNIFF_UART_8N1;
    }
    s_usart_fmt = (sniff_uart_format_t)format;
    sniff_usart_set_config(s_usart_baud, s_usart_fmt);
    uart_start_it();
}

uint32_t sniff_app_usart_baud(void)
{
    return s_usart_baud;
}

uint8_t sniff_app_usart_format(void)
{
    return (uint8_t)s_usart_fmt;
}

void sniff_app_set_can_bitrate(uint32_t bitrate)
{
    s_can_bitrate = bitrate ? bitrate : SNIFF_CAN_BITRATE;
    sniff_can_set_bitrate(s_can_bitrate);
    if ((s_channels & SNIFF_CH_CAN) != 0) {
        (void)sniff_can_init(s_can_bitrate);
    }
}

uint32_t sniff_app_can_bitrate(void)
{
    return s_can_bitrate;
}

uint8_t sniff_app_channels(void)
{
    return s_channels;
}

void sniff_app_set_channels(uint8_t channels)
{
    uint8_t prev = s_channels;
    s_channels = channels;
    if ((s_channels & SNIFF_CH_CAN) != 0) {
        (void)sniff_can_init(s_can_bitrate);
    }
    if ((s_channels & SNIFF_CH_USART) != 0) {
        sniff_usart_set_config(s_usart_baud, s_usart_fmt);
        (void)sniff_usart_init(s_usart_baud);
    }
    if ((s_channels & SNIFF_CH_RS485) != 0) {
        sniff_rs485_set_config(s_rs485_baud, s_rs485_fmt);
        (void)sniff_rs485_init(s_rs485_baud);
    }
    if ((s_channels & SNIFF_CH_I2C) != 0) {
        (void)sniff_i2c_init();
    }
    apply_channels();

    /* Выключенные UART — остановить IT, чтобы не крутились в фоне */
    if ((prev & SNIFF_CH_USART) && !(s_channels & SNIFF_CH_USART)) {
        (void)HAL_UART_AbortReceive_IT(&huart2);
    }
    if ((prev & SNIFF_CH_RS485) && !(s_channels & SNIFF_CH_RS485) && !s_rs485_paused) {
        (void)HAL_UART_AbortReceive_IT(&huart1);
    }
    if (!s_rs485_paused) {
        uart_start_it();
    }
}

void sniff_app_uart_restart(void)
{
    uart_start_it();
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        sniff_usart_on_byte(s_u2);
        if (HAL_UART_Receive_IT(&huart2, &s_u2, 1) != HAL_OK) {
            s_u2_need_recover = 1;
        }
    } else if (huart->Instance == USART1) {
        if (!s_rs485_paused) {
            sniff_rs485_on_byte(s_u1);
            if (HAL_UART_Receive_IT(&huart1, &s_u1, 1) != HAL_OK) {
                s_u1_need_recover = 1;
            }
        }
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART2) {
        s_u2_need_recover = 1;
    } else if (huart->Instance == USART1) {
        s_u1_need_recover = 1;
    }
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == SNIFF_I2C_SCL_PIN) {
        sniff_i2c_on_scl_rise();
    } else if (GPIO_Pin == SNIFF_I2C_SDA_PIN) {
        bool sda = HAL_GPIO_ReadPin(SNIFF_I2C_SDA_PORT, SNIFF_I2C_SDA_PIN) == GPIO_PIN_SET;
        bool scl = HAL_GPIO_ReadPin(SNIFF_I2C_SCL_PORT, SNIFF_I2C_SCL_PIN) == GPIO_PIN_SET;
        sniff_i2c_on_sda_edge(sda, scl);
    } else if (GPIO_Pin == MCP2515_INT_PIN) {
        sniff_can_on_int();
    }
}
