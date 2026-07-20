# Анализатор логов Sniffer

Приложение на Python + Qt6 (PySide6) для просмотра логов с прибора Multi-Protocol Sniffer.

## Возможности

- Открытие `*.SNF` и `*MAP.SNF` (CAN, Modbus, UART, I2C, OBD, карты); старые `.TXT` тоже открываются
- Расшифровка `.SNF` (XOR-обфускация, ключ из UID в заголовке)
- **Файл → Экспорт…** — TXT (как на приборе) или CSV (таблица)
- Таблица с колонками под протокол, фильтры, поиск
- Hex / ASCII выбранного кадра
- Навигация по маркерам `# SESSION`, `# MAP`, `# MARK`, `# SCAN`, `# ROLLOVER`
- **Связка TX↔RX** (Modbus / OBD): колонка «↔», подсветка пары, Ctrl+P
- **Декодеры**:
  - Modbus — разбор PDU (адрес, qty, регистры, coils)
  - OBD — база стандартных Mode 01 PID + формулы
  - CAN — загрузка DBC (`Файл → Загрузить DBC…`), пример `examples/demo.dbc`
- Открытие папки тома `SNIFFER`, drag-and-drop файла

> Прибор пишет только `.SNF` (обфускация на USB). Notepad не откроет `.SNF`.
> Лимит файла ~512 КиБ plaintext; дальше — архив `*2.SNF` и маркер `# ROLLOVER`.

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
