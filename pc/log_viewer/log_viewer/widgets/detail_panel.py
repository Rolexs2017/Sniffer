"""Деталь выбранного кадра: hex dump + декодеры."""
from __future__ import annotations

from PySide6.QtGui import QFont
from PySide6.QtWidgets import QPlainTextEdit

from ..model import format_hex_dump, hex_to_ascii
from ..parsers.base import LogRecord, Protocol
from ..decoders import decode_record
from ..decoders.can_dbc import DbcDatabase


class DetailPanel(QPlainTextEdit):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setReadOnly(True)
        self.setMaximumBlockCount(800)
        font = QFont("Consolas", 10)
        if not font.exactMatch():
            font = QFont("Courier New", 10)
        self.setFont(font)
        self.setPlaceholderText("Выберите кадр в таблице…")
        self.setMinimumHeight(140)
        self._protocol = Protocol.UNKNOWN
        self._dbc: DbcDatabase | None = None

    def set_context(self, protocol: Protocol, dbc: DbcDatabase | None = None) -> None:
        self._protocol = protocol
        self._dbc = dbc

    def show_record(
        self,
        rec: LogRecord | None,
        *,
        pair_info: str = "",
    ) -> None:
        if rec is None:
            self.clear()
            return
        lines = [
            f"Строка {rec.line_no}  |  {rec.kind}  |  {rec.direction or '—'}",
            rec.raw,
            "",
        ]
        if rec.fields:
            for k, v in rec.fields.items():
                if k == "label":
                    continue
                lines.append(f"  {k}: {v}")
            lines.append("")

        decoded = decode_record(
            self._protocol,
            rec,
            dbc=self._dbc,
            pair_info=pair_info,
        )
        if decoded:
            lines.extend(decoded)
            lines.append("")

        if rec.payload_hex:
            lines.append("Hex dump:")
            lines.append(format_hex_dump(rec.payload_hex))
            lines.append("")
            lines.append(f"ASCII: {hex_to_ascii(rec.payload_hex)}")
        elif not rec.is_marker:
            lines.append("(нет полезной нагрузки)")
        self.setPlainText("\n".join(lines))
