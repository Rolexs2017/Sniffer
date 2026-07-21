"""Фасад декодеров (Modbus / OBD / CAN DBC / I2C / UART)."""
from __future__ import annotations

from ..model import hex_to_ascii
from ..parsers.base import LogRecord, Protocol
from .can_dbc import DbcDatabase, decode_can_frame
from .format_lines import fmt_pair, fmt_reg_value
from .modbus_pdu import decode_modbus_pdu, parse_func_field, tx_pdu_start
from .obd_pids import decode_obd_frame


def _decode_map_mb_line(rec: LogRecord) -> list[str]:
    """Разбор строки R#### / C#### как на LCD."""
    import re

    typ = str(rec.fields.get("type", "")).upper()
    addr = str(rec.fields.get("addr", ""))
    val = str(rec.fields.get("value", ""))
    lines = ["— Карта регистров —"]
    if typ == "C":
        m = re.match(r"(\d+)\s+(ON|OFF)", val, re.I)
        if m:
            state = "ON" if m.group(2).upper() == "ON" else "OFF"
            lines.append(fmt_pair("coil", f"C{addr}", "значение", state))
        else:
            lines.append(fmt_pair("coil", f"C{addr}", "значение", val))
        return lines
    m = re.match(
        r"0x([0-9A-Fa-f]{1,4})\s*=\s*(\d+)\s*\((-?\d+)\)(?:\s*\"(.)(.)\")?",
        val,
    )
    if m:
        hx, unsigned, signed, a0, a1 = m.group(1), m.group(2), m.group(3), m.group(4), m.group(5)
        reg_no = int(addr, 10) if addr.isdigit() else 0
        val_n = int(unsigned, 10)
        lines.append(fmt_reg_value(reg_no, val_n))
        lines.append(fmt_pair("hex", f"0x{hx.upper()}", "signed", signed))
        if a0 is not None:
            lines.append(f"  ASCII - \"{a0}{a1 or ''}\"")
    else:
        lines.append(fmt_pair("регистр", f"R{addr}", "значение", val))
    return lines


def _decode_i2c(rec: LogRecord) -> list[str]:
    lines = ["— I2C —"]
    adr = str(rec.fields.get("adr", ""))
    data = rec.payload_hex or ""
    ack = str(rec.fields.get("ack", ""))
    data_s = data if data else "(пусто)"
    lines.append(fmt_pair("адрес", adr, "данные", data_s))
    if ack:
        lines.append(f"  ACK - {ack}")
    return lines


def _decode_map_i2c(rec: LogRecord) -> list[str]:
    lines = ["— I2C MAP —"]
    off = str(rec.fields.get("offset", ""))
    off_s = off if off.lower().startswith("0x") else f"0x{off.upper()}"
    data = rec.payload_hex or "(пусто)"
    ascii_part = str(rec.fields.get("ascii", ""))
    lines.append(fmt_pair("смещение", off_s, "данные", data))
    if ascii_part:
        lines.append(fmt_pair("ASCII", ascii_part, "длина", str(rec.fields.get("len", ""))))
    return lines


def _decode_uart(rec: LogRecord) -> list[str]:
    lines = ["— UART —"]
    data = rec.payload_hex or ""
    ln = str(rec.fields.get("len", len(data) // 2 if data else 0))
    if data:
        ascii_s = hex_to_ascii(data)
        show = ascii_s if any(32 <= ord(c) < 127 for c in ascii_s) else data
    else:
        show = "(пусто)"
    lines.append(fmt_pair("длина", ln, "данные", show))
    return lines


def decode_record(
    protocol: Protocol,
    rec: LogRecord,
    *,
    dbc: DbcDatabase | None = None,
    pair_info: str = "",
    partner: LogRecord | None = None,
) -> list[str]:
    lines: list[str] = []
    if pair_info:
        lines.append(pair_info)
        lines.append("")

    if protocol == Protocol.MODBUS and rec.kind == "frame":
        start_addr = None
        slave = str(rec.fields.get("slave", ""))
        fcode = parse_func_field(str(rec.fields.get("func", "")))
        if partner and partner.kind == "frame" and partner.direction == "TX":
            pf = parse_func_field(str(partner.fields.get("func", "")))
            if pf is not None and (fcode is None or (pf & 0x7F) == (fcode & 0x7F)):
                pslave = str(partner.fields.get("slave", slave))
                start_addr = tx_pdu_start(partner.payload_hex, pf, slave=pslave)
        lines.extend(decode_modbus_pdu(
            rec.payload_hex,
            func_hint=str(rec.fields.get("func", "")),
            direction=rec.direction,
            is_error=rec.is_error,
            start_addr=start_addr,
            slave=slave,
        ))
    elif protocol == Protocol.MAP_MB and rec.kind == "frame":
        lines.extend(_decode_map_mb_line(rec))
    elif protocol == Protocol.I2C and rec.kind == "frame":
        lines.extend(_decode_i2c(rec))
    elif protocol == Protocol.MAP_I2C and rec.kind == "frame":
        lines.extend(_decode_map_i2c(rec))
    elif protocol == Protocol.UART and rec.kind == "frame":
        lines.extend(_decode_uart(rec))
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
