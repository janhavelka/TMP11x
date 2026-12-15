#!/usr/bin/env python3
"""Verify the complete 4 MiB S3 flash set beside its build receipt."""

import argparse
from hashlib import sha256
import json
from pathlib import Path
import sys

from hil_tmp11x_images import load_inventory, verify_bin


# Tables generated from the pinned Arduino 3.3.11 default.csv and IDF 5.5.5
# partitions_singleapp.csv. The factory / first OTA slot starts at 0x10000.
TABLE_DIGEST = {
    "Arduino": "148b959cbff1c38aa8e1d5c0ba9d612c54997b945e56a63f41223eef650653a1",
    "IDF": "7f00b6c042a89b15b0cac534f82ed988caf29278ff5700b0c511eb1b5bb7c820",
}


FIXTURE_HZ = {"address": 100000, "retained": 100000, "dedicated": 100000,
              "broadcast": 100000, "ara": 100000, "bench": 400000}


def describe(directory, backend, profile, revision):
    rows = load_inventory(directory / "image-receipt.json")
    hz = FIXTURE_HZ[profile]
    required = dict(backend=backend, target="esp32s3", profile=profile, bus_hz=hz,
                    source=revision, address_mask=8)
    if (len(rows) != 1 or any(rows[0][key] != value for key, value in required.items())
            or not {"trace", "volatile-cycle"}.issubset(rows[0]["route_classes"])):
        raise ValueError("receipt does not qualify this direct 0x4B trace profile")

    arduino = backend == "Arduino"
    boot = "bootloader.bin" if arduino else "bootloader/bootloader.bin"
    table = "partitions.bin" if arduino else "partition_table/partition-table.bin"
    name = "firmware" if arduino else "tmp11x_observation"
    app = name + ".bin"
    offsets = {boot: 0, table: 0x8000, app: 0x10000}
    files = [*offsets, name + ".elf", name + ".map", "image-receipt.json"]
    if arduino:
        offsets["boot_app0.bin"] = 0xe000
        files.extend(["boot_app0.bin", "firmware.factory.bin"])
    else:
        files.append("flasher_args.json")
        args = json.loads((directory / "flasher_args.json").read_bytes())
        if (not isinstance(args, dict)
                or args.get("flash_files") != {hex(n): path for path, n in offsets.items()}
                or args.get("flash_settings") != {"flash_mode": "dio", "flash_size": "4MB", "flash_freq": "80m"}
                or args.get("write_flash_args") != ["--flash_mode", "dio", "--flash_size", "4MB", "--flash_freq", "80m"]
                or not isinstance(args.get("extra_esptool_args"), dict)
                or args["extra_esptool_args"].get("chip") != "esp32s3"):
            raise ValueError("IDF flasher arguments disagree with the S3 fixture layout")

    records = {}
    linked = {}
    for path in files:
        data = (directory / path).read_bytes()
        if not data:
            raise ValueError(f"empty build artifact {path}")
        records[path] = {"size": len(data), "sha256": sha256(data).hexdigest()}
        if path in (app, name + ".elf"):
            linked[path] = data
        if path in offsets:
            records[path]["offset"] = hex(offsets[path])
    if records[table]["sha256"] != TABLE_DIGEST[backend]:
        raise ValueError("partition table differs from the qualified 4 MiB layout")
    if records[boot]["size"] > 0x8000 or records[app]["size"] > (0x140000 if arduino else 0x100000):
        raise ValueError("image exceeds its reserved flash region")
    elf_sha256 = records[name + ".elf"]["sha256"]
    if elf_sha256 != rows[0]["elf_sha256"] or records[app]["sha256"] != rows[0]["bin_sha256"]:
        raise ValueError("image receipt does not match the linked ELF and application")
    image = linked[app]
    verify_bin(image, "esp32s3", revision, elf_sha256, cli=True, record=rows[0], elf=linked[name + ".elf"])
    loader = (directory / boot).read_bytes()
    if (len(loader) < 56 or loader[0] != 0xe9 or loader[12:14] != b"\x09\x00"
            or loader[23] != 1 or loader[-32:] != sha256(loader[:-32]).digest()):
        raise ValueError("invalid ESP32-S3 bootloader")
    if image[2:4] != b"\x02\x2f" or loader[2:4] != image[2:4]:
        raise ValueError("bootloader and application must declare DIO, 4 MiB, 80 MHz")
    if arduino:
        if records["boot_app0.bin"]["sha256"] != "f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0":
            raise ValueError("Arduino OTA boot data differs from the pinned first-slot selection")
        # Compare all bytes including erased padding against PIO's own offset selection.
        merged = bytearray(b"\xff") * (0x10000 + len(image))
        for path, offset in offsets.items():
            payload = (directory / path).read_bytes()
            merged[offset:offset + len(payload)] = payload
        if sha256(merged).hexdigest() != records["firmware.factory.bin"]["sha256"]:
            raise ValueError("separate flash files disagree with the linked PIO factory image")

    return {**required, "flash_size_bytes": 4 << 20, "flash_mode": "dio",
            "flash_frequency_hz": 80000000, "files": records}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("backend", choices=TABLE_DIGEST)
    parser.add_argument("profile", choices=FIXTURE_HZ)
    parser.add_argument("revision", help="full source SHA built in CI")
    parser.add_argument("--record", action="store_true", help="create the build manifest")
    args = parser.parse_args()
    path = args.directory / "flash-set.json"
    try:
        expected = describe(args.directory, args.backend, args.profile, args.revision)
        if args.record and not path.exists():
            with path.open("x", encoding="utf-8", newline="\n") as out:
                json.dump(expected, out, indent=2)
                out.write("\n")
        if json.loads(path.read_bytes()) != expected:
            raise ValueError("archived flash set differs from its manifest")
    except (OSError, ValueError) as error:
        print(f"{path}: {error}", file=sys.stderr)
        return 1
    print(f"{path} sha256={sha256(path.read_bytes()).hexdigest()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
