"""
Реестр плагинов декодеров.

Плагин — функция decode(protocol, record) -> list[str].
Положите .py в эту папку — при старте подхватится автоматически.

Пример: см. example_echo.py
"""
from __future__ import annotations

import importlib
import pkgutil
import traceback
from typing import Callable, Protocol as TypingProtocol

from ..parsers.base import LogRecord, Protocol

DecodeFn = Callable[[Protocol, LogRecord], list[str]]

_REGISTRY: list[tuple[str, DecodeFn]] = []
_LAST_ERRORS: list[str] = []


class DecoderPlugin(TypingProtocol):
    name: str

    def decode(self, protocol: Protocol, record: LogRecord) -> list[str]:
        ...


def register(name: str, fn: DecodeFn) -> None:
    # не дублировать при повторном discover
    _REGISTRY[:] = [(n, f) for n, f in _REGISTRY if n != name]
    _REGISTRY.append((name, fn))


def clear_registry() -> None:
    _REGISTRY.clear()
    _LAST_ERRORS.clear()


def registered_names() -> list[str]:
    return [n for n, _ in _REGISTRY]


def last_discover_errors() -> list[str]:
    return list(_LAST_ERRORS)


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


def discover_builtin_plugins() -> list[str]:
    """Импортирует подмодули log_viewer.plugins (кроме registry). Возвращает имена."""
    import sys
    import log_viewer.plugins as pkg

    _LAST_ERRORS.clear()
    for mod in pkgutil.iter_modules(pkg.__path__, pkg.__name__ + "."):
        if mod.name.endswith(".registry") or mod.name.endswith(".__init__"):
            continue
        try:
            if mod.name in sys.modules:
                importlib.reload(sys.modules[mod.name])
            else:
                importlib.import_module(mod.name)
        except Exception:
            _LAST_ERRORS.append(f"{mod.name}: {traceback.format_exc(limit=1).strip()}")
    return registered_names()
