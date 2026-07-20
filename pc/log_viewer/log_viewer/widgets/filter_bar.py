"""Панель фильтров."""
from __future__ import annotations

from PySide6.QtCore import Signal
from PySide6.QtWidgets import (
    QWidget, QHBoxLayout, QLabel, QLineEdit, QComboBox, QCheckBox,
)

from ..parsers.base import Protocol

_MAP_PROTOCOLS = frozenset({Protocol.MAP_MB, Protocol.MAP_I2C, Protocol.MAP_CAN})


class FilterBar(QWidget):
    textChanged = Signal(str)
    directionChanged = Signal(str)
    idChanged = Signal(str)
    errorsToggled = Signal(bool)

    def __init__(self, parent=None):
        super().__init__(parent)
        layout = QHBoxLayout(self)
        layout.setContentsMargins(0, 0, 0, 0)

        layout.addWidget(QLabel("Поиск:"))
        self.search = QLineEdit()
        self.search.setPlaceholderText("текст / hex…")
        self.search.setClearButtonEnabled(True)
        self.search.textChanged.connect(self.textChanged.emit)
        layout.addWidget(self.search, stretch=2)

        self._dir_label = QLabel("Напр.:")
        layout.addWidget(self._dir_label)
        self.direction = QComboBox()
        self.direction.addItem("Все", "all")
        self.direction.addItem("TX", "TX")
        self.direction.addItem("RX", "RX")
        self.direction.currentIndexChanged.connect(self._on_dir)
        layout.addWidget(self.direction)

        layout.addWidget(QLabel("ID:"))
        self.id_edit = QLineEdit()
        self.id_edit.setPlaceholderText("7E0, 7E8, 100-1FF")
        self.id_edit.setMinimumWidth(160)
        self.id_edit.setMaximumWidth(260)
        self.id_edit.setClearButtonEnabled(True)
        self.id_edit.setToolTip(
            "Один или несколько ID (hex), через запятую.\n"
            "Диапазон: 7E0-7E8. Префикс 0x необязателен."
        )
        self.id_edit.textChanged.connect(self.idChanged.emit)
        layout.addWidget(self.id_edit)

        self.errors = QCheckBox("Только ошибки")
        self.errors.toggled.connect(self.errorsToggled.emit)
        layout.addWidget(self.errors)

    def _on_dir(self) -> None:
        self.directionChanged.emit(self.direction.currentData())

    def focus_search(self) -> None:
        self.search.setFocus()
        self.search.selectAll()

    def set_search_text(self, text: str, *, focus: bool = True) -> None:
        self.search.setText(text)
        if focus:
            self.search.setFocus()
            self.search.selectAll()

    def search_text(self) -> str:
        return self.search.text()

    def set_id_text(self, text: str) -> None:
        self.id_edit.setText(text)

    def id_text(self) -> str:
        return self.id_edit.text()

    def set_protocol_chrome(self, protocol: Protocol) -> None:
        """Скрыть фильтр направления для карт регистров / CANMAP."""
        is_map = protocol in _MAP_PROTOCOLS
        self._dir_label.setVisible(not is_map)
        self.direction.setVisible(not is_map)
        if is_map and self.direction.currentData() != "all":
            self.direction.setCurrentIndex(0)
