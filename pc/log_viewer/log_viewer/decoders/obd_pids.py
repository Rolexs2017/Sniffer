"""База стандартных OBD-II Mode 01 PID (SAE J1979 / Wikipedia OBD-II PIDs)."""
from __future__ import annotations

from dataclasses import dataclass
from typing import Callable

from .format_lines import fmt_pair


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


def _c(data: bytes) -> int:
    return data[2] if len(data) > 2 else 0


def _d(data: bytes) -> int:
    return data[3] if len(data) > 3 else 0


def _u16(data: bytes) -> int:
    return (_a(data) * 256) + _b(data)


def _pct255(d: bytes) -> str:
    return f"{_a(d) * 100 / 255:.1f}"


def _temp(d: bytes) -> str:
    return f"{_a(d) - 40}"


def _trim(d: bytes) -> str:
    return f"{(_a(d) - 128) * 100 / 128:.1f}"


def _o2_legacy(d: bytes) -> str:
    v = _a(d) / 200.0
    if len(d) < 2 or _b(d) == 0xFF:
        return f"{v:.3f} V"
    return f"{v:.3f} V, STFT {_trim(bytes([_b(d)]))} %"


def _lambda_v(d: bytes) -> str:
    lam = 2.0 * _u16(d) / 65536.0
    volts = 8.0 * ((_c(d) * 256) + _d(d)) / 65536.0
    return f"λ={lam:.4f}, {volts:.3f} V"


def _lambda_i(d: bytes) -> str:
    lam = 2.0 * _u16(d) / 65536.0
    ma = (((_c(d) * 256) + _d(d)) / 256.0) - 128.0
    return f"λ={lam:.4f}, {ma:.2f} mA"


def _cat_temp(d: bytes) -> str:
    return f"{_u16(d) / 10.0 - 40.0:.1f}"


def _signed_u16_div4(d: bytes) -> str:
    raw = _u16(d)
    if raw >= 0x8000:
        raw -= 0x10000
    return f"{raw / 4.0:.2f}"


def _signed_u16(d: bytes) -> str:
    raw = _u16(d)
    if raw >= 0x8000:
        raw -= 0x10000
    return f"{raw}"


def _hex_n(d: bytes, n: int = 4) -> str:
    return " ".join(f"{b:02X}" for b in d[:n])


def _fuel_type(d: bytes) -> str:
    names = {
        0: "Not available",
        1: "Gasoline",
        2: "Methanol",
        3: "Ethanol",
        4: "Diesel",
        5: "LPG",
        6: "CNG",
        7: "Propane",
        8: "Electric",
        9: "Bifuel gasoline",
        10: "Bifuel methanol",
        11: "Bifuel ethanol",
        12: "Bifuel LPG",
        13: "Bifuel CNG",
        14: "Bifuel propane",
        15: "Bifuel electric",
        16: "Bifuel electric/combustion",
        17: "Hybrid gasoline",
        18: "Hybrid ethanol",
        19: "Hybrid diesel",
        20: "Hybrid electric",
        21: "Hybrid electric/combustion",
        22: "Hybrid regenerative",
        23: "Bifuel hydrogen",
        24: "Bifuel hydrogen/combustion",
    }
    return names.get(_a(d), f"type 0x{_a(d):02X}")


PID_DB: dict[int, PidInfo] = {
    0x00: PidInfo(0x00, "PIDs supported [01-20]", "", "bitmap", lambda d: _hex_n(d)),
    0x01: PidInfo(0x01, "Monitor status since DTCs cleared", "", "bitmap", lambda d: _hex_n(d)),
    0x02: PidInfo(0x02, "Freeze DTC", "", "DTC", lambda d: _hex_n(d, 2)),
    0x03: PidInfo(0x03, "Fuel system status", "", "bitmap", lambda d: _hex_n(d, 2)),
    0x04: PidInfo(0x04, "Calculated engine load", "%", "A*100/255", _pct255),
    0x05: PidInfo(0x05, "Engine coolant temperature", "°C", "A-40", _temp),
    0x06: PidInfo(0x06, "Short term fuel trim — Bank 1", "%", "(A-128)*100/128", _trim),
    0x07: PidInfo(0x07, "Long term fuel trim — Bank 1", "%", "(A-128)*100/128", _trim),
    0x08: PidInfo(0x08, "Short term fuel trim — Bank 2", "%", "(A-128)*100/128", _trim),
    0x09: PidInfo(0x09, "Long term fuel trim — Bank 2", "%", "(A-128)*100/128", _trim),
    0x0A: PidInfo(0x0A, "Fuel pressure (gauge)", "kPa", "A*3", lambda d: f"{_a(d) * 3}"),
    0x0B: PidInfo(0x0B, "Intake manifold absolute pressure", "kPa", "A", lambda d: f"{_a(d)}"),
    0x0C: PidInfo(0x0C, "Engine RPM", "rpm", "((A*256)+B)/4",
                  lambda d: f"{_u16(d) / 4:.2f}"),
    0x0D: PidInfo(0x0D, "Vehicle speed", "km/h", "A", lambda d: f"{_a(d)}"),
    0x0E: PidInfo(0x0E, "Timing advance", "°", "A/2-64",
                  lambda d: f"{_a(d) / 2 - 64:.1f}"),
    0x0F: PidInfo(0x0F, "Intake air temperature", "°C", "A-40", _temp),
    0x10: PidInfo(0x10, "MAF air flow rate", "g/s", "((A*256)+B)/100",
                  lambda d: f"{_u16(d) / 100:.2f}"),
    0x11: PidInfo(0x11, "Throttle position", "%", "A*100/255", _pct255),
    0x12: PidInfo(0x12, "Commanded secondary air status", "", "bitmap",
                  lambda d: f"0x{_a(d):02X}"),
    0x13: PidInfo(0x13, "Oxygen sensors present (2 banks)", "", "bitmap",
                  lambda d: f"0x{_a(d):02X}"),
    0x14: PidInfo(0x14, "O2 Sensor 1 (Bank 1 Sensor 1)", "V / %", "A/200, STFT B", _o2_legacy),
    0x15: PidInfo(0x15, "O2 Sensor 2 (Bank 1 Sensor 2)", "V / %", "A/200, STFT B", _o2_legacy),
    0x16: PidInfo(0x16, "O2 Sensor 3", "V / %", "A/200, STFT B", _o2_legacy),
    0x17: PidInfo(0x17, "O2 Sensor 4", "V / %", "A/200, STFT B", _o2_legacy),
    0x18: PidInfo(0x18, "O2 Sensor 5", "V / %", "A/200, STFT B", _o2_legacy),
    0x19: PidInfo(0x19, "O2 Sensor 6", "V / %", "A/200, STFT B", _o2_legacy),
    0x1A: PidInfo(0x1A, "O2 Sensor 7", "V / %", "A/200, STFT B", _o2_legacy),
    0x1B: PidInfo(0x1B, "O2 Sensor 8", "V / %", "A/200, STFT B", _o2_legacy),
    0x1C: PidInfo(0x1C, "OBD standards", "", "enum", lambda d: f"0x{_a(d):02X}"),
    0x1D: PidInfo(0x1D, "Oxygen sensors present (4 banks)", "", "bitmap",
                  lambda d: f"0x{_a(d):02X}"),
    0x1E: PidInfo(0x1E, "Auxiliary input status (PTO)", "", "bit0",
                  lambda d: "PTO on" if (_a(d) & 1) else "PTO off"),
    0x1F: PidInfo(0x1F, "Run time since engine start", "s", "(A*256)+B",
                  lambda d: f"{_u16(d)}"),
    0x20: PidInfo(0x20, "PIDs supported [21-40]", "", "bitmap", lambda d: _hex_n(d)),
    0x21: PidInfo(0x21, "Distance with MIL on", "km", "(A*256)+B",
                  lambda d: f"{_u16(d)}"),
    0x22: PidInfo(0x22, "Fuel rail pressure (rel. to manifold)", "kPa",
                  "0.079*((A*256)+B)",
                  lambda d: f"{0.079 * _u16(d):.3f}"),
    0x23: PidInfo(0x23, "Fuel rail gauge pressure", "kPa", "10*((A*256)+B)",
                  lambda d: f"{10 * _u16(d)}"),
    0x24: PidInfo(0x24, "O2 Sensor 1 (wide λ+V)", "λ / V", "λ,V", _lambda_v),
    0x25: PidInfo(0x25, "O2 Sensor 2 (wide λ+V)", "λ / V", "λ,V", _lambda_v),
    0x26: PidInfo(0x26, "O2 Sensor 3 (wide λ+V)", "λ / V", "λ,V", _lambda_v),
    0x27: PidInfo(0x27, "O2 Sensor 4 (wide λ+V)", "λ / V", "λ,V", _lambda_v),
    0x28: PidInfo(0x28, "O2 Sensor 5 (wide λ+V)", "λ / V", "λ,V", _lambda_v),
    0x29: PidInfo(0x29, "O2 Sensor 6 (wide λ+V)", "λ / V", "λ,V", _lambda_v),
    0x2A: PidInfo(0x2A, "O2 Sensor 7 (wide λ+V)", "λ / V", "λ,V", _lambda_v),
    0x2B: PidInfo(0x2B, "O2 Sensor 8 (wide λ+V)", "λ / V", "λ,V", _lambda_v),
    0x2C: PidInfo(0x2C, "Commanded EGR", "%", "A*100/255", _pct255),
    0x2D: PidInfo(0x2D, "EGR Error", "%", "(A-128)*100/128", _trim),
    0x2E: PidInfo(0x2E, "Commanded evaporative purge", "%", "A*100/255", _pct255),
    0x2F: PidInfo(0x2F, "Fuel tank level", "%", "A*100/255", _pct255),
    0x30: PidInfo(0x30, "Warm-ups since codes cleared", "", "A", lambda d: f"{_a(d)}"),
    0x31: PidInfo(0x31, "Distance since codes cleared", "km", "(A*256)+B",
                  lambda d: f"{_u16(d)}"),
    0x32: PidInfo(0x32, "Evap system vapor pressure", "Pa", "signed/4", _signed_u16_div4),
    0x33: PidInfo(0x33, "Absolute barometric pressure", "kPa", "A", lambda d: f"{_a(d)}"),
    0x34: PidInfo(0x34, "O2 Sensor 1 (wide λ+current)", "λ / mA", "λ,mA", _lambda_i),
    0x35: PidInfo(0x35, "O2 Sensor 2 (wide λ+current)", "λ / mA", "λ,mA", _lambda_i),
    0x36: PidInfo(0x36, "O2 Sensor 3 (wide λ+current)", "λ / mA", "λ,mA", _lambda_i),
    0x37: PidInfo(0x37, "O2 Sensor 4 (wide λ+current)", "λ / mA", "λ,mA", _lambda_i),
    0x38: PidInfo(0x38, "O2 Sensor 5 (wide λ+current)", "λ / mA", "λ,mA", _lambda_i),
    0x39: PidInfo(0x39, "O2 Sensor 6 (wide λ+current)", "λ / mA", "λ,mA", _lambda_i),
    0x3A: PidInfo(0x3A, "O2 Sensor 7 (wide λ+current)", "λ / mA", "λ,mA", _lambda_i),
    0x3B: PidInfo(0x3B, "O2 Sensor 8 (wide λ+current)", "λ / mA", "λ,mA", _lambda_i),
    0x3C: PidInfo(0x3C, "Catalyst temperature B1S1", "°C", "/10-40", _cat_temp),
    0x3D: PidInfo(0x3D, "Catalyst temperature B2S1", "°C", "/10-40", _cat_temp),
    0x3E: PidInfo(0x3E, "Catalyst temperature B1S2", "°C", "/10-40", _cat_temp),
    0x3F: PidInfo(0x3F, "Catalyst temperature B2S2", "°C", "/10-40", _cat_temp),
    0x40: PidInfo(0x40, "PIDs supported [41-60]", "", "bitmap", lambda d: _hex_n(d)),
    0x41: PidInfo(0x41, "Monitor status this drive cycle", "", "bitmap", lambda d: _hex_n(d)),
    0x42: PidInfo(0x42, "Control module voltage", "V", "((A*256)+B)/1000",
                  lambda d: f"{_u16(d) / 1000:.3f}"),
    0x43: PidInfo(0x43, "Absolute load value", "%", "((A*256)+B)*100/255",
                  lambda d: f"{_u16(d) * 100 / 255:.1f}"),
    0x44: PidInfo(0x44, "Commanded equivalence ratio (λ)", "", "2*u16/65536",
                  lambda d: f"{2.0 * _u16(d) / 65536:.4f}"),
    0x45: PidInfo(0x45, "Relative throttle position", "%", "A*100/255", _pct255),
    0x46: PidInfo(0x46, "Ambient air temperature", "°C", "A-40", _temp),
    0x47: PidInfo(0x47, "Absolute throttle position B", "%", "A*100/255", _pct255),
    0x48: PidInfo(0x48, "Absolute throttle position C", "%", "A*100/255", _pct255),
    0x49: PidInfo(0x49, "Accelerator pedal position D", "%", "A*100/255", _pct255),
    0x4A: PidInfo(0x4A, "Accelerator pedal position E", "%", "A*100/255", _pct255),
    0x4B: PidInfo(0x4B, "Accelerator pedal position F", "%", "A*100/255", _pct255),
    0x4C: PidInfo(0x4C, "Commanded throttle actuator", "%", "A*100/255", _pct255),
    0x4D: PidInfo(0x4D, "Time run with MIL on", "min", "(A*256)+B",
                  lambda d: f"{_u16(d)}"),
    0x4E: PidInfo(0x4E, "Time since codes cleared", "min", "(A*256)+B",
                  lambda d: f"{_u16(d)}"),
    0x51: PidInfo(0x51, "Fuel type", "", "enum", _fuel_type),
    0x52: PidInfo(0x52, "Ethanol fuel %", "%", "A*100/255", _pct255),
    0x53: PidInfo(0x53, "Absolute evap vapor pressure", "kPa", "u16/200",
                  lambda d: f"{_u16(d) / 200:.3f}"),
    0x54: PidInfo(0x54, "Evap system vapor pressure", "Pa", "signed u16", _signed_u16),
    0x55: PidInfo(0x55, "Short term secondary O2 trim B1/B3", "%", "trim A,B",
                  lambda d: f"{_trim(d)} / {_trim(bytes([_b(d)]))}"),
    0x56: PidInfo(0x56, "Long term secondary O2 trim B1/B3", "%", "trim A,B",
                  lambda d: f"{_trim(d)} / {_trim(bytes([_b(d)]))}"),
    0x57: PidInfo(0x57, "Short term secondary O2 trim B2/B4", "%", "trim A,B",
                  lambda d: f"{_trim(d)} / {_trim(bytes([_b(d)]))}"),
    0x58: PidInfo(0x58, "Long term secondary O2 trim B2/B4", "%", "trim A,B",
                  lambda d: f"{_trim(d)} / {_trim(bytes([_b(d)]))}"),
    0x59: PidInfo(0x59, "Fuel rail absolute pressure", "kPa", "10*u16",
                  lambda d: f"{10 * _u16(d)}"),
    0x5A: PidInfo(0x5A, "Relative accelerator pedal position", "%", "A*100/255", _pct255),
    0x5B: PidInfo(0x5B, "Hybrid battery pack remaining life", "%", "A*100/255", _pct255),
    0x5C: PidInfo(0x5C, "Engine oil temperature", "°C", "A-40", _temp),
    0x5D: PidInfo(0x5D, "Fuel injection timing", "°", "u16/128-210",
                  lambda d: f"{_u16(d) / 128.0 - 210.0:.2f}"),
    0x5E: PidInfo(0x5E, "Engine fuel rate", "L/h", "u16/20",
                  lambda d: f"{_u16(d) / 20.0:.2f}"),
    0x5F: PidInfo(0x5F, "Emission requirements", "", "bitmap",
                  lambda d: f"0x{_a(d):02X}"),
    0x61: PidInfo(0x61, "Driver demand engine torque", "%", "A-125",
                  lambda d: f"{_a(d) - 125}"),
    0x62: PidInfo(0x62, "Actual engine torque", "%", "A-125",
                  lambda d: f"{_a(d) - 125}"),
    0x63: PidInfo(0x63, "Engine reference torque", "N·m", "(A*256)+B",
                  lambda d: f"{_u16(d)}"),
    0x8E: PidInfo(0x8E, "Engine friction percent torque", "%", "A-125",
                  lambda d: f"{_a(d) - 125}"),
    0xA2: PidInfo(0xA2, "Cylinder fuel rate", "mg/stroke", "u16/32",
                  lambda d: f"{_u16(d) / 32.0:.2f}"),
    0xA6: PidInfo(0xA6, "Odometer", "km", "u32/10",
                  lambda d: f"{((_a(d) << 24) + (_b(d) << 16) + (_c(d) << 8) + _d(d)) / 10.0:.1f}"),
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
        svc_label = f"0x{svc_i:02X} ({'ответ' if is_resp else 'запрос'} mode {mode:02X})"
        if pid_i is not None:
            lines.append(fmt_pair("сервис", svc_label, "PID", f"0x{pid_i:02X}"))
        else:
            lines.append(f"  сервис - {svc_label}")
    elif pid_i is not None:
        lines.append(f"  PID - 0x{pid_i:02X}")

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
            unit = info.unit.strip()
            val_s = f"{val} {unit}".strip() if unit else str(val)
            lines.append(fmt_pair("PID", f"0x{pid_i:02X} ({info.name})", "значение", val_s))
        except Exception as e:
            lines.append(f"  ошибка декода: {e}")
    elif pid_i is not None and pid_i in PID_DB and not value_bytes and svc_i is not None and svc_i >= 0x40:
        info = PID_DB[pid_i]
        lines.append(fmt_pair("PID", f"0x{pid_i:02X} ({info.name})", "значение", "(нет данных)"))
    elif pid_i is not None and pid_i not in PID_DB:
        lines.append("  PID нет во встроенной базе")
    elif not value_bytes and svc_i is not None and svc_i < 0x40:
        lines.append("  запрос (нет value bytes)")

    return lines
