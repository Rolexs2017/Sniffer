# Анализатор логов Sniffer

Приложение на Python + Qt6 (PySide6) для просмотра логов с прибора Multi-Protocol Sniffer.

## Возможности

- Открытие `*LOG.SNF` / `*LOG.TXT` и `*MAP.*` (CAN, Modbus, UART, I2C, OBD, карты)
- Расшифровка `.SNF` (AES-128-CTR, ключ из UID в заголовке)
- **Файл → Экспорт…** — TXT (как на приборе) или CSV (таблица)
- Таблица с колонками под протокол, фильтры, поиск
- Hex / ASCII выбранного кадра
- Навигация по маркерам `# SESSION`, `# MAP`, `# MARK`
- **Связка TX↔RX** (Modbus / OBD): колонка «↔», подсветка пары, Ctrl+P
- **Декодеры**:
  - Modbus — разбор PDU (адрес, qty, регистры, coils)
  - OBD — база стандартных Mode 01 PID + формулы
  - CAN — загрузка DBC (`Файл → Загрузить DBC…`), пример `examples/demo.dbc`
- **Плагины** пользовательских декодеров (`log_viewer/plugins/`)
- Открытие папки тома `SNIFFER`, drag-and-drop файла

> По умолчанию прибор пишет `.SNF` (обфускация на USB). Режим открытого `.TXT` —
> в настройках прибора («Лог TXT»). Notepad не откроет `.SNF`.

## Установка

```bash
cd pc/log_viewer
python -m venv .venv
# Windows:
.venv\Scripts\activate
# Linux/macOS:
# source .venv/bin/activate
pip install -r requirements.txt
```

## Запуск

```bash
cd pc/log_viewer
python main.py
# или
python -m log_viewer
python main.py ..\..\samples\usb_logs
```

Примеры логов: `../../samples/usb_logs/`.

## Горячие клавиши

| Клавиша | Действие |
|---------|----------|
| Ctrl+O | Открыть файл |
| Ctrl+Shift+O | Открыть папку |
| Ctrl+E | Экспорт TXT/CSV |
| Ctrl+F | Фокус на поиск |
| Ctrl+P | К парному кадру TX↔RX |
| Ctrl+C | Копировать выделение / ячейку |
| Ctrl+Shift+F | Вставить выделение в строку поиска |
| F3 / Shift+F3 | Следующая / предыдущая сессия |

## Плагины декодеров

Встроенные декодеры всегда работают. Плагины — способ добавить **свою** логику без правки ядра.

### Зачем

- Фирменные CAN-кадры, которых нет в DBC
- Свой словарь Modbus-регистров (имена тегов)
- Редкие UDS DID / сервисные ответы
- Пометки «подозрительных» кадров в нижней панели

### Как сделать

1. Создайте файл в `log_viewer/plugins/`, например `my_can.py`.
2. Зарегистрируйте функцию:

```python
from log_viewer.parsers.base import LogRecord, Protocol
from log_viewer.plugins.registry import register

def decode(protocol: Protocol, record: LogRecord) -> list[str]:
    if protocol != Protocol.CAN or record.kind != "frame":
        return []
    # верните строки для блока «Плагины» в детали кадра
    return ["мой сигнал = …"]

register("my_can", decode)
```

3. Перезапустите приложение — `discover_builtin_plugins()` импортирует все модули папки.

Готовый демо-плагин: `log_viewer/plugins/example_echo.py` (срабатывает на CAN ID `0x100`).

Справка в UI: **Справка → О плагинах декодеров**.
