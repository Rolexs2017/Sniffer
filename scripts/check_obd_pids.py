"""Сверка числа Mode01 PID между FW (obd_decode.c) и PC (obd_pids.py)."""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FW = ROOT / "src" / "obd_decode.c"
PC = ROOT / "pc" / "log_viewer" / "log_viewer" / "decoders" / "obd_pids.py"


def fw_pids(text: str) -> set[int]:
    # Only cases inside obd_pid_name() — ignore uds_nrc_name etc.
    m = re.search(
        r"const char \*obd_pid_name\(uint8_t pid\)\s*\{(.*?)^\}",
        text,
        re.S | re.M,
    )
    body = m.group(1) if m else text
    return {int(x.group(1), 16) for x in re.finditer(r"case\s+0x([0-9A-Fa-f]{2})\s*:", body)}


def pc_pids(text: str) -> set[int]:
    # Keys in PID table: 0x0C: (
    return {
        int(m.group(1), 16)
        for m in re.finditer(r"(?m)^\s*0x([0-9A-Fa-f]{2})\s*:", text)
    }


def main() -> int:
    if not FW.is_file() or not PC.is_file():
        print("missing sources")
        return 1
    a = fw_pids(FW.read_text(encoding="utf-8", errors="replace"))
    b = pc_pids(PC.read_text(encoding="utf-8", errors="replace"))
    only_fw = sorted(a - b)
    only_pc = sorted(b - a)
    print(f"FW unique case-pids: {len(a)}")
    print(f"PC hex literals:     {len(b)}")
    if only_fw:
        print("only in FW:", ", ".join(f"0x{x:02X}" for x in only_fw[:40]),
              ("..." if len(only_fw) > 40 else ""))
    if only_pc:
        print("only in PC (may include non-PID hex):",
              ", ".join(f"0x{x:02X}" for x in only_pc[:40]),
              ("..." if len(only_pc) > 40 else ""))
    # Soft check: FW PIDs should appear in PC
    missing = sorted(a - b)
    if missing:
        print(f"WARN: {len(missing)} FW PID cases missing from PC literals")
        return 1
    print("OK: all FW case-PIDs present in PC source")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
