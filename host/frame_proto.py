"""Бинарный протокол кадров (зеркало firmware frame_proto)."""
from __future__ import annotations

import struct
from dataclasses import dataclass
from typing import Iterator, Optional

MAGIC = b"\xaa\x55"
MAX_PAYLOAD = 512

TYPE_CAN = 0x01
TYPE_USART = 0x02
TYPE_SPI = 0x03
TYPE_I2C = 0x04
TYPE_RS485 = 0x05
TYPE_STATUS = 0x10
TYPE_LOG = 0x11
TYPE_SCAN_I2C = 0x20
TYPE_SCAN_MODBUS = 0x21
TYPE_CMD = 0x80

CMD_PING = 0x01
CMD_SET_CHANNELS = 0x02
CMD_SET_USART_BAUD = 0x03
CMD_SET_RS485_BAUD = 0x04
CMD_SET_CAN_BITRATE = 0x05
CMD_GET_STATUS = 0x06
CMD_SCAN_I2C = 0x10
CMD_SCAN_MODBUS = 0x11

CH_CAN = 1 << 0
CH_USART = 1 << 1
CH_SPI = 1 << 2
CH_I2C = 1 << 3
CH_RS485 = 1 << 4

TYPE_NAMES = {
    TYPE_CAN: "CAN",
    TYPE_USART: "USART",
    TYPE_SPI: "SPI",
    TYPE_I2C: "I2C",
    TYPE_RS485: "RS485",
    TYPE_STATUS: "STATUS",
    TYPE_LOG: "LOG",
    TYPE_SCAN_I2C: "SCAN_I2C",
    TYPE_SCAN_MODBUS: "SCAN_MODBUS",
}


def crc8(data: bytes) -> int:
    crc = 0
    for b in data:
        crc ^= b
        for _ in range(8):
            if crc & 0x80:
                crc = ((crc << 1) ^ 0x31) & 0xFF
            else:
                crc = (crc << 1) & 0xFF
    return crc


@dataclass
class Frame:
    type: int
    flags: int
    payload: bytes

    @property
    def name(self) -> str:
        return TYPE_NAMES.get(self.type, f"0x{self.type:02X}")


def encode(frame_type: int, flags: int, payload: bytes = b"") -> bytes:
    if len(payload) > MAX_PAYLOAD:
        raise ValueError("payload too large")
    hdr = bytes([frame_type, flags]) + struct.pack("<H", len(payload))
    body = hdr + payload
    return MAGIC + body + bytes([crc8(body)])


def encode_cmd(cmd: int, payload: bytes = b"") -> bytes:
    return encode(TYPE_CMD, 0, bytes([cmd]) + payload)


class Parser:
    def __init__(self) -> None:
        self._buf = bytearray()

    def feed(self, data: bytes) -> Iterator[Frame]:
        self._buf.extend(data)
        while True:
            frame = self._try_one()
            if frame is None:
                break
            yield frame

    def _try_one(self) -> Optional[Frame]:
        buf = self._buf
        while len(buf) >= 2 and not (buf[0] == 0xAA and buf[1] == 0x55):
            del buf[0]
        if len(buf) < 6:
            return None
        typ, flags, length = buf[2], buf[3], struct.unpack_from("<H", buf, 4)[0]
        total = 6 + length + 1
        if length > MAX_PAYLOAD:
            del buf[0]
            return None
        if len(buf) < total:
            return None
        payload = bytes(buf[6 : 6 + length])
        expect = crc8(bytes(buf[2 : 6 + length]))
        got = buf[6 + length]
        del buf[:total]
        if expect != got:
            return None
        return Frame(typ, flags, payload)


def _fmt_scan(label: str, payload: bytes) -> str:
    if not payload:
        return f"{label} <empty>"
    n = payload[0]
    addrs = payload[1 : 1 + n]
    if label == "SCAN_I2C":
        lst = " ".join(f"0x{a:02X}" for a in addrs)
    else:
        lst = " ".join(str(a) for a in addrs)
    return f"{label} found={n}: {lst if lst else '(none)'}"


def format_frame(f: Frame) -> str:
    if f.type == TYPE_CAN:
        if len(f.payload) < 4:
            return "CAN <short>"
        can_id = (f.payload[0] << 16) | (f.payload[1] << 8) | f.payload[2]
        dlc = f.payload[3]
        data = f.payload[4 : 4 + dlc]
        ext = "EXT" if f.flags & 1 else "STD"
        rtr = " RTR" if f.flags & 2 else ""
        return f"CAN {ext}{rtr} id=0x{can_id:X} dlc={dlc} {data.hex(' ')}"
    if f.type == TYPE_I2C:
        if not f.payload:
            return "I2C <empty>"
        addr = f.payload[0]
        data = f.payload[1:]
        rw = "RD" if f.flags & 1 else "WR"
        nack = " NACK" if f.flags & 2 else ""
        return f"I2C {rw}{nack} addr=0x{addr:02X} {data.hex(' ')}"
    if f.type == TYPE_SCAN_I2C:
        return _fmt_scan("SCAN_I2C", f.payload)
    if f.type == TYPE_SCAN_MODBUS:
        return _fmt_scan("SCAN_MODBUS", f.payload)
    if f.type == TYPE_LOG:
        try:
            msg = f.payload.decode("utf-8", errors="replace")
        except Exception:
            msg = f.payload.hex(" ")
        return f"LOG {msg}"
    if f.type == TYPE_STATUS and len(f.payload) >= 13:
        ch = f.payload[0]
        usart = struct.unpack_from("<I", f.payload, 1)[0]
        rs485 = struct.unpack_from("<I", f.payload, 5)[0]
        can = struct.unpack_from("<I", f.payload, 9)[0]
        return f"STATUS ch=0x{ch:02X} usart={usart} rs485={rs485} can={can}"
    if f.type in (TYPE_USART, TYPE_RS485, TYPE_SPI):
        text = ""
        try:
            text = f.payload.decode("utf-8", errors="ignore")
            if any(c < " " and c not in "\r\n\t" for c in text):
                text = ""
        except Exception:
            text = ""
        hexpart = f.payload.hex(" ")
        if text and (text.isprintable() or any(c in text for c in "\r\n\t")):
            return f"{f.name} [{len(f.payload)}] {hexpart} | {text!r}"
        return f"{f.name} [{len(f.payload)}] {hexpart}"
    return f"{f.name} flags=0x{f.flags:02X} {f.payload.hex(' ')}"
