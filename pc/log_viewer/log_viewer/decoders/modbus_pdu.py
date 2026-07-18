"""Разбор Modbus PDU из hex-данных лога."""
from __future__ import annotations

from dataclasses import dataclass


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


def parse_func_field(func: str) -> int | None:
    """'RD_Hld/03' или '03' → 3."""
    import re
    m = re.search(r"/([0-9A-Fa-f]{2})\b", func)
    if m:
        return int(m.group(1), 16)
    m = re.search(r"\b([0-9A-Fa-f]{2})\b", func)
    return int(m.group(1), 16) if m else None


def decode_modbus_pdu(
    payload_hex: str,
    *,
    func_hint: str = "",
    direction: str = "",
    is_error: bool = False,
) -> list[str]:
    data = _bytes(payload_hex)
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
        lines.append(f"  адрес начала: {start} (0x{start:04X})")
        lines.append(f"  количество:   {qty}")
    elif direction == "TX" and fcode == 0x05 and len(data) >= 4:
        addr = _u16(data, 0)
        val = _u16(data, 2)
        lines.append(f"  coil: {addr} (0x{addr:04X})")
        lines.append(f"  значение: {'ON' if val == 0xFF00 else 'OFF' if val == 0 else f'0x{val:04X}'}")
    elif direction == "TX" and fcode == 0x06 and len(data) >= 4:
        addr = _u16(data, 0)
        val = _u16(data, 2)
        lines.append(f"  регистр: {addr} (0x{addr:04X})")
        lines.append(f"  значение: {val} (0x{val:04X})")
    elif direction == "TX" and fcode == 0x10 and len(data) >= 5:
        start = _u16(data, 0)
        qty = _u16(data, 2)
        bcnt = data[4]
        lines.append(f"  адрес начала: {start} (0x{start:04X})")
        lines.append(f"  регистров: {qty}, байт: {bcnt}")
        regs = data[5:]
        for i in range(0, min(len(regs), qty * 2), 2):
            if i + 1 < len(regs):
                v = (regs[i] << 8) | regs[i + 1]
                lines.append(f"    [{start + i // 2}] = {v} (0x{v:04X})")
    elif direction == "RX" and fcode in (0x01, 0x02) and len(data) >= 1:
        bcnt = data[0]
        bits = data[1 : 1 + bcnt]
        lines.append(f"  байт данных: {bcnt}")
        bitlist = []
        for bi, b in enumerate(bits):
            for bit in range(8):
                bitlist.append("1" if (b >> bit) & 1 else "0")
        lines.append(f"  coils/inputs: {''.join(bitlist[:bcnt * 8])}")
    elif direction == "RX" and fcode in (0x03, 0x04) and len(data) >= 1:
        bcnt = data[0]
        regs = data[1 : 1 + bcnt]
        lines.append(f"  байт данных: {bcnt} -> регистров: {bcnt // 2}")
        for i in range(0, len(regs) - 1, 2):
            v = (regs[i] << 8) | regs[i + 1]
            lines.append(f"    R[{i // 2}] = {v} (0x{v:04X}) signed={v if v < 0x8000 else v - 0x10000}")
    elif direction == "RX" and fcode in (0x05, 0x06, 0x0F, 0x10):
        lines.append(f"  echo/ack PDU: {payload_hex}")
        if len(data) >= 4:
            a, b = _u16(data, 0), _u16(data, 2)
            lines.append(f"  поля: {a}, {b}")
    else:
        lines.append(f"  raw PDU ({len(data)} B): {payload_hex}")

    return lines
