"""Делегат: ячейка открывается как read-only QLineEdit — можно выделять и копировать текст."""
from __future__ import annotations

from PySide6.QtCore import Qt, QEvent
from PySide6.QtGui import QPalette, QPainter
from PySide6.QtWidgets import (
    QStyledItemDelegate,
    QLineEdit,
    QWidget,
    QStyle,
    QStyleOptionViewItem,
)

from ..colors import COLORS


class SelectableCellDelegate(QStyledItemDelegate):
    def paint(
        self,
        painter: QPainter,
        option: QStyleOptionViewItem,
        index,
    ) -> None:
        opt = QStyleOptionViewItem(option)
        self.initStyleOption(opt, index)
        selected = bool(opt.state & QStyle.StateFlag.State_Selected)
        hover = bool(opt.state & QStyle.StateFlag.State_MouseOver) and not selected
        if selected or hover:
            opt.palette.setColor(QPalette.ColorRole.Text, COLORS.table_text)
            opt.palette.setColor(QPalette.ColorRole.HighlightedText, COLORS.selection_text)
        super().paint(painter, opt, index)

    def createEditor(self, parent: QWidget, option, index) -> QWidget:
        ed = QLineEdit(parent)
        ed.setReadOnly(True)
        ed.setFrame(False)
        ed.setStyleSheet(
            "QLineEdit {"
            "  background: #0A0A0A;"
            "  color: #FFFFFF;"
            "  selection-background-color: #1A56DB;"
            "  selection-color: #FFFFFF;"
            "}"
        )
        text = index.data(Qt.DisplayRole)
        ed.setText("" if text is None else str(text))
        ed.setCursorPosition(0)
        return ed

    def setEditorData(self, editor: QWidget, index) -> None:
        if isinstance(editor, QLineEdit):
            text = index.data(Qt.DisplayRole)
            editor.setText("" if text is None else str(text))

    def setModelData(self, editor: QWidget, model, index) -> None:
        # только просмотр — не пишем в модель
        return

    def updateEditorGeometry(self, editor: QWidget, option, index) -> None:
        editor.setGeometry(option.rect)

    def eventFilter(self, editor: QWidget, event: QEvent) -> bool:
        # Esc / клик вне — закрыть редактор
        if event.type() == QEvent.Type.KeyPress and hasattr(event, "key"):
            if event.key() == Qt.Key_Escape:
                self.closeEditor.emit(editor, QStyledItemDelegate.NoHint)
                return True
        return super().eventFilter(editor, event)
