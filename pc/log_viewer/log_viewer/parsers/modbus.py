"""Парсер MBLOG.TXT (Modbus RTU)."""
from __future__ import annotations

import re

from .base import LogRecord, ParseResult, Protocol

_FRAME = re.compile(
    r"^(TX|RX|BAD)\s+\(\s*"
    r"(\d{1,3})\s*,\s*"
    r"([^,]+)\s*,\s*"
    r"([0-9A-Fa-f]*)\s*,\s*"
    r"(OK|FAIL)\s*"
    r"\)\s*$",
    re.IGNORECASE,
)


def parse_modbus(lines: list[str]) -> ParseResult:
    records: list[LogRecord] = []
    markers: list[tuple[int, str]] = []
    header = ""

    for i, raw in enumerate(lines, start=1):
        line = raw.strip()
        if not line:
            continue
        if line.startswith("#"):
            kind = "session" if "SESSION" in line.upper() else (
                "mark" if "MARK" in line.upper() else "other"
            )
            if kind == "session" and not header:
                header = line
            markers.append((len(records), line))
            records.append(LogRecord(
                line_no=i, raw=line, kind=kind, is_marker=True,
                fields={"label": line},
            ))
            continue
        m = _FRAME.match(line)
        if m:
            direction, slave, func, data, status = m.groups()
            is_err = direction.upper() == "BAD" or status.upper() == "FAIL"
            records.append(LogRecord(
                line_no=i,
                raw=line,
                kind="frame",
                direction=direction.upper(),
                payload_hex=data.upper(),
                is_error=is_err,
                fields={
                    "slave": slave,
                    "func": func.strip(),
                    "status": status.upper(),
                },
            ))
            continue
        records.append(LogRecord(line_no=i, raw=line, kind="other"))

    return ParseResult(Protocol.MODBUS, header, records, markers)
