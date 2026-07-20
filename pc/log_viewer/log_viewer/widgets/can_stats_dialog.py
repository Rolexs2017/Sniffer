"""Диалог статистики протокола + heatmap частоты."""
from __future__ import annotations

from PySide6.QtCore import Qt, Signal
from PySide6.QtGui import QColor, QBrush
from PySide6.QtWidgets import (
    QDialog, QVBoxLayout, QHBoxLayout, QLabel, QTableWidget,
    QTableWidgetItem, QPushButton, QHeaderView, QAbstractItemView,
)

from ..can_stats import ProtocolStats, StatRow


def _heat(share: float) -> QColor:
    t = max(0.0, min(1.0, share ** 0.5))
    r = int(210 - 120 * t)
    g = int(200 + 40 * t)
    b = int(210 - 80 * t)
    return QColor(r, g, b)


class CanStatsDialog(QDialog):
    """Имя сохранено для совместимости; работает для любого ProtocolStats."""

    filterIdRequested = Signal(str)  # legacy: только текст → ID-фильтр
    filterRequested = Signal(str, str)  # text, target (id|search)

    def __init__(self, stats: ProtocolStats, parent=None):
        super().__init__(parent)
        self.setWindowTitle(f"Статистика — {stats.protocol.value}")
        self.resize(680, 500)
        self._stats = stats

        layout = QVBoxLayout(self)
        head = (
            f"<b>{stats.protocol.value}</b> — "
            f"уникальных ({stats.key_title}): <b>{stats.unique}</b>, "
            f"сумма: <b>{stats.total_hits}</b>"
        )
        if stats.note:
            head += f"<br><span style='color:#666'>{stats.note}</span>"
        if stats.summary:
            head += f"<br>{stats.summary}"
        layout.addWidget(QLabel(head))

        self.table = QTableWidget(0, 5)
        self.table.setHorizontalHeaderLabels(
            [stats.key_title, "n", "%", "Heat", "Детали"]
        )
        self.table.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.table.setSelectionMode(QAbstractItemView.SingleSelection)
        self.table.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.table.verticalHeader().setVisible(False)
        self.table.horizontalHeader().setSectionResizeMode(4, QHeaderView.Stretch)
        self.table.doubleClicked.connect(self._apply_selected)
        layout.addWidget(self.table, stretch=1)

        max_share = max((r.share for r in stats.rows), default=1.0) or 1.0
        self.table.setRowCount(len(stats.rows))
        for i, row in enumerate(stats.rows):
            key_item = QTableWidgetItem(row.key)
            key_item.setData(Qt.UserRole, row)
            n_item = QTableWidgetItem(str(row.count))
            n_item.setTextAlignment(Qt.AlignRight | Qt.AlignVCenter)
            pct_item = QTableWidgetItem(f"{100.0 * row.share:.1f}")
            pct_item.setTextAlignment(Qt.AlignRight | Qt.AlignVCenter)
            heat = QTableWidgetItem(
                "█" * max(1, int(round(20 * row.share / max_share)))
            )
            heat.setForeground(QBrush(QColor(20, 90, 60)))
            heat.setBackground(QBrush(_heat(row.share / max_share)))
            detail_item = QTableWidgetItem(row.detail)
            for col, item in enumerate((key_item, n_item, pct_item, heat, detail_item)):
                self.table.setItem(i, col, item)

        self.table.resizeColumnsToContents()

        buttons = QHBoxLayout()
        btn_filter = QPushButton("Фильтр по выбранному")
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

    def _selected_row(self) -> StatRow | None:
        rows = self.table.selectionModel().selectedRows()
        idx = rows[0].row() if rows else self.table.currentRow()
        if idx < 0:
            return None
        item = self.table.item(idx, 0)
        if not item:
            return None
        data = item.data(Qt.UserRole)
        return data if isinstance(data, StatRow) else None

    def _emit_filter(self, text: str, target: str) -> None:
        self.filterRequested.emit(text, target)
        if target == "id":
            self.filterIdRequested.emit(text)
        self.accept()

    def _apply_selected(self) -> None:
        row = self._selected_row()
        if row:
            self._emit_filter(row.filter_text, row.filter_target)

    def _apply_top10(self) -> None:
        top = self._stats.rows[:10]
        if not top:
            return
        target = top[0].filter_target
        if target == "search":
            text = top[0].filter_text
        else:
            text = ",".join(r.filter_text for r in top)
        self._emit_filter(text, target)
