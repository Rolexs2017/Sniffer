"""Расшифровка логов .SNF (XOR-обфускация, заголовок SNF1).

Совместимо с прошивкой: include/snf_crypto.h + src/snf_crypto.c
Не криптозащита — только чтобы сырой файл на USB не читался как текст.
"""
from __future__ import annotations

import struct
from pathlib import Path

SNF_MAGIC = b"SNF1"
SNF_VERSION = 1
SNF_HEADER_SIZE = 64
SNF_UID_SIZE = 12
SNF_IV_SIZE = 16
SNF_KEY_SIZE = 16

# Должен совпадать с SNF_CRYPTO_SECRET_BYTES в include/sniffer_config.h
_SECRET = bytes(
    [
        0x53,
        0x4E,
        0x49,
        0x46,
        0x46,
        0x45,
        0x52,
        0x21,
        0xA5,
        0x5A,
        0xC3,
        0x3C,
        0x12,
        0x34,
        0x56,
        0x78,
    ]
)


def derive_key(uid: bytes) -> bytes:
    if len(uid) != SNF_UID_SIZE:
        raise ValueError("uid must be 12 bytes")
    key = bytearray(_SECRET)
    for i, b in enumerate(uid):
        key[i % 16] ^= b
        j = (i * 3) % 16
        key[j] = (key[j] + b + i) & 0xFF
    return bytes(key)


def hdr_crc(packed40: bytes) -> int:
    c = 0
    for b in packed40[:40]:
        c = (c * 131 + b) & 0xFFFFFFFF
    return c


def parse_header(raw: bytes) -> dict:
    if len(raw) < SNF_HEADER_SIZE:
        raise ValueError("SNF header too short")
    if raw[0:4] != SNF_MAGIC or raw[4] != SNF_VERSION:
        raise ValueError("not SNF1")
    c = hdr_crc(raw)
    got = struct.unpack_from("<I", raw, 40)[0]
    if c != got:
        raise ValueError("SNF header CRC mismatch")
    uid = raw[8:20]
    iv = raw[20:36]
    plain_len = struct.unpack_from("<I", raw, 36)[0]
    return {
        "kind": raw[5],
        "flags": raw[6],
        "uid": uid,
        "iv": iv,
        "plain_len": plain_len,
    }


def xor_crypt(key: bytes, iv: bytes, offset: int, data: bytes) -> bytes:
    if len(key) != SNF_KEY_SIZE or len(iv) != SNF_IV_SIZE:
        raise ValueError("bad key/iv size")
    out = bytearray(len(data))
    for i, b in enumerate(data):
        pos = offset + i
        ks = key[pos % 16] ^ iv[pos % 16] ^ (pos & 0xFF) ^ ((pos >> 8) & 0xFF)
        out[i] = b ^ ks
    return bytes(out)


def is_snf_bytes(data: bytes) -> bool:
    return len(data) >= 4 and data[0:4] == SNF_MAGIC


def is_snf_path(path: str | Path) -> bool:
    return Path(path).suffix.upper() == ".SNF"


def decrypt_snf(data: bytes) -> bytes:
    h = parse_header(data)
    if SNF_HEADER_SIZE + h["plain_len"] > len(data):
        raise ValueError("SNF truncated")
    key = derive_key(h["uid"])
    cipher = data[SNF_HEADER_SIZE : SNF_HEADER_SIZE + h["plain_len"]]
    return xor_crypt(key, h["iv"], 0, cipher)


def _hex_bytes(data: bytes) -> str:
    return data.hex().upper()


def expand_bin1_plaintext(plain: bytes) -> bytes:
    """Если есть `# FMT bin1`, развернуть бинарные кадры 0xA5 в ASCII-строки."""
    if b"# FMT bin1" not in plain[:512]:
        return plain

    out = bytearray()
    i = 0
    n = len(plain)
    while i < n:
        if plain[i] == 0xA5 and i + 5 <= n:
            typ = plain[i + 1]
            meta_len = plain[i + 2]
            payload = plain[i + 3] | (plain[i + 4] << 8)
            total = 5 + payload
            if payload < meta_len or i + total > n:
                out.append(plain[i])
                i += 1
                continue
            meta = plain[i + 5 : i + 5 + meta_len]
            body = plain[i + 5 + meta_len : i + total]
            if typ == 1:  # UART
                line = f"RX ({_hex_bytes(body)})\r\n"
            elif typ == 2:  # MB
                direction = {0: "TX", 1: "RX", 3: "BAD"}.get(meta[0] if meta else 0, "RX")
                addr = meta[1] if len(meta) > 1 else 0
                fc = meta[2] if len(meta) > 2 else 0
                crc = "OK" if (len(meta) > 3 and meta[3]) else "FAIL"
                line = f"{direction} ({addr:03d}, FC/{fc:02X}, {_hex_bytes(body)}, {crc})\r\n"
            elif typ == 3:  # I2C
                addr = meta[0] if meta else 0
                flags = meta[1] if len(meta) > 1 else 0
                ack = "NACK" if (flags & 0x02) else "ACK"
                tag = "RX" if (flags & 0x01) else "TX"
                line = f"S {tag} P (adr-0x{addr:02X}, {ack}, {_hex_bytes(body)})\r\n"
            elif typ == 4:  # CAN
                if len(meta) >= 6:
                    can_id = meta[0] | (meta[1] << 8) | (meta[2] << 16) | (meta[3] << 24)
                    ext = 1 if (meta[4] & 1) else 0
                    rtr = 1 if (meta[4] & 2) else 0
                    line = (
                        f"RX (id-0x{can_id:X}, ext-{ext}, rtr-{rtr}, "
                        f"datd-{_hex_bytes(body)})\r\n"
                    )
                else:
                    line = f"RX (CAN {_hex_bytes(body)})\r\n"
            else:
                line = f"# BIN typ={typ} {_hex_bytes(body)}\r\n"
            out.extend(line.encode("ascii", errors="replace"))
            i += total
            continue
        # текстовый заголовок / прочее до следующего 0xA5
        j = plain.find(b"\xa5", i + 1)
        if j < 0:
            out.extend(plain[i:])
            break
        chunk = plain[i:j]
        # не копировать «сырой» мусор между bin-кадрами, если это не ASCII-строки
        if b"# " in chunk or b"\r\n" in chunk:
            out.extend(chunk)
        i = j
    return bytes(out)


def pack_header(uid: bytes, iv: bytes, plain_len: int, kind: int = 0) -> bytes:
    out = bytearray(SNF_HEADER_SIZE)
    out[0:4] = SNF_MAGIC
    out[4] = SNF_VERSION
    out[5] = kind & 0xFF
    out[8:20] = uid
    out[20:36] = iv
    struct.pack_into("<I", out, 36, plain_len)
    c = hdr_crc(out)
    struct.pack_into("<I", out, 40, c)
    return bytes(out)


def encrypt_snf(plain: bytes, uid: bytes | None = None, iv: bytes | None = None, kind: int = 0) -> bytes:
    if uid is None:
        uid = bytes([0xA5] * SNF_UID_SIZE)
    if iv is None:
        iv = bytes(range(16))
    if len(uid) != SNF_UID_SIZE or len(iv) != SNF_IV_SIZE:
        raise ValueError("bad uid/iv size")
    key = derive_key(uid)
    hdr = pack_header(uid, iv, len(plain), kind)
    cipher = xor_crypt(key, iv, 0, plain)
    return hdr + cipher


def read_snf_text(path: str | Path) -> str:
    data = Path(path).read_bytes()
    plain = expand_bin1_plaintext(decrypt_snf(data))
    for enc in ("utf-8", "utf-8-sig", "cp1251", "latin-1"):
        try:
            return plain.decode(enc)
        except UnicodeDecodeError:
            continue
    return plain.decode("latin-1", errors="replace")
