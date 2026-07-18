"""Делегат: ячейка открывается как read-only QLineEdit — можно выделять и копировать текст."""
from __future__ import annotations

from PySide6.QtCore import Qt, QEvent
from PySide6.QtWidgets import QStyledItemDelegate, QLineEdit, QWidget


class SelectableCellDelegate(QStyledItemDelegate):
    def createEditor(self, parent: QWidget, option, index) -> QWidget:
        ed = QLineEdit(parent)
        ed.setReadOnly(True)
        ed.setFrame(False)
        ed.setStyleSheet("QLineEdit { background: palette(base); selection-background-color: palette(highlight); }")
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
