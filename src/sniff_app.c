/**
 * @file sniff_app.c
 */
#include "sniff_app.h"
#include "sniffer_config.h"
#include "sniff_queue.h"
#include "frame_proto.h"
#include "sniff_can.h"
#include "sniff_usart.h"
#include "sniff_rs485.h"
#include "sniff_spi.h"
#include "sniff_i2c.h"
#include "scan_i2c.h"
#include "scan_modbus.h"
#include "host_link.h"
#include "main.h"
#include <string.h>

extern UART_HandleTypeDef huart1;
extern UART_HandleTypeDef huart2;
extern UART_HandleTypeDef huart6;

static uint8_t s_channels = SNIFF_DEFAULT_CHANNELS;
static uint32_t s_usart_baud = SNIFF_USART_BAUD;
static sniff_uart_format_t s_usart_fmt = SNIFF_UART_8N1;
static uint32_t s_rs485_baud = SNIFF_RS485_BAUD;
static sniff_uart_format_t s_rs485_fmt = SNIFF_UART_8N1;
static uint32_t s_can_bitrate = SNIFF_CAN_BITRATE;
static uint8_t s_rs485_paused;

static uint8_t s_u2;
static uint8_t s_u6;

static void usb_tx_wrap(const uint8_t *data, uint16_t len)
{
    sniff_app_usb_tx(data, len);
}

static void send_status(void)
{
    /* [ch:u8][usart_baud:u32 LE][rs485_baud:u32 LE][can_bitrate:u32 LE] */
    uint8_t st[13];
    st[0] = s_channels;
    memcpy(&st[1], &s_usart_baud, 4);
    memcpy(&st[5], &s_rs485_baud, 4);
    memcpy(&st[9], &s_can_bitrate, 4);
    (void)fp_send(usb_tx_wrap, FP_TYPE_STATUS, 0, st, sizeof(st));
}

static void apply_channels(void)
{
    sniff_can_enable((s_channels & SNIFF_CH_CAN) != 0);
    sniff_usart_enable((s_channels & SNIFF_CH_USART) != 0);
    sniff_spi_enable((s_channels & SNIFF_CH_SPI) != 0);
    sniff_i2c_enable((s_channels & SNIFF_CH_I2C) != 0);
    sniff_rs485_enable((s_channels & SNIFF_CH_RS485) != 0);
}

static void uart_start_it(void)
{
    (void)HAL_UART_Receive_IT(&huart2, &s_u2, 1);
    if (!s_rs485_paused) {
        (void)HAL_UART_Receive_IT(&huart6, &s_u6, 1);
    }
}

static void on_cmd(uint8_t cmd, const uint8_t *payload, uint16_t len)
{
    switch (cmd) {
    case FP_CMD_PING:
        (void)fp_send(usb_tx_wrap, FP_TYPE_STATUS, 0x01, (const uint8_t *)"OK", 2);
        break;
    case FP_CMD_SET_CHANNELS:
        if (len >= 1) {
            s_channels = payload[0];
            apply_channels();
        }
        send_status();
        break;
    case FP_CMD_SET_USART_BAUD:
        if (len >= 4) {
            memcpy(&s_usart_baud, payload, 4);
            sniff_usart_set_config(s_usart_baud, s_usart_fmt);
            (void)sniff_usart_init(s_usart_baud);
            uart_start_it();
        }
        send_status();
        break;
    case FP_CMD_SET_RS485_BAUD:
        if (len >= 4) {
            memcpy(&s_rs485_baud, payload, 4);
            sniff_rs485_set_config(s_rs485_baud, s_rs485_fmt);
            (void)sniff_rs485_init(s_rs485_baud);
            uart_start_it();
        }
        send_status();
        break;
    case FP_CMD_SET_CAN_BITRATE:
        if (len >= 4) {
            memcpy(&s_can_bitrate, payload, 4);
            sniff_can_set_bitrate(s_can_bitrate);
            (void)sniff_can_init(s_can_bitrate);
        }
        send_status();
        break;
    case FP_CMD_GET_STATUS:
        send_status();
        break;
    case FP_CMD_SCAN_I2C: {
        uint8_t start = SCAN_I2C_ADDR_MIN;
        uint8_t end = SCAN_I2C_ADDR_MAX;
        if (len >= 2) {
            start = payload[0];
            end = payload[1];
        }
        (void)fp_send(usb_tx_wrap, FP_TYPE_LOG, 0, (const uint8_t *)"I2C scan...", 11);
        uint8_t found[112];
        uint8_t n = 0;
        if (scan_i2c_run(start, end, found, &n, (uint8_t)sizeof(found))) {
            uint8_t out[113];
            out[0] = n;
            if (n) {
                memcpy(&out[1], found, n);
            }
            (void)fp_send(usb_tx_wrap, FP_TYPE_SCAN_I2C, 0, out, (uint16_t)(1u + n));
        } else {
            (void)fp_send(usb_tx_wrap, FP_TYPE_LOG, 1, (const uint8_t *)"I2C scan fail", 13);
        }
        apply_channels();
        break;
    }
    case FP_CMD_SCAN_MODBUS: {
        uint8_t start = SCAN_MB_ADDR_MIN;
        uint8_t end = 32; /* по умолчанию 1..32, полный 1..247 долго */
        uint16_t tmo = 50;
        if (len >= 2) {
            start = payload[0];
            end = payload[1];
        }
        if (len >= 4) {
            tmo = (uint16_t)(payload[2] | ((uint16_t)payload[3] << 8));
        }
        (void)fp_send(usb_tx_wrap, FP_TYPE_LOG, 0, (const uint8_t *)"Modbus scan...", 14);
        uint8_t found[247];
        uint8_t n = 0;
        if (scan_modbus_run(start, end, tmo, found, &n, (uint8_t)sizeof(found))) {
            uint8_t out[248];
            out[0] = n;
            if (n) {
                memcpy(&out[1], found, n);
            }
            (void)fp_send(usb_tx_wrap, FP_TYPE_SCAN_MODBUS, 0, out, (uint16_t)(1u + n));
            uart_start_it();
        } else {
            (void)fp_send(usb_tx_wrap, FP_TYPE_LOG, 1, (const uint8_t *)"Modbus scan fail", 16);
            uart_start_it();
        }
        break;
    }
    default:
        break;
    }
}

void sniff_app_init(void)
{
    sniff_queue_init();
    fp_parser_init(on_cmd);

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
    if (s_channels & SNIFF_CH_SPI) {
        (void)sniff_spi_init(SNIFF_SPI_MODE);
    }
    if (s_channels & SNIFF_CH_I2C) {
        (void)sniff_i2c_init();
    }
    apply_channels();
    uart_start_it();
    send_status();
}

void sniff_app_poll(void)
{
    if (s_channels & SNIFF_CH_USART) {
        sniff_usart_poll();
    }
    if (!s_rs485_paused && (s_channels & SNIFF_CH_RS485)) {
        sniff_rs485_poll();
    }
    if (s_channels & SNIFF_CH_SPI) {
        sniff_spi_poll();
    }
    if (s_channels & SNIFF_CH_I2C) {
        sniff_i2c_poll();
    }
    if (s_channels & SNIFF_CH_CAN) {
        sniff_can_poll();
    }

    fp_frame_t f;
    while (sniff_queue_pop(&f)) {
        (void)fp_send(usb_tx_wrap, f.type, f.flags, f.payload, f.len);
    }
}

void sniff_app_pause_rs485(void)
{
    s_rs485_paused = 1;
    sniff_rs485_enable(false);
    (void)HAL_UART_AbortReceive_IT(&huart6);
}

void sniff_app_resume_rs485(void)
{
    s_rs485_paused = 0;
    if (s_channels & SNIFF_CH_RS485) {
        sniff_rs485_set_config(s_rs485_baud, s_rs485_fmt);
        (void)sniff_rs485_init(s_rs485_baud);
        sniff_rs485_enable(true);
        (void)HAL_UART_Receive_IT(&huart6, &s_u6, 1);
    }
}

void sniff_app_set_rs485_config(uint32_t baud, uint8_t format)
{
    s_rs485_baud = baud ? baud : SNIFF_RS485_BAUD;
    if (format > (uint8_t)SNIFF_UART_8N2) {
        format = (uint8_t)SNIFF_UART_8N1;
    }
    s_rs485_fmt = (sniff_uart_format_t)format;
    sniff_rs485_set_config(s_rs485_baud, s_rs485_fmt);
    if (!s_rs485_paused) {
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

void sniff_app_on_usb_rx(const uint8_t *data, uint32_t len)
{
    fp_parser_feed(data, len);
}

uint8_t sniff_app_channels(void)
{
    return s_channels;
}

void sniff_app_set_channels(uint8_t channels)
{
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
    if ((s_channels & SNIFF_CH_SPI) != 0) {
        (void)sniff_spi_init(SNIFF_SPI_MODE);
    }
    if ((s_channels & SNIFF_CH_I2C) != 0) {
        (void)sniff_i2c_init();
    }
    apply_channels();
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
    if (huart->Instance == USART1) {
        host_link_on_byte(*host_link_rx_ptr());
        host_link_rx_restart();
    } else if (huart->Instance == USART2) {
        sniff_usart_on_byte(s_u2);
        (void)HAL_UART_Receive_IT(&huart2, &s_u2, 1);
    } else if (huart->Instance == USART6) {
        if (!s_rs485_paused) {
            sniff_rs485_on_byte(s_u6);
            (void)HAL_UART_Receive_IT(&huart6, &s_u6, 1);
        }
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
    } else if (GPIO_Pin == SNIFF_SPI_CS_PIN) {
        bool active = HAL_GPIO_ReadPin(SNIFF_SPI_CS_PORT, SNIFF_SPI_CS_PIN) == GPIO_PIN_RESET;
        sniff_spi_on_cs(active);
    } else if (GPIO_Pin == MCP2515_INT_PIN) {
        sniff_can_on_int();
    }
}
