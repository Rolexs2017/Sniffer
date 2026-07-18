"""База стандартных OBD-II Mode 01 PID + разбор из datd."""
from __future__ import annotations

from dataclasses import dataclass
from typing import Callable


@dataclass(frozen=True)
class PidInfo:
    pid: int
    name: str
    unit: str
    formula: str
    decode: Callable[[bytes], str]


def _a(data: bytes) -> int:
    return data[0] if data else 0


def _b(data: bytes) -> int:
    return data[1] if len(data) > 1 else 0


def _pid04(d: bytes) -> str:
    return f"{_a(d) * 100 / 255:.1f}"


def _pid05(d: bytes) -> str:
    return f"{_a(d) - 40}"


def _pid06(d: bytes) -> str:
    return f"{(_a(d) - 128) * 100 / 128:.1f}"


def _pid0b(d: bytes) -> str:
    return f"{_a(d)}"


def _pid0c(d: bytes) -> str:
    return f"{((_a(d) * 256) + _b(d)) / 4:.2f}"


def _pid0d(d: bytes) -> str:
    return f"{_a(d)}"


def _pid0f(d: bytes) -> str:
    return f"{_a(d) - 40}"


def _pid11(d: bytes) -> str:
    return f"{_a(d) * 100 / 255:.1f}"


def _pid1f(d: bytes) -> str:
    return f"{(_a(d) * 256) + _b(d)}"


def _pid21(d: bytes) -> str:
    return f"{(_a(d) * 256) + _b(d)}"


def _pid2f(d: bytes) -> str:
    return f"{_a(d) * 100 / 255:.1f}"


def _pid42(d: bytes) -> str:
    return f"{((_a(d) * 256) + _b(d)) / 1000:.3f}"


def _pid43(d: bytes) -> str:
    return f"{((_a(d) * 256) + _b(d)) * 100 / 255:.1f}"


def _pid45(d: bytes) -> str:
    return f"{_a(d) * 100 / 255:.1f}"


def _pid46(d: bytes) -> str:
    return f"{_a(d) - 40}"


PID_DB: dict[int, PidInfo] = {
    0x04: PidInfo(0x04, "Calculated engine load", "%", "A*100/255", _pid04),
    0x05: PidInfo(0x05, "Engine coolant temperature", "°C", "A-40", _pid05),
    0x06: PidInfo(0x06, "Short term fuel trim — Bank 1", "%", "(A-128)*100/128", _pid06),
    0x07: PidInfo(0x07, "Long term fuel trim — Bank 1", "%", "(A-128)*100/128", _pid06),
    0x0B: PidInfo(0x0B, "Intake manifold absolute pressure", "kPa", "A", _pid0b),
    0x0C: PidInfo(0x0C, "Engine RPM", "rpm", "((A*256)+B)/4", _pid0c),
    0x0D: PidInfo(0x0D, "Vehicle speed", "km/h", "A", _pid0d),
    0x0F: PidInfo(0x0F, "Intake air temperature", "°C", "A-40", _pid0f),
    0x10: PidInfo(0x10, "MAF air flow rate", "g/s", "((A*256)+B)/100",
                  lambda d: f"{((_a(d) * 256) + _b(d)) / 100:.2f}"),
    0x11: PidInfo(0x11, "Throttle position", "%", "A*100/255", _pid11),
    0x1C: PidInfo(0x1C, "OBD standards", "", "A", lambda d: f"0x{_a(d):02X}"),
    0x1F: PidInfo(0x1F, "Run time since engine start", "s", "(A*256)+B", _pid1f),
    0x21: PidInfo(0x21, "Distance with MIL on", "km", "(A*256)+B", _pid21),
    0x2F: PidInfo(0x2F, "Fuel tank level", "%", "A*100/255", _pid2f),
    0x42: PidInfo(0x42, "Control module voltage", "V", "((A*256)+B)/1000", _pid42),
    0x43: PidInfo(0x43, "Absolute load value", "%", "((A*256)+B)*100/255", _pid43),
    0x45: PidInfo(0x45, "Relative throttle position", "%", "A*100/255", _pid45),
    0x46: PidInfo(0x46, "Ambient air temperature", "°C", "A-40", _pid46),
}


def _hex_bytes(hex_str: str) -> bytes:
    hx = "".join(c for c in hex_str if c in "0123456789abcdefABCDEF")
    if len(hx) % 2:
        hx = hx[:-1]
    return bytes.fromhex(hx) if hx else b""


def decode_obd_frame(
    payload_hex: str,
    *,
    svc: str = "",
    pid: str = "",
    fields: dict | None = None,
) -> list[str]:
    """Декод Mode 01/41 из datd или полей лога."""
    lines: list[str] = ["— OBD / PID —"]
    fields = fields or {}
    data = _hex_bytes(payload_hex)

    # ISO-TP single frame: PCI, then service, pid, data…
    # datd-04410C0BB8 → 04 | 41 | 0C | 0B B8
    svc_i: int | None = None
    pid_i: int | None = None
    value_bytes = b""

    try:
        if svc:
            svc_i = int(str(svc), 16)
    except ValueError:
        pass
    try:
        if pid:
            pid_i = int(str(pid), 16)
    except ValueError:
        pass

    if len(data) >= 3 and data[0] <= 7:
        # PCI present
        pci_len = data[0] & 0x0F
        body = data[1 : 1 + pci_len]
        if len(body) >= 1 and svc_i is None:
            svc_i = body[0]
        if len(body) >= 2 and pid_i is None:
            pid_i = body[1]
        value_bytes = body[2:] if len(body) > 2 else b""
    elif len(data) >= 2:
        if svc_i is None:
            svc_i = data[0]
        if pid_i is None:
            pid_i = data[1]
        value_bytes = data[2:]

    if svc_i is not None:
        mode = svc_i & 0x3F
        is_resp = svc_i >= 0x40
        lines.append(
            f"Сервис: 0x{svc_i:02X} "
            f"({'ответ' if is_resp else 'запрос'} mode {mode:02X})"
        )
    if pid_i is not None:
        lines.append(f"PID: 0x{pid_i:02X}")

    # значения уже в логе
    known = []
    for k, v in fields.items():
        if k.lower() in ("id", "svc", "pid", "did", "pci", "n", "datd"):
            continue
        known.append(f"  из лога: {k}={v}")
    if known:
        lines.extend(known)

    if pid_i is not None and pid_i in PID_DB and value_bytes:
        info = PID_DB[pid_i]
        try:
            val = info.decode(value_bytes)
            lines.append(f"  база PID: {info.name}")
            lines.append(f"  формула: {info.formula}")
            lines.append(f"  значение: {val} {info.unit}".rstrip())
        except Exception as e:
            lines.append(f"  ошибка декода: {e}")
    elif pid_i is not None and pid_i not in PID_DB:
        lines.append("  PID нет во встроенной базе (можно расширить plugins)")
    elif not value_bytes and svc_i is not None and svc_i < 0x40:
        lines.append("  запрос (нет value bytes)")

    return lines
