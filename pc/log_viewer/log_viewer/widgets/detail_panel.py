"""Деталь выбранного кадра: hex dump + декодеры. Клик по ASCII↔RTU."""
from __future__ import annotations

from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QFont, QMouseEvent, QAction, QKeySequence, QPalette
from PySide6.QtWidgets import QPlainTextEdit, QApplication, QMenu

from ..colors import COLORS, DETAIL_PANEL_STYLE
from ..parsers.base import LogRecord, Protocol
from ..decoders import decode_record
from ..decoders.can_dbc import DbcDatabase
from ..model import format_hex_dump, hex_to_ascii, hex_to_rtu


class DetailPanel(QPlainTextEdit):
    textToSearch = Signal(str)

    def __init__(self, parent=None):
        super().__init__(parent)
        self.setReadOnly(True)
        self.setMaximumBlockCount(800)
        self.setTextInteractionFlags(
            Qt.TextSelectableByMouse | Qt.TextSelectableByKeyboard
        )
        font = QFont("Consolas", 10)
        if not font.exactMatch():
            font = QFont("Courier New", 10)
        self.setFont(font)
        self.setStyleSheet(DETAIL_PANEL_STYLE)
        pal = self.palette()
        pal.setColor(QPalette.ColorRole.Base, COLORS.terminal_bg)
        pal.setColor(QPalette.ColorRole.Text, COLORS.terminal_text)
        pal.setColor(QPalette.ColorRole.PlaceholderText, COLORS.terminal_placeholder)
        self.setPalette(pal)
        self.setPlaceholderText("Выберите кадр в таблице…")
        self.setMinimumHeight(140)
        self.setToolTip(
            "Выделите текст → Ctrl+C копировать, Ctrl+Shift+F — в поиск.\n"
            "Клик по ASCII/RTU — переключить вид."
        )
        self._protocol = Protocol.UNKNOWN
        self._dbc: DbcDatabase | None = None
        self._rec: LogRecord | None = None
        self._pair_info = ""
        self._ascii_as_rtu = False
        self._payload_line = -1
        self._partner: LogRecord | None = None

        act_copy = QAction("Копировать", self)
        act_copy.setShortcut(QKeySequence.Copy)
        act_copy.triggered.connect(self.copy)
        self.addAction(act_copy)

        act_search = QAction("В поиск", self)
        act_search.triggered.connect(self._selection_to_search)
        self.addAction(act_search)

        self.setContextMenuPolicy(Qt.CustomContextMenu)
        self.customContextMenuRequested.connect(self._context_menu)

    def set_context(self, protocol: Protocol, dbc: DbcDatabase | None = None) -> None:
        self._protocol = protocol
        self._dbc = dbc

    def set_ascii_rtu_mode(self, as_rtu: bool) -> None:
        if self._ascii_as_rtu == as_rtu:
            return
        self._ascii_as_rtu = as_rtu
        if self._rec is not None:
            self.show_record(self._rec, pair_info=self._pair_info, partner=self._partner)

    def show_record(
        self,
        rec: LogRecord | None,
        *,
        pair_info: str = "",
        partner: LogRecord | None = None,
    ) -> None:
        self._rec = rec
        self._pair_info = pair_info
        self._partner = partner
        self._payload_line = -1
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
            partner=partner,
        )
        if decoded:
            lines.extend(decoded)
            lines.append("")

        if rec.payload_hex:
            lines.append("Hex dump:")
            lines.append(format_hex_dump(
                rec.payload_hex, ascii_as_rtu=self._ascii_as_rtu,
            ))
            lines.append("")
            if self._ascii_as_rtu:
                label = f"RTU: {hex_to_rtu(rec.payload_hex)}  «клик → ASCII»"
            else:
                label = f"ASCII: {hex_to_ascii(rec.payload_hex)}  «клик → RTU»"
            self._payload_line = len(lines)
            lines.append(label)
        elif not rec.is_marker:
            lines.append("(нет полезной нагрузки)")
        self.setPlainText("\n".join(lines))

    def _selected_or_line(self) -> str:
        cursor = self.textCursor()
        text = cursor.selectedText().replace("\u2029", "\n").strip()
        if text:
            return text
        # без выделения — текущая строка
        return cursor.block().text().strip()

    def _selection_to_search(self) -> None:
        text = self._selected_or_line()
        if text:
            # убрать подсказки «клик → …»
            for tip in ("  «клик → ASCII»", "  «клик → RTU»"):
                if text.endswith(tip):
                    text = text[: -len(tip)].strip()
            if text.startswith("ASCII:"):
                text = text[6:].strip()
            elif text.startswith("RTU:"):
                text = text[4:].strip()
            self.textToSearch.emit(text)
            QApplication.clipboard().setText(text)

    def _context_menu(self, pos) -> None:
        menu = QMenu(self)
        menu.addAction("Копировать", self.copy)
        menu.addAction("Копировать всё", lambda: QApplication.clipboard().setText(self.toPlainText()))
        menu.addSeparator()
        menu.addAction("В поиск", self._selection_to_search)
        menu.exec(self.mapToGlobal(pos))

    def mousePressEvent(self, event: QMouseEvent) -> None:
        if event.button() == Qt.LeftButton and self._rec and self._rec.payload_hex:
            pos = event.position().toPoint() if hasattr(event, "position") else event.pos()
            cursor = self.cursorForPosition(pos)
            text = cursor.block().text().lstrip()
            # переключение ASCII/RTU только без выделения (простой клик по метке)
            if not self.textCursor().hasSelection() and (
                text.startswith("ASCII:") or text.startswith("RTU:")
            ):
                self._ascii_as_rtu = not self._ascii_as_rtu
                self.show_record(self._rec, pair_info=self._pair_info, partner=self._partner)
                parent = self.window()
                if hasattr(parent, "sync_ascii_rtu_from_detail"):
                    parent.sync_ascii_rtu_from_detail(self._ascii_as_rtu)
                event.accept()
                return
        super().mousePressEvent(event)
