"""Фасад декодеров + хуки плагинов."""
from __future__ import annotations

from ..parsers.base import LogRecord, Protocol
from .can_dbc import DbcDatabase, decode_can_frame
from .modbus_pdu import decode_modbus_pdu
from .obd_pids import decode_obd_frame
from ..plugins.registry import run_plugins, registered_names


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
    elif protocol == Protocol.CAN and rec.kind == "frame":
        try:
            fid = int(str(rec.fields.get("id", "0")), 0)
        except ValueError:
            fid = 0
        lines.extend(decode_can_frame(dbc, fid, rec.payload_hex))

    names = registered_names()
    if names:
        extra = run_plugins(protocol, rec)
        if lines:
            lines.append("")
        lines.append("— Плагины —")
        if extra:
            lines.extend(extra)
        else:
            lines.append(f"  (нет совпадений для этого кадра)")
            lines.append(f"  загружено: {', '.join(names)}")
            if protocol == Protocol.CAN:
                lines.append("  демо example_can_0x100 срабатывает на ID 0x100")
    return lines
