#!/usr/bin/env python3
"""Verify an ESP application BIN against its linked ELF, map, target and source."""

import argparse
import hashlib
from pathlib import Path
import re
import sys

from hil_tmp11x_images import (
    CHIP_IDS, CLI_CLASSES, PROGRAM_PROFILES, append_record, load_inventory, verify_bin, verify_build_profile,
)
from check_fixture_flash import check_program_files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="application .bin beside the .elf and .map")
    parser.add_argument("--target", choices=CHIP_IDS, required=True)
    parser.add_argument("--revision", required=True, help="full Git SHA built by this job")
    parser.add_argument("--cli", action="store_true", help="require the linked CLI evidence fields")
    parser.add_argument("--record", type=Path, help="append the verified CLI image to this JSON inventory")
    parser.add_argument("--from-receipt", type=Path, help="import matching metadata from a reviewed build receipt")
    parser.add_argument("--backend", choices=("Arduino", "IDF"), help="backend from the link job")
    parser.add_argument("--profile", help="profile from the link job, required even on import")
    parser.add_argument("--protocol", type=int, choices=(1, 2), help="link job wire version (default 1)")
    parser.add_argument("--address-mask", type=int)
    parser.add_argument("--bus-hz", type=int)
    parser.add_argument("--route-class", dest="route_classes", action="append", choices=CLI_CLASSES,
                        help="repeat per class on receipt creation and on protocol 2 import")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-f0-9]{40}", args.revision) or args.image.suffix != ".bin":
        parser.error("expected a full source SHA and an application .bin")
    protocol = args.protocol if args.protocol is not None else 1
    settings = (args.address_mask, args.bus_hz)
    if args.record:
        if not args.cli:
            parser.error("--record requires --cli")
        if args.from_receipt and (any(value is not None for value in settings)
                                  or (protocol == 1 and args.route_classes)):
            parser.error("--from-receipt supplies the address mask, rate and (for v1) route classes")
        if not args.backend or not args.profile:
            parser.error("--record requires --backend and --profile from the link job")
        if not args.from_receipt and any(value is None for value in (*settings, args.route_classes)):
            parser.error("--record requires --from-receipt or --address-mask, --bus-hz and --route-class")
        if protocol == 2 and not args.route_classes:
            parser.error("protocol 2 requires --route-class from the link job")
    elif any(value is not None for value in (args.from_receipt, args.backend, args.profile, args.protocol,
                                             args.route_classes, *settings)):
        parser.error("image inventory options require --record")

    try:
        image = args.image.read_bytes()
        elf = args.image.with_suffix(".elf").read_bytes()
        if not elf.startswith(b"\x7fELF") or not args.image.with_suffix(".map").stat().st_size:
            raise ValueError("missing linked ELF or empty link map")
        elf_sha256 = hashlib.sha256(elf).hexdigest()
        bin_sha256 = hashlib.sha256(image).hexdigest()
        row = None
        if args.record:
            identity = {"source": args.revision, "target": args.target, "protocol": protocol,
                        "elf_sha256": elf_sha256, "bin_sha256": bin_sha256}
            if args.from_receipt:
                row = next((r for r in load_inventory(args.from_receipt)
                            if all(r[key] == value for key, value in identity.items())), None)
                if row is None:
                    raise ValueError("build receipt differs from the verified application")
                if protocol == 2 and sorted(row["route_classes"]) != sorted(args.route_classes):
                    raise ValueError("receipt route classes differ from the selected link job")
            else:
                row = {**identity, "backend": args.backend, "profile": args.profile, "bus_hz": args.bus_hz,
                       "address_mask": args.address_mask, "route_classes": args.route_classes}
        verify_bin(image, args.target, args.revision, elf_sha256, args.cli, record=row, elf=elf)
        if args.record:
            verify_build_profile(row, args.backend, args.profile, protocol)
            creating_program = args.profile in PROGRAM_PROFILES and not args.from_receipt
            if args.profile in PROGRAM_PROFILES:
                receipt = args.image.parent / "image-receipt.json"
                if (args.from_receipt or args.record) != receipt or receipt.is_symlink():
                    raise ValueError("PROGRAM requires image-receipt.json beside the application")
                check_program_files(args.image, image, row, args.from_receipt is not None)
            append_record(args.record, row, fresh=creating_program)
    except (OSError, ValueError) as error:
        print(f"{args.image}: {error}", file=sys.stderr)
        return 1

    print(f"{args.image.name} target={args.target} revision={args.revision} "
          f"elf_sha256={elf_sha256} bin_sha256={bin_sha256}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
