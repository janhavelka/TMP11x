"""Stamp the firmware inputs without changing the portable library version."""

import subprocess
from pathlib import Path

Import("env")  # PlatformIO/SCons build environment.

root = Path(env.subst("$PROJECT_DIR"))
timing_profiles = {"-DTMP11X_CLI_PROFILE=address", "-DTMP11X_CLI_PROFILE=bench"}
if env.subst("$PIOENV") == "esp32s3fixture" and timing_profiles.intersection(env.subst("$SRC_BUILD_FLAGS").split()):
    env.Append(LINKFLAGS=["-Wl,-T,examples/esp32/trace-iram.ld"])
    env.Depends("$BUILD_DIR/firmware.elf", "$PROJECT_DIR/examples/esp32/trace-iram.ld")

try:
    def git(*args):
        return subprocess.check_output(
            ["git", "--no-optional-locks", *args], cwd=root, text=True, stderr=subprocess.DEVNULL
        ).strip()

    revision = git("rev-parse", "--verify", "HEAD")
    if git("status", "--porcelain", "--untracked-files=normal", "--",
           "platformio.ini", "src", "include", "examples"):
        revision += "-dirty"
except (OSError, subprocess.CalledProcessError):
    revision = "unknown"

generated = Path(env.subst("$BUILD_DIR")) / "generated"
generated.mkdir(parents=True, exist_ok=True)
header = generated / "FirmwareRevision.h"
content = f'#pragma once\n#define TMP11X_SOURCE_REVISION "{revision}"\n'
if not header.exists() or header.read_text(encoding="ascii") != content:
    header.write_text(content, encoding="ascii")
env.Append(CPPPATH=[str(generated)])
