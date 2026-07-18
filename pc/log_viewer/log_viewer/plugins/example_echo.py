"""
Пример плагина: для CAN ID 0x100 печатает длину payload.

Скопируйте файл и измените логику — при старте приложения
discover_builtin_plugins() подхватит модуль автоматически.

Чтобы увидеть блок «Плагины» с текстом этого демо:
  откройте CANLOG.TXT и выберите кадр с ID 0x100.
На любом другом кадре блок всё равно есть, но с пометкой «нет совпадений».
"""
from __future__ import annotations

from log_viewer.parsers.base import LogRecord, Protocol
from log_viewer.plugins.registry import register


def _decode(protocol: Protocol, record: LogRecord) -> list[str]:
    if protocol != Protocol.CAN or record.kind != "frame":
        return []
    try:
        fid = int(str(record.fields.get("id", "0")), 0)
    except ValueError:
        return []
    if fid != 0x100:
        return []
    n = len(record.payload_hex) // 2
    return [f"демо: кадр 0x100, {n} байт данных"]


register("example_can_0x100", _decode)
