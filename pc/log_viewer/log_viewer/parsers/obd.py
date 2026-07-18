"""Парсер OBD.TXT / ODBMAP.TXT."""
from __future__ import annotations

import re

from .base import LogRecord, ParseResult, Protocol

_KV = re.compile(r"([A-Za-z0-9_-]+)-([^\s,)]+)")


def parse_obd(lines: list[str]) -> ParseResult:
    records: list[LogRecord] = []
    markers: list[tuple[int, str]] = []
    header = ""

    for i, raw in enumerate(lines, start=1):
        line = raw.strip()
        if not line:
            continue
        if line.startswith("#"):
            up = line.upper()
            kind = "session" if "SESSION" in up else (
                "scan" if "SCAN" in up else (
                    "mark" if "MARK" in up else (
                        "rollover" if "ROLLOVER" in up else "other"
                    )
                )
            )
            if kind == "session" and not header:
                header = line
            markers.append((len(records), line))
            records.append(LogRecord(
                line_no=i, raw=line, kind=kind, is_marker=True,
                fields={"label": line},
            ))
            continue

        m = re.match(r"^(TX|RX|ISOTP)\s+\((.+)\)\s*$", line, re.IGNORECASE)
        if m:
            direction = m.group(1).upper()
            body = m.group(2)
            fields: dict[str, str] = {}
            for km in _KV.finditer(body):
                key, val = km.group(1), km.group(2)
                fields[key.lower()] = val
            # decoded values like RPM=3000, SPEED=72, VIN=...
            for dm in re.finditer(r"([A-Za-z_][A-Za-z0-9_]*)=([^,\s]+)", body):
                fields[dm.group(1)] = dm.group(2)
            data = fields.pop("datd", "")
            records.append(LogRecord(
                line_no=i,
                raw=line,
                kind="frame",
                direction=direction,
                payload_hex=data.upper(),
                fields=fields,
            ))
            continue
        records.append(LogRecord(line_no=i, raw=line, kind="other"))

    return ParseResult(Protocol.OBD, header, records, markers)
