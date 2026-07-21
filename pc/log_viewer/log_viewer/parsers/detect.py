"""Определение протокола по имени файла и заголовку SESSION/MAP."""
from __future__ import annotations

import re
from pathlib import Path

from .base import Protocol

_NAME_MAP = {
    # текущие имена
    "CAN.TXT": Protocol.CAN,
    "CAN.SNF": Protocol.CAN,
    "CAN2.TXT": Protocol.CAN,
    "CAN2.SNF": Protocol.CAN,
    "MB.TXT": Protocol.MODBUS,
    "MB.SNF": Protocol.MODBUS,
    "MB2.TXT": Protocol.MODBUS,
    "MB2.SNF": Protocol.MODBUS,
    "UART.TXT": Protocol.UART,
    "UART.SNF": Protocol.UART,
    "UART2.TXT": Protocol.UART,
    "UART2.SNF": Protocol.UART,
    "I2C.TXT": Protocol.I2C,
    "I2C.SNF": Protocol.I2C,
    "I2C2.TXT": Protocol.I2C,
    "I2C2.SNF": Protocol.I2C,
    "OBD.TXT": Protocol.OBD,
    "OBD.SNF": Protocol.OBD,
    "OBD2.TXT": Protocol.OBD,
    "OBD2.SNF": Protocol.OBD,
    "OBDMAP.TXT": Protocol.OBD,
    "OBDMAP.SNF": Protocol.OBD,
    "OBDMAP2.TXT": Protocol.OBD,
    "OBDMAP2.SNF": Protocol.OBD,
    "CANMAP.TXT": Protocol.MAP_CAN,
    "CANMAP.SNF": Protocol.MAP_CAN,
    "CANMAP2.TXT": Protocol.MAP_CAN,
    "CANMAP2.SNF": Protocol.MAP_CAN,
    "ODBMAP.TXT": Protocol.OBD,
    "ODBMAP.SNF": Protocol.OBD,
    "ODBMAP2.TXT": Protocol.OBD,
    "ODBMAP2.SNF": Protocol.OBD,
    "MBMAP.TXT": Protocol.MAP_MB,
    "MBMAP.SNF": Protocol.MAP_MB,
    "I2CMAP.TXT": Protocol.MAP_I2C,
    "I2CMAP.SNF": Protocol.MAP_I2C,
    # старые имена (*LOG / OBDSCA) — открытие архивов
    "CANLOG.TXT": Protocol.CAN,
    "CANLOG.SNF": Protocol.CAN,
    "CANLOG2.TXT": Protocol.CAN,
    "CANLOG2.SNF": Protocol.CAN,
    "MBLOG.TXT": Protocol.MODBUS,
    "MBLOG.SNF": Protocol.MODBUS,
    "MBLOG2.TXT": Protocol.MODBUS,
    "MBLOG2.SNF": Protocol.MODBUS,
    "UARTLOG.TXT": Protocol.UART,
    "UARTLOG.SNF": Protocol.UART,
    "UARTLOG2.TXT": Protocol.UART,
    "UARTLOG2.SNF": Protocol.UART,
    "I2CLOG.TXT": Protocol.I2C,
    "I2CLOG.SNF": Protocol.I2C,
    "I2CLOG2.TXT": Protocol.I2C,
    "I2CLOG2.SNF": Protocol.I2C,
    "OBDLOG.TXT": Protocol.OBD,
    "OBDLOG.SNF": Protocol.OBD,
    "OBDLOG2.TXT": Protocol.OBD,
    "OBDLOG2.SNF": Protocol.OBD,
    "OBDSCA.TXT": Protocol.OBD,
    "OBDSCA.SNF": Protocol.OBD,
    "OBDSCA2.TXT": Protocol.OBD,
    "OBDSCA2.SNF": Protocol.OBD,
}

_SESSION_RE = re.compile(
    r"#\s*SESSION\s+(CAN|Modbus|UART|I2C|OBD(?:/UDS)?)\b",
    re.IGNORECASE,
)
_MAP_RE = re.compile(r"#\s*MAP\s+(MB|I2C|CAN)\b", re.IGNORECASE)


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
            key = m.group(1).upper()
            if key == "MB":
                return Protocol.MAP_MB
            if key == "I2C":
                return Protocol.MAP_I2C
            if key == "CAN":
                return Protocol.MAP_CAN
        # эвристики по строкам кадров
        if re.match(r"^ID\s+0x", s, re.I) and "ext=" in s.lower():
            return Protocol.MAP_CAN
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
        if re.match(r"^(R|C)\d{4,5}:", s):
            return Protocol.MAP_MB
        if re.match(r"^[0-9A-Fa-f]{2,4}:\s+[0-9A-Fa-f]", s):
            return Protocol.MAP_I2C
    return None


def detect_protocol(path: str | Path, text: str) -> Protocol:
    return detect_from_name(path) or detect_from_text(text) or Protocol.UNKNOWN
