"""Парсеры MBMAP.TXT / I2CMAP.TXT."""
from __future__ import annotations

import re

from .base import LogRecord, ParseResult, Protocol

_MB_REG = re.compile(
    r"^(R|C)(\d{4}):\s*(.+)$",
    re.IGNORECASE,
)
_I2C_ROW = re.compile(
    r"^([0-9A-Fa-f]{2,4}):\s+([0-9A-Fa-f\s]+?)(?:\s*\|([^|]*)\|)?\s*$",
)


def parse_map_mb(lines: list[str]) -> ParseResult:
    records: list[LogRecord] = []
    markers: list[tuple[int, str]] = []
    header = ""

    for i, raw in enumerate(lines, start=1):
        line = raw.strip()
        if not line:
            continue
        if line.startswith("#"):
            kind = "map" if "MAP" in line.upper() else "other"
            if kind == "map":
                if not header:
                    header = line
                markers.append((len(records), line))
            records.append(LogRecord(
                line_no=i, raw=line, kind=kind, is_marker=True,
                fields={"label": line},
            ))
            continue
        m = _MB_REG.match(line)
        if m:
            prefix, addr, rest = m.groups()
            records.append(LogRecord(
                line_no=i,
                raw=line,
                kind="frame",
                fields={
                    "type": prefix.upper(),
                    "addr": addr,
                    "value": rest.strip(),
                },
                payload_hex="",
            ))
            continue
        records.append(LogRecord(line_no=i, raw=line, kind="other"))

    return ParseResult(Protocol.MAP_MB, header, records, markers)


def parse_map_i2c(lines: list[str]) -> ParseResult:
    records: list[LogRecord] = []
    markers: list[tuple[int, str]] = []
    header = ""

    for i, raw in enumerate(lines, start=1):
        line = raw.rstrip("\n").rstrip("\r")
        s = line.strip()
        if not s:
            continue
        if s.startswith("#"):
            kind = "map" if "MAP" in s.upper() else "other"
            if kind == "map":
                if not header:
                    header = s
                markers.append((len(records), s))
            records.append(LogRecord(
                line_no=i, raw=s, kind=kind, is_marker=True,
                fields={"label": s},
            ))
            continue
        m = _I2C_ROW.match(s)
        if m:
            off, hexpart, ascii_part = m.group(1), m.group(2), m.group(3) or ""
            data = "".join(hexpart.split()).upper()
            records.append(LogRecord(
                line_no=i,
                raw=s,
                kind="frame",
                payload_hex=data,
                fields={
                    "offset": off.upper(),
                    "ascii": ascii_part,
                    "len": str(len(data) // 2),
                },
            ))
            continue
        records.append(LogRecord(line_no=i, raw=s, kind="other"))

    return ParseResult(Protocol.MAP_I2C, header, records, markers)
