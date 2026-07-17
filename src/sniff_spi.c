/**
 * @file sniff_spi.c
 * @brief SPI slave sniffer (hspi2). Кадр = байты между CS active и release.
 */
#include "sniff_spi.h"
#include "sniff_queue.h"
#include "frame_proto.h"
#include "sniffer_config.h"
#include "main.h"
#include <string.h>

extern SPI_HandleTypeDef hspi2;

static bool     s_enabled = true;
static bool     s_in_frame;
static uint8_t  s_rx_byte;
static uint8_t  s_buf[SNIFF_SPI_RX_BUF];
static uint16_t s_len;

bool sniff_spi_init(uint8_t mode)
{
    switch (mode & 3u) {
    case 0:
        hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
        hspi2.Init.CLKPhase    = SPI_PHASE_1EDGE;
        break;
    case 1:
        hspi2.Init.CLKPolarity = SPI_POLARITY_LOW;
        hspi2.Init.CLKPhase    = SPI_PHASE_2EDGE;
        break;
    case 2:
        hspi2.Init.CLKPolarity = SPI_POLARITY_HIGH;
        hspi2.Init.CLKPhase    = SPI_PHASE_1EDGE;
        break;
    default:
        hspi2.Init.CLKPolarity = SPI_POLARITY_HIGH;
        hspi2.Init.CLKPhase    = SPI_PHASE_2EDGE;
        break;
    }
    hspi2.Init.Mode = SPI_MODE_SLAVE;
    hspi2.Init.Direction = SPI_DIRECTION_2LINES;
    hspi2.Init.DataSize = SPI_DATASIZE_8BIT;
    hspi2.Init.NSS = SPI_NSS_SOFT; /* CS via GPIO EXTI */
    hspi2.Init.FirstBit = SPI_FIRSTBIT_MSB;
    hspi2.Init.TIMode = SPI_TIMODE_DISABLE;
    hspi2.Init.CRCCalculation = SPI_CRCCALCULATION_DISABLE;
    (void)HAL_SPI_Init(&hspi2);

    s_len = 0;
    s_in_frame = false;
    s_enabled = true;
    return HAL_SPI_Receive_IT(&hspi2, &s_rx_byte, 1) == HAL_OK;
}

void sniff_spi_enable(bool on)
{
    s_enabled = on;
}

void sniff_spi_on_cs(bool active)
{
    if (!s_enabled) {
        return;
    }
    if (active) {
        s_len = 0;
        s_in_frame = true;
    } else if (s_in_frame) {
        s_in_frame = false;
        if (s_len > 0) {
            (void)sniff_queue_push(FP_TYPE_SPI, 0, s_buf, s_len);
        }
        s_len = 0;
    }
}

static void sniff_spi_on_byte(uint8_t b)
{
    if (!s_enabled || !s_in_frame) {
        return;
    }
    if (s_len < SNIFF_SPI_RX_BUF) {
        s_buf[s_len++] = b;
    }
}

void sniff_spi_poll(void)
{
    /* frame ends on CS */
}

void HAL_SPI_RxCpltCallback(SPI_HandleTypeDef *hspi)
{
    if (hspi->Instance != hspi2.Instance) {
        return;
    }
    sniff_spi_on_byte(s_rx_byte);
    (void)HAL_SPI_Receive_IT(&hspi2, &s_rx_byte, 1);
}
