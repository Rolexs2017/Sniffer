# STM32 Multi-Protocol Sniffer (PlatformIO)

Сканер / сниффер **CAN · USART · I2C · RS485** на **WeAct BlackPill V3.1 (STM32F411CCU6)**  
с onboard **W25Q128**, дисплеем **2.8" ILI9341 + XPT2046** и хост-CLI по USART1.

## Возможности

| Режим UI | Функции |
|----------|---------|
| **Сниффер** | Modbus / UART / I2C / CAN / OBD → лог на W25Q (`*.TXT`) |
| **Сканер** | Активный скан I2C и Modbus-RTU |
| **USB-накопитель** | Mass Storage (TinyUSB MSC) на W25Q128, том FAT16 `SNIFFER` |

- Кириллица на экране (UTF-8, шрифт 5×7)
- Тач (bit-bang SPI) + кнопка **KEY** на плате
- Хост-протокол кадров по USART1

**Важно:** пины **PA11/PA12** — и RS485 (USART6), и USB Device. В режиме USB-накопителя RS485 отключается; после «Назад» восстанавливается.

## Плата

- MCU: STM32F411CCU6 (нет bxCAN и USART3)
- Flash снизу: W25Q128 → SPI1 (PA4–PA7)
- Дисплей + тач: ILI9341 / XPT2046 → **SPI3**
- CAN: внешний **MCP2515** (опционально, SPI1, CS=PB0)
- Связь с ПК: USART1 PA9/PA10 @ 115200 (USB‑UART адаптер)
- USB MSC: разъём USB самой BlackPill

Подробности: [`docs/hardware.md`](docs/hardware.md).  
Протокол кадров: [`docs/protocol.md`](docs/protocol.md).

## Подключение к STM32

Все сигналы **3.3 V**. Источник правды по пинам: [`include/sniffer_config.h`](include/sniffer_config.h).

```mermaid
flowchart LR
  subgraph MCU["BlackPill F411"]
    SPI1["SPI1<br/>PA5/6/7"]
    SPI3["SPI3<br/>PB3/4/5"]
    U1["USART1<br/>PA9/10"]
    U2["USART2 RX<br/>PA3"]
    U6["USART6<br/>PA11/12"]
    I2C["I2C EXTI<br/>PB6/7"]
  end

  W25Q["W25Q128<br/>onboard"] --- SPI1
  MCP["MCP2515<br/>CAN"] --- SPI1
  TFT["ILI9341 + XPT2046<br/>2.8″ TFT"] --- SPI3
  PC["ПК USB-UART"] --- U1
  UART_BUS["UART шина"] --- U2
  RS485["RS485 / MAX485"] --- U6
  I2C_BUS["I2C шина"] --- I2C
```

### Сводка пинов

| Пин | Назначение |
|-----|------------|
| **PA0** | KEY (кнопка платы, active low) |
| **PA1** | Touch IRQ (T_IRQ) |
| **PA3** | USART2 RX — сниффер UART |
| **PA4** | W25Q CS |
| **PA5 / PA6 / PA7** | SPI1 SCK / MISO / MOSI (W25Q + MCP2515) |
| **PA8** | TFT подсветка (BL / LED) |
| **PA9 / PA10** | USART1 TX / RX — хост CLI |
| **PA11 / PA12** | USART6 TX / RX — RS485 **или** USB D−/D+ |
| **PA15** | Touch CS (T_CS) |
| **PB0 / PB1** | MCP2515 CS / INT |
| **PB2** | RS485 DE/RE (LOW = listen) |
| **PB3 / PB4 / PB5** | SPI3 SCK / MISO / MOSI (TFT + touch) |
| **PB6 / PB7** | I2C SCL / SDA (сниффер + сканер) |
| **PB8 / PB9 / PB10** | TFT CS / DC / RST |
| **PC13** | LED (active low) |

### Дисплей 2.8″ ILI9341 + XPT2046

```
BlackPill              TFT / Touch
───────                ───────────
3V3  ───────────────── VCC
GND  ───────────────── GND
PB3  ───────────────── SCK / T_CLK
PB5  ───────────────── MOSI / T_DIN
PB4  ───────────────── MISO / T_DO   ← обязательно для тача
PB8  ───────────────── CS   (LCD)
PB9  ───────────────── DC / RS
PB10 ───────────────── RESET
PA8  ───────────────── LED  (подсветка)
PA15 ───────────────── T_CS
PA1  ───────────────── T_IRQ
```

### MCP2515 (CAN, опционально)

```
BlackPill              MCP2515
───────                ───────
3V3 / GND
PA5  ───────────────── SCK
PA6  ───────────────── MISO / SO
PA7  ───────────────── MOSI / SI
PB0  ───────────────── CS
PB1  ───────────────── INT
```

### RS485 (USART6)

```
BlackPill              MAX485 / transceiver
───────                ────────────────────
PA11 ───────────────── DI  (TX)
PA12 ───────────────── RO  (RX)
PB2  ───────────────── DE+RE (LOW = приём)
A/B  ───────────────── шина RS485
```

> Не подключай USB Device и RS485 одновременно: оба используют **PA11/PA12**.

### Шинные снифферы

| Канал | Пины | Режим |
|-------|------|-------|
| UART | PA3 | USART2 RX only |
| I2C | PB6 SCL, PB7 SDA | EXTI sniffer / master scan |
| Modbus/RS485 | PA11/12 + DE PB2 | USART6 |

## UI и управление

**Главный экран:** Сниффер · Сканер · USB-накопитель.

| Ввод | Действие |
|------|----------|
| Тач по кнопке | Вход в режим / действие |
| KEY коротко | Вход (на главном) или действие |
| KEY долго (~1 с) | Цикл выбора / Назад |
| Назад | Возврат (из USB — стоп MSC) |

## Сборка и прошивка

```bash
pio run -e blackpill_f411cc            # кварц 25 MHz (типичный V3.1)
pio run -e blackpill_f411cc_xtal8      # кварц 8 MHz
pio run -e blackpill_f411cc -t upload  # DFU
pio run -e blackpill_f411cc_stlink -t upload
```

Зависимость **TinyUSB** подтягивается PlatformIO (`lib_deps`); скрипт [`scripts/tinyusb_build.py`](scripts/tinyusb_build.py) ограничивает сборку device/MSC/dwc2.

## Хост (Python CLI)

```bash
pip install -r host/requirements.txt
python host/sniffer_cli.py -p COM3 --channels usart,rs485
python host/sniffer_cli.py -p COM3 --scan-i2c
python host/sniffer_cli.py -p COM3 --scan-modbus --mb-from 1 --mb-to 32
python host/sniffer_cli.py -p COM3 --channels all --can-bitrate 500000
```

- `--scan-i2c` — адреса `0x08…0x77` на PB6/PB7  
- `--scan-modbus` — Modbus-RTU по RS485 (USART6 + DE=PB2), по умолчанию slave `1…32`

Хост работает по **USART1**, независимо от режима USB MSC.

## Структура

```
platformio.ini
include/     конфиг, драйверы, tusb_config, usb_msc, storage_msc
src/         main, UI, sniff/scan, ILI9341, XPT2046, W25Q, USB MSC
scripts/     tinyusb_build.py
host/        sniffer_cli.py, frame_proto.py
docs/        hardware.md, protocol.md
```

## Лицензия

MIT
