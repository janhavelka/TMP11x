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

    def link(app, profile, binary, *definitions):
        project = root / "examples/esp_idf" / app
        out = build / f"{args.target}-{profile}"
        command = [sys.executable, idf, "-C", project, "-B", out, "-D", f"IDF_TARGET={args.target}"]
        for definition in definitions:
            command.extend(["-D", definition])
        subprocess.run([*command, "build"], check=True)
        check = [sys.executable, "tools/check_firmware_image.py", out / (binary + ".bin"),
                 "--target", args.target, "--revision", args.revision]
        if app == "basic":
            check.append("--cli")
        subprocess.run(check, check=True)

    if args.target != "esp32p4":
        link("minimal", "minimal", "tmp11x_minimal")
        link("basic", "basic", "tmp11x_observation", "TMP11X_SECOND_SENSOR=0")
        if args.target == "esp32s2":
            link("basic", "address", "tmp11x_observation", "TMP11X_SECOND_SENSOR=0", "TMP11X_ADDRESS=0x4B")
        if args.target == "esp32s3":
            link("basic", "two-address", "tmp11x_observation", "TMP11X_SECOND_SENSOR=1")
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
