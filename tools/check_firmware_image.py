#!/usr/bin/env python3
"""Verify an ESP application BIN against its linked ELF, map, target and source."""

import argparse
import hashlib
from pathlib import Path
import re
import sys


CHIP_IDS = {"esp32s2": 2, "esp32s3": 9, "esp32p4": 18}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="application .bin beside the .elf and .map")
    parser.add_argument("--target", choices=CHIP_IDS, required=True)
    parser.add_argument("--revision", required=True, help="full Git SHA built by this job")
    parser.add_argument("--cli", action="store_true", help="require the linked CLI evidence fields")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-f0-9]{40}", args.revision) or args.image.suffix != ".bin":
        parser.error("expected a full source SHA and an application .bin")

    try:
        image = args.image.read_bytes()
        elf = args.image.with_suffix(".elf").read_bytes()
        if not elf.startswith(b"\x7fELF") or not args.image.with_suffix(".map").stat().st_size:
            raise ValueError("missing linked ELF or empty link map")
        if image[:1] != b"\xe9" or int.from_bytes(image[12:14], "little") != CHIP_IDS[args.target]:
            raise ValueError(f"image header does not identify {args.target}")
        digest = hashlib.sha256(elf)
        if image[32:36] != bytes.fromhex("3254cdab") or image[0xb0:0xd0] != digest.digest():
            raise ValueError("application descriptor does not match the linked ELF")
        # These unsigned CI profiles use esptool's appended image digest.
        if image[23] != 1 or hashlib.sha256(image[:-32]).digest() != image[-32:]:
            raise ValueError("missing or invalid appended BIN SHA-256")
        stamp = args.revision.encode("ascii")
        if stamp + b"\0" not in image or stamp + b"-dirty\0" in image:
            raise ValueError("image lacks the clean source revision")
        if args.cli:
            for field in (b"route_may_clear", b"ready_at_admission", b"write_attempts"):
                if field + b"\0" not in image:
                    raise ValueError(f"image lacks CLI field {field.decode()}")
    except (OSError, ValueError) as error:
        print(f"{args.image}: {error}", file=sys.stderr)
        return 1

    print(f"{args.image.name} target={args.target} revision={args.revision} "
          f"elf_sha256={digest.hexdigest()} bin_sha256={hashlib.sha256(image).hexdigest()}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
