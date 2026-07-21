"""Палитра log viewer — тёмные таблицы, терминальная панель деталей."""
from __future__ import annotations

from dataclasses import dataclass

from PySide6.QtGui import QColor


@dataclass(frozen=True)
class AppColors:
    # Текст в тёмных таблицах
    table_text: QColor
    table_err: QColor
    table_mark: QColor

    # Фон таблицы
    table_bg: QColor
    table_alt_bg: QColor
    table_header_bg: QColor
    table_grid: QColor

    # Подсветка пары TX↔RX
    pair_bg: QColor
    pair_sel_bg: QColor

    # Интерактив таблицы
    hover_bg: QColor
    selection_bg: QColor
    selection_text: QColor
    file_list_sel_bg: QColor

    # Панель деталей (терминал)
    terminal_bg: QColor
    terminal_text: QColor
    terminal_placeholder: QColor


COLORS = AppColors(
    table_text=QColor(0xFF, 0xFF, 0xFF),
    table_err=QColor(0xFC, 0xA5, 0xA5),
    table_mark=QColor(0xFD, 0xE6, 0x8A),
    table_bg=QColor(0x0A, 0x0A, 0x0A),
    table_alt_bg=QColor(0x14, 0x14, 0x14),
    table_header_bg=QColor(0x1A, 0x1A, 0x1A),
    table_grid=QColor(0x2A, 0x2A, 0x2A),
    pair_bg=QColor(0x15, 0x20, 0x30),
    pair_sel_bg=QColor(0x1E, 0x2D, 0x45),
    hover_bg=QColor(0x2A, 0x2A, 0x2A),
    selection_bg=QColor(0x1A, 0x56, 0xDB),
    selection_text=QColor(0xFF, 0xFF, 0xFF),
    file_list_sel_bg=QColor(0x1E, 0x2D, 0x45),
    terminal_bg=QColor(0x0A, 0x0A, 0x0A),
    terminal_text=QColor(0x00, 0xFF, 0x00),
    terminal_placeholder=QColor(0x00, 0xAA, 0x00),
)


TABLE_VIEW_STYLE = """
QTableView {
    background-color: #0A0A0A;
    color: #FFFFFF;
    alternate-background-color: #141414;
    gridline-color: #2A2A2A;
    selection-background-color: #1A56DB;
    selection-color: #FFFFFF;
    outline: none;
}
QTableView::item:hover {
    background-color: #2A2A2A;
    color: #FFFFFF;
}
QTableView::item:selected {
    background-color: #1A56DB;
    color: #FFFFFF;
}
QTableView::item:selected:hover {
    background-color: #1648C0;
    color: #FFFFFF;
}
QHeaderView::section {
    background-color: #1A1A1A;
    color: #FFFFFF;
    border: 1px solid #2A2A2A;
    padding: 4px 6px;
}
"""

STATS_TABLE_STYLE = """
QTableWidget {
    background-color: #0A0A0A;
    color: #FFFFFF;
    gridline-color: #2A2A2A;
    selection-background-color: #1A56DB;
    selection-color: #FFFFFF;
}
QTableWidget::item:hover {
    background-color: #2A2A2A;
    color: #FFFFFF;
}
QTableWidget::item:selected {
    background-color: #1A56DB;
    color: #FFFFFF;
}
QHeaderView::section {
    background-color: #1A1A1A;
    color: #FFFFFF;
    border: 1px solid #2A2A2A;
    padding: 4px 6px;
}
"""

DETAIL_PANEL_STYLE = """
QPlainTextEdit {
    background-color: #0A0A0A;
    color: #00FF00;
    border: 1px solid #1F2937;
    selection-background-color: #006600;
    selection-color: #00FF00;
}
"""
