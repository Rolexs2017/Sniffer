"""Скан папки тома SNIFFER и известные имена логов."""
from __future__ import annotations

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
