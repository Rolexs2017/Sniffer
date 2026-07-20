"""Фасад декодеров (Modbus / OBD / CAN DBC)."""
from __future__ import annotations

from ..parsers.base import LogRecord, Protocol
from .can_dbc import DbcDatabase, decode_can_frame
from .modbus_pdu import decode_modbus_pdu
from .obd_pids import decode_obd_frame


def decode_record(
    protocol: Protocol,
    rec: LogRecord,
    *,
    dbc: DbcDatabase | None = None,
    pair_info: str = "",
) -> list[str]:
    lines: list[str] = []
    if pair_info:
        lines.append(pair_info)
        lines.append("")

    if protocol == Protocol.MODBUS and rec.kind == "frame":
        lines.extend(decode_modbus_pdu(
            rec.payload_hex,
            func_hint=str(rec.fields.get("func", "")),
            direction=rec.direction,
            is_error=rec.is_error,
        ))
    elif protocol == Protocol.OBD and rec.kind == "frame":
        lines.extend(decode_obd_frame(
            rec.payload_hex,
            svc=str(rec.fields.get("svc", "")),
            pid=str(rec.fields.get("pid", "")),
            fields=rec.fields,
        ))
    elif protocol in (Protocol.CAN, Protocol.MAP_CAN) and rec.kind == "frame":
        try:
            fid = int(str(rec.fields.get("id", "0")), 0)
        except ValueError:
            fid = 0
        lines.extend(decode_can_frame(dbc, fid, rec.payload_hex))

    return lines
