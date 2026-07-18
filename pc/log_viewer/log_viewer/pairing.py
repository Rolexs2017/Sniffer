"""Связка кадров запрос → ответ (Modbus / OBD)."""
from __future__ import annotations

import re
from .parsers.base import LogRecord, ParseResult, Protocol


def _func_code(func: str) -> str:
    """'RD_Hld/03' → '03'; '03' → '03'."""
    m = re.search(r"/([0-9A-Fa-f]{2})\b", func)
    if m:
        return m.group(1).upper()
    m = re.search(r"\b([0-9A-Fa-f]{2})\b", func)
    return m.group(1).upper() if m else func.strip().upper()


def _can_id_int(val: str) -> int | None:
    try:
        return int(str(val).strip(), 0)
    except (TypeError, ValueError):
        return None


def _obd_response_ids(req_id: int) -> set[int]:
    """Типичные ECU-ответы на запрос."""
    out: set[int] = set()
    if req_id == 0x7DF:
        # functional: 7E8…7EF
        out.update(range(0x7E8, 0x7F0))
    elif 0x7E0 <= req_id <= 0x7E7:
        out.add(req_id + 8)
    else:
        out.add(req_id)
    return out


def build_pairs(result: ParseResult) -> dict[int, int]:
    """
    Возвращает словарь record_index → partner_index (двусторонний).
    """
    pairs: dict[int, int] = {}
    records = result.records
    if result.protocol == Protocol.MODBUS:
        _pair_modbus(records, pairs)
    elif result.protocol == Protocol.OBD:
        _pair_obd(records, pairs)
    return pairs


def _pair_modbus(records: list[LogRecord], pairs: dict[int, int]) -> None:
    n = len(records)
    for i, rec in enumerate(records):
        if rec.kind != "frame" or rec.direction != "TX":
            continue
        if i in pairs:
            continue
        slave = str(rec.fields.get("slave", ""))
        fcode = _func_code(str(rec.fields.get("func", "")))
        for j in range(i + 1, min(i + 40, n)):
            other = records[j]
            if other.kind != "frame":
                continue
            if other.direction not in ("RX", "BAD"):
                if other.direction == "TX":
                    break  # следующий запрос — пары нет
                continue
            if str(other.fields.get("slave", "")) != slave:
                continue
            of = _func_code(str(other.fields.get("func", "")))
            # exception response: func = request|0x80
            if of != fcode and of != f"{int(fcode, 16) | 0x80:02X}":
                continue
            pairs[i] = j
            pairs[j] = i
            break


def _pair_obd(records: list[LogRecord], pairs: dict[int, int]) -> None:
    n = len(records)
    for i, rec in enumerate(records):
        if rec.kind != "frame" or rec.direction != "TX":
            continue
        if i in pairs:
            continue
        req_id = _can_id_int(str(rec.fields.get("id", "")))
        if req_id is None:
            continue
        expect = _obd_response_ids(req_id)
        req_pid = str(rec.fields.get("pid", "")).upper().lstrip("0X")
        req_svc = str(rec.fields.get("svc", "")).upper().lstrip("0X")
        for j in range(i + 1, min(i + 60, n)):
            other = records[j]
            if other.kind != "frame":
                continue
            if other.direction == "TX":
                break
            if other.direction not in ("RX", "ISOTP"):
                continue
            oid = _can_id_int(str(other.fields.get("id", "")))
            if oid is None or oid not in expect:
                continue
            # если есть pid — сверить (ответ svc = req+0x40)
            opid = str(other.fields.get("pid", "")).upper().lstrip("0X")
            osvc = str(other.fields.get("svc", "")).upper().lstrip("0X")
            if req_pid and opid and opid != req_pid:
                continue
            if req_svc and osvc:
                try:
                    if int(osvc, 16) != (int(req_svc, 16) + 0x40) and osvc != req_svc:
                        # UDS positive = req|0x40; allow DID responses without strict check
                        if "did" not in {k.lower() for k in other.fields}:
                            continue
                except ValueError:
                    pass
            pairs[i] = j
            pairs[j] = i
            break
