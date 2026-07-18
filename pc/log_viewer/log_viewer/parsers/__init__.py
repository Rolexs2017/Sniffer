"""Загрузка и разбор файла лога."""
from __future__ import annotations

from pathlib import Path

from .base import ParseResult, Protocol
from .can import parse_can
from .detect import detect_protocol
from .i2c import parse_i2c
from .map_regs import parse_map_i2c, parse_map_mb
from .modbus import parse_modbus
from .obd import parse_obd
from .uart import parse_uart

__all__ = [
    "Protocol",
    "ParseResult",
    "detect_protocol",
    "load_log_file",
    "parse_text",
]


def read_text(path: str | Path) -> str:
    data = Path(path).read_bytes()
    for enc in ("utf-8", "utf-8-sig", "cp1251", "latin-1"):
        try:
            return data.decode(enc)
        except UnicodeDecodeError:
            continue
    return data.decode("latin-1", errors="replace")


def parse_text(text: str, protocol: Protocol) -> ParseResult:
    lines = text.splitlines()
    parsers = {
        Protocol.CAN: parse_can,
        Protocol.MODBUS: parse_modbus,
        Protocol.UART: parse_uart,
        Protocol.I2C: parse_i2c,
        Protocol.OBD: parse_obd,
        Protocol.MAP_MB: parse_map_mb,
        Protocol.MAP_I2C: parse_map_i2c,
    }
    fn = parsers.get(protocol)
    if fn is None:
        # fallback: treat as UART-like raw lines
        return parse_uart(lines)
    return fn(lines)


def load_log_file(path: str | Path) -> ParseResult:
    path = Path(path)
    text = read_text(path)
    protocol = detect_protocol(path, text)
    return parse_text(text, protocol)
