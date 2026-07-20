"""Скан папки тома SNIFFER и известные имена логов."""
from __future__ import annotations

import string
import sys
from pathlib import Path

KNOWN_NAMES = (
    "CAN.SNF",
    "CAN2.SNF",
    "MB.SNF",
    "MB2.SNF",
    "UART.SNF",
    "UART2.SNF",
    "I2C.SNF",
    "I2C2.SNF",
    "OBD.SNF",
    "OBD2.SNF",
    "OBDMAP.SNF",
    "OBDMAP2.SNF",
    "CANMAP.SNF",
    "MBMAP.SNF",
    "I2CMAP.SNF",
)

_KNOWN_STEMS = frozenset(
    {
        "CAN", "CAN2", "MB", "MB2", "UART", "UART2",
        "I2C", "I2C2", "OBD", "OBD2", "OBDMAP", "OBDMAP2",
        "CANMAP", "CANMAP2", "MBMAP", "I2CMAP", "ODBMAP", "ODBMAP2",
    }
)

_LEGACY_PREFIXES = (
    "CANLOG", "MBLOG", "UARTLOG", "I2CLOG", "OBDLOG", "OBDSCA",
)


def list_sniffer_logs(folder: Path) -> list[Path]:
    """Вернуть список файлов логов/карт в папке (SNF + старые TXT/LOG)."""
    folder = folder.resolve()
    found: list[Path] = []
    for name in KNOWN_NAMES:
        p = folder / name
        if p.is_file():
            found.append(p)

    globs: list[Path] = []
    for pat in ("*.TXT", "*.txt", "*.SNF", "*.snf"):
        globs.extend(sorted(folder.glob(pat)))
    for p in globs:
        up = p.name.upper()
        stem = p.stem.upper()
        if p in found or not up.endswith((".TXT", ".SNF")):
            continue
        if stem in _KNOWN_STEMS or stem.startswith(_LEGACY_PREFIXES):
            found.append(p)
    return found


def _volume_label(root: Path) -> str:
    """Метка тома Windows (пусто на других ОС / при ошибке)."""
    if sys.platform != "win32":
        return ""
    try:
        import ctypes
        from ctypes import wintypes

        GetVolumeInformationW = ctypes.windll.kernel32.GetVolumeInformationW
        label = ctypes.create_unicode_buffer(261)
        serial = wintypes.DWORD()
        max_comp = wintypes.DWORD()
        flags = wintypes.DWORD()
        fs_name = ctypes.create_unicode_buffer(261)
        drive = str(root)
        if not drive.endswith("\\"):
            drive += "\\"
        ok = GetVolumeInformationW(
            drive,
            label,
            261,
            ctypes.byref(serial),
            ctypes.byref(max_comp),
            ctypes.byref(flags),
            fs_name,
            261,
        )
        return label.value if ok else ""
    except (OSError, AttributeError, ValueError, TypeError):
        return ""


def find_sniffer_volumes() -> list[Path]:
    """Найти смонтированные тома с логами Sniffer (или меткой SNIFFER)."""
    roots: list[Path] = []
    if sys.platform == "win32":
        candidates = [Path(f"{letter}:/") for letter in string.ascii_uppercase]
    else:
        candidates = [Path("/media"), Path("/mnt"), Path("/Volumes")]
        extra: list[Path] = []
        for base in candidates:
            if base.is_dir():
                extra.extend(p for p in base.iterdir() if p.is_dir())
        candidates = extra

    seen: set[Path] = set()
    for root in candidates:
        try:
            if not root.exists() or not root.is_dir():
                continue
            resolved = root.resolve()
        except OSError:
            continue
        if resolved in seen:
            continue
        label = _volume_label(root).upper()
        has_logs = bool(list_sniffer_logs(root))
        if has_logs or label == "SNIFFER":
            seen.add(resolved)
            roots.append(resolved)
    return roots


def format_size(n: int) -> str:
    if n < 1024:
        return f"{n} B"
    if n < 1024 * 1024:
        return f"{n / 1024:.1f} KB"
    return f"{n / (1024 * 1024):.1f} MB"
