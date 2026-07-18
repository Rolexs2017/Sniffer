"""Расшифровка логов .SNF (AES-128-CTR, заголовок SNF1).

Совместимо с прошивкой: include/snf_crypto.h + src/snf_crypto.c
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

_SBOX = [
    0x63, 0x7C, 0x77, 0x7B, 0xF2, 0x6B, 0x6F, 0xC5, 0x30, 0x01, 0x67, 0x2B, 0xFE, 0xD7, 0xAB, 0x76,
    0xCA, 0x82, 0xC9, 0x7D, 0xFA, 0x59, 0x47, 0xF0, 0xAD, 0xD4, 0xA2, 0xAF, 0x9C, 0xA4, 0x72, 0xC0,
    0xB7, 0xFD, 0x93, 0x26, 0x36, 0x3F, 0xF7, 0xCC, 0x34, 0xA5, 0xE5, 0xF1, 0x71, 0xD8, 0x31, 0x15,
    0x04, 0xC7, 0x23, 0xC3, 0x18, 0x96, 0x05, 0x9A, 0x07, 0x12, 0x80, 0xE2, 0xEB, 0x27, 0xB2, 0x75,
    0x09, 0x83, 0x2C, 0x1A, 0x1B, 0x6E, 0x5A, 0xA0, 0x52, 0x3B, 0xD6, 0xB3, 0x29, 0xE3, 0x2F, 0x84,
    0x53, 0xD1, 0x00, 0xED, 0x20, 0xFC, 0xB1, 0x5B, 0x6A, 0xCB, 0xBE, 0x39, 0x4A, 0x4C, 0x58, 0xCF,
    0xD0, 0xEF, 0xAA, 0xFB, 0x43, 0x4D, 0x33, 0x85, 0x45, 0xF9, 0x02, 0x7F, 0x50, 0x3C, 0x9F, 0xA8,
    0x51, 0xA3, 0x40, 0x8F, 0x92, 0x9D, 0x38, 0xF5, 0xBC, 0xB6, 0xDA, 0x21, 0x10, 0xFF, 0xF3, 0xD2,
    0xCD, 0x0C, 0x13, 0xEC, 0x5F, 0x97, 0x44, 0x17, 0xC4, 0xA7, 0x7E, 0x3D, 0x64, 0x5D, 0x19, 0x73,
    0x60, 0x81, 0x4F, 0xDC, 0x22, 0x2A, 0x90, 0x88, 0x46, 0xEE, 0xB8, 0x14, 0xDE, 0x5E, 0x0B, 0xDB,
    0xE0, 0x32, 0x3A, 0x0A, 0x49, 0x06, 0x24, 0x5C, 0xC2, 0xD3, 0xAC, 0x62, 0x91, 0x95, 0xE4, 0x79,
    0xE7, 0xC8, 0x37, 0x6D, 0x8D, 0xD5, 0x4E, 0xA9, 0x6C, 0x56, 0xF4, 0xEA, 0x65, 0x7A, 0xAE, 0x08,
    0xBA, 0x78, 0x25, 0x2E, 0x1C, 0xA6, 0xB4, 0xC6, 0xE8, 0xDD, 0x74, 0x1F, 0x4B, 0xBD, 0x8B, 0x8A,
    0x70, 0x3E, 0xB5, 0x66, 0x48, 0x03, 0xF6, 0x0E, 0x61, 0x35, 0x57, 0xB9, 0x86, 0xC1, 0x1D, 0x9E,
    0xE1, 0xF8, 0x98, 0x11, 0x69, 0xD9, 0x8E, 0x94, 0x9B, 0x1E, 0x87, 0xE9, 0xCE, 0x55, 0x28, 0xDF,
    0x8C, 0xA1, 0x89, 0x0D, 0xBF, 0xE6, 0x42, 0x68, 0x41, 0x99, 0x2D, 0x0F, 0xB0, 0x54, 0xBB, 0x16,
]

_RCON = [0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80, 0x1B, 0x36]


def _xtime(x: int) -> int:
    return ((x << 1) ^ (0x1B if (x & 0x80) else 0)) & 0xFF


def _key_expansion(key: bytes) -> list[int]:
    rk = list(key)
    for i in range(4, 44):
        t = rk[4 * (i - 1) : 4 * i]
        if i % 4 == 0:
            t = [
                _SBOX[t[1]] ^ _RCON[i // 4],
                _SBOX[t[2]],
                _SBOX[t[3]],
                _SBOX[t[0]],
            ]
        rk.extend(
            [
                rk[4 * (i - 4)] ^ t[0],
                rk[4 * (i - 4) + 1] ^ t[1],
                rk[4 * (i - 4) + 2] ^ t[2],
                rk[4 * (i - 4) + 3] ^ t[3],
            ]
        )
    return rk


def _add_round_key(s: list[int], rk: list[int], round_: int) -> None:
    for i in range(16):
        s[i] ^= rk[round_ * 16 + i]


def _sub_bytes(s: list[int]) -> None:
    for i in range(16):
        s[i] = _SBOX[s[i]]


def _shift_rows(s: list[int]) -> None:
    s[1], s[5], s[9], s[13] = s[5], s[9], s[13], s[1]
    s[2], s[6], s[10], s[14] = s[10], s[14], s[2], s[6]
    s[3], s[7], s[11], s[15] = s[15], s[3], s[7], s[11]


def _mix_columns(s: list[int]) -> None:
    for i in range(4):
        a0, a1, a2, a3 = s[i * 4 : i * 4 + 4]
        s[i * 4] = _xtime(a0) ^ _xtime(a1) ^ a1 ^ a2 ^ a3
        s[i * 4 + 1] = a0 ^ _xtime(a1) ^ _xtime(a2) ^ a2 ^ a3
        s[i * 4 + 2] = a0 ^ a1 ^ _xtime(a2) ^ _xtime(a3) ^ a3
        s[i * 4 + 3] = _xtime(a0) ^ a0 ^ a1 ^ a2 ^ _xtime(a3)


def _aes_encrypt_block(rk: list[int], block: bytes) -> bytes:
    s = list(block)
    _add_round_key(s, rk, 0)
    for round_ in range(1, 10):
        _sub_bytes(s)
        _shift_rows(s)
        _mix_columns(s)
        _add_round_key(s, rk, round_)
    _sub_bytes(s)
    _shift_rows(s)
    _add_round_key(s, rk, 10)
    return bytes(s)


def derive_key(uid: bytes) -> bytes:
    if len(uid) != SNF_UID_SIZE:
        raise ValueError("uid must be 12 bytes")
    seed = bytearray(_SECRET)
    for i, b in enumerate(uid):
        seed[i % 16] ^= b
        j = (i * 3) % 16
        seed[j] = (seed[j] + b + i) & 0xFF
    rk = _key_expansion(_SECRET)
    return _aes_encrypt_block(rk, bytes(seed))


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


def aes_ctr_crypt(key: bytes, iv: bytes, offset: int, data: bytes) -> bytes:
    rk = _key_expansion(key)
    ctr = bytearray(iv)
    block_n = offset // 16
    rem = offset % 16
    c = ((ctr[12] << 24) | (ctr[13] << 16) | (ctr[14] << 8) | ctr[15]) + block_n
    ctr[12] = (c >> 24) & 0xFF
    ctr[13] = (c >> 16) & 0xFF
    ctr[14] = (c >> 8) & 0xFF
    ctr[15] = c & 0xFF

    out = bytearray(len(data))
    i = 0
    if rem and data:
        stream = _aes_encrypt_block(rk, bytes(ctr))
        n = min(16 - rem, len(data))
        for j in range(n):
            out[i] = data[i] ^ stream[rem + j]
            i += 1
        # inc ctr
        for k in range(15, 11, -1):
            ctr[k] = (ctr[k] + 1) & 0xFF
            if ctr[k]:
                break
    while i + 16 <= len(data):
        stream = _aes_encrypt_block(rk, bytes(ctr))
        for j in range(16):
            out[i + j] = data[i + j] ^ stream[j]
        i += 16
        for k in range(15, 11, -1):
            ctr[k] = (ctr[k] + 1) & 0xFF
            if ctr[k]:
                break
    if i < len(data):
        stream = _aes_encrypt_block(rk, bytes(ctr))
        j = 0
        while i < len(data):
            out[i] = data[i] ^ stream[j]
            i += 1
            j += 1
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
    return aes_ctr_crypt(key, h["iv"], 0, cipher)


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
    cipher = aes_ctr_crypt(key, iv, 0, plain)
    return hdr + cipher


def read_snf_text(path: str | Path) -> str:
    data = Path(path).read_bytes()
    plain = decrypt_snf(data)
    for enc in ("utf-8", "utf-8-sig", "cp1251", "latin-1"):
        try:
            return plain.decode(enc)
        except UnicodeDecodeError:
            continue
    return plain.decode("latin-1", errors="replace")
