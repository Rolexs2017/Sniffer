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

Все логические сигналы **3.3 V**. Общий **GND** обязателен между всеми модулями.  
Источник правды по пинам: [`include/sniffer_config.h`](include/sniffer_config.h).

```mermaid
flowchart TB
  BP["WeAct BlackPill F411"]

  BP -->|"SPI3 + GPIO"| LCD["2.8″ ILI9341 + XPT2046"]
  BP -->|"SPI1 PA5–7 + PB0/PB1"| CAN["Waveshare MCP2515 CAN"]
  BP -->|"USART6 PA11/12 + PB2"| RS["Waveshare RS485 MAX3485"]
  BP -->|"USART1 PA9/10"| HOST["USB-UART → ПК"]
  BP -->|"USB PA11/12"| USB["USB MSC (взаимоискл. с RS485)"]

  RS --- BUS485["шина A / B"]
  CAN --- BUSCAN["шина CANH / CANL"]
```

### 1. LCD 2.8″ ILI9341 + XPT2046 (SPI3)

Типичный китайский/Waveshare-совместимый модуль с общим SPI для экрана и тача.

| BlackPill | Сигнал модуля | Примечание |
|-----------|---------------|------------|
| **3V3** | VCC | только 3.3 V |
| **GND** | GND | |
| **PB3** | SCK / CLK / T_CLK | общий SPI clock |
| **PB5** | MOSI / SDI / T_DIN | |
| **PB4** | MISO / SDO / T_DO | **обязателен для тача** |
| **PB8** | CS / LCD_CS | chip-select дисплея |
| **PB9** | DC / RS / A0 | команда/данные |
| **PB10** | RST / RESET | |
| **PA8** | LED / BL / BLK | подсветка |
| **PA15** | T_CS / TOUCH_CS | chip-select тача |
| **PA1** | T_IRQ / PEN / IRQ | прерывание тача (опц.) |

```
BlackPill F411                 2.8″ TFT + Touch
─────────────                  ────────────────
3V3  ───────────────────────── VCC
GND  ───────────────────────── GND
PB3  ───────────────────────── SCK  / T_CLK
PB5  ───────────────────────── MOSI / T_DIN
PB4  ───────────────────────── MISO / T_DO
PB8  ───────────────────────── CS   (LCD)
PB9  ───────────────────────── DC / RS
PB10 ───────────────────────── RESET
PA8  ───────────────────────── LED  (подсветка)
PA15 ───────────────────────── T_CS
PA1  ───────────────────────── T_IRQ
```

Без **MISO/T_DO → PB4** картинка есть, тач молчит (можно пользоваться **KEY**).

---

### 2. Waveshare RS485 Board (MAX3485 / 3.3 V)

Плата Waveshare **RS485 Board**: на разъёме TTL часто один пин **RSE** (= DE + /RE).  
В прошивке направление = **PB2**, в режиме сниффера/скана держится **LOW** (приём).

| BlackPill | Waveshare RS485 | Назначение |
|-----------|-----------------|------------|
| **3V3** | VCC | питание 3.3 V (не 5 V) |
| **GND** | GND | общий земля |
| **PA11** | DI | USART6 TX → Driver Input |
| **PA12** | RO | USART6 RX ← Receiver Output |
| **PB2** | **RSE** | LOW = приём, HIGH = передача |
| — | A | RS-485 линия A (неинвертирующая) |
| — | B | RS-485 линия B (инвертирующая) |

Если на модуле **отдельные** выводы DE и /RE (не RSE) — соедини их вместе и подключи к **PB2**.

```
BlackPill F411              Waveshare RS485 (MAX3485)
─────────────               ─────────────────────────
3V3  ────────────────────── VCC
GND  ────────────────────── GND
PA11 (USART6 TX) ────────── DI
PA12 (USART6 RX) ────────── RO
PB2  ────────────────────── RSE   (или DE+/RE tied)

                            A ──── шина RS-485 A
                            B ──── шина RS-485 B
```

> **Важно:** PA11/PA12 = USB D−/D+. Не используй разъём USB платы и RS485 одновременно. В UI «USB-накопитель» RS485 отключается в софте.

Для длинной линии на концах шины — терминатор **120 Ω** между A и B (если его нет на модуле).

---

### 3. CAN — Waveshare MCP2515 (+ SN65HVD230)

Типичный модуль **MCP2515 CAN** (SPI + трансивер). Делит **SPI1** с onboard W25Q (отдельный CS).

| BlackPill | Модуль CAN | Назначение |
|-----------|------------|------------|
| **3V3** или **5V*** | VCC | *см. маркировку модуля; логика SPI = 3.3 V |
| **GND** | GND | |
| **PA5** | SCK | SPI1 clock |
| **PA7** | SI / MOSI | SPI data in (к MCP2515) |
| **PA6** | SO / MISO | SPI data out (от MCP2515) |
| **PB0** | CS | chip-select |
| **PB1** | INT | прерывание (active low) |
| — | CANH | шина CAN High |
| — | CANL | шина CAN Low |

```
BlackPill F411              Waveshare MCP2515 CAN
─────────────               ─────────────────────
3V3  ────────────────────── VCC   (или 5V, если указано на плате)
GND  ────────────────────── GND
PA5  ────────────────────── SCK
PA7  ────────────────────── SI  / MOSI
PA6  ────────────────────── SO  / MISO
PB0  ────────────────────── CS
PB1  ────────────────────── INT

                            CANH ──── шина CAN H
                            CANL ──── шина CAN L
```

Кварц на модуле: в прошивке по умолчанию **8 MHz** (`MCP2515_OSC_HZ` в `sniffer_config.h`).  
Если на плате стоит **16 MHz** — поменяй `#define MCP2515_OSC_HZ 16000000u`.

На многих модулях есть джампер **120 Ω** — включай на конце шины.

---

### Сводка всех пинов BlackPill

| Пин | Назначение |
|-----|------------|
| **PA0** | KEY (кнопка платы, active low) |
| **PA1** | Touch IRQ (T_IRQ) |
| **PA3** | USART2 RX — сниффер UART |
| **PA4** | W25Q CS (onboard) |
| **PA5 / PA6 / PA7** | SPI1 SCK / MISO / MOSI (W25Q + MCP2515) |
| **PA8** | TFT подсветка (BL) |
| **PA9 / PA10** | USART1 TX / RX — хост CLI |
| **PA11 / PA12** | USART6 TX / RX — RS485 **или** USB D−/D+ |
| **PA15** | Touch CS (T_CS) |
| **PB0 / PB1** | MCP2515 CS / INT |
| **PB2** | RS485 RSE / DE+/RE (LOW = listen) |
| **PB3 / PB4 / PB5** | SPI3 SCK / MISO / MOSI (TFT + touch) |
| **PB6 / PB7** | I2C SCL / SDA (сниффер + сканер) |
| **PB8 / PB9 / PB10** | TFT CS / DC / RST |
| **PC13** | LED (active low) |

### Дополнительно (без внешних модулей)

| Канал | Пины | Режим |
|-------|------|-------|
| UART sniff | PA3 | USART2 RX only |
| I2C sniff / scan | PB6 SCL, PB7 SDA | EXTI / master |
| Host CLI | PA9/PA10 | USB-UART адаптер @ 115200 |
| W25Q128 | PA4–7 | уже на плате |

Подробности: [`docs/hardware.md`](docs/hardware.md).  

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
