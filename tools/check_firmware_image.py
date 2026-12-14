#!/usr/bin/env python3
"""Verify an ESP application BIN against its linked ELF, map, target and source."""

import argparse
import hashlib
from pathlib import Path
import re
import sys


from hil_tmp11x_images import CHIP_IDS, CLI_CLASSES, append_record, load_inventory, verify_bin


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path, help="application .bin beside the .elf and .map")
    parser.add_argument("--target", choices=CHIP_IDS, required=True)
    parser.add_argument("--revision", required=True, help="full Git SHA built by this job")
    parser.add_argument("--cli", action="store_true", help="require the linked CLI evidence fields")
    parser.add_argument("--record", type=Path, help="append the verified CLI image to this JSON inventory")
    parser.add_argument("--from-receipt", type=Path, help="import matching metadata from a reviewed build receipt")
    parser.add_argument("--backend", choices=("Arduino", "IDF"))
    parser.add_argument("--profile", help="name of the linked build profile")
    parser.add_argument("--address-mask", type=int)
    parser.add_argument("--bus-hz", type=int)
    parser.add_argument("--route-class", dest="route_classes", action="append", choices=CLI_CLASSES,
                        help="repeat once per supported route class when producing a build receipt")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-f0-9]{40}", args.revision) or args.image.suffix != ".bin":
        parser.error("expected a full source SHA and an application .bin")
    metadata = (args.backend, args.profile, args.address_mask, args.bus_hz, args.route_classes)
    if args.record:
        if not args.cli:
            parser.error("--record requires --cli")
        if args.from_receipt and any(value is not None for value in metadata):
            parser.error("--from-receipt supplies all build profile metadata")
        if not args.from_receipt and any(value is None for value in metadata):
            parser.error("--record requires --from-receipt or --backend, --profile, --address-mask, "
                         "--bus-hz and --route-class")
    elif args.from_receipt or any(value is not None for value in metadata):
        parser.error("image inventory options require --record")

    try:
        image = args.image.read_bytes()
        elf = args.image.with_suffix(".elf").read_bytes()
        if not elf.startswith(b"\x7fELF") or not args.image.with_suffix(".map").stat().st_size:
            raise ValueError("missing linked ELF or empty link map")
        elf_sha256 = hashlib.sha256(elf).hexdigest()
        bin_sha256 = hashlib.sha256(image).hexdigest()
        trace = None
        if args.record:
            identity = {"source": args.revision, "target": args.target, "protocol": 1,
                        "elf_sha256": elf_sha256, "bin_sha256": bin_sha256}
            if args.from_receipt:
                row = next((r for r in load_inventory(args.from_receipt)
                            if all(r[key] == value for key, value in identity.items())), None)
                if row is None:
                    raise ValueError("build receipt differs from the verified application")
            else:
                row = {**identity, "backend": args.backend, "profile": args.profile, "bus_hz": args.bus_hz,
                       "address_mask": args.address_mask, "route_classes": args.route_classes}
            trace = "trace" in row["route_classes"]
        verify_bin(image, args.target, args.revision, elf_sha256, args.cli, trace=trace)
        if args.record:
            append_record(args.record, row)
    except (OSError, ValueError) as error:
        print(f"{args.image}: {error}", file=sys.stderr)
        return 1

    print(f"{args.image.name} target={args.target} revision={args.revision} "
          f"elf_sha256={elf_sha256} bin_sha256={bin_sha256}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
