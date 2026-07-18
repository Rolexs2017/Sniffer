"""Проверка размера прошивки после сборки (лимит STM32F411CC = 256 KiB)."""
from __future__ import annotations

import sys
from pathlib import Path

FLASH_LIMIT = 256 * 1024
WARN_PCT = 90


def main() -> int:
    # PlatformIO: python scripts/check_fw_size.py .pio/build/env/firmware.elf
    if len(sys.argv) < 2:
        print("usage: check_fw_size.py <firmware.elf|bin>")
        return 2
    path = Path(sys.argv[1])
    if not path.is_file():
        print(f"missing: {path}")
        return 1
    if path.suffix.lower() == ".bin":
        size = path.stat().st_size
        print(f"bin size: {size} / {FLASH_LIMIT} ({100.0 * size / FLASH_LIMIT:.1f}%)")
        if size > FLASH_LIMIT:
            print("ERROR: exceeds flash")
            return 1
        if size * 100 >= FLASH_LIMIT * WARN_PCT:
            print("WARN: flash nearly full")
        return 0

    # Prefer arm-none-eabi-size if available via PATH / PIO
    import subprocess

    try:
        out = subprocess.check_output(
            ["arm-none-eabi-size", "-A", str(path)], text=True, errors="replace"
        )
    except (OSError, subprocess.CalledProcessError) as e:
        # fallback: .bin sibling
        bin_path = path.with_suffix(".bin")
        if bin_path.is_file():
            return main_with([str(bin_path)])
        print(f"size tool failed: {e}")
        return 1

    text = 0
    data = 0
    bss = 0
    for line in out.splitlines():
        parts = line.split()
        if len(parts) >= 2 and parts[0] in (".text", ".data", ".rodata", ".init", ".fini"):
            try:
                text += int(parts[1])
            except ValueError:
                pass
        if len(parts) >= 2 and parts[0] == ".data":
            try:
                data = int(parts[1])
            except ValueError:
                pass
        if len(parts) >= 2 and parts[0] == ".bss":
            try:
                bss = int(parts[1])
            except ValueError:
                pass

    # Also parse classic one-line summary
    try:
        summary = subprocess.check_output(
            ["arm-none-eabi-size", str(path)], text=True, errors="replace"
        ).strip().splitlines()
        if len(summary) >= 2:
            cols = summary[1].split()
            flash = int(cols[0]) + int(cols[1])  # text + data
            ram = int(cols[1]) + int(cols[2])
            print(f"flash(text+data)={flash} / {FLASH_LIMIT} ({100.0 * flash / FLASH_LIMIT:.1f}%)")
            print(f"ram(data+bss)={ram}")
            if flash > FLASH_LIMIT:
                print("ERROR: exceeds flash")
                return 1
            if flash * 100 >= FLASH_LIMIT * WARN_PCT:
                print("WARN: flash nearly full")
            return 0
    except (OSError, subprocess.CalledProcessError, ValueError, IndexError):
        pass

    print(out)
    print(f"(parsed text~{text} data~{data} bss~{bss})")
    return 0


def main_with(argv: list[str]) -> int:
    sys.argv = ["check_fw_size.py"] + argv
    return main()


if __name__ == "__main__":
    raise SystemExit(main())
