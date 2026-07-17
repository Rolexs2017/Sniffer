# Patch TinyUSB library.json so PlatformIO only builds device/MSC/dwc2.
Import("env")
from pathlib import Path
import json

# srcDir defaults to "src/" → filters are relative to src/
LIBJSON = {
    "name": "TinyUSB",
    "version": "0.17.0",
    "build": {
        "includeDir": "src",
        "srcDir": "src",
        "flags": [
            "-DCFG_TUSB_MCU=OPT_MCU_STM32F4",
            "-DCFG_TUSB_OS=OPT_OS_NONE"
        ],
        "srcFilter": [
            "-<*>",
            "+<tusb.c>",
            "+<common/*.c>",
            "+<device/*.c>",
            "+<class/msc/msc_device.c>",
            "+<portable/synopsys/dwc2/*.c>"
        ]
    },
    "frameworks": "*",
    "platforms": "*"
}

libdeps = Path(env["PROJECT_LIBDEPS_DIR"]) / env["PIOENV"]
inc = str((Path(env["PROJECT_DIR"]) / "include").resolve()).replace("\\", "/")
LIBJSON["build"]["flags"].append("-I" + inc)

if libdeps.exists():
    for p in libdeps.iterdir():
        if not p.is_dir():
            continue
        if not (p / "src" / "tusb.c").exists():
            continue
        path = p / "library.json"
        path.write_text(json.dumps(LIBJSON, indent=2), encoding="utf-8")
        print("tinyusb_build: patched", path)

env.Append(CPPPATH=[str(Path(env["PROJECT_DIR"]) / "include")])
