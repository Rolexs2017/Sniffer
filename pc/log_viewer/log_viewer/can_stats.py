"""Статистика кадров по всем протоколам (ключ + частота + heatmap)."""
from __future__ import annotations

from collections import Counter
from dataclasses import dataclass

from .id_filter import record_can_id
from .parsers.base import LogRecord, ParseResult, Protocol


@dataclass
class StatRow:
    key: str
    count: int
    share: float
    detail: str = ""
    filter_text: str = ""
    filter_target: str = "id"  # id | search


@dataclass
class ProtocolStats:
    protocol: Protocol
    key_title: str
    total_hits: int
    unique: int
    rows: list[StatRow]
    note: str = ""
    summary: str = ""


def _weight(rec: LogRecord, protocol: Protocol) -> int:
    if protocol == Protocol.MAP_CAN and "n" in rec.fields:
        try:
            return max(1, int(str(rec.fields["n"])))
        except ValueError:
            return 1
    return 1


def _dir_summary(records: list[LogRecord]) -> str:
    c = Counter()
    for rec in records:
        if rec.kind != "frame":
            continue
        d = (rec.direction or "").upper()
        if d:
            c[d] += 1
    if not c:
        return ""
    return "  ·  ".join(f"{k}: {v}" for k, v in sorted(c.items()))


def _err_count(records: list[LogRecord]) -> int:
    return sum(1 for r in records if r.kind == "frame" and r.is_error)


def _fmt_id(cid: int) -> str:
    return f"0x{cid:X}"


def _group(
    items: list[tuple[str, int, str, str, str]],
) -> list[StatRow]:
    """items: (key, weight, detail, filter_text, filter_target)"""
    counts: Counter[str] = Counter()
    meta: dict[str, tuple[str, str, str]] = {}
    for key, w, detail, ftext, ftarget in items:
        counts[key] += w
        if key not in meta:
            meta[key] = (detail, ftext, ftarget)
    if not counts:
        return []
    total = sum(counts.values())
    rows: list[StatRow] = []
    for key, cnt in sorted(counts.items(), key=lambda kv: (-kv[1], kv[0])):
        detail, ftext, ftarget = meta[key]
        rows.append(StatRow(
            key=key,
            count=cnt,
            share=(cnt / total) if total else 0.0,
            detail=detail,
            filter_text=ftext or key,
            filter_target=ftarget,
        ))
    return rows


def build_protocol_stats(
    result: ParseResult,
    *,
    dbc_names: dict[int, str] | None = None,
) -> ProtocolStats | None:
    frames = [r for r in result.records if r.kind == "frame"]
    if not frames and result.protocol == Protocol.UNKNOWN:
        return None

    proto = result.protocol
    names = dbc_names or {}
    items: list[tuple[str, int, str, str, str]] = []
    key_title = "Ключ"
    note = ""

    if proto in (Protocol.CAN, Protocol.MAP_CAN, Protocol.OBD):
        key_title = "ID"
        if proto == Protocol.MAP_CAN:
            note = "счётчик = поле n (наблюдения на шине)"
        for rec in frames:
            cid = record_can_id(rec.fields)
            if cid is None:
                continue
            cid &= 0x1FFFFFFF
            key = _fmt_id(cid)
            parts = []
            if rec.fields.get("ext") not in (None, ""):
                parts.append(f"ext={rec.fields['ext']}")
            if proto == Protocol.OBD:
                for k in ("svc", "pid", "did"):
                    if rec.fields.get(k):
                        parts.append(f"{k}={rec.fields[k]}")
            dbc = names.get(cid, "")
            if dbc:
                parts.append(dbc)
            elif rec.payload_hex:
                parts.append(rec.payload_hex[:16])
            items.append((key, _weight(rec, proto), ", ".join(parts), key, "id"))

    elif proto == Protocol.MODBUS:
        key_title = "Slave"
        for rec in frames:
            slave = str(rec.fields.get("slave", "")).strip()
            if not slave:
                continue
            func = str(rec.fields.get("func", ""))
            st = str(rec.fields.get("status", ""))
            detail = f"func={func}" + (f", {st}" if st else "")
            if rec.payload_hex:
                detail += f"  {rec.payload_hex[:12]}"
            items.append((slave, 1, detail, slave, "id"))

    elif proto == Protocol.I2C:
        key_title = "Адрес"
        for rec in frames:
            adr = str(rec.fields.get("adr", "")).strip()
            if not adr:
                continue
            ack = str(rec.fields.get("ack", ""))
            ln = str(rec.fields.get("len", ""))
            detail = f"{ack}" + (f", len={ln}" if ln else "")
            if rec.payload_hex:
                detail += f"  {rec.payload_hex[:12]}"
            items.append((adr, 1, detail, adr, "id"))

    elif proto == Protocol.UART:
        key_title = "Длина"
        note = "группировка по длине payload (байт)"
        for rec in frames:
            ln = str(rec.fields.get("len", "")).strip() or str(len(rec.payload_hex) // 2)
            key = f"len={ln}"
            detail = rec.direction or "—"
            if rec.payload_hex:
                detail += f"  {rec.payload_hex[:16]}"
            items.append((key, 1, detail, ln, "id"))

    elif proto == Protocol.MAP_MB:
        key_title = "Адрес"
        for rec in frames:
            addr = str(rec.fields.get("addr", "")).strip()
            if not addr:
                continue
            typ = str(rec.fields.get("type", ""))
            val = str(rec.fields.get("value", ""))[:40]
            detail = f"{typ}: {val}" if typ else val
            items.append((addr, 1, detail, addr, "id"))

    elif proto == Protocol.MAP_I2C:
        key_title = "Смещение"
        for rec in frames:
            off = str(rec.fields.get("offset", "")).strip()
            if not off:
                continue
            ln = str(rec.fields.get("len", ""))
            detail = f"len={ln}" if ln else ""
            if rec.payload_hex:
                detail = (detail + "  " if detail else "") + rec.payload_hex[:16]
            ascii_s = str(rec.fields.get("ascii", "")).strip()
            if ascii_s:
                detail = (detail + "  " if detail else "") + ascii_s[:24]
            items.append((off, 1, detail, off, "id"))

    else:
        # UNKNOWN / прочее — по направлению или сырой префикс
        key_title = "Напр. / вид"
        for rec in frames:
            key = rec.direction or rec.kind or "?"
            detail = rec.raw[:48]
            items.append((key, 1, detail, key, "search"))

    rows = _group(items)
    total = sum(r.count for r in rows)
    parts = [_dir_summary(result.records)]
    errs = _err_count(result.records)
    if errs:
        parts.append(f"ошибок: {errs}")
    if not frames:
        parts.append("нет кадров")
    summary = "  ·  ".join(p for p in parts if p)

    return ProtocolStats(
        protocol=proto,
        key_title=key_title,
        total_hits=total,
        unique=len(rows),
        rows=rows,
        note=note,
        summary=summary,
    )


# совместимость со старым именем
def build_can_stats(
    result: ParseResult,
    *,
    dbc_names: dict[int, str] | None = None,
) -> ProtocolStats | None:
    if result.protocol not in (Protocol.CAN, Protocol.MAP_CAN, Protocol.OBD):
        return None
    return build_protocol_stats(result, dbc_names=dbc_names)
