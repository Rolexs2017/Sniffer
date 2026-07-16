#!/usr/bin/env python3
"""CLI для STM32 multi-protocol sniffer + I2C/Modbus scanners."""
from __future__ import annotations

import argparse
import struct
import sys
import time

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    print("Установи зависимости: pip install -r host/requirements.txt", file=sys.stderr)
    sys.exit(1)

from frame_proto import (
    CH_CAN,
    CH_I2C,
    CH_RS485,
    CH_SPI,
    CH_USART,
    CMD_GET_STATUS,
    CMD_PING,
    CMD_SCAN_I2C,
    CMD_SCAN_MODBUS,
    CMD_SET_CAN_BITRATE,
    CMD_SET_CHANNELS,
    CMD_SET_RS485_BAUD,
    CMD_SET_USART_BAUD,
    TYPE_SCAN_I2C,
    TYPE_SCAN_MODBUS,
    Parser,
    encode_cmd,
    format_frame,
)


def list_serial_ports() -> None:
    ports = list(list_ports.comports())
    if not ports:
        print("COM-порты не найдены")
        return
    for p in ports:
        print(f"  {p.device:12} {p.description}")


def parse_channels(s: str) -> int:
    if s.lower() in ("all", "*"):
        return CH_CAN | CH_USART | CH_SPI | CH_I2C | CH_RS485
    mask = 0
    for part in s.replace(",", " ").split():
        p = part.strip().lower()
        if p == "can":
            mask |= CH_CAN
        elif p in ("usart", "uart"):
            mask |= CH_USART
        elif p == "spi":
            mask |= CH_SPI
        elif p == "i2c":
            mask |= CH_I2C
        elif p == "rs485":
            mask |= CH_RS485
        else:
            raise argparse.ArgumentTypeError(f"unknown channel: {part}")
    return mask


def wait_scan(ser, parser: Parser, expect_type: int, timeout: float) -> int:
    t0 = time.time()
    while time.time() - t0 < timeout:
        chunk = ser.read(256)
        if chunk:
            for frame in parser.feed(chunk):
                print(format_frame(frame))
                if frame.type == expect_type:
                    return 0
        else:
            time.sleep(0.01)
    print("timeout waiting for scan result", file=sys.stderr)
    return 2


def main() -> int:
    ap = argparse.ArgumentParser(description="STM32 sniffer + I2C/Modbus-RTU scanner")
    ap.add_argument("-p", "--port", help="COM-порт")
    ap.add_argument("-b", "--baud", type=int, default=115200)
    ap.add_argument("--list", action="store_true", help="список COM-портов")
    ap.add_argument("--channels", type=parse_channels)
    ap.add_argument("--usart-baud", type=int)
    ap.add_argument("--rs485-baud", type=int)
    ap.add_argument("--can-bitrate", type=int)
    ap.add_argument("--ping", action="store_true")
    ap.add_argument("--scan-i2c", action="store_true", help="скан I2C 0x08..0x77")
    ap.add_argument("--i2c-from", type=lambda x: int(x, 0), default=0x08)
    ap.add_argument("--i2c-to", type=lambda x: int(x, 0), default=0x77)
    ap.add_argument("--scan-modbus", action="store_true", help="скан Modbus-RTU по RS485")
    ap.add_argument("--mb-from", type=int, default=1)
    ap.add_argument("--mb-to", type=int, default=32)
    ap.add_argument("--mb-timeout", type=int, default=50, help="мс на адрес")
    args = ap.parse_args()

    if args.list:
        list_serial_ports()
        return 0

    if not args.port:
        print("Укажи -p COMx или --list", file=sys.stderr)
        list_serial_ports()
        return 1

    ser = serial.Serial(args.port, args.baud, timeout=0.05)
    time.sleep(0.3)
    ser.reset_input_buffer()

    def send_cmd(cmd: int, payload: bytes = b"") -> None:
        ser.write(encode_cmd(cmd, payload))

    send_cmd(CMD_PING)
    if args.channels is not None:
        send_cmd(CMD_SET_CHANNELS, bytes([args.channels & 0xFF]))
    if args.usart_baud is not None:
        send_cmd(CMD_SET_USART_BAUD, struct.pack("<I", args.usart_baud))
    if args.rs485_baud is not None:
        send_cmd(CMD_SET_RS485_BAUD, struct.pack("<I", args.rs485_baud))
    if args.can_bitrate is not None:
        send_cmd(CMD_SET_CAN_BITRATE, struct.pack("<I", args.can_bitrate))
    send_cmd(CMD_GET_STATUS)

    parser = Parser()

    if args.scan_i2c:
        send_cmd(CMD_SCAN_I2C, bytes([args.i2c_from & 0xFF, args.i2c_to & 0xFF]))
        return wait_scan(ser, parser, TYPE_SCAN_I2C, timeout=5.0)

    if args.scan_modbus:
        payload = bytes([args.mb_from & 0xFF, args.mb_to & 0xFF]) + struct.pack(
            "<H", args.mb_timeout
        )
        send_cmd(CMD_SCAN_MODBUS, payload)
        # ~timeout_ms * (end-start+1) + margin
        n_addr = max(1, args.mb_to - args.mb_from + 1)
        timeout = n_addr * (args.mb_timeout / 1000.0) + 5.0
        return wait_scan(ser, parser, TYPE_SCAN_MODBUS, timeout=timeout)

    print(f"Listening on {args.port} … Ctrl+C to stop")
    try:
        while True:
            chunk = ser.read(256)
            if chunk:
                for frame in parser.feed(chunk):
                    print(format_frame(frame))
                    if args.ping and frame.type == 0x10:
                        return 0
            else:
                time.sleep(0.005)
    except KeyboardInterrupt:
        print("\nbye")
    finally:
        ser.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
