/**
 * @file sniffer_config.h
 * @brief WeAct BlackPill V3.1 (STM32F411CC) — пины и каналы.
 *
 * Важно:
 *  - У F411 нет bxCAN → CAN через внешний MCP2515 (SPI1, CS=PB0).
 *  - RS485 на USART1 (PA9 TX / PA10 RX) — USB D+/D− свободны (PA11/PA12).
 *  - W25Q128 снизу платы: SPI1 PA4/PA5/PA6/PA7.
 */
#ifndef SNIFFER_CONFIG_H
#define SNIFFER_CONFIG_H

#include <stdint.h>
#include "stm32f4xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SNIFF_CH_CAN     (1u << 0)
#define SNIFF_CH_USART   (1u << 1)
/* bit2 reserved (бывший SPI sniff) */
#define SNIFF_CH_I2C     (1u << 3)
#define SNIFF_CH_RS485   (1u << 4)

#ifndef SNIFF_DEFAULT_CHANNELS
/* 0 = в простое ничего не слушаем; активен только выбранный протокол */
#define SNIFF_DEFAULT_CHANNELS  0u
#endif

#ifndef SNIFF_USART_BAUD
#define SNIFF_USART_BAUD        115200u
#endif

#ifndef SNIFF_RS485_BAUD
#define SNIFF_RS485_BAUD        115200u
#endif

#ifndef SNIFF_CAN_BITRATE
#define SNIFF_CAN_BITRATE       500000u
#endif

#ifndef SNIFF_I2C_MAX_BYTES
#define SNIFF_I2C_MAX_BYTES     64u
#endif

/* Кадр UART/RS485 (сборка); byte-ring отдельно в sniff_uart_cap */
#ifndef SNIFF_UART_RX_BUF
#define SNIFF_UART_RX_BUF       384u
#endif

#ifndef SNIFF_FRAME_QUEUE
#define SNIFF_FRAME_QUEUE       32u
#endif

/* Кольца для плотного потока */
#ifndef SNIFF_CAN_RING_N
#define SNIFF_CAN_RING_N        64u
#endif
#ifndef SNIFF_I2C_RING_N
#define SNIFF_I2C_RING_N        24u
#endif

#define SNIFF_I2C_BUSY_TIMEOUT_MS       100u
#define SNIFF_CAN_RECOVER_INITIAL_MS    250u
#define SNIFF_CAN_RECOVER_MAX_MS        5000u
#define SNIFF_CAN_MODE_RETRY_MS         500u
#define SNIFF_UART_RECOVER_DELAY_MS     200u

/* LED PC13 — active LOW на BlackPill */
#define SNIFF_LED_PORT          GPIOC
#define SNIFF_LED_PIN           GPIO_PIN_13
#define SNIFF_LED_ON()          HAL_GPIO_WritePin(SNIFF_LED_PORT, SNIFF_LED_PIN, GPIO_PIN_RESET)
#define SNIFF_LED_OFF()         HAL_GPIO_WritePin(SNIFF_LED_PORT, SNIFF_LED_PIN, GPIO_PIN_SET)

/* User KEY на BlackPill (active LOW) */
#define SNIFF_KEY_PORT          GPIOA
#define SNIFF_KEY_PIN           GPIO_PIN_0

/* RS485 DE/RE — LOW = listen */
#define SNIFF_RS485_DE_PORT     GPIOB
#define SNIFF_RS485_DE_PIN      GPIO_PIN_2

/* RS485 module VCC enable (PB12): HIGH = powered, LOW = off (USB MSC) */
#define SNIFF_RS485_PWR_PORT    GPIOB
#define SNIFF_RS485_PWR_PIN     GPIO_PIN_12
#define SNIFF_RS485_PWR_ON() \
    HAL_GPIO_WritePin(SNIFF_RS485_PWR_PORT, SNIFF_RS485_PWR_PIN, GPIO_PIN_SET)
#define SNIFF_RS485_PWR_OFF() \
    HAL_GPIO_WritePin(SNIFF_RS485_PWR_PORT, SNIFF_RS485_PWR_PIN, GPIO_PIN_RESET)

/* I2C EXTI sniffer */
#define SNIFF_I2C_SCL_PORT      GPIOB
#define SNIFF_I2C_SCL_PIN       GPIO_PIN_6
#define SNIFF_I2C_SDA_PORT      GPIOB
#define SNIFF_I2C_SDA_PIN       GPIO_PIN_7

/* Onboard W25Q128 — SPI1 */
#define W25Q_CS_PORT            GPIOA
#define W25Q_CS_PIN             GPIO_PIN_4

/* Осциллограф: ADC1_IN2 */
#define SCOPE_ADC_PORT          GPIOA
#define SCOPE_ADC_PIN           GPIO_PIN_2
/* Генератор: TIM1_CH3N на PB15 (PA10 занят USART1 RX; замкни на SCOPE_ADC_PIN) */
#define SCOPE_TEST_OUT_PORT     GPIOB
#define SCOPE_TEST_OUT_PIN      GPIO_PIN_15

/* Внешний MCP2515 (опционально) — тот же SPI1, отдельный CS */
#define MCP2515_CS_PORT         GPIOB
#define MCP2515_CS_PIN          GPIO_PIN_0
#define MCP2515_INT_PORT        GPIOB
#define MCP2515_INT_PIN         GPIO_PIN_1
/* Кварц на модуле MCP2515: 8 или 16 МГц */
#ifndef MCP2515_OSC_HZ
#define MCP2515_OSC_HZ          8000000u
#endif

/* ---- 2.8" ILI9341 + XPT2046 Touch (SPI3) ---- */
#define TFT_SPI                 hspi3
#define TFT_CS_PORT             GPIOB
#define TFT_CS_PIN              GPIO_PIN_8
#define TFT_DC_PORT             GPIOB
#define TFT_DC_PIN              GPIO_PIN_9
#define TFT_RST_PORT            GPIOB
#define TFT_RST_PIN             GPIO_PIN_10
#define TFT_BL_PORT             GPIOA
#define TFT_BL_PIN              GPIO_PIN_8
#define TOUCH_CS_PORT           GPIOA
#define TOUCH_CS_PIN            GPIO_PIN_15
#define TOUCH_IRQ_PORT          GPIOA
#define TOUCH_IRQ_PIN           GPIO_PIN_1

#define TFT_WIDTH               320
#define TFT_HEIGHT              240

/* Калибровка тача */
#define TOUCH_SWAP_XY           1
#define TOUCH_INVERT_X          1
#define TOUCH_INVERT_Y          1

/* ---- .SNF XOR obfuscation secret ----
 * Можно переопределить -D SNF_CRYPTO_SECRET_BYTES=... в build_flags.
 * Должен совпадать с pc/log_viewer/log_viewer/snf.py.
 */
#ifndef SNF_CRYPTO_SECRET_BYTES
#define SNF_CRYPTO_SECRET_BYTES \
    0x53u, 0x4Eu, 0x49u, 0x46u, 0x46u, 0x45u, 0x52u, 0x21u, \
    0xA5u, 0x5Au, 0xC3u, 0x3Cu, 0x12u, 0x34u, 0x56u, 0x78u
#endif

/* Watchdog: по умолчанию ~4 с; WATCHDOG_SOFT ~16 с; WATCHDOG_DISABLE — выкл. */
#if defined(WATCHDOG_DISABLE)
/* IWDG не стартует (удобно для ST-Link debug) */
#elif defined(WATCHDOG_SOFT)
#define WATCHDOG_IWDG_RELOAD    7999u  /* ~16 с при PSC=64 */
#else
#define WATCHDOG_IWDG_RELOAD    1999u  /* ~4 с */
#endif

#ifdef __cplusplus
}
#endif

#endif /* SNIFFER_CONFIG_H */
