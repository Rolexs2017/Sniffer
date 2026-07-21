"""Разбор Modbus PDU из hex-данных лога."""
from __future__ import annotations

from dataclasses import dataclass

from .format_lines import fmt_pair, fmt_reg_value


FUNC_NAMES = {
    0x01: "Read Coils",
    0x02: "Read Discrete Inputs",
    0x03: "Read Holding Registers",
    0x04: "Read Input Registers",
    0x05: "Write Single Coil",
    0x06: "Write Single Register",
    0x0F: "Write Multiple Coils",
    0x10: "Write Multiple Registers",
}


@dataclass
class DecodeLine:
    text: str


def _bytes(hex_str: str) -> bytes:
    hx = "".join(c for c in hex_str if c in "0123456789abcdefABCDEF")
    if len(hx) % 2:
        hx = hx[:-1]
    return bytes.fromhex(hx) if hx else b""


def _u16(data: bytes, off: int) -> int | None:
    if off + 2 > len(data):
        return None
    return (data[off] << 8) | data[off + 1]


def _fmt_reg_value(addr: int, val: int) -> str:
    return fmt_reg_value(addr, val)


def parse_func_field(func: str) -> int | None:
    """'RD_Hld/03', 'FC/03' или '03' → 3."""
    import re
    m = re.search(r"/([0-9A-Fa-f]{2})\b", func)
    if m:
        return int(m.group(1), 16)
    m = re.search(r"\b([0-9A-Fa-f]{2})\b", func)
    return int(m.group(1), 16) if m else None


def modbus_crc16(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b
        for _ in range(8):
            if crc & 1:
                crc = (crc >> 1) ^ 0xA001
            else:
                crc >>= 1
    return crc & 0xFFFF


def _rtu_crc_ok(frame: bytes) -> bool:
    if len(frame) < 4:
        return False
    calc = modbus_crc16(frame[:-2])
    return frame[-2] == (calc & 0xFF) and frame[-1] == ((calc >> 8) & 0xFF)


def extract_modbus_pdu(
    payload_hex: str,
    *,
    func_hint: str = "",
    slave: str = "",
) -> bytes:
    """PDU без addr/FC/CRC. Поддерживает bin1 (полный RTU) и текст (только PDU)."""
    data = _bytes(payload_hex)
    if len(data) < 4:
        return data

    fcode = parse_func_field(func_hint)
    if fcode is None:
        return data

    fc_byte = fcode & 0x7F
    slave_n = None
    if slave:
        try:
            slave_n = int(str(slave).strip(), 10)
        except ValueError:
            pass

    if data[0] == 0 or data[0] > 247:
        return data
    if (data[1] & 0x7F) != fc_byte:
        return data
    if slave_n is not None and data[0] != slave_n:
        return data

    if _rtu_crc_ok(data):
        return data[2:-2]
    # bin1 иногда пишет кадр без CRC в конце
    if len(data) > 2:
        return data[2:]
    return data


def tx_pdu_start(payload_hex: str, fcode: int | None, *, slave: str = "") -> int | None:
    """Адрес начала из PDU запроса (FC 01–06, 10)."""
    if fcode is None:
        return None
    hint = f"FC/{fcode:02X}"
    data = extract_modbus_pdu(payload_hex, func_hint=hint, slave=slave)
    if fcode in (0x01, 0x02, 0x03, 0x04, 0x05, 0x06) and len(data) >= 2:
        return _u16(data, 0)
    if fcode == 0x10 and len(data) >= 2:
        return _u16(data, 0)
    return None


def decode_modbus_pdu(
    payload_hex: str,
    *,
    func_hint: str = "",
    direction: str = "",
    is_error: bool = False,
    start_addr: int | None = None,
    slave: str = "",
) -> list[str]:
    data = extract_modbus_pdu(payload_hex, func_hint=func_hint, slave=slave)
    lines: list[str] = ["— Modbus PDU —"]
    if not data:
        lines.append("(нет данных)")
        return lines

    fcode = parse_func_field(func_hint)
    direction = direction.upper()

    if is_error or direction == "BAD":
        lines.append("Ошибка / BAD кадр")
        if len(data) >= 1:
            # иногда только exception code
            lines.append(f"  raw: {payload_hex}")
            if len(data) == 1:
                lines.append(f"  exception code?: {data[0]} (0x{data[0]:02X})")
        return lines

    name = FUNC_NAMES.get(fcode or -1, "")
    if fcode is not None:
        lines.append(f"Функция: 0x{fcode:02X} ({name or '?'})")

    if direction == "TX" and fcode in (0x01, 0x02, 0x03, 0x04) and len(data) >= 4:
        start = _u16(data, 0)
        qty = _u16(data, 2)
        lines.append(fmt_pair(
            "адрес",
            f"{start} (0x{start:04X})",
            "количество",
            str(qty),
        ))
    elif direction == "TX" and fcode == 0x05 and len(data) >= 4:
        addr = _u16(data, 0)
        val = _u16(data, 2)
        state = "ON" if val == 0xFF00 else "OFF" if val == 0 else f"0x{val:04X}"
        lines.append(fmt_pair("coil", f"{addr} (0x{addr:04X})", "значение", state))
    elif direction == "TX" and fcode == 0x06 and len(data) >= 4:
        addr = _u16(data, 0)
        val = _u16(data, 2)
        lines.append(_fmt_reg_value(addr, val))
    elif direction == "TX" and fcode == 0x10 and len(data) >= 5:
        start = _u16(data, 0)
        qty = _u16(data, 2)
        bcnt = data[4]
        lines.append(fmt_pair(
            "адрес",
            f"{start} (0x{start:04X})",
            "регистров",
            f"{qty}, байт {bcnt}",
        ))
        regs = data[5:]
        for i in range(0, min(len(regs), qty * 2), 2):
            if i + 1 < len(regs):
                v = (regs[i] << 8) | regs[i + 1]
                reg_no = start + i // 2
                lines.append(_fmt_reg_value(reg_no, v))
    elif direction == "RX" and fcode in (0x01, 0x02) and len(data) >= 1:
        bcnt = data[0]
        bits = data[1 : 1 + bcnt]
        lines.append(f"  байт данных: {bcnt}")
        bitlist = []
        for bi, b in enumerate(bits):
            for bit in range(8):
                bitlist.append("1" if (b >> bit) & 1 else "0")
        flat = "".join(bitlist[:bcnt * 8])
        if start_addr is not None and flat:
            preview = ", ".join(
                f"C{start_addr + i:04d}={'ON' if c == '1' else 'OFF'}"
                for i, c in enumerate(flat[:8])
            )
            if len(flat) > 8:
                preview += ", …"
            lines.append(fmt_pair("coil", f"с {start_addr:04d}", "значение", preview))
        else:
            lines.append(f"  coils/inputs: {flat}")
    elif direction == "RX" and fcode in (0x03, 0x04) and len(data) >= 1:
        bcnt = data[0]
        regs = data[1 : 1 + bcnt]
        lines.append(f"  байт данных: {bcnt} -> регистров: {bcnt // 2}")
        for i in range(0, len(regs) - 1, 2):
            v = (regs[i] << 8) | regs[i + 1]
            idx = i // 2
            if start_addr is not None:
                reg_no = start_addr + idx
                lines.append(_fmt_reg_value(reg_no, v))
            else:
                lines.append(
                    f"  регистр - [{idx}]; значение - {v} (0x{v:04X})"
                    "  «адрес из TX-запроса неизвестен»"
                )
    elif direction == "RX" and fcode in (0x05, 0x06, 0x0F, 0x10):
        lines.append(f"  echo/ack PDU: {data.hex().upper()}")
        if len(data) >= 4:
            a, b = _u16(data, 0), _u16(data, 2)
            if fcode == 0x06:
                lines.append(_fmt_reg_value(a, b))
            else:
                lines.append(f"  поля: {a}, {b}")
    else:
        lines.append(f"  raw PDU ({len(data)} B): {payload_hex}")

    return lines
