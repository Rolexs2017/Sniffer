/**
 * @file host_link.c
 * @brief Host protocol over USART1 (замена USB CDC на этапе PlatformIO).
 */
#include "host_link.h"
#include "sniff_app.h"
#include "main.h"

extern UART_HandleTypeDef huart1;

static uint8_t s_rx;

void sniff_app_usb_tx(const uint8_t *data, uint16_t len)
{
    if (!data || len == 0) {
        return;
    }
    /* Блокирующая отправка — для CLI достаточно; при переполнении можно DMA */
    (void)HAL_UART_Transmit(&huart1, (uint8_t *)data, len, 50);
}

void host_link_init(void)
{
    s_rx = 0;
    (void)HAL_UART_Receive_IT(&huart1, &s_rx, 1);
}

void host_link_poll(void)
{
    /* RX через IRQ */
}

void host_link_on_byte(uint8_t b)
{
    sniff_app_on_usb_rx(&b, 1);
}

void host_link_rx_restart(void)
{
    (void)HAL_UART_Receive_IT(&huart1, &s_rx, 1);
}

uint8_t *host_link_rx_ptr(void)
{
    return &s_rx;
}
