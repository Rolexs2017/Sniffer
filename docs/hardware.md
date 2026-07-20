# Подключение — WeAct BlackPill V3.1 (STM32F411CCU6)

Все сигналы **3.3 V**. Пины заданы в [`include/sniffer_config.h`](../include/sniffer_config.h).

Краткая версия также в [README.md](../README.md#подключение-к-stm32).

Схема: [`wiring_overview.svg`](wiring_overview.svg) / [`wiring_overview.png`](wiring_overview.png).

## Важно про F411

| Ограничение | Как обходим |
|-------------|-------------|
| Нет bxCAN | Внешний **MCP2515** на SPI1 (CS=PB0, INT=PB1) |
| USB D+/D− = PA11/PA12 | RS485 на **USART1 / PA9–PA10** — пины **не пересекаются** |
| SPI1 занят W25Q | MCP2515 делит SPI1, отдельный CS |
| Дисплей | **SPI3** (PB3–5) |
| Генератор | **PB15** TIM1_CH3N (PA10 занят USART1 RX) |

## Схема блоков

```mermaid
flowchart TB
  MCU["STM32F411CC<br/>BlackPill V3.1"]

  MCU -->|SPI1 PA4-7| W25["W25Q128 onboard"]
  MCU -->|SPI1 + PB0/PB1| MCP["MCP2515 CAN"]
  MCU -->|SPI3 PB3-5 + GPIO| TFT["2.8″ ILI9341 + XPT2046"]
  MCU -->|USART2 PA3| UART["UART sniff RX"]
  MCU -->|USART1 PA9/10 + PB2| RS["RS485 / Modbus"]
  MCU -->|PB6/PB7| I2C["I2C sniff / scan"]
  MCU -->|USB PA11/12| MSC["USB MSC том SNIFFER"]
  MCU -->|PB15 TIM1_CH3N| GEN["Генератор"]
```

## Полная таблица пинов

| Пин | Функция | Направление | Примечание |
|-----|---------|-------------|------------|
| PA0 | KEY | IN, pull-up | Кнопка платы, active low |
| PA1 | T_IRQ | IN | XPT2046 interrupt |
| PA2 | ADC1_IN2 | IN (analog) | Осциллограф (0…3.3 V) |
| PA3 | USART2 RX | IN | Сниффер UART |
| PA4 | W25Q CS | OUT | Soft CS, idle HIGH |
| PA5 | SPI1 SCK | OUT | W25Q + MCP2515 |
| PA6 | SPI1 MISO | IN | |
| PA7 | SPI1 MOSI | OUT | |
| PA8 | TFT BL | OUT PWM | TIM1_CH1 |
| PA9 | USART1 TX | OUT | RS485 **DI** |
| PA10 | USART1 RX | IN | RS485 **RO** |
| PA11 | USB D− | — | только USB OTG FS |
| PA12 | USB D+ | — | только USB OTG FS |
| PA15 | T_CS | OUT | Touch chip-select |
| PB0 | MCP2515 CS | OUT | Soft CS |
| PB1 | MCP2515 INT | IN, EXTI | Falling |
| PB2 | RS485 DE/RE | OUT | LOW = listen |
| PB3 | SPI3 SCK | OUT | TFT + touch |
| PB4 | SPI3 MISO | IN | **T_DO обязателен** |
| PB5 | SPI3 MOSI | OUT | TFT + touch |
| PB6 | I2C SCL | EXTI / AF | Sniff + scan |
| PB7 | I2C SDA | EXTI / AF | Sniff + scan |
| PB8 | TFT CS | OUT | |
| PB9 | TFT DC | OUT | |
| PB10 | TFT RST | OUT | |
| PB12 | RS485 VCC en | OUT | HIGH = модуль включён |
| PB13 | — | — | свободен |
| PB14 | — | — | свободен |
| PB15 | генератор | OUT PWM | TIM1_CH3N — замкни на PA2 для теста scope |
| PC13 | LED | OUT | Active low |

## Дисплей 2.8" SPI ILI9341 + Touch

```
BlackPill          2.8" TFT
3V3 / GND
PB3  SCK    ─────  SCK / T_CLK
PB5  MOSI   ─────  MOSI / T_DIN
PB4  MISO   ─────  MISO / T_DO
PB8  CS     ─────  CS   (LCD)
PB9  DC     ─────  DC/RS
PB10 RST    ─────  RESET
PA8  BL     ─────  LED (подсветка)
PA15 CS     ─────  T_CS (touch)
PA1  IRQ    ─────  T_IRQ
```

Без **T_DO → PB4** экран рисует, тач не работает. Пользуйся кнопкой **KEY**.

## MCP2515 (CAN)

```
PA5 SCK  ─── SCK
PA6 MISO ─── SO
PA7 MOSI ─── SI
PB0 CS   ─── CS
PB1 INT  ─── INT
3V3/GND
```

Кварц на модуле: по умолчанию `MCP2515_OSC_HZ = 8 MHz` (`sniffer_config.h`).

## RS485 (USART1) + USB

```
PA9  ─── DI  (TX)     USART1
PA10 ─── RO  (RX)     USART1
PB2  ─── DE+RE (LOW = приём)
PB12 ─── VCC enable модуля (опционально)

PA11/PA12 ─── USB D−/D+  (разъём BlackPill)
```

**Перепайка со старой схемы:** DI/RO снять с PA11/PA12 и повесить на PA9/PA10.  
Иначе USB снова будет «подгружен» модулем RS485.

В режиме **USB-накопитель** RS485 паузируется (flash/SPI), но пины UART с USB больше не делятся.

## Onboard W25Q128

Уже разведён на плате: **SPI1 PA4–PA7**. Используется для USB MSC и файлов логов сниффера.

## Кварц / прошивка

```bash
pio run -e blackpill_f411cc -t upload       # HSE 25 MHz
pio run -e blackpill_f411cc_xtal8 -t upload # HSE 8 MHz
```
