# Анализатор логов Sniffer

Приложение на Python + Qt6 (PySide6) для просмотра логов с прибора Multi-Protocol Sniffer.

## Возможности

- Открытие `*LOG.TXT` и `*MAP.TXT` (CAN, Modbus, UART, I2C, OBD, карты регистров)
- Таблица с колонками под протокол, фильтры, поиск
- Hex / ASCII выбранного кадра
- Навигация по маркерам `# SESSION`, `# MAP`, `# MARK`
- **Связка TX↔RX** (Modbus / OBD): колонка «↔», подсветка пары, Ctrl+P
- **Декодеры**:
  - Modbus — разбор PDU (адрес, qty, регистры, coils)
  - OBD — база стандартных Mode 01 PID + формулы
  - CAN — загрузка DBC (`Файл → Загрузить DBC…`), пример `examples/demo.dbc`
- Открытие папки тома `SNIFFER`, drag-and-drop файла

> Плагины пользовательских декодеров — в ветке `feature/decoder-plugins`.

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
| Ctrl+F | Фокус на поиск |
| Ctrl+P | К парному кадру TX↔RX |
| F3 / Shift+F3 | Следующая / предыдущая сессия |
