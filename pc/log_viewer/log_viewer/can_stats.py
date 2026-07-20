"""Статистика CAN / CANMAP по идентификаторам."""
from __future__ import annotations

from dataclasses import dataclass

from .id_filter import record_can_id
from .parsers.base import ParseResult, Protocol


@dataclass
class IdStat:
    can_id: int
    count: int
    share: float  # 0..1
    ext: str = ""
    sample_hex: str = ""
    dbc_name: str = ""


@dataclass
class CanStats:
    protocol: Protocol
    total_hits: int
    unique: int
    rows: list[IdStat]


def build_can_stats(result: ParseResult, *, dbc_names: dict[int, str] | None = None) -> CanStats | None:
    if result.protocol not in (Protocol.CAN, Protocol.MAP_CAN, Protocol.OBD):
        return None

    counts: dict[int, int] = {}
    meta: dict[int, tuple[str, str]] = {}  # ext, sample

    for rec in result.records:
        if rec.kind != "frame":
            continue
        cid = record_can_id(rec.fields)
        if cid is None:
            continue
        cid &= 0x1FFFFFFF
        # CANMAP: поле n — число наблюдений на шине
        if result.protocol == Protocol.MAP_CAN and "n" in rec.fields:
            try:
                n = max(1, int(str(rec.fields["n"])))
            except ValueError:
                n = 1
        else:
            n = 1
        counts[cid] = counts.get(cid, 0) + n
        if cid not in meta:
            meta[cid] = (
                str(rec.fields.get("ext", "")),
                rec.payload_hex[:16],
            )

    if not counts:
        return CanStats(result.protocol, 0, 0, [])

    total = sum(counts.values())
    rows: list[IdStat] = []
    names = dbc_names or {}
    for cid, cnt in sorted(counts.items(), key=lambda kv: (-kv[1], kv[0])):
        ext, sample = meta.get(cid, ("", ""))
        rows.append(IdStat(
            can_id=cid,
            count=cnt,
            share=(cnt / total) if total else 0.0,
            ext=ext,
            sample_hex=sample,
            dbc_name=names.get(cid, ""),
        ))
    return CanStats(result.protocol, total, len(rows), rows)
