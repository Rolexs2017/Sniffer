"""Парсинг фильтра CAN/OBD ID: список и диапазоны."""
from __future__ import annotations

import re
from dataclasses import dataclass, field


def parse_hex_id(token: str) -> int | None:
    s = token.strip().lower().replace("0x", "").replace("_", "")
    if not s or not re.fullmatch(r"[0-9a-f]+", s):
        return None
    try:
        return int(s, 16)
    except ValueError:
        return None


@dataclass
class IdFilter:
    """Пустой фильтр = пропускать всё. Иначе OR по одиночным ID и диапазонам."""
    singles: set[int] = field(default_factory=set)
    ranges: list[tuple[int, int]] = field(default_factory=list)
    raw: str = ""

    @property
    def active(self) -> bool:
        return bool(self.singles or self.ranges)

    def matches(self, can_id: int) -> bool:
        if not self.active:
            return True
        cid = can_id & 0x1FFFFFFF
        if cid in self.singles:
            return True
        for lo, hi in self.ranges:
            if lo <= cid <= hi:
                return True
        return False


def parse_id_filter(text: str) -> IdFilter:
    """
    Примеры: 7E0 | 0x7E0,7E8 | 7E0-7E8 | 100, 200-2FF
    Разделители: запятая, пробел, точка с запятой.
    """
    raw = (text or "").strip()
    filt = IdFilter(raw=raw)
    if not raw:
        return filt
    parts = re.split(r"[\s,;]+", raw)
    for part in parts:
        if not part:
            continue
        if "-" in part:
            # диапазон: a-b (не путать с ведущим минусом)
            a_s, b_s = part.split("-", 1)
            a, b = parse_hex_id(a_s), parse_hex_id(b_s)
            if a is None or b is None:
                continue
            if a > b:
                a, b = b, a
            filt.ranges.append((a, b))
        else:
            v = parse_hex_id(part)
            if v is not None:
                filt.singles.add(v)
    return filt


def record_can_id(fields: dict) -> int | None:
    """Извлечь числовой ID из полей кадра (id / addr / slave)."""
    for key in ("id", "addr", "slave", "adr"):
        if key not in fields:
            continue
        val = str(fields[key]).strip()
        if not val:
            continue
        try:
            if val.lower().startswith("0x") or re.fullmatch(r"[0-9A-Fa-f]+", val):
                return int(val, 0) if val.lower().startswith("0x") else int(val, 16)
            return int(val, 0)
        except ValueError:
            parsed = parse_hex_id(val)
            if parsed is not None:
                return parsed
    return None
