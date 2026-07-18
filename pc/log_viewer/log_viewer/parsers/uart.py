"""Парсер UARTLOG.TXT."""
from __future__ import annotations

import re

from .base import LogRecord, ParseResult, Protocol

_FRAME = re.compile(r"^(RX|TX)\s+\(([0-9A-Fa-f]*)\)\s*$", re.IGNORECASE)


def parse_uart(lines: list[str]) -> ParseResult:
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
            direction, data = m.groups()
            records.append(LogRecord(
                line_no=i,
                raw=line,
                kind="frame",
                direction=direction.upper(),
                payload_hex=data.upper(),
                fields={"len": str(len(data) // 2)},
            ))
            continue
        records.append(LogRecord(line_no=i, raw=line, kind="other"))

    return ParseResult(Protocol.UART, header, records, markers)
