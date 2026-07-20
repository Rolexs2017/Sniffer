"""Общие типы записей лога."""
from __future__ import annotations

from dataclasses import dataclass, field
from enum import Enum
from typing import Any


class Protocol(str, Enum):
    CAN = "CAN"
    MODBUS = "Modbus"
    UART = "UART"
    I2C = "I2C"
    OBD = "OBD"
    MAP_MB = "MBMAP"
    MAP_I2C = "I2CMAP"
    MAP_CAN = "CANMAP"
    UNKNOWN = "Неизвестно"


@dataclass
class LogRecord:
    line_no: int
    raw: str
    kind: str = "frame"  # frame | session | mark | map | other
    direction: str = ""  # TX | RX | BAD | …
    fields: dict[str, Any] = field(default_factory=dict)
    payload_hex: str = ""
    is_error: bool = False
    is_marker: bool = False

    def search_blob(self) -> str:
        parts = [self.raw, self.direction, self.payload_hex]
        for k, v in self.fields.items():
            parts.append(f"{k}={v}")
        return " ".join(parts).lower()


@dataclass
class ParseResult:
    protocol: Protocol
    session_header: str
    records: list[LogRecord]
    markers: list[tuple[int, str]]  # (record_index, label)

    @property
    def frame_count(self) -> int:
        return sum(1 for r in self.records if r.kind == "frame")
