"""Главное окно анализатора логов Sniffer."""
from __future__ import annotations

import sys
from pathlib import Path

from PySide6.QtCore import Qt, QSettings, QUrl
from PySide6.QtGui import QAction, QKeySequence, QDragEnterEvent, QDropEvent
from PySide6.QtWidgets import (
    QApplication,
    QMainWindow,
    QWidget,
    QVBoxLayout,
    QHBoxLayout,
    QSplitter,
    QTableView,
    QListWidget,
    QListWidgetItem,
    QLabel,
    QComboBox,
    QToolBar,
    QFileDialog,
    QMessageBox,
    QStatusBar,
    QAbstractItemView,
    QHeaderView,
    QStyle,
    QMenu,
)

from . import __version__
from .model import LogTableModel, LogFilterProxy
from .parsers import load_log_file, read_text
from .parsers.base import ParseResult, Protocol
from .decoders import decode_record
from .decoders.can_dbc import DbcDatabase, load_dbc
from .plugins.registry import discover_builtin_plugins, last_discover_errors
from .widgets.filter_bar import FilterBar
from .widgets.detail_panel import DetailPanel
from .widgets.selectable_delegate import SelectableCellDelegate

KNOWN_NAMES = (
    "CANLOG.SNF",
    "CANLOG.TXT",
    "MBLOG.SNF",
    "MBLOG.TXT",
    "UARTLOG.SNF",
    "UARTLOG.TXT",
    "I2CLOG.SNF",
    "I2CLOG.TXT",
    "OBDLOG.SNF",
    "OBDLOG.TXT",
    "MBMAP.SNF",
    "MBMAP.TXT",
    "I2CMAP.SNF",
    "I2CMAP.TXT",
)


class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.setWindowTitle(f"Анализатор логов Sniffer {__version__}")
        self.resize(1100, 720)
        self.setAcceptDrops(True)

        self._path: Path | None = None
        self._folder: Path | None = None
        self._result: ParseResult | None = None
        self._plain_text: str = ""
        self._dbc: DbcDatabase | None = None
        self._settings = QSettings("Sniffer", "LogViewer")

        names = discover_builtin_plugins()
        self._model = LogTableModel(self)
        self._proxy = LogFilterProxy(self)
        self._proxy.setSourceModel(self._model)

        self._build_ui()
        self._build_menu()
        self._build_toolbar()
        self.setStatusBar(QStatusBar(self))
        if names:
            self.statusBar().showMessage(f"Плагины: {', '.join(names)}")
        else:
            err = last_discover_errors()
            msg = "Плагины не загружены"
            if err:
                msg += f" ({err[0][:80]})"
            self.statusBar().showMessage(msg)

        dbc_path = self._settings.value("dbc_path", "")
        if isinstance(dbc_path, str) and dbc_path and Path(dbc_path).is_file():
            try:
                self._dbc = load_dbc(dbc_path)
            except OSError:
                pass

    def _build_ui(self) -> None:
        central = QWidget()
        self.setCentralWidget(central)
        root = QHBoxLayout(central)

        self.file_list = QListWidget()
        self.file_list.setMaximumWidth(180)
        self.file_list.setToolTip("Файлы логов в папке")
        self.file_list.itemDoubleClicked.connect(self._on_file_list_open)
        root.addWidget(self.file_list)

        right = QVBoxLayout()
        root.addLayout(right, stretch=1)

        self.filter_bar = FilterBar()
        self.filter_bar.textChanged.connect(self._proxy.set_text_filter)
        self.filter_bar.directionChanged.connect(self._proxy.set_direction)
        self.filter_bar.idChanged.connect(self._proxy.set_id_filter)
        self.filter_bar.errorsToggled.connect(self._proxy.set_errors_only)
        right.addWidget(self.filter_bar)

        nav = QHBoxLayout()
        nav.addWidget(QLabel("Сессия / метка:"))
        self.session_combo = QComboBox()
        self.session_combo.setMinimumWidth(280)
        self.session_combo.activated.connect(self._goto_marker_combo)
        nav.addWidget(self.session_combo, stretch=1)
        self.btn_prev = QAction("⟵ сессия", self)
        self.btn_next = QAction("сессия ⟶", self)
        # buttons via toolbar later; also add small labels
        right.addLayout(nav)

        splitter = QSplitter(Qt.Vertical)
        self.table = QTableView()
        self.table.setModel(self._proxy)
        self.table.setItemDelegate(SelectableCellDelegate(self.table))
        # строки для навигации + ячейки для копирования
        self.table.setSelectionBehavior(QAbstractItemView.SelectItems)
        self.table.setSelectionMode(QAbstractItemView.ExtendedSelection)
        self.table.setEditTriggers(
            QAbstractItemView.DoubleClicked | QAbstractItemView.EditKeyPressed
        )
        self.table.setAlternatingRowColors(True)
        self.table.setSortingEnabled(False)
        self.table.verticalHeader().setVisible(False)
        self.table.horizontalHeader().setStretchLastSection(True)
        self.table.horizontalHeader().setSectionResizeMode(QHeaderView.Interactive)
        self.table.setShowGrid(False)
        self.table.selectionModel().selectionChanged.connect(self._on_selection)
        self.table.clicked.connect(self._on_table_clicked)
        self.table.setContextMenuPolicy(Qt.CustomContextMenu)
        self.table.customContextMenuRequested.connect(self._table_context_menu)
        hdr = self.table.horizontalHeader()
        hdr.setSectionsClickable(True)
        hdr.sectionClicked.connect(self._on_header_clicked)
        splitter.addWidget(self.table)

        self.detail = DetailPanel()
        self.detail.textToSearch.connect(self._paste_to_search)
        splitter.addWidget(self.detail)
        splitter.setStretchFactor(0, 3)
        splitter.setStretchFactor(1, 1)
        right.addWidget(splitter, stretch=1)

        self.info_label = QLabel("")
        self.info_label.setTextInteractionFlags(Qt.TextSelectableByMouse)
        right.addWidget(self.info_label)

    def _build_menu(self) -> None:
        menu = self.menuBar().addMenu("Файл")

        act_open = QAction("Открыть…", self)
        act_open.setShortcut(QKeySequence.Open)
        act_open.triggered.connect(self.open_file_dialog)
        menu.addAction(act_open)

        act_folder = QAction("Открыть папку…", self)
        act_folder.setShortcut(QKeySequence("Ctrl+Shift+O"))
        act_folder.triggered.connect(self.open_folder_dialog)
        menu.addAction(act_folder)

        self.recent_menu = menu.addMenu("Недавние")
        self._rebuild_recent_menu()

        menu.addSeparator()
        act_dbc = QAction("Загрузить DBC…", self)
        act_dbc.triggered.connect(self.load_dbc_dialog)
        menu.addAction(act_dbc)
        act_dbc_clear = QAction("Сбросить DBC", self)
        act_dbc_clear.triggered.connect(self.clear_dbc)
        menu.addAction(act_dbc_clear)

        menu.addSeparator()
        act_export = QAction("Экспорт…", self)
        act_export.setShortcut(QKeySequence("Ctrl+E"))
        act_export.triggered.connect(self.export_dialog)
        menu.addAction(act_export)

        menu.addSeparator()
        act_quit = QAction("Выход", self)
        act_quit.setShortcut(QKeySequence.Quit)
        act_quit.triggered.connect(self.close)
        menu.addAction(act_quit)

        nav_menu = self.menuBar().addMenu("Навигация")
        act_pair = QAction("К паре TX↔RX", self)
        act_pair.setShortcut(QKeySequence("Ctrl+P"))
        act_pair.triggered.connect(self.goto_pair)
        nav_menu.addAction(act_pair)

        help_menu = self.menuBar().addMenu("Справка")
        act_about = QAction("О программе", self)
        act_about.triggered.connect(self._about)
        help_menu.addAction(act_about)
        act_plugins = QAction("О плагинах декодеров", self)
        act_plugins.triggered.connect(self._about_plugins)
        help_menu.addAction(act_plugins)

        # shortcuts for session nav
        act_prev = QAction(self)
        act_prev.setShortcut(QKeySequence("Shift+F3"))
        act_prev.triggered.connect(self.prev_session)
        self.addAction(act_prev)

        act_next = QAction(self)
        act_next.setShortcut(QKeySequence("F3"))
        act_next.triggered.connect(self.next_session)
        self.addAction(act_next)

        act_find = QAction(self)
        act_find.setShortcut(QKeySequence.Find)
        act_find.triggered.connect(self.filter_bar.focus_search)
        self.addAction(act_find)

        act_copy = QAction("Копировать", self)
        act_copy.setShortcut(QKeySequence.Copy)
        act_copy.triggered.connect(self._copy_selection)
        self.addAction(act_copy)

        act_to_search = QAction("В поиск", self)
        act_to_search.setShortcut(QKeySequence("Ctrl+Shift+F"))
        act_to_search.triggered.connect(self._selection_to_search)
        self.addAction(act_to_search)

        edit_menu = self.menuBar().addMenu("Правка")
        edit_menu.addAction(act_copy)
        edit_menu.addAction(act_to_search)
        edit_menu.addAction(act_find)

    def _build_toolbar(self) -> None:
        tb = QToolBar("Главная")
        tb.setMovable(False)
        self.addToolBar(tb)

        style = self.style()
        open_act = QAction(style.standardIcon(QStyle.SP_DialogOpenButton), "Открыть", self)
        open_act.triggered.connect(self.open_file_dialog)
        tb.addAction(open_act)

        folder_act = QAction(style.standardIcon(QStyle.SP_DirOpenIcon), "Папка", self)
        folder_act.triggered.connect(self.open_folder_dialog)
        tb.addAction(folder_act)
        tb.addSeparator()

        prev = QAction("⟵ сессия", self)
        prev.triggered.connect(self.prev_session)
        tb.addAction(prev)
        nxt = QAction("сессия ⟶", self)
        nxt.triggered.connect(self.next_session)
        tb.addAction(nxt)

        pair = QAction("↔ пара", self)
        pair.setToolTip("Перейти к парному кадру (Ctrl+P)")
        pair.triggered.connect(self.goto_pair)
        tb.addAction(pair)

        tb.addSeparator()
        self.path_label = QLabel("  файл не открыт  ")
        tb.addWidget(self.path_label)

    def _about(self) -> None:
        QMessageBox.about(
            self,
            "О программе",
            f"<b>Анализатор логов Sniffer</b> {__version__}<br>"
            "Python + PySide6 (Qt6)<br><br>"
            "Просмотр CAN / Modbus / UART / I2C / OBD и карт регистров.<br>"
            "Декодеры: Modbus PDU, OBD PID, CAN DBC.<br>"
            "Связка TX↔RX для Modbus и OBD.",
        )

    def _about_plugins(self) -> None:
        QMessageBox.information(
            self,
            "Плагины декодеров",
            "<b>Как устроены плагины</b><br><br>"
            "Встроенные декодеры (Modbus / OBD / DBC) всегда активны.<br>"
            "Дополнительно можно добавить свой Python-модуль в папку "
            "<code>log_viewer/plugins/</code>.<br><br>"
            "Плагин регистрирует функцию "
            "<code>decode(protocol, record) → list[str]</code> "
            "через <code>register(имя, fn)</code>. "
            "При старте вызывается <code>discover_builtin_plugins()</code> — "
            "все модули в папке импортируются автоматически.<br><br>"
            "Строки, которые вернёт плагин, попадают в нижнюю панель "
            "в блок «Плагины».<br><br>"
            "Пример: <code>plugins/example_echo.py</code> "
            "(для CAN ID 0x100).<br><br>"
            "Плагины удобны для: фирменных CAN-сигналов без DBC, "
            "своих Modbus map’ов, редких UDS DID, пометки «интересных» кадров.",
        )

    def load_dbc_dialog(self) -> None:
        start = self._settings.value("dbc_path", str(Path.cwd()))
        path, _ = QFileDialog.getOpenFileName(
            self,
            "Загрузить DBC",
            str(start),
            "DBC (*.dbc);;Все файлы (*.*)",
        )
        if not path:
            return
        try:
            self._dbc = load_dbc(path)
        except OSError as e:
            QMessageBox.critical(self, "DBC", str(e))
            return
        self._settings.setValue("dbc_path", path)
        n = len(self._dbc.messages)
        self.statusBar().showMessage(f"DBC: {Path(path).name} — сообщений: {n}")
        if self._result:
            self.detail.set_context(self._result.protocol, self._dbc)
            self._refresh_decode_column()
            self._on_selection()

    def clear_dbc(self) -> None:
        self._dbc = None
        self._settings.setValue("dbc_path", "")
        self.statusBar().showMessage("DBC сброшен")
        if self._result:
            self.detail.set_context(self._result.protocol, None)
            self._refresh_decode_column()
            self._on_selection()

    def goto_pair(self) -> None:
        row = self._current_source_row()
        if row < 0:
            return
        partner = self._model.partner_of(row)
        if partner is None:
            self.statusBar().showMessage("Нет парного кадра для выбранной строки")
            return
        self._select_source_row(partner)

    def _refresh_decode_column(self) -> None:
        if not self._result:
            self._model.set_decode_summaries({})
            return
        summaries: dict[int, str] = {}
        proto = self._result.protocol
        for i, rec in enumerate(self._result.records):
            if rec.kind != "frame":
                continue
            lines = decode_record(proto, rec, dbc=self._dbc)
            # краткая строка для таблицы — первая «ценная» после заголовка
            brief = ""
            for ln in lines:
                s = ln.strip()
                if not s or s.startswith("—") or s.startswith("DBC не") or s.startswith("ID "):
                    continue
                if s.startswith("Функция:") or s.startswith("Сервис:") or s.startswith("Сообщение:"):
                    continue
                if "значение:" in s.lower() or " = " in s or s.startswith("адрес") or s.startswith("регистр"):
                    brief = s.lstrip(" -")
                    break
                if s.startswith("база PID:") or "rpm" in s.lower():
                    brief = s
                    break
            if not brief:
                for ln in lines:
                    if ln.strip().startswith("значение:"):
                        brief = ln.strip()
                        break
            summaries[i] = brief[:60]
        self._model.set_decode_summaries(summaries)

    def _rebuild_recent_menu(self) -> None:
        self.recent_menu.clear()
        recent = self._settings.value("recent", [])
        if not isinstance(recent, list):
            recent = []
        if not recent:
            act = QAction("(пусто)", self)
            act.setEnabled(False)
            self.recent_menu.addAction(act)
            return
        for p in recent[:10]:
            act = QAction(p, self)
            act.triggered.connect(lambda checked=False, path=p: self.load_path(Path(path)))
            self.recent_menu.addAction(act)

    def _add_recent(self, path: Path) -> None:
        recent = self._settings.value("recent", [])
        if not isinstance(recent, list):
            recent = []
        s = str(path.resolve())
        recent = [x for x in recent if x != s]
        recent.insert(0, s)
        self._settings.setValue("recent", recent[:12])
        self._rebuild_recent_menu()

    def open_file_dialog(self) -> None:
        start = str(self._folder or self._path.parent if self._path else Path.cwd())
        path, _ = QFileDialog.getOpenFileName(
            self,
            "Открыть лог",
            start,
            "Логи Sniffer (*.SNF *.snf *.TXT *.txt);;SNF (*.SNF *.snf);;TXT (*.TXT *.txt);;Все файлы (*.*)",
        )
        if path:
            self.load_path(Path(path))

    def open_folder_dialog(self) -> None:
        start = str(self._folder or Path.cwd())
        path = QFileDialog.getExistingDirectory(self, "Открыть папку тома SNIFFER", start)
        if path:
            self.load_folder(Path(path))

    def load_folder(self, folder: Path) -> None:
        folder = folder.resolve()
        if not folder.is_dir():
            QMessageBox.warning(self, "Ошибка", f"Не папка:\n{folder}")
            return
        self._folder = folder
        self.file_list.clear()
        found = []
        for name in KNOWN_NAMES:
            p = folder / name
            if p.is_file():
                found.append(p)
        # also any *LOG / *MAP (.TXT / .SNF)
        globs = []
        for pat in ("*.TXT", "*.txt", "*.SNF", "*.snf"):
            globs.extend(sorted(folder.glob(pat)))
        for p in globs:
            up = p.name.upper()
            if p not in found and (
                up.endswith("LOG.TXT")
                or up.endswith("MAP.TXT")
                or up.endswith("LOG.SNF")
                or up.endswith("MAP.SNF")
            ):
                found.append(p)
        for p in found:
            item = QListWidgetItem(p.name)
            item.setData(Qt.UserRole, str(p))
            size = p.stat().st_size
            item.setToolTip(f"{p}\n{size} байт")
            self.file_list.addItem(item)
        self.statusBar().showMessage(f"Папка: {folder} — файлов: {len(found)}")
        if found:
            self.load_path(found[0])

    def _on_file_list_open(self, item: QListWidgetItem) -> None:
        path = item.data(Qt.UserRole)
        if path:
            self.load_path(Path(path))

    def load_path(self, path: Path) -> None:
        path = path.resolve()
        if not path.is_file():
            QMessageBox.warning(self, "Ошибка", f"Файл не найден:\n{path}")
            return
        try:
            text = read_text(path)
            result = load_log_file(path)
        except (OSError, ValueError) as e:
            QMessageBox.critical(self, "Ошибка чтения", str(e))
            return
        self._path = path
        self._plain_text = text
        self._result = result
        self._model.set_result(result)
        self.detail.set_context(result.protocol, self._dbc)
        self._refresh_decode_column()
        self._fill_markers(result)
        self.path_label.setText(f"  {path.name}  ")
        self.setWindowTitle(f"{path.name} — Анализатор логов Sniffer")
        proto = result.protocol.value
        n = result.frame_count
        total = len(result.records)
        paired = len(self._model.pairs) // 2
        hdr = result.session_header or "—"
        dbc_note = ""
        if self._dbc:
            dbc_note = f"  |  DBC: {Path(self._dbc.path).name}"
        self.info_label.setText(
            f"Протокол: <b>{proto}</b>  |  кадров: {n}  |  пар TX↔RX: {paired}  "
            f"|  строк: {total}  |  {hdr}{dbc_note}"
        )
        self.statusBar().showMessage(f"Загружено: {path}")
        self._add_recent(path)
        self.table.resizeColumnsToContents()
        if self._proxy.rowCount() > 0:
            self.table.selectRow(0)

    def export_dialog(self) -> None:
        if not self._result or not self._path:
            QMessageBox.information(self, "Экспорт", "Сначала откройте файл лога.")
            return
        start = str(self._path.with_suffix(".txt"))
        path, selected = QFileDialog.getSaveFileName(
            self,
            "Экспорт лога",
            start,
            "Текст (*.txt);;CSV (*.csv)",
        )
        if not path:
            return
        out = Path(path)
        try:
            if "CSV" in selected or out.suffix.lower() == ".csv":
                self._export_csv(out)
            else:
                out.write_text(self._plain_text, encoding="utf-8", newline="\n")
        except OSError as e:
            QMessageBox.critical(self, "Экспорт", str(e))
            return
        self.statusBar().showMessage(f"Экспорт: {out}")

    def _export_csv(self, path: Path) -> None:
        import csv

        assert self._result is not None
        ncols = self._model.columnCount()
        headers = [
            self._model.headerData(i, Qt.Horizontal, Qt.DisplayRole) or f"c{i}"
            for i in range(ncols)
        ]
        with path.open("w", encoding="utf-8", newline="") as f:
            w = csv.writer(f, delimiter=";")
            w.writerow(headers)
            for row in range(self._model.rowCount()):
                w.writerow(
                    [
                        self._model.data(self._model.index(row, c), Qt.DisplayRole) or ""
                        for c in range(ncols)
                    ]
                )

    def _fill_markers(self, result: ParseResult) -> None:
        self.session_combo.blockSignals(True)
        self.session_combo.clear()
        if not result.markers:
            self.session_combo.addItem("(нет маркеров)", -1)
        else:
            for idx, label in result.markers:
                short = label if len(label) < 80 else label[:77] + "…"
                self.session_combo.addItem(short, idx)
        self.session_combo.blockSignals(False)

    def _goto_marker_combo(self) -> None:
        src_row = self.session_combo.currentData()
        if isinstance(src_row, int) and src_row >= 0:
            self._select_source_row(src_row)

    def _select_source_row(self, source_row: int) -> None:
        idx = self._proxy.mapFromSource(self._model.index(source_row, 0))
        if idx.isValid():
            self.table.selectRow(idx.row())
            self.table.scrollTo(idx, QAbstractItemView.PositionAtCenter)

    def _current_source_row(self) -> int:
        cur = self.table.currentIndex()
        if not cur.isValid():
            indexes = self.table.selectionModel().selectedIndexes()
            if not indexes:
                return -1
            cur = indexes[0]
        return self._proxy.mapToSource(cur).row()

    def prev_session(self) -> None:
        if not self._result or not self._result.markers:
            return
        cur = self._current_source_row()
        prev = None
        for idx, _ in self._result.markers:
            if idx < cur:
                prev = idx
            else:
                break
        if prev is not None:
            self._select_source_row(prev)
            # sync combo
            for i in range(self.session_combo.count()):
                if self.session_combo.itemData(i) == prev:
                    self.session_combo.setCurrentIndex(i)
                    break

    def next_session(self) -> None:
        if not self._result or not self._result.markers:
            return
        cur = self._current_source_row()
        for idx, _ in self._result.markers:
            if idx > cur:
                self._select_source_row(idx)
                for i in range(self.session_combo.count()):
                    if self.session_combo.itemData(i) == idx:
                        self.session_combo.setCurrentIndex(i)
                        break
                return

    def _paste_to_search(self, text: str) -> None:
        text = (text or "").strip()
        if not text:
            return
        self.filter_bar.set_search_text(text)
        self.statusBar().showMessage(f"В поиске: {text[:60]}")

    def _current_cell_text(self) -> str:
        # если открыт редактор ячейки — берём выделение / весь текст
        ed = self.table.indexWidget(self.table.currentIndex())
        # indexWidget may be None; editor is via commit
        focus = QApplication.focusWidget()
        if isinstance(focus, type(None)):
            pass
        else:
            from PySide6.QtWidgets import QLineEdit
            if isinstance(focus, QLineEdit) and self.table.isAncestorOf(focus):
                sel = focus.selectedText()
                return sel if sel else focus.text()

        indexes = self.table.selectionModel().selectedIndexes()
        if not indexes:
            cur = self.table.currentIndex()
            if cur.isValid():
                indexes = [cur]
        if not indexes:
            # деталь
            if self.detail.hasFocus():
                return self.detail.textCursor().selectedText().replace("\u2029", "\n").strip()
            return ""
        # уникальные по порядку: строки TSV
        indexes = sorted(indexes, key=lambda i: (i.row(), i.column()))
        rows: dict[int, list[str]] = {}
        for idx in indexes:
            rows.setdefault(idx.row(), [])
            val = idx.data(Qt.DisplayRole)
            rows[idx.row()].append("" if val is None else str(val))
        return "\n".join("\t".join(cols) for cols in rows.values())

    def _copy_selection(self) -> None:
        # приоритет: выделение в детали, затем таблица
        if self.detail.hasFocus() or (
            self.detail.textCursor().hasSelection()
            and not self.table.hasFocus()
        ):
            text = self.detail.textCursor().selectedText().replace("\u2029", "\n")
            if not text.strip():
                text = self.detail.toPlainText()
        else:
            text = self._current_cell_text()
        if text:
            QApplication.clipboard().setText(text)
            self.statusBar().showMessage(f"Скопировано ({len(text)} симв.)")

    def _selection_to_search(self) -> None:
        if self.detail.hasFocus() and self.detail.textCursor().hasSelection():
            text = self.detail.textCursor().selectedText().replace("\u2029", "\n").strip()
        else:
            text = self._current_cell_text().strip()
            # если несколько ячеек — первая
            if "\t" in text or "\n" in text:
                text = text.split("\n")[0].split("\t")[0].strip()
        self._paste_to_search(text)

    def _table_context_menu(self, pos) -> None:
        menu = QMenu(self)
        menu.addAction("Копировать", self._copy_selection)
        menu.addAction("В поиск", self._selection_to_search)
        menu.addSeparator()
        idx = self.table.indexAt(pos)
        if idx.isValid():
            cols = getattr(self._model, "_cols", [])
            src = self._proxy.mapToSource(idx)
            if src.column() < len(cols) and cols[src.column()][0] == "ascii":
                menu.addAction("ASCII ↔ RTU", self._toggle_ascii_rtu)
            menu.addAction("Выделить текст ячейки", lambda: self.table.edit(idx))
        menu.exec(self.table.viewport().mapToGlobal(pos))

    def _on_header_clicked(self, section: int) -> None:
        if section == self._model.ascii_column():
            self._toggle_ascii_rtu()

    def _on_table_clicked(self, index) -> None:
        if not index.isValid():
            return
        src = self._proxy.mapToSource(index)
        cols = getattr(self._model, "_cols", [])
        if src.column() < len(cols) and cols[src.column()][0] == "ascii":
            self._toggle_ascii_rtu()

    def _toggle_ascii_rtu(self) -> None:
        as_rtu = self._model.toggle_ascii_rtu()
        self.detail.set_ascii_rtu_mode(as_rtu)
        mode = "RTU" if as_rtu else "ASCII"
        self.statusBar().showMessage(f"Поле данных: {mode} (клик по ASCII/RTU — переключить)")

    def sync_ascii_rtu_from_detail(self, as_rtu: bool) -> None:
        if self._model.ascii_as_rtu != as_rtu:
            self._model.toggle_ascii_rtu()
        mode = "RTU" if as_rtu else "ASCII"
        self.statusBar().showMessage(f"Поле данных: {mode} (клик по ASCII/RTU — переключить)")

    def _on_selection(self, *_args) -> None:
        indexes = self.table.selectionModel().selectedIndexes()
        if not indexes:
            cur = self.table.currentIndex()
            if not cur.isValid():
                self.detail.show_record(None)
                self._model.set_pair_highlight(set())
                return
            indexes = [cur]
        # деталь по строке текущей/первой выделенной ячейки
        src = self._proxy.mapToSource(indexes[0])
        row = src.row()
        rec = self._model.record_at(row)
        partner = self._model.partner_of(row)
        highlight = {row}
        pair_info = ""
        if partner is not None and self._result:
            highlight.add(partner)
            pref = self._result.records[partner]
            pair_info = (
                f"↔ Пара: строка {pref.line_no} ({pref.direction}) — Ctrl+P чтобы перейти"
            )
        self._model.set_pair_highlight(highlight)
        self.detail.show_record(rec, pair_info=pair_info)

    def dragEnterEvent(self, event: QDragEnterEvent) -> None:
        if event.mimeData().hasUrls():
            event.acceptProposedAction()

    def dropEvent(self, event: QDropEvent) -> None:
        for url in event.mimeData().urls():
            path = Path(url.toLocalFile())
            if path.is_file():
                self.load_path(path)
                event.acceptProposedAction()
                return
            if path.is_dir():
                self.load_folder(path)
                event.acceptProposedAction()
                return


def main(argv: list[str] | None = None) -> int:
    argv = argv if argv is not None else sys.argv
    app = QApplication(argv)
    app.setApplicationName("Sniffer Log Viewer")
    app.setOrganizationName("Sniffer")
    win = MainWindow()
    # CLI: path argument
    if len(argv) > 1:
        p = Path(argv[1])
        if p.is_dir():
            win.load_folder(p)
        elif p.is_file():
            win.load_path(p)
    win.show()
    return app.exec()
