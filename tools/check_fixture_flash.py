#!/usr/bin/env python3
"""Verify the complete 4 MiB S3 flash set beside its build receipt."""

import argparse
from hashlib import sha256
import json
from pathlib import Path
import sys

from hil_tmp11x_images import PROGRAM_PROFILES, _parse_inventory, _unique_fields, verify_bin


# Tables generated from the pinned Arduino 3.3.11 default.csv and IDF 5.5.5
# partitions_singleapp.csv. The factory / first OTA slot starts at 0x10000.
TABLE_DIGEST = {
    "Arduino": "148b959cbff1c38aa8e1d5c0ba9d612c54997b945e56a63f41223eef650653a1",
    "IDF": "7f00b6c042a89b15b0cac534f82ed988caf29278ff5700b0c511eb1b5bb7c820",
}

# Generated from examples/esp32/program-*.csv. These tables reserve the
# journal, unit and first-use sectors.
PROGRAM_TABLE_DIGEST = {
    "Arduino": "28934361211426b034e5effcb0b2967c3b32b8c4924b23cc3568c6cc94e53870",
    "IDF": "7d693553e61fd62fc508123e682d2c851224a0e74ed11880026c05ebd8784593",
}


FIXTURE_HZ = {"address": 100000, "retained": 100000, "dedicated": 100000,
              "broadcast": 100000, "ara": 100000, "program": 100000, "program-reset": 100000, "bench": 400000}


def _idf_arguments(data, offsets, program):
    args = json.loads(data, object_pairs_hook=_unique_fields)
    if (not isinstance(args, dict)
            or args.get("flash_files") != {hex(n): path for path, n in offsets.items()}
            or args.get("flash_settings") != {"flash_mode": "dio", "flash_size": "4MB", "flash_freq": "80m"}
            or args.get("write_flash_args") != ["--flash_mode", "dio", "--flash_size", "4MB", "--flash_freq", "80m"]
            or not isinstance(args.get("extra_esptool_args"), dict)
            or args["extra_esptool_args"].get("chip") != "esp32s3"):
        raise ValueError("IDF flasher arguments disagree with the S3 fixture layout")
    if program:
        # Pin the complete IDF 5.5.5 selection, including its redundant named
        # entries. An extra erase or write must never reach the owner sectors.
        named = {"bootloader": "bootloader/bootloader.bin", "app": "tmp11x_observation.bin",
                 "partition-table": "partition_table/partition-table.bin"}
        extra = args["extra_esptool_args"]
        if (set(args) != {"flash_files", "flash_settings", "write_flash_args", "extra_esptool_args", *named}
                or extra != {"after": "hard_reset", "before": "default_reset", "stub": True, "chip": "esp32s3"}
                or extra["stub"] is not True
                or any(args[key] != {"offset": hex(offsets[path]), "file": path, "encrypted": "false"}
                       for key, path in named.items())):
            raise ValueError("unexpected PROGRAM flasher arguments")


def _layout(directory, backend, *, program):
    """Check only the flash payloads. Receipts and route checks are separate."""
    arduino = backend == "Arduino"
    boot = "bootloader.bin" if arduino else "bootloader/bootloader.bin"
    table = "partitions.bin" if arduino else "partition_table/partition-table.bin"
    name = "firmware" if arduino else "tmp11x_observation"
    app = name + ".bin"
    offsets = {boot: 0, table: 0x8000, app: 0x10000}
    if arduino:
        offsets["boot_app0.bin"] = 0xe000
    files = [*offsets, "firmware.factory.bin" if arduino else "flasher_args.json"]
    payloads = {path: (directory / path).read_bytes() for path in files}
    tables = PROGRAM_TABLE_DIGEST if program else TABLE_DIGEST
    if sha256(payloads[table]).hexdigest() != tables[backend]:
        raise ValueError("partition table differs from the qualified 4 MiB layout")
    # Include the last sector erased by each payload. The first app slot
    # ends well before the journal at 0x290000 on both single-app tables.
    end = 0
    for path, start in sorted(offsets.items(), key=lambda item: item[1]):
        if start < end or not payloads[path]:
            raise ValueError(f"overlapping or empty flash region {path}")
        end = (start + len(payloads[path]) + 4095) & ~4095
    if end > 0x10000 + (0x140000 if arduino else 0x100000):
        raise ValueError("image exceeds its reserved flash region")
    for path, kind in ((boot, "bootloader"), (app, "application")):
        image = payloads[path]
        if (len(image) < 56 or image[0] != 0xe9 or image[12:14] != b"\x09\x00"
                or image[23] != 1 or image[-32:] != sha256(image[:-32]).digest()):
            raise ValueError(f"invalid ESP32-S3 {kind}")
        if image[2:4] != b"\x02\x2f":
            raise ValueError("bootloader and application must declare DIO, 4 MiB, 80 MHz")
    if arduino:
        if sha256(payloads["boot_app0.bin"]).hexdigest() != "f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0":
            raise ValueError("Arduino OTA boot data differs from the pinned first-slot selection")
        # Compare all bytes including erased padding against PIO's own offset selection.
        merged = bytearray(b"\xff") * (0x10000 + len(payloads[app]))
        for path, offset in offsets.items():
            payload = payloads[path]
            merged[offset:offset + len(payload)] = payload
        if merged != payloads["firmware.factory.bin"]:
            raise ValueError("separate flash files disagree with the linked PIO factory image")
    else:
        _idf_arguments(payloads["flasher_args.json"], offsets, program)
    return name, offsets, payloads


def describe(directory, backend, profile, revision):
    receipt = (directory / "image-receipt.json").read_bytes()
    rows = _parse_inventory(receipt)
    hz = FIXTURE_HZ[profile]
    required = dict(backend=backend, target="esp32s3", profile=profile, bus_hz=hz,
                    source=revision, address_mask=8)
    if (len(rows) != 1 or any(rows[0][key] != value for key, value in required.items())
            or not {"trace", "volatile-cycle"}.issubset(rows[0]["route_classes"])):
        raise ValueError("receipt does not qualify this direct 0x4B trace profile")

    name, offsets, payloads = _layout(directory, backend, program=profile in PROGRAM_PROFILES)
    # Preserve the archived manifest order and hash exactly the bytes checked.
    files = {}
    for path in offsets:
        files[path] = payloads[path]
        if path == name + ".bin":
            for suffix in (".elf", ".map"):
                files[name + suffix] = (directory / (name + suffix)).read_bytes()
            files["image-receipt.json"] = receipt
    files.update(payloads)
    records = {}
    for path, data in files.items():
        if not data:
            raise ValueError(f"empty build artifact {path}")
        records[path] = {"size": len(data), "sha256": sha256(data).hexdigest()}
        if path in offsets:
            records[path]["offset"] = hex(offsets[path])
    elf_sha256 = records[name + ".elf"]["sha256"]
    if elf_sha256 != rows[0]["elf_sha256"] or records[name + ".bin"]["sha256"] != rows[0]["bin_sha256"]:
        raise ValueError("image receipt does not match the linked ELF and application")
    verify_bin(files[name + ".bin"], "esp32s3", revision, elf_sha256, cli=True, record=rows[0], elf=files[name + ".elf"])

    return {**required, "flash_size_bytes": 4 << 20, "flash_mode": "dio",
            "flash_frequency_hz": 80000000, "files": records}


def check_program_files(path, image, row, importing):
    """Bind the PROGRAM receipt to its actual app slot and the complete flash set."""
    if row["profile"] not in PROGRAM_PROFILES:
        raise ValueError("expected a direct PROGRAM profile")
    directory = path.parent
    if path.name != ("firmware.bin" if row["backend"] == "Arduino" else "tmp11x_observation.bin"):
        raise ValueError("unexpected PROGRAM application filename")
    if not importing:
        _, _, payloads = _layout(directory, row["backend"], program=True)
        if payloads[path.name] != image:
            raise ValueError("PROGRAM application changed during verification")
        return
    if _parse_inventory((directory / "image-receipt.json").read_bytes()) != [row]:
        raise ValueError("PROGRAM import differs from the archived receipt")
    expected = describe(directory, row["backend"], row["profile"], row["source"])
    raw = (directory / "flash-set.json").read_bytes()
    manifest = json.loads(raw, object_pairs_hook=_unique_fields)
    if manifest != expected or expected["files"][path.name]["sha256"] != row["bin_sha256"]:
        raise ValueError("PROGRAM flash set differs from its manifest")
    return sha256(raw).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    parser.add_argument("directory", type=Path)
    parser.add_argument("backend", choices=TABLE_DIGEST)
    parser.add_argument("profile", nargs="?", choices=FIXTURE_HZ)
    parser.add_argument("revision", nargs="?", help="full source SHA built in CI")
    parser.add_argument("--program-layout-only", action="store_true",
                        help="check the reserved PROGRAM layout without qualifying firmware or writing a manifest")
    parser.add_argument("--record", action="store_true", help="create the build manifest")
    args = parser.parse_args()
    if args.program_layout_only:
        if args.record or args.profile is not None or args.revision is not None:
            parser.error("layout-only checks cannot select or record an image")
        try:
            _layout(args.directory, args.backend, program=True)
        except (OSError, ValueError) as error:
            parser.error(str(error))
        print("PROGRAM layout only. Firmware unqualified. No upload authorization.")
        return 0
    if not args.profile or not args.revision:
        parser.error("a profile and revision are required for image verification")
    path = args.directory / "flash-set.json"
    try:
        expected = describe(args.directory, args.backend, args.profile, args.revision)
        if args.record and not path.exists():
            with path.open("x", encoding="utf-8", newline="\n") as out:
                json.dump(expected, out, indent=2)
                out.write("\n")
        manifest = path.read_bytes()
        if json.loads(manifest, object_pairs_hook=_unique_fields) != expected:
            raise ValueError("archived flash set differs from its manifest")
    except (OSError, ValueError) as error:
        print(f"{path}: {error}", file=sys.stderr)
        return 1
    print(f"{path} sha256={sha256(manifest).hexdigest()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
