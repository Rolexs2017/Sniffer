"""
Реестр плагинов декодеров.

Плагин — функция или объект с методом decode(protocol, record) -> list[str].
Положите .py в эту папку или зарегистрируйте в коде.

Пример: см. example_echo.py
"""
from __future__ import annotations

import importlib
import pkgutil
from typing import Callable, Protocol as TypingProtocol

from ..parsers.base import LogRecord, Protocol

DecodeFn = Callable[[Protocol, LogRecord], list[str]]

_REGISTRY: list[tuple[str, DecodeFn]] = []


class DecoderPlugin(TypingProtocol):
    name: str

    def decode(self, protocol: Protocol, record: LogRecord) -> list[str]:
        ...


def register(name: str, fn: DecodeFn) -> None:
    _REGISTRY.append((name, fn))


def clear_registry() -> None:
    _REGISTRY.clear()


def run_plugins(protocol: Protocol, record: LogRecord) -> list[str]:
    out: list[str] = []
    for name, fn in _REGISTRY:
        try:
            lines = fn(protocol, record) or []
            if lines:
                out.append(f"[{name}]")
                out.extend(f"  {ln}" if not ln.startswith(" ") else ln for ln in lines)
        except Exception as e:
            out.append(f"[{name}] ошибка: {e}")
    return out


def discover_builtin_plugins() -> None:
    """Импортирует подмодули log_viewer.plugins (кроме registry)."""
    import log_viewer.plugins as pkg

    for mod in pkgutil.iter_modules(pkg.__path__, pkg.__name__ + "."):
        if mod.name.endswith(".registry"):
            continue
        try:
            importlib.import_module(mod.name)
        except Exception:
            pass
