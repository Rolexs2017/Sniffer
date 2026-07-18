"""Парсер CANLOG.TXT."""
from __future__ import annotations

import re

from .base import LogRecord, ParseResult, Protocol

_FRAME = re.compile(
    r"^(RX|TX)\s+\(\s*"
    r"id-(0x[0-9A-Fa-f]+)\s*,\s*"
    r"ext-(\d)\s*,\s*"
    r"rtr-(\d)\s*,\s*"
    r"datd-([0-9A-Fa-f]*)\s*"
    r"\)\s*$",
    re.IGNORECASE,
)


def parse_can(lines: list[str]) -> ParseResult:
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
            rec = LogRecord(line_no=i, raw=line, kind=kind, is_marker=True,
                            fields={"label": line})
            markers.append((len(records), line))
            records.append(rec)
            continue
        m = _FRAME.match(line)
        if m:
            direction, can_id, ext, rtr, data = m.groups()
            can_id = "0x" + can_id[2:].upper() if can_id.lower().startswith("0x") else can_id.upper()
            records.append(LogRecord(
                line_no=i,
                raw=line,
                kind="frame",
                direction=direction.upper(),
                payload_hex=data.upper(),
                fields={
                    "id": can_id,
                    "ext": ext,
                    "rtr": rtr,
                    "dlc": str(len(data) // 2),
                },
            ))
            continue
        records.append(LogRecord(line_no=i, raw=line, kind="other"))

    return ParseResult(Protocol.CAN, header, records, markers)
