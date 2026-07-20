"""Диалог статистики CAN ID + heatmap частоты."""
from __future__ import annotations

from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QColor, QBrush
from PySide6.QtWidgets import (
    QDialog, QVBoxLayout, QHBoxLayout, QLabel, QTableWidget,
    QTableWidgetItem, QPushButton, QHeaderView, QAbstractItemView,
)

from ..can_stats import CanStats


def _heat(share: float) -> QColor:
    """От светло-серого к насыщенному teal по доле."""
    t = max(0.0, min(1.0, share ** 0.5))
    r = int(230 - 140 * t)
    g = int(235 - 40 * t)
    b = int(240 - 20 * t)
    # акцент: чем чаще — тем зеленее
    g = int(200 + 40 * t)
    r = int(210 - 120 * t)
    b = int(210 - 80 * t)
    return QColor(r, g, b)


class CanStatsDialog(QDialog):
    filterIdRequested = Signal(str)

    def __init__(self, stats: CanStats, parent=None):
        super().__init__(parent)
        self.setWindowTitle("Статистика CAN")
        self.resize(640, 480)
        self._stats = stats

        layout = QVBoxLayout(self)
        proto = stats.protocol.value
        layout.addWidget(QLabel(
            f"<b>{proto}</b> — уникальных ID: <b>{stats.unique}</b>, "
            f"сумма счётчиков: <b>{stats.total_hits}</b>"
            + (" (поле n для CANMAP)" if proto == "CANMAP" else "")
        ))

        self.table = QTableWidget(0, 6)
        self.table.setHorizontalHeaderLabels(
            ["ID", "n", "%", "Heat", "EXT", "DBC / данные"]
        )
        self.table.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.table.setSelectionMode(QAbstractItemView.SingleSelection)
        self.table.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.table.verticalHeader().setVisible(False)
        self.table.horizontalHeader().setSectionResizeMode(5, QHeaderView.Stretch)
        self.table.doubleClicked.connect(self._apply_selected)
        layout.addWidget(self.table, stretch=1)

        max_share = max((r.share for r in stats.rows), default=1.0) or 1.0
        self.table.setRowCount(len(stats.rows))
        for i, row in enumerate(stats.rows):
            id_item = QTableWidgetItem(f"0x{row.can_id:X}")
            id_item.setData(Qt.UserRole, row.can_id)
            n_item = QTableWidgetItem(str(row.count))
            n_item.setTextAlignment(Qt.AlignRight | Qt.AlignVCenter)
            pct_item = QTableWidgetItem(f"{100.0 * row.share:.1f}")
            pct_item.setTextAlignment(Qt.AlignRight | Qt.AlignVCenter)
            heat = QTableWidgetItem("█" * max(1, int(round(20 * row.share / max_share))))
            heat.setForeground(QBrush(QColor(20, 90, 60)))
            heat.setBackground(QBrush(_heat(row.share / max_share)))
            ext_item = QTableWidgetItem(row.ext)
            note = row.dbc_name or row.sample_hex
            note_item = QTableWidgetItem(note)
            for col, item in enumerate((id_item, n_item, pct_item, heat, ext_item, note_item)):
                self.table.setItem(i, col, item)

        self.table.resizeColumnsToContents()

        buttons = QHBoxLayout()
        btn_filter = QPushButton("Фильтр по выбранному ID")
        btn_filter.clicked.connect(self._apply_selected)
        btn_top = QPushButton("Топ‑10 в фильтр")
        btn_top.clicked.connect(self._apply_top10)
        btn_close = QPushButton("Закрыть")
        btn_close.clicked.connect(self.accept)
        buttons.addWidget(btn_filter)
        buttons.addWidget(btn_top)
        buttons.addStretch(1)
        buttons.addWidget(btn_close)
        layout.addLayout(buttons)

    def _selected_id_hex(self) -> str | None:
        rows = self.table.selectionModel().selectedRows()
        if not rows:
            cur = self.table.currentRow()
            if cur < 0:
                return None
            item = self.table.item(cur, 0)
        else:
            item = self.table.item(rows[0].row(), 0)
        if not item:
            return None
        cid = item.data(Qt.UserRole)
        if isinstance(cid, int):
            return f"0x{cid:X}"
        return item.text()

    def _apply_selected(self) -> None:
        hx = self._selected_id_hex()
        if hx:
            self.filterIdRequested.emit(hx)
            self.accept()

    def _apply_top10(self) -> None:
        top = self._stats.rows[:10]
        if not top:
            return
        text = ",".join(f"0x{r.can_id:X}" for r in top)
        self.filterIdRequested.emit(text)
        self.accept()
