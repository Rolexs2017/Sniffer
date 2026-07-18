#!/usr/bin/env python3
"""Smoke: encrypt/decrypt .SNF round-trip (совместимо с прошивкой)."""
from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "pc" / "log_viewer"))

from log_viewer.snf import decrypt_snf, encrypt_snf, is_snf_bytes, parse_header  # noqa: E402


def main() -> int:
    sample_txt = ROOT / "samples" / "usb_logs" / "MBLOG.TXT"
    out_snf = ROOT / "samples" / "usb_logs" / "MBLOG.SNF"
    if not sample_txt.is_file():
        plain = b"# SESSION Modbus test\r\nTX (1, 0x03) 01 03 00 00 00 01\r\n"
        print(f"sample missing, using built-in ({len(plain)} B)")
    else:
        plain = sample_txt.read_bytes()
        # keep smoke fast
        if len(plain) > 4096:
            plain = plain[:4096]
        print(f"plaintext from {sample_txt.name}: {len(plain)} B")

    uid = bytes([0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB, 0xCC])
    iv = bytes(range(16))
    blob = encrypt_snf(plain, uid=uid, iv=iv, kind=1)
    assert is_snf_bytes(blob)
    h = parse_header(blob)
    assert h["plain_len"] == len(plain)
    assert h["uid"] == uid
    back = decrypt_snf(blob)
    assert back == plain, "round-trip mismatch"
    out_snf.write_bytes(blob)
    print(f"OK: wrote {out_snf} ({len(blob)} B disk, {len(plain)} B plain)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
