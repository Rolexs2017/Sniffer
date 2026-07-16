# STM32 Multi-Protocol Sniffer (PlatformIO)

Сканер-сниффер **CAN / USART / SPI / I2C / RS485** на **WeAct BlackPill V3.1 (STM32F411CCU6)** + **W25Q128** + экран **2.8" ILI9341 Touch**.

На экране главное меню:
- **Сниффер** — (следующая итерация)
- **Сканер** — I2C / Modbus
- **USB-накопитель** — MSC на W25Q128 (RS485 на это время отключается)

## Плата

- MCU: STM32F411CCU6 (нет встроенного CAN и USART3)
- Flash снизу: W25Q128JWSIQ → SPI1 (PA4–PA7)
- Дисплей: ILI9341 + XPT2046 → **SPI3** (кнопки I2C / Modbus scan)
- CAN: внешний **MCP2515** (опционально)
- Связь с ПК: USART1 (USB‑UART), 115200

## Сборка

```bash
pio run -e blackpill_f411cc          # кварц 25 MHz (типичный V3.1)
pio run -e blackpill_f411cc_xtal8    # кварц 8 MHz
pio run -e blackpill_f411cc -t upload  # DFU
```

## Хост

```bash
pip install -r host/requirements.txt
python host/sniffer_cli.py -p COM3 --channels usart,rs485
python host/sniffer_cli.py -p COM3 --scan-i2c
python host/sniffer_cli.py -p COM3 --scan-modbus --mb-from 1 --mb-to 32
python host/sniffer_cli.py -p COM3 --channels all --can-bitrate 500000
```

`--scan-i2c` — активный опрос адресов `0x08…0x77` на PB6/PB7.  
`--scan-modbus` — Modbus-RTU по RS485 (USART6 + DE), по умолчанию slave `1…32`.

## Пины

См. [`docs/hardware.md`](docs/hardware.md).

## Структура

```
platformio.ini
include/   sniffer_config.h, w25q128.h, …
src/       main, HAL, sniffer modules, MCP2515 CAN, W25Q
host/      Python CLI
docs/
```

## Лицензия

MIT
