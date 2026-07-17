# STM32 Multi-Protocol Sniffer (PlatformIO)

Сканер / сниффер **CAN · USART · SPI · I2C · RS485** на **WeAct BlackPill V3.1 (STM32F411CCU6)**  
с onboard **W25Q128**, дисплеем **2.8" ILI9341 + XPT2046** и хост-CLI по USART1.

## Возможности

| Режим UI | Состояние |
|----------|-----------|
| **Сниффер** | Заглушка (следующая итерация) |
| **Сканер** | Активный скан I2C и Modbus-RTU |
| **USB-накопитель** | Mass Storage (TinyUSB MSC) на W25Q128, том FAT16 `SNIFFER` |

- Пассивный снифф каналов (логи на ПК через host protocol)
- Кириллица на экране (UTF-8, шрифт 5×7)
- Тач (bit-bang SPI) + кнопка **KEY** на плате

**Важно:** пины **PA11/PA12** — и RS485 (USART6), и USB Device. В режиме USB-накопителя RS485 отключается; после «Назад» восстанавливается.

## Плата

- MCU: STM32F411CCU6 (нет bxCAN и USART3)
- Flash снизу: W25Q128 → SPI1 (PA4–PA7)
- Дисплей + тач: ILI9341 / XPT2046 → **SPI3** (PB3–5, CS LCD PB8, T_CS PA15)
- CAN: внешний **MCP2515** (опционально, SPI1, CS=PB0)
- Связь с ПК: USART1 PA9/PA10 @ 115200 (USB‑UART адаптер)
- USB MSC: разъём USB самой BlackPill (режим «USB-накопитель»)

Подробные пины: [`docs/hardware.md`](docs/hardware.md).  
Протокол кадров: [`docs/protocol.md`](docs/protocol.md).

## UI и управление

**Главный экран:** Сниффер · Сканер · USB-накопитель.

| Ввод | Действие |
|------|----------|
| Тач по кнопке | Вход в режим / действие |
| KEY коротко | Вход (на главном) или действие сканера |
| KEY долго (~1 с) | Цикл выбора пункта / действия |
| Назад | Возврат в главное меню (из USB — стоп MSC) |

В **Сканере:** Скан I2C, Скан MB, Обновить, Назад.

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
