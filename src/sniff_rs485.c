/**
 * @file sniff_rs485.c
 * @brief RS485 via USART1: IRQ → event-ring, poll → кадры → hook.
 */
#include "sniff_rs485.h"
#include "sniff_uart_cap.h"
#include "sniffer_config.h"
#include "watchdog.h"
#include "main.h"

extern UART_HandleTypeDef huart1;

static bool s_enabled = true;
static uint32_t s_baud = SNIFF_RS485_BAUD;
static sniff_uart_format_t s_fmt = SNIFF_UART_8N1;
static sniff_rs485_frame_fn s_frame_hook;
static uint8_t s_hw_apply = 1;
static sniff_uart_cap_t s_cap;

static void de_listen(void)
{
    HAL_GPIO_WritePin(SNIFF_RS485_DE_PORT, SNIFF_RS485_DE_PIN, GPIO_PIN_RESET);
}

static void update_idle(void)
{
    sniff_uart_cap_set_idle_cyc(&s_cap, sniff_uart_idle_cycles(s_baud, s_fmt));
}

void sniff_rs485_set_hw_apply(bool on)
{
    s_hw_apply = on ? 1u : 0u;
}

void sniff_rs485_flush_rx(void)
{
    while (__HAL_UART_GET_FLAG(&huart1, UART_FLAG_RXNE)) {
        (void)huart1.Instance->DR;
    }
    __HAL_UART_CLEAR_OREFLAG(&huart1);
}

void sniff_rs485_clear_buffer(void)
{
    sniff_uart_cap_reset(&s_cap);
}

void sniff_rs485_bus_reset(void)
{
    sniff_rs485_clear_buffer();
    if (!s_hw_apply) {
        return;
    }
    (void)HAL_UART_AbortReceive_IT(&huart1);
    __HAL_UART_CLEAR_PEFLAG(&huart1);
    __HAL_UART_CLEAR_FEFLAG(&huart1);
    __HAL_UART_CLEAR_NEFLAG(&huart1);
    __HAL_UART_CLEAR_OREFLAG(&huart1);
    huart1.ErrorCode = HAL_UART_ERROR_NONE;
    sniff_rs485_flush_rx();
    (void)sniff_rs485_apply_hw(true);
    de_listen();
}

void sniff_rs485_turnaround_delay(void)
{
    uint32_t baud = s_baud ? s_baud : SNIFF_RS485_BAUD;
    uint32_t ms = (38500u / baud) + 1u;
    if (ms < 2u) {
        ms = 2u;
    }
    if (ms > 10u) {
        ms = 10u;
    }
    uint32_t t0 = HAL_GetTick();
    while ((HAL_GetTick() - t0) < ms) {
        watchdog_kick();
    }
}

bool sniff_rs485_apply_hw(bool tx_rx_mode)
{
    if (!s_hw_apply) {
        return false;
    }
    HAL_UART_Abort_IT(&huart1);
    huart1.Init.BaudRate = s_baud;
    sniff_uart_apply_format(&huart1, s_fmt);
    huart1.Init.Mode = tx_rx_mode ? UART_MODE_TX_RX : UART_MODE_RX;
    if (HAL_UART_Init(&huart1) != HAL_OK) {
        return false;
    }
    de_listen();
    return true;
}

void sniff_rs485_set_config(uint32_t baud, sniff_uart_format_t fmt)
{
    if (baud == 0) {
        baud = SNIFF_RS485_BAUD;
    }
    if (fmt > SNIFF_UART_8N2) {
        fmt = SNIFF_UART_8N1;
    }
    s_baud = baud;
    s_fmt = fmt;
    update_idle();

    if (!s_hw_apply) {
        return;
    }

    HAL_UART_Abort_IT(&huart1);
    huart1.Init.BaudRate = baud;
    sniff_uart_apply_format(&huart1, fmt);
    (void)HAL_UART_Init(&huart1);
    de_listen();
}

bool sniff_rs485_init(uint32_t baud)
{
    de_listen();
    sniff_uart_cap_init(&s_cap);
    sniff_rs485_set_config(baud, s_fmt);
    s_enabled = true;
    return true;
}

void sniff_rs485_set_frame_hook(sniff_rs485_frame_fn fn)
{
    s_frame_hook = fn;
}

void sniff_rs485_set_idle_ms(uint16_t ms)
{
    if (ms == 0) {
        update_idle();
        return;
    }
    sniff_uart_cap_set_idle_cyc(&s_cap,
        (uint32_t)(((uint64_t)ms * (uint64_t)SystemCoreClock) / 1000u));
}

void sniff_rs485_enable(bool on)
{
    s_enabled = on;
}

void sniff_rs485_on_byte(uint8_t b)
{
    if (!s_enabled) {
        return;
    }
    sniff_uart_cap_on_byte(&s_cap, b);
}

void sniff_rs485_poll(void)
{
    uint8_t frame[SNIFF_UART_RX_BUF];
    uint16_t len;
    uint8_t n;

    (void)sniff_uart_cap_assemble(&s_cap);
    /* Не больше 8 кадров за poll — не блокировать CAN/logQ */
    for (n = 0; n < 8u; n++) {
        if (!sniff_uart_cap_pop_frame(&s_cap, frame, &len, sizeof(frame))) {
            break;
        }
        if (s_frame_hook && len) {
            s_frame_hook(frame, len);
        }
    }
}
