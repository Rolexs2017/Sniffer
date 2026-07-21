"""Простой загрузчик DBC и декод сигналов CAN."""
from __future__ import annotations

import re
from dataclasses import dataclass, field
from pathlib import Path

from .format_lines import fmt_pair


@dataclass
class CanSignal:
    name: str
    start_bit: int
    length: int
    byte_order: str  # 'little' (Intel @1) | 'big' (Motorola @0)
    is_signed: bool
    scale: float
    offset: float
    unit: str
    min_v: float | None = None
    max_v: float | None = None


@dataclass
class CanMessage:
    frame_id: int
    name: str
    dlc: int
    signals: list[CanSignal] = field(default_factory=list)


@dataclass
class DbcDatabase:
    messages: dict[int, CanMessage] = field(default_factory=dict)
    path: str = ""

    def get(self, frame_id: int) -> CanMessage | None:
        return self.messages.get(frame_id & 0x1FFFFFFF)


_BO_RE = re.compile(
    r"^BO_\s+(\d+)\s+(\w+)\s*:\s*(\d+)\s+\w+",
)
_SG_RE = re.compile(
    r"^SG_\s+(\w+)\s*:\s*(\d+)\|(\d+)@([01])([+-])\s*"
    r"\(([^,]+),([^)]+)\)\s*"
    r"\[([^|]*)\|([^\]]*)\]\s*"
    r'"([^"]*)"',
)


def load_dbc(path: str | Path) -> DbcDatabase:
    db = DbcDatabase(path=str(path))
    current: CanMessage | None = None
    text = Path(path).read_text(encoding="utf-8", errors="replace")
    for raw in text.splitlines():
        line = raw.strip()
        if not line or line.startswith("BS_") or line.startswith("BU_"):
            continue
        m = _BO_RE.match(line)
        if m:
            fid, name, dlc = int(m.group(1)), m.group(2), int(m.group(3))
            current = CanMessage(frame_id=fid, name=name, dlc=dlc)
            db.messages[fid] = current
            continue
        m = _SG_RE.match(line)
        if m and current is not None:
            name = m.group(1)
            start, length = int(m.group(2)), int(m.group(3))
            order = "little" if m.group(4) == "1" else "big"
            signed = m.group(5) == "-"
            scale, offset = float(m.group(6)), float(m.group(7))
            try:
                vmin = float(m.group(8)) if m.group(8) else None
            except ValueError:
                vmin = None
            try:
                vmax = float(m.group(9)) if m.group(9) else None
            except ValueError:
                vmax = None
            unit = m.group(10)
            current.signals.append(CanSignal(
                name=name,
                start_bit=start,
                length=length,
                byte_order=order,
                is_signed=signed,
                scale=scale,
                offset=offset,
                unit=unit,
                min_v=vmin,
                max_v=vmax,
            ))
    return db


def _extract_bits_le(data: bytes, start: int, length: int) -> int:
    """Intel (little-endian) bit layout."""
    val = 0
    for i in range(length):
        bit = start + i
        byte_i = bit // 8
        bit_i = bit % 8
        if byte_i >= len(data):
            break
        if (data[byte_i] >> bit_i) & 1:
            val |= 1 << i
    return val


def _extract_bits_be(data: bytes, start: int, length: int) -> int:
    """Motorola (big-endian) — упрощённый вариант по start bit DBC."""
    # Convert DBC start bit to bit index in big-endian numbering
    val = 0
    bit = start
    for i in range(length):
        byte_i = bit // 8
        bit_i = 7 - (bit % 8)
        if 0 <= byte_i < len(data) and (data[byte_i] >> bit_i) & 1:
            val = (val << 1) | 1
        else:
            val <<= 1
        # next bit in motorola: within byte down, then next byte
        if bit % 8 == 0:
            bit += 15
        else:
            bit -= 1
    return val


def _sign_extend(val: int, length: int) -> int:
    sign = 1 << (length - 1)
    return (val & (sign - 1)) - (val & sign)


def decode_signal(sig: CanSignal, data: bytes) -> float:
    if sig.byte_order == "little":
        raw = _extract_bits_le(data, sig.start_bit, sig.length)
    else:
        raw = _extract_bits_be(data, sig.start_bit, sig.length)
    if sig.is_signed:
        raw = _sign_extend(raw, sig.length)
    return raw * sig.scale + sig.offset


def decode_can_frame(db: DbcDatabase | None, frame_id: int, payload_hex: str) -> list[str]:
    hx = "".join(c for c in payload_hex if c in "0123456789abcdefABCDEF")
    if len(hx) % 2:
        hx = hx[:-1]
    data = bytes.fromhex(hx) if hx else b""
    data_s = hx.upper() if hx else "(пусто)"

    lines = ["— CAN —"]
    if db is None:
        lines.append(fmt_pair("ID", f"0x{frame_id:X}", "данные", data_s))
        lines.append("  DBC не загружен (Файл → Загрузить DBC…)")
        return lines
    msg = db.get(frame_id)
    if msg is None:
        lines.append(fmt_pair("ID", f"0x{frame_id:X}", "данные", data_s))
        lines.append(f"  ID 0x{frame_id:X} нет в {Path(db.path).name or 'DBC'}")
        return lines

    lines.append(f"  сообщение - {msg.name} (DLC {msg.dlc})")
    if not msg.signals:
        lines.append(fmt_pair("ID", f"0x{frame_id:X}", "данные", data_s))
        return lines
    for sig in msg.signals:
        try:
            val = decode_signal(sig, data)
            unit = sig.unit.strip()
            val_s = f"{val:g} {unit}".strip() if unit else f"{val:g}"
            lines.append(fmt_pair("сигнал", sig.name, "значение", val_s))
        except Exception as e:
            lines.append(f"  сигнал - {sig.name}; ошибка - {e}")
    return lines
