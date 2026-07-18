"""Определение протокола по имени файла и заголовку SESSION/MAP."""
from __future__ import annotations

import re
from pathlib import Path

from .base import Protocol

_NAME_MAP = {
    "CANLOG.TXT": Protocol.CAN,
    "CANLOG.SNF": Protocol.CAN,
    "MBLOG.TXT": Protocol.MODBUS,
    "MBLOG.SNF": Protocol.MODBUS,
    "UARTLOG.TXT": Protocol.UART,
    "UARTLOG.SNF": Protocol.UART,
    "I2CLOG.TXT": Protocol.I2C,
    "I2CLOG.SNF": Protocol.I2C,
    "OBDLOG.TXT": Protocol.OBD,
    "OBDLOG.SNF": Protocol.OBD,
    "MBMAP.TXT": Protocol.MAP_MB,
    "MBMAP.SNF": Protocol.MAP_MB,
    "I2CMAP.TXT": Protocol.MAP_I2C,
    "I2CMAP.SNF": Protocol.MAP_I2C,
}

_SESSION_RE = re.compile(
    r"#\s*SESSION\s+(CAN|Modbus|UART|I2C|OBD(?:/UDS)?)\b",
    re.IGNORECASE,
)
_MAP_RE = re.compile(r"#\s*MAP\s+(MB|I2C)\b", re.IGNORECASE)


def detect_from_name(path: str | Path) -> Protocol | None:
    name = Path(path).name.upper()
    return _NAME_MAP.get(name)


def detect_from_text(text: str) -> Protocol | None:
    for line in text.splitlines()[:80]:
        s = line.strip()
        if not s:
            continue
        m = _SESSION_RE.match(s)
        if m:
            key = m.group(1).upper()
            if key.startswith("OBD"):
                return Protocol.OBD
            if key == "CAN":
                return Protocol.CAN
            if key == "MODBUS":
                return Protocol.MODBUS
            if key == "UART":
                return Protocol.UART
            if key == "I2C":
                return Protocol.I2C
        m = _MAP_RE.match(s)
        if m:
            return Protocol.MAP_MB if m.group(1).upper() == "MB" else Protocol.MAP_I2C
        # эвристики по строкам кадров
        if re.match(r"^(RX|TX)\s+\(id-0x", s, re.I):
            if "svc-" in s.lower() or "pid-" in s.lower():
                return Protocol.OBD
            return Protocol.CAN
        if re.match(r"^(TX|RX|BAD)\s+\(\d{1,3},", s, re.I):
            return Protocol.MODBUS
        if re.match(r"^RX\s+\([0-9A-Fa-f]+\)\s*$", s):
            return Protocol.UART
        if re.match(r"^S\s+(TX|RX)\b", s, re.I):
            return Protocol.I2C
        if re.match(r"^(R|C)\d{4}:", s):
            return Protocol.MAP_MB
        if re.match(r"^[0-9A-Fa-f]{2,4}:\s+[0-9A-Fa-f]", s):
            return Protocol.MAP_I2C
    return None


def detect_protocol(path: str | Path, text: str) -> Protocol:
    return detect_from_name(path) or detect_from_text(text) or Protocol.UNKNOWN
