#!/usr/bin/env python3
"""Link the CI profiles from the repository root with an activated ESP-IDF Python."""

import argparse
import os
from pathlib import Path
import subprocess
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("target", choices=("esp32s2", "esp32s3", "esp32p4"))
    parser.add_argument("revision", help="full Git SHA expected in each application image")
    args = parser.parse_args()
    root = Path.cwd()
    build = root / "build/ci-idf"
    idf = Path(os.environ["IDF_PATH"]) / "tools/idf.py"

    def link(app, profile, binary, *definitions, address=0x48, second=False, scl_hz=100000):
        project = root / "examples/esp_idf" / app
        out = build / f"{args.target}-{profile}"
        command = [sys.executable, idf, "-C", project, "-B", out, "-D", f"IDF_TARGET={args.target}"]
        fixture = args.target == "esp32s3" and app == "basic" and profile in (
            "address", "bench", "retained", "dedicated", "broadcast", "ara", "program", "program-reset")
        if profile in ("program", "program-reset"):
            if out.exists():
                raise ValueError("PROGRAM needs a fresh IDF build directory")
        elif fixture:
            defaults = f"{project.as_posix()}/sdkconfig.defaults;{project.as_posix()}/sdkconfig.fixture"
            definitions = (*definitions, f"SDKCONFIG_DEFAULTS={defaults}")
        if app == "basic":
            definitions = (*definitions, f"TMP11X_ADDRESS=0x{address:02X}", f"TMP11X_SECOND_SENSOR={int(second)}",
                           f"TMP11X_SCL_HZ={scl_hz}", f"TMP11X_CLI_PROFILE={profile}")
        for definition in definitions:
            command.extend(["-D", definition])
        subprocess.run([*command, "build"], check=True)
        check = [sys.executable, "tools/check_firmware_image.py", out / (binary + ".bin"),
                 "--target", args.target, "--revision", args.revision]
        if app == "basic":
            mask = 1 << (address - 0x48) | int(second) << 1
            check.extend(["--cli", "--protocol", "2", "--backend", "IDF", "--profile", profile, "--address-mask", str(mask),
                          "--bus-hz", str(scl_hz), "--route-class", "observe", "--route-class", "volatile-cycle",
                          "--route-class", "trace", "--route-class", "trigger-only", "--route-class", "addressed-reset"])
            if profile == "retained":
                check.extend(["--route-class", "retained-temp"])
            if profile == "dedicated":
                check.extend(["--route-class", "scratch-write", "--route-class", "traceability-loss"])
            if profile in ("program", "program-reset"):
                check.extend(["--route-class", "nonvolatile", "--route-class", "traceability-loss"])
            if profile in ("broadcast", "program-reset"):
                check.extend(["--route-class", "general-call-reset"])
            if profile == "ara":
                check.extend(["--route-class", "alert-response"])
            check.extend(["--record", out / "image-receipt.json"])
        subprocess.run(check, check=True)
        if fixture:
            subprocess.run([sys.executable, "tools/check_fixture_flash.py", out, "IDF",
                            profile, args.revision, "--record"], check=True)

    if args.target != "esp32p4":
        link("minimal", "minimal", "tmp11x_minimal")
        link("basic", "basic", "tmp11x_observation")
        if args.target == "esp32s2":
            link("basic", "address", "tmp11x_observation", address=0x4B)
        if args.target == "esp32s3":
            link("basic", "two-address", "tmp11x_observation", second=True)
            # Direct 0x4B sensor heads at 100 kHz and at the owner's 400 kHz main rate.
            link("basic", "address", "tmp11x_observation", address=0x4B)
            link("basic", "retained", "tmp11x_observation", address=0x4B)
            link("basic", "dedicated", "tmp11x_observation", address=0x4B)
            link("basic", "broadcast", "tmp11x_observation", address=0x4B)
            link("basic", "ara", "tmp11x_observation", address=0x4B)
            link("basic", "program", "tmp11x_observation", address=0x4B)
            link("basic", "program-reset", "tmp11x_observation", address=0x4B)
            link("basic", "bench", "tmp11x_observation", address=0x4B, scl_hz=400000)
        return

    link("p4", "default", "tmp11x_p4_shared_bus")
    # Synthetic pin and channel assignments for link qualification only.
    direct = build / "direct.defaults"
    direct.write_text("CONFIG_TMP11X_HP_PORT=0\nCONFIG_TMP11X_SDA=4\nCONFIG_TMP11X_SCL=5\n"
                      "CONFIG_TMP11X_FIRST_ADDRESS=0x48\n", encoding="ascii")
    peer = build / "peer.defaults"
    peer.write_text("CONFIG_TMP11X_SECOND_ADDRESS=0x48\nCONFIG_TMP11X_MUX_ADDRESS=0x70\n"
                    "CONFIG_TMP11X_FIRST_CHANNEL=0\nCONFIG_TMP11X_SECOND_CHANNEL=1\n", encoding="ascii")
    defaults = f"SDKCONFIG_DEFAULTS={root.as_posix()}/examples/esp_idf/p4/sdkconfig.defaults;{direct.as_posix()}"
    link("p4", "direct", "tmp11x_p4_shared_bus", defaults)
    link("p4", "paired", "tmp11x_p4_shared_bus", "TMP11X_WITH_TMP1X2=ON", f"{defaults};{peer.as_posix()}")


if __name__ == "__main__":
    main()
