"""Единый формат строк декода: «поле - …; значение - …»."""
from __future__ import annotations


def fmt_pair(left_label: str, left: str, right_label: str, right: str) -> str:
    return f"  {left_label} - {left}; {right_label} - {right}"


def fmt_reg_value(addr: int, val: int) -> str:
    return fmt_pair(
        "регистр",
        f"{addr} (0x{addr:04X})",
        "значение",
        f"{val} (0x{val:04X})",
    )
