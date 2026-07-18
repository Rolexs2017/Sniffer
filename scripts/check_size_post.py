# PlatformIO: после линковки проверить размер firmware
Import("env")
import os

def _check_size(source, target, env):
    root = env["PROJECT_DIR"]
    elf = str(target[0])
    script = os.path.join(root, "scripts", "check_fw_size.py")
    env.Execute('"$PYTHONEXE" "%s" "%s"' % (script, elf))

env.AddPostAction("$BUILD_DIR/${PROGNAME}.elf", _check_size)
