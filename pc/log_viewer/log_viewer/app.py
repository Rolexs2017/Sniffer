"""Главное окно анализатора логов Sniffer."""
from __future__ import annotations

import sys
from pathlib import Path

from PySide6.QtCore import Qt, QSettings
from PySide6.QtGui import QAction, QKeySequence, QDragEnterEvent, QDropEvent, QColor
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
    QPushButton,
)

from . import __version__
from .colors import COLORS, TABLE_VIEW_STYLE
from .model import LogTableModel, LogFilterProxy
from .parsers import load_log_file, read_text
from .parsers.base import ParseResult, Protocol
from .decoders import decode_record
from .decoders.can_dbc import DbcDatabase, load_dbc
from .widgets.filter_bar import FilterBar
from .widgets.detail_panel import DetailPanel
from .widgets.selectable_delegate import SelectableCellDelegate
from .file_browser import list_sniffer_logs, find_sniffer_volumes, format_size
from .can_stats import build_protocol_stats
from .id_filter import record_can_id
from .widgets.can_stats_dialog import CanStatsDialog

_MAP_PROTOCOLS = frozenset({Protocol.MAP_MB, Protocol.MAP_I2C, Protocol.MAP_CAN})
_CAN_LIKE = frozenset({Protocol.CAN, Protocol.MAP_CAN, Protocol.OBD})


def default_dbc_dir() -> Path:
    """Каталог pc/dbc рядом с приложением."""
    here = Path(__file__).resolve()
    candidates = [
        here.parents[2] / "dbc",          # …/pc/log_viewer/log_viewer → pc/dbc
        here.parents[1].parent / "dbc",   # запасной
        Path.cwd() / "dbc",
        Path.cwd().parent / "dbc",
    ]
    for c in candidates:
        if c.is_dir():
            return c
    return candidates[0]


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

        self._model = LogTableModel(self)
        self._proxy = LogFilterProxy(self)
        self._proxy.setSourceModel(self._model)

        self._build_ui()
        self._build_menu()
        self._build_toolbar()
        self.setStatusBar(QStatusBar(self))
        self.statusBar().showMessage("Готово")

        dbc_path = self._settings.value("dbc_path", "")
        if isinstance(dbc_path, str) and dbc_path and Path(dbc_path).is_file():
            try:
                self._dbc = load_dbc(dbc_path)
            except OSError:
                pass
        self.act_can_stats.setEnabled(False)
        self.act_can_stats_tb.setEnabled(False)

    def _build_ui(self) -> None:
        central = QWidget()
        self.setCentralWidget(central)
        root = QHBoxLayout(central)

        left = QVBoxLayout()
        self.file_list = QListWidget()
        self.file_list.setMaximumWidth(200)
        self.file_list.setToolTip("Файлы логов в папке (клик — открыть)")
        self.file_list.itemClicked.connect(self._on_file_list_open)
        left.addWidget(self.file_list, stretch=1)
        refresh_folder = QPushButton("Обновить список")
        refresh_folder.setToolTip("Пересканировать папку")
        refresh_folder.clicked.connect(self.refresh_folder)
        left.addWidget(refresh_folder)
        root.addLayout(left)

        right = QVBoxLayout()
        root.addLayout(right, stretch=1)

        self.filter_bar = FilterBar()
        self.filter_bar.textChanged.connect(self._proxy.set_text_filter)
        self.filter_bar.directionChanged.connect(self._proxy.set_direction)
        self.filter_bar.idChanged.connect(self._proxy.set_id_filter)
        self.filter_bar.errorsToggled.connect(self._proxy.set_errors_only)
        right.addWidget(self.filter_bar)

        nav = QHBoxLayout()
        self.nav_label = QLabel("Сессия / метка:")
        nav.addWidget(self.nav_label)
        self.session_combo = QComboBox()
        self.session_combo.setMinimumWidth(280)
        self.session_combo.activated.connect(self._goto_marker_combo)
        nav.addWidget(self.session_combo, stretch=1)
        right.addLayout(nav)

        splitter = QSplitter(Qt.Vertical)
        self.table = QTableView()
        self.table.setModel(self._proxy)
        self.table.setStyleSheet(TABLE_VIEW_STYLE)
        self.table.setItemDelegate(SelectableCellDelegate(self.table))
        self.table.viewport().setMouseTracking(True)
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

        act_vol = QAction("Открыть том SNIFFER…", self)
        act_vol.setShortcut(QKeySequence("Ctrl+Shift+S"))
        act_vol.triggered.connect(self.open_sniffer_volume)
        menu.addAction(act_vol)

        act_reload = QAction("Обновить", self)
        act_reload.setShortcut(QKeySequence.Refresh)
        act_reload.triggered.connect(self.reload_current)
        menu.addAction(act_reload)

        self.recent_menu = menu.addMenu("Недавние")
        self._rebuild_recent_menu()

        menu.addSeparator()
        act_dbc = QAction("Загрузить DBC…", self)
        act_dbc.triggered.connect(self.load_dbc_dialog)
        menu.addAction(act_dbc)
        self.recent_dbc_menu = menu.addMenu("Недавние DBC")
        self._rebuild_recent_dbc_menu()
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

        act_copy = QAction("Копировать", self)
        act_copy.setShortcut(QKeySequence.Copy)
        act_copy.triggered.connect(self._copy_selection)
        self.addAction(act_copy)

        act_to_search = QAction("В поиск", self)
        act_to_search.setShortcut(QKeySequence("Ctrl+Shift+F"))
        act_to_search.triggered.connect(self._selection_to_search)
        self.addAction(act_to_search)

        act_find = QAction("Найти", self)
        act_find.setShortcut(QKeySequence.Find)
        act_find.triggered.connect(self.filter_bar.focus_search)
        self.addAction(act_find)

        edit_menu = self.menuBar().addMenu("Правка")
        edit_menu.addAction(act_copy)
        edit_menu.addAction(act_to_search)
        edit_menu.addAction(act_find)

        nav_menu = self.menuBar().addMenu("Навигация")
        self.act_pair = QAction("К паре TX↔RX", self)
        self.act_pair.setShortcut(QKeySequence("Ctrl+P"))
        self.act_pair.triggered.connect(self.goto_pair)
        nav_menu.addAction(self.act_pair)

        analysis = self.menuBar().addMenu("Анализ")
        self.act_can_stats = QAction("Статистика…", self)
        self.act_can_stats.setShortcut(QKeySequence("Ctrl+I"))
        self.act_can_stats.triggered.connect(self.show_can_stats)
        analysis.addAction(self.act_can_stats)

        help_menu = self.menuBar().addMenu("Справка")
        act_about = QAction("О программе", self)
        act_about.triggered.connect(self._about)
        help_menu.addAction(act_about)

        act_prev = QAction(self)
        act_prev.setShortcut(QKeySequence("Shift+F3"))
        act_prev.triggered.connect(self.prev_session)
        self.addAction(act_prev)

        act_next = QAction(self)
        act_next.setShortcut(QKeySequence("F3"))
        act_next.triggered.connect(self.next_session)
        self.addAction(act_next)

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

        vol_act = QAction("SNIFFER", self)
        vol_act.setToolTip("Найти и открыть том SNIFFER")
        vol_act.triggered.connect(self.open_sniffer_volume)
        tb.addAction(vol_act)

        reload_act = QAction(style.standardIcon(QStyle.SP_BrowserReload), "Обновить", self)
        reload_act.setToolTip("Перечитать текущий файл (F5)")
        reload_act.triggered.connect(self.reload_current)
        tb.addAction(reload_act)
        tb.addSeparator()

        self.act_prev_sess = QAction("⟵ сессия", self)
        self.act_prev_sess.triggered.connect(self.prev_session)
        tb.addAction(self.act_prev_sess)
        self.act_next_sess = QAction("сессия ⟶", self)
        self.act_next_sess.triggered.connect(self.next_session)
        tb.addAction(self.act_next_sess)

        self.act_pair_tb = QAction("↔ пара", self)
        self.act_pair_tb.setToolTip("Перейти к парному кадру (Ctrl+P)")
        self.act_pair_tb.triggered.connect(self.goto_pair)
        tb.addAction(self.act_pair_tb)

        self.act_can_stats_tb = QAction("Стат.", self)
        self.act_can_stats_tb.setToolTip("Статистика по ключам протокола (Ctrl+I)")
        self.act_can_stats_tb.triggered.connect(self.show_can_stats)
        tb.addAction(self.act_can_stats_tb)

        tb.addSeparator()
        self.path_label = QLabel("  файл не открыт  ")
        tb.addWidget(self.path_label)

    def _about(self) -> None:
        QMessageBox.about(
            self,
            "О программе",
            f"<b>Анализатор логов Sniffer</b> {__version__}<br>"
            "Python + PySide6 (Qt6)<br><br>"
            "Просмотр CAN / Modbus / UART / I2C / OBD и карт (MB/I2C/CANMAP).<br>"
            "Декодеры: Modbus PDU, OBD PID, CAN DBC.<br>"
            "Связка TX↔RX для Modbus и OBD. Поддержка .SNF.",
        )

    def load_dbc_dialog(self) -> None:
        dbc_dir = default_dbc_dir()
        last = self._settings.value("dbc_path", "")
        if isinstance(last, str) and last and Path(last).is_file():
            start = last
        elif dbc_dir.is_dir():
            start = str(dbc_dir)
        else:
            start = str(Path.cwd())
        path, _ = QFileDialog.getOpenFileName(
            self,
            "Загрузить DBC",
            start,
            "DBC (*.dbc);;Все файлы (*.*)",
        )
        if not path:
            return
        self._apply_dbc(Path(path))

    def _apply_dbc(self, path: Path) -> None:
        try:
            self._dbc = load_dbc(path)
        except OSError as e:
            QMessageBox.critical(self, "DBC", str(e))
            return
        self._settings.setValue("dbc_path", str(path.resolve()))
        self._add_recent_dbc(path)
        n = len(self._dbc.messages)
        hint = self._dbc_match_hint()
        msg = f"DBC: {path.name} — сообщений: {n}"
        if hint:
            msg = f"{msg}  |  {hint}"
        self.statusBar().showMessage(msg)
        if hint and hint.startswith("нет совпадений"):
            QMessageBox.information(
                self,
                "DBC",
                f"Загружен {path.name} ({n} сообщений).\n\n"
                f"{hint.capitalize()}.\n"
                "Выберите другой DBC под эту шину или проверьте ID в логе.",
            )
        if self._result:
            self.detail.set_context(self._result.protocol, self._dbc)
            self._refresh_decode_column()
            self._on_selection()
            self._refresh_info_label()

    def clear_dbc(self) -> None:
        self._dbc = None
        self._settings.setValue("dbc_path", "")
        self.statusBar().showMessage("DBC сброшен")
        if self._result:
            self.detail.set_context(self._result.protocol, None)
            self._refresh_decode_column()
            self._on_selection()
            self._refresh_info_label()

    def _dbc_match_hint(self) -> str:
        if not self._dbc or not self._result:
            return ""
        if self._result.protocol not in _CAN_LIKE:
            return ""
        log_ids: set[int] = set()
        for rec in self._result.records:
            if rec.kind != "frame":
                continue
            cid = record_can_id(rec.fields)
            if cid is not None:
                log_ids.add(cid & 0x1FFFFFFF)
        if not log_ids:
            return ""
        matched = sum(1 for i in log_ids if self._dbc.get(i) is not None)
        if matched == 0:
            return f"нет совпадений ID (0/{len(log_ids)})"
        return f"совпало ID: {matched}/{len(log_ids)}"

    def _rebuild_recent_dbc_menu(self) -> None:
        self.recent_dbc_menu.clear()
        recent = self._settings.value("recent_dbc", [])
        if not isinstance(recent, list):
            recent = []
        if not recent:
            act = QAction("(пусто)", self)
            act.setEnabled(False)
            self.recent_dbc_menu.addAction(act)
            browse = QAction(f"Открыть папку {default_dbc_dir().name}…", self)
            browse.triggered.connect(self.load_dbc_dialog)
            self.recent_dbc_menu.addAction(browse)
            return
        for p in recent[:10]:
            act = QAction(p, self)
            act.triggered.connect(lambda checked=False, path=p: self._apply_dbc(Path(path)))
            self.recent_dbc_menu.addAction(act)
        self.recent_dbc_menu.addSeparator()
        browse = QAction("Выбрать файл…", self)
        browse.triggered.connect(self.load_dbc_dialog)
        self.recent_dbc_menu.addAction(browse)

    def _add_recent_dbc(self, path: Path) -> None:
        recent = self._settings.value("recent_dbc", [])
        if not isinstance(recent, list):
            recent = []
        s = str(path.resolve())
        recent = [x for x in recent if x != s]
        recent.insert(0, s)
        self._settings.setValue("recent_dbc", recent[:12])
        self._rebuild_recent_dbc_menu()

    def show_can_stats(self) -> None:
        if not self._result:
            QMessageBox.information(self, "Статистика", "Сначала откройте файл лога.")
            return
        names: dict[int, str] = {}
        if self._dbc and self._result.protocol in _CAN_LIKE:
            for fid, msg in self._dbc.messages.items():
                names[fid & 0x1FFFFFFF] = msg.name
        stats = build_protocol_stats(self._result, dbc_names=names)
        if stats is None or not stats.rows:
            QMessageBox.information(
                self,
                "Статистика",
                "Недостаточно кадров для статистики.",
            )
            return
        dlg = CanStatsDialog(stats, self)
        dlg.filterRequested.connect(self._apply_stat_filter)
        dlg.exec()

    def _apply_stat_filter(self, text: str, target: str) -> None:
        if target == "search":
            self.filter_bar.set_search_text(text)
            self.statusBar().showMessage(f"Поиск: {text}")
        else:
            self.filter_bar.set_id_text(text)
            self.statusBar().showMessage(f"Фильтр: {text}")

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
            partner_rec = None
            p = self._model.pairs.get(i)
            if p is not None and 0 <= p < len(self._result.records):
                partner_rec = self._result.records[p]
            lines = decode_record(
                proto, rec, dbc=self._dbc, partner=partner_rec,
            )
            # краткая строка для таблицы — первая «ценная» после заголовка
            brief = ""
            for ln in lines:
                s = ln.strip()
                if not s or s.startswith("—") or s.startswith("DBC не") or s.startswith("ID "):
                    continue
                if s.startswith("Функция:") or s.startswith("Сервис:") or s.startswith("Сообщение:"):
                    continue
                if (
                    "значение:" in s.lower()
                    or "значение -" in s.lower()
                    or " - " in s and ";" in s
                    or " = " in s
                    or s.startswith("адрес")
                    or s.startswith("регистр")
                    or s.startswith("сигнал")
                    or s.startswith("PID")
                    or s.startswith("сервис")
                ):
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

    def open_sniffer_volume(self) -> None:
        vols = find_sniffer_volumes()
        if not vols:
            QMessageBox.information(
                self,
                "Том SNIFFER",
                "Том не найден.\nПодключите устройство по USB (MSC) "
                "или откройте папку вручную.",
            )
            return
        if len(vols) == 1:
            self.load_folder(vols[0])
            return
        # несколько томов — выбор через диалог папки, стартуя с первого
        path = QFileDialog.getExistingDirectory(
            self,
            "Выберите том SNIFFER",
            str(vols[0]),
        )
        if path:
            self.load_folder(Path(path))

    def load_folder(self, folder: Path, *, keep_file: bool = False) -> None:
        folder = folder.resolve()
        if not folder.is_dir():
            QMessageBox.warning(self, "Ошибка", f"Не папка:\n{folder}")
            return
        self._folder = folder
        prev = self._path
        self.file_list.clear()
        found = list_sniffer_logs(folder)
        for p in found:
            item = QListWidgetItem(f"{p.name}  ·  {format_size(p.stat().st_size)}")
            item.setData(Qt.UserRole, str(p))
            item.setToolTip(f"{p}\n{p.stat().st_size} байт")
            self.file_list.addItem(item)
        self.statusBar().showMessage(f"Папка: {folder} — файлов: {len(found)}")
        if keep_file and prev and any(p == prev for p in found):
            self._highlight_file_list(prev)
            return
        if found:
            self.file_list.setCurrentRow(0)
            self.load_path(found[0])

    def refresh_folder(self) -> None:
        if self._folder and self._folder.is_dir():
            self.load_folder(self._folder, keep_file=True)
        else:
            self.statusBar().showMessage("Папка не открыта")

    def _highlight_file_list(self, path: Path) -> None:
        target = str(path.resolve())
        for i in range(self.file_list.count()):
            item = self.file_list.item(i)
            p = item.data(Qt.UserRole)
            selected = p == target
            item.setSelected(selected)
            if selected:
                self.file_list.setCurrentRow(i)
                item.setBackground(COLORS.file_list_sel_bg)
            else:
                item.setBackground(QColor())

    def _on_file_list_open(self, item: QListWidgetItem) -> None:
        path = item.data(Qt.UserRole)
        if path:
            self.load_path(Path(path))

    def reload_current(self) -> None:
        if not self._path:
            self.statusBar().showMessage("Нет открытого файла")
            return
        self.load_path(self._path)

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
        self._folder = path.parent
        self._model.set_result(result)
        self.detail.set_context(result.protocol, self._dbc)
        self._refresh_decode_column()
        self._fill_markers(result)
        self._apply_protocol_chrome(result.protocol)
        self.path_label.setText(f"  {path.name}  ")
        self.setWindowTitle(f"{path.name} — Анализатор логов Sniffer")
        self._refresh_info_label()
        hint = self._dbc_match_hint()
        status = f"Загружено: {path}"
        if hint:
            status = f"{status}  |  DBC: {hint}"
            if hint.startswith("нет совпадений"):
                status = f"{status} — смените DBC"
        self.statusBar().showMessage(status)
        self._add_recent(path)
        self._highlight_file_list(path)
        self.table.resizeColumnsToContents()
        if self._proxy.rowCount() > 0:
            self.table.selectRow(0)

    def _refresh_info_label(self) -> None:
        if not self._result:
            self.info_label.setText("")
            return
        result = self._result
        proto = result.protocol.value
        n = result.frame_count
        total = len(result.records)
        paired = len(self._model.pairs) // 2
        hdr = result.session_header or "—"
        dbc_note = ""
        if self._dbc:
            match = self._dbc_match_hint()
            dbc_note = f"  |  DBC: {Path(self._dbc.path).name}"
            if match:
                dbc_note += f" ({match})"
        pair_note = "" if result.protocol in _MAP_PROTOCOLS else f"  |  пар TX↔RX: {paired}"
        self.info_label.setText(
            f"Протокол: <b>{proto}</b>  |  кадров: {n}{pair_note}"
            f"  |  строк: {total}  |  {hdr}{dbc_note}"
        )

    def _apply_protocol_chrome(self, protocol: Protocol) -> None:
        is_map = protocol in _MAP_PROTOCOLS
        self.filter_bar.set_protocol_chrome(protocol)
        self.nav_label.setText("Маркер / MAP:" if is_map else "Сессия / метка:")
        self.act_pair.setVisible(not is_map)
        self.act_pair_tb.setVisible(not is_map)
        self.act_can_stats.setEnabled(True)
        self.act_can_stats_tb.setEnabled(True)
        label = "⟵ маркер" if is_map else "⟵ сессия"
        label_n = "маркер ⟶" if is_map else "сессия ⟶"
        self.act_prev_sess.setText(label)
        self.act_next_sess.setText(label_n)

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
            if src.column() < len(cols):
                col_key = cols[src.column()][0]
                if col_key == "ascii":
                    menu.addAction("ASCII ↔ RTU", self._toggle_ascii_rtu)
                elif col_key in ("adr", "addr", "slave"):
                    menu.addAction("BIN ↔ HEX", self._toggle_addr_hex)
            menu.addAction("Выделить текст ячейки", lambda: self.table.edit(idx))
        menu.exec(self.table.viewport().mapToGlobal(pos))

    def _on_header_clicked(self, section: int) -> None:
        if section == self._model.ascii_column():
            self._toggle_ascii_rtu()
        elif section == self._model.addr_column():
            self._toggle_addr_hex()

    def _on_table_clicked(self, index) -> None:
        if not index.isValid():
            return
        src = self._proxy.mapToSource(index)
        cols = getattr(self._model, "_cols", [])
        if src.column() < len(cols):
            col_key = cols[src.column()][0]
            if col_key == "ascii":
                self._toggle_ascii_rtu()
            elif col_key in ("adr", "addr", "slave"):
                self._toggle_addr_hex()

    def _toggle_ascii_rtu(self) -> None:
        as_rtu = self._model.toggle_ascii_rtu()
        self.detail.set_ascii_rtu_mode(as_rtu)
        mode = "RTU" if as_rtu else "ASCII"
        self.statusBar().showMessage(f"Поле данных: {mode} (клик по ASCII/RTU — переключить)")

    def _toggle_addr_hex(self) -> None:
        as_hex = self._model.toggle_addr_hex()
        mode = "HEX" if as_hex else "BIN"
        self.statusBar().showMessage(f"Поле адреса: {mode} (клик по BIN/HEX — переключить)")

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
        partner_rec = None
        if partner is not None and self._result:
            highlight.add(partner)
            partner_rec = self._result.records[partner]
            pair_info = (
                f"↔ Пара: строка {partner_rec.line_no} ({partner_rec.direction}) — Ctrl+P чтобы перейти"
            )
        self._model.set_pair_highlight(highlight)
        self.detail.show_record(rec, pair_info=pair_info, partner=partner_rec)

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
