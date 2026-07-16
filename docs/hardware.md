# Подключение — WeAct BlackPill V3.1 (STM32F411CCU6)

Все сигналы **3.3 V**.

## Важно про F411

| Ограничение | Как обходим |
|-------------|-------------|
| Нет bxCAN | Внешний **MCP2515** на SPI1 (CS=PB0, INT=PB1) |
| Нет USART3 | RS485 на **USART6 / PA12** |
| PA11/PA12 = USB | RS485 и USB Device **нельзя** одновременно |
| SPI1 занят W25Q | MCP2515 делит SPI1, отдельный CS |
| SPI2 — sniffer | Дисплей на **SPI3** |

## Пины

| Функция | Пин | Примечание |
|---------|-----|------------|
| Host USART1 | PA9 TX / PA10 RX | USB‑UART → ПК |
| USART sniff | PA3 RX | USART2 |
| RS485 | PA12 RX, PA11 TX, DE=PB2 | USART6 |
| SPI sniff | PB13–15, CS PB12 | SPI2 slave |
| I2C sniff / scan | PB6/PB7 | EXTI + master scan |
| LED | PC13 | active low |
| W25Q128 | PA4–7 | SPI1 |
| MCP2515 | PB0 CS, PB1 INT | SPI1 |
| **ILI9341** | см. ниже | SPI3 |
| **XPT2046** | см. ниже | SPI3 shared |

## Дисплей 2.8" SPI ILI9341 + Touch

Типичный модуль с XPT2046 на той же SPI-шине:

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

На экране: **I2C SCAN**, **MODBUS**, **REFRESH STATUS**.

Если оси тача перевёрнуты — поправь `TOUCH_X_*` / `TOUCH_Y_*` в `xpt2046.c` или `MADCTL` в `ili9341.c`.

## MCP2515 (CAN)

```
PA5/6/7 + PB0 CS + PB1 INT
```

## Кварц / прошивка

```bash
pio run -e blackpill_f411cc -t upload
```
