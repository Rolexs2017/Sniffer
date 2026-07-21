"""Модель таблицы логов и прокси-фильтр."""
from __future__ import annotations

import re

from PySide6.QtCore import QAbstractTableModel, QModelIndex, Qt, QSortFilterProxyModel
from PySide6.QtGui import QBrush

from .colors import COLORS
from .parsers.base import LogRecord, ParseResult, Protocol
from .pairing import build_pairs

# (key, заголовок)
COLUMNS: dict[Protocol, list[tuple[str, str]]] = {
    Protocol.CAN: [
        ("line", "№"),
        ("dir", "Напр."),
        ("id", "ID"),
        ("ext", "EXT"),
        ("rtr", "RTR"),
        ("dlc", "DLC"),
        ("data", "Данные"),
        ("decode", "Декод"),
    ],
    Protocol.MODBUS: [
        ("line", "№"),
        ("pair", "↔"),
        ("dir", "Напр."),
        ("slave", "Slave"),
        ("func", "Функция"),
        ("status", "Статус"),
        ("data", "Данные"),
        ("decode", "Декод"),
    ],
    Protocol.UART: [
        ("line", "№"),
        ("dir", "Напр."),
        ("len", "Длина"),
        ("data", "Hex"),
        ("ascii", "ASCII"),
    ],
    Protocol.I2C: [
        ("line", "№"),
        ("dir", "Напр."),
        ("adr", "Адрес"),
        ("ack", "ACK"),
        ("len", "Длина"),
        ("data", "Данные"),
    ],
    Protocol.OBD: [
        ("line", "№"),
        ("pair", "↔"),
        ("dir", "Напр."),
        ("id", "ID"),
        ("svc", "Svc"),
        ("pid", "PID"),
        ("decoded", "В логе"),
        ("decode", "Декод"),
        ("data", "Данные"),
    ],
    Protocol.MAP_MB: [
        ("line", "№"),
        ("type", "Тип"),
        ("addr", "Адрес"),
        ("value", "Значение"),
    ],
    Protocol.MAP_I2C: [
        ("line", "№"),
        ("offset", "Смещ."),
        ("data", "Hex"),
        ("ascii", "ASCII"),
    ],
    Protocol.MAP_CAN: [
        ("line", "№"),
        ("id", "ID"),
        ("ext", "EXT"),
        ("rtr", "RTR"),
        ("n", "n"),
        ("dlc", "DLC"),
        ("data", "Данные"),
        ("decode", "Декод"),
    ],
    Protocol.UNKNOWN: [
        ("line", "№"),
        ("raw", "Строка"),
    ],
}

_ADDR_KEYS = frozenset({"adr", "slave"})


def parse_address_value(val: str) -> int | None:
    s = str(val).strip()
    if not s:
        return None
    try:
        if s.lower().startswith("0x"):
            return int(s, 16)
        if re.fullmatch(r"\d+", s):
            return int(s, 10)
        if re.fullmatch(r"[0-9A-Fa-f]+", s):
            return int(s, 16)
        return int(s, 0)
    except ValueError:
        return None


def format_address(val: str, as_hex: bool) -> str:
    n = parse_address_value(val)
    if n is None:
        return str(val)
    if as_hex:
        return f"0x{n:02X}" if n <= 0xFF else f"0x{n:X}"
    return str(n)


def hex_to_ascii(hex_str: str) -> str:
    hx = "".join(c for c in hex_str if c in "0123456789abcdefABCDEF")
    if len(hx) % 2:
        hx = hx[:-1]
    out = []
    for i in range(0, len(hx), 2):
        b = int(hx[i : i + 2], 16)
        out.append(chr(b) if 32 <= b < 127 else ".")
    return "".join(out)


def hex_to_rtu(hex_str: str) -> str:
    """Бинарный вид RTU: байты через пробел (48 65 6C …)."""
    hx = "".join(c for c in hex_str if c in "0123456789abcdefABCDEF").upper()
    if len(hx) % 2:
        hx = hx[:-1]
    if not hx:
        return ""
    return " ".join(hx[i : i + 2] for i in range(0, len(hx), 2))


def format_hex_dump(hex_str: str, width: int = 16, *, ascii_as_rtu: bool = False) -> str:
    hx = "".join(c for c in hex_str if c in "0123456789abcdefABCDEF").upper()
    if len(hx) % 2:
        hx = hx[:-1]
    if not hx:
        return "(пусто)"
    lines = []
    for off in range(0, len(hx) // 2, width):
        chunk = hx[off * 2 : (off + width) * 2]
        bytes_list = [chunk[i : i + 2] for i in range(0, len(chunk), 2)]
        hex_part = " ".join(bytes_list)
        if ascii_as_rtu:
            side = " ".join(bytes_list)
        else:
            side = hex_to_ascii(chunk)
        lines.append(f"{off:04X}: {hex_part:<{width * 3}} |{side}|")
    return "\n".join(lines)


class LogTableModel(QAbstractTableModel):
    def __init__(self, parent=None):
        super().__init__(parent)
        self._result: ParseResult | None = None
        self._cols: list[tuple[str, str]] = COLUMNS[Protocol.UNKNOWN]
        self._pairs: dict[int, int] = {}
        self._highlight: set[int] = set()
        self._decode_cache: dict[int, str] = {}
        self._ascii_as_rtu = False
        self._addr_as_hex = False

    def set_result(self, result: ParseResult | None) -> None:
        self.beginResetModel()
        self._result = result
        self._pairs = build_pairs(result) if result else {}
        self._highlight = set()
        self._decode_cache = {}
        self._ascii_as_rtu = False
        self._addr_as_hex = False
        if result:
            self._cols = COLUMNS.get(result.protocol, COLUMNS[Protocol.UNKNOWN])
        else:
            self._cols = COLUMNS[Protocol.UNKNOWN]
        self.endResetModel()

    @property
    def ascii_as_rtu(self) -> bool:
        return self._ascii_as_rtu

    @property
    def addr_as_hex(self) -> bool:
        return self._addr_as_hex

    def toggle_ascii_rtu(self) -> bool:
        """ASCII ↔ RTU. True = сейчас RTU."""
        self._ascii_as_rtu = not self._ascii_as_rtu
        if self.rowCount() and self.columnCount():
            # обновить заголовок и ячейки ascii
            self.headerDataChanged.emit(Qt.Horizontal, 0, self.columnCount() - 1)
            left = self.index(0, 0)
            right = self.index(self.rowCount() - 1, self.columnCount() - 1)
            self.dataChanged.emit(left, right, [Qt.DisplayRole, Qt.ToolTipRole])
        return self._ascii_as_rtu

    def toggle_addr_hex(self) -> bool:
        """BIN (dec) ↔ HEX. True = сейчас HEX."""
        self._addr_as_hex = not self._addr_as_hex
        if self.rowCount() and self.columnCount():
            self.headerDataChanged.emit(Qt.Horizontal, 0, self.columnCount() - 1)
            left = self.index(0, 0)
            right = self.index(self.rowCount() - 1, self.columnCount() - 1)
            self.dataChanged.emit(left, right, [Qt.DisplayRole, Qt.ToolTipRole])
        return self._addr_as_hex

    def ascii_column(self) -> int:
        for i, (key, _) in enumerate(self._cols):
            if key == "ascii":
                return i
        return -1

    def addr_column(self) -> int:
        for i, (key, _) in enumerate(self._cols):
            if key in _ADDR_KEYS:
                return i
        return -1

    def is_addr_column(self, col: int) -> bool:
        if 0 <= col < len(self._cols):
            return self._cols[col][0] in _ADDR_KEYS
        return False

    def set_decode_summaries(self, summaries: dict[int, str]) -> None:
        """Краткие строки декода для колонки «Декод»."""
        self._decode_cache = summaries
        if self.rowCount() and self.columnCount():
            left = self.index(0, 0)
            right = self.index(self.rowCount() - 1, self.columnCount() - 1)
            self.dataChanged.emit(left, right, [Qt.DisplayRole])

    def set_pair_highlight(self, rows: set[int]) -> None:
        old = self._highlight
        self._highlight = set(rows)
        touched = old | self._highlight
        for r in touched:
            if 0 <= r < self.rowCount():
                left = self.index(r, 0)
                right = self.index(r, self.columnCount() - 1)
                self.dataChanged.emit(left, right, [Qt.BackgroundRole])

    @property
    def pairs(self) -> dict[int, int]:
        return self._pairs

    @property
    def result(self) -> ParseResult | None:
        return self._result

    def partner_of(self, row: int) -> int | None:
        return self._pairs.get(row)

    def record_at(self, row: int) -> LogRecord | None:
        if not self._result or row < 0 or row >= len(self._result.records):
            return None
        return self._result.records[row]

    def rowCount(self, parent=QModelIndex()) -> int:
        if parent.isValid() or not self._result:
            return 0
        return len(self._result.records)

    def columnCount(self, parent=QModelIndex()) -> int:
        if parent.isValid():
            return 0
        return len(self._cols)

    def headerData(self, section, orientation, role=Qt.DisplayRole):
        if orientation != Qt.Horizontal or not (0 <= section < len(self._cols)):
            return None
        key, title = self._cols[section]
        if role == Qt.DisplayRole:
            if key == "ascii":
                return "RTU" if self._ascii_as_rtu else "ASCII"
            if key in _ADDR_KEYS:
                return "HEX" if self._addr_as_hex else "BIN"
            return title
        if role == Qt.ToolTipRole:
            if key == "ascii":
                return "Клик: переключить ASCII ↔ RTU"
            if key in _ADDR_KEYS:
                return "Клик: переключить BIN ↔ HEX"
        return None

    def data(self, index: QModelIndex, role=Qt.DisplayRole):
        if not index.isValid() or not self._result:
            return None
        row = index.row()
        rec = self._result.records[row]
        key = self._cols[index.column()][0]

        if role == Qt.DisplayRole:
            return self._cell_text(rec, key, row)
        if role == Qt.ForegroundRole:
            return self._fg(rec)
        if role == Qt.BackgroundRole:
            if row in self._highlight:
                return QBrush(
                    COLORS.pair_sel_bg if len(self._highlight) <= 2 else COLORS.pair_bg
                )
            return None
        if role == Qt.UserRole:
            return rec
        if role == Qt.ToolTipRole and key == "pair":
            p = self._pairs.get(row)
            if p is not None:
                return f"Пара: строка {self._result.records[p].line_no}"
        return None

    def _cell_text(self, rec: LogRecord, key: str, row: int) -> str:
        if key == "pair":
            p = self._pairs.get(row)
            if p is None:
                return ""
            return str(self._result.records[p].line_no) if self._result else ""
        if key == "decode":
            return self._decode_cache.get(row, "")

        if rec.is_marker or rec.kind in ("session", "mark", "map"):
            if key == "line":
                return str(rec.line_no)
            if key in ("raw", "data", "value", "decoded"):
                return rec.raw
            if key == "dir":
                return "●"
            return ""
        if key == "line":
            return str(rec.line_no)
        if key == "dir":
            return rec.direction
        if key == "raw":
            return rec.raw
        if key == "data":
            return rec.payload_hex
        if key == "ascii":
            if self._ascii_as_rtu:
                # RTU: байты из payload; если только поле ascii из MAP — из hex data
                if rec.payload_hex:
                    return hex_to_rtu(rec.payload_hex)
                return ""
            if "ascii" in rec.fields:
                return str(rec.fields["ascii"])
            return hex_to_ascii(rec.payload_hex)
        if key in _ADDR_KEYS:
            raw = str(rec.fields.get(key, ""))
            if not raw:
                return ""
            return format_address(raw, self._addr_as_hex)
        if key == "addr":
            return str(rec.fields.get("addr", ""))
        if key == "decoded":
            skip = {"id", "svc", "pid", "did", "pci", "n", "datd"}
            parts = [
                f"{k}={v}"
                for k, v in rec.fields.items()
                if k.lower() not in skip
            ]
            return ", ".join(parts)
        return str(rec.fields.get(key, ""))

    def _fg(self, rec: LogRecord) -> QBrush:
        if rec.is_error:
            return QBrush(COLORS.table_err)
        if rec.is_marker:
            return QBrush(COLORS.table_mark)
        return QBrush(COLORS.table_text)

    def flags(self, index: QModelIndex):
        if not index.isValid():
            return Qt.NoItemFlags
        # Editable только чтобы открыть read-only редактор для выделения текста
        return Qt.ItemIsEnabled | Qt.ItemIsSelectable | Qt.ItemIsEditable

    def setData(self, index: QModelIndex, value, role=Qt.EditRole) -> bool:
        return False


class LogFilterProxy(QSortFilterProxyModel):
    def __init__(self, parent=None):
        super().__init__(parent)
        self._text = ""
        self._dir = "all"
        self._id = ""
        self._id_filter = None  # IdFilter | None
        self._errors_only = False
        self.setFilterCaseSensitivity(Qt.CaseInsensitive)

    def set_text_filter(self, text: str) -> None:
        self._text = text.strip().lower()
        self.invalidateFilter()

    def set_direction(self, direction: str) -> None:
        self._dir = direction
        self.invalidateFilter()

    def set_id_filter(self, text: str) -> None:
        from .id_filter import parse_id_filter

        self._id = text.strip()
        self._id_filter = parse_id_filter(self._id)
        self.invalidateFilter()

    def set_errors_only(self, on: bool) -> None:
        self._errors_only = on
        self.invalidateFilter()

    def filterAcceptsRow(self, source_row: int, source_parent: QModelIndex) -> bool:
        from .id_filter import record_can_id

        model = self.sourceModel()
        if not isinstance(model, LogTableModel):
            return True
        rec = model.record_at(source_row)
        if rec is None:
            return False
        if rec.is_marker:
            if self._errors_only:
                return False
            if self._text and self._text not in rec.raw.lower():
                return False
            return True
        if self._errors_only and not rec.is_error:
            return False
        if self._dir != "all":
            if rec.direction.upper() != self._dir.upper():
                if not (self._dir.upper() == "RX" and rec.direction.upper() == "BAD"):
                    return False
        if self._id_filter is not None and self._id_filter.active:
            cid = record_can_id(rec.fields)
            if cid is None or not self._id_filter.matches(cid):
                return False
        elif self._id:
            # fallback: подстрока (Modbus addr и т.п. без hex-ID)
            blob = " ".join(str(v) for v in rec.fields.values()).lower()
            blob += " " + rec.payload_hex.lower()
            needle = self._id.lower().replace("0x", "")
            if needle and needle not in blob.replace("0x", ""):
                return False
        if self._text and self._text not in rec.search_blob():
            return False
        return True
