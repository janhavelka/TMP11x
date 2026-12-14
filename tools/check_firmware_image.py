#!/usr/bin/env python3
"""Verify an ESP application BIN against its linked ELF, map, target and source."""

import argparse
import hashlib
from pathlib import Path
import re
import sys


from hil_tmp11x_images import CHIP_IDS, CLI_CLASSES, append_record, load_inventory, verify_bin


# Independent expectations for .github/workflows/ci.yml and scripts/ci_idf.py.
# Receipt production checks the values passed by each job against this table.
# Imports select the job independently of the receipt, even for identical bus settings.
# Values are (address mask, SCL Hz).
CLI_PROFILES = {
    ("Arduino", "esp32s2", "default"): (1, 100000),
    ("Arduino", "esp32s2", "boundary"): (8, 39063),
    ("Arduino", "esp32s2", "bench"): (8, 400000),
    ("Arduino", "esp32s3", "default"): (1, 100000),
    ("Arduino", "esp32s3", "boundary"): (3, 1000),
    ("Arduino", "esp32s3", "address"): (8, 100000),
    ("Arduino", "esp32s3", "bench"): (8, 400000),
    ("IDF", "esp32s2", "basic"): (1, 100000),
    ("IDF", "esp32s2", "address"): (8, 100000),
    ("IDF", "esp32s3", "basic"): (1, 100000),
    ("IDF", "esp32s3", "two-address"): (3, 100000),
    ("IDF", "esp32s3", "address"): (8, 100000),
    ("IDF", "esp32s3", "bench"): (8, 400000),
}

# Earlier S2 boundary jobs selected 0x48. The local 74fb5da S3 address
# build ran at 400 kHz. Scope these exceptions to the exact linked ELFs
# recorded in docs/firmware-cli-handoff.md.
EARLY_S2_BOUNDARY = {
    "b56c9eb962c737bf2c26b1bee6ad6b044ba8dd57c87926a875cc04ba870f3ba2",
    "2cfd64e002f13a78d3a9b86f946a08fd96005f6639936b2e83c77f9a5d3812da",
    "219cd433b0f5bc4d1f3841dddb593fd7f8b5bf0807fe57bb2555c82e8c126521",
    "e39b9b9d0a6abf85d7c17ee683ff1b8941cd6ead9f55ae6f89ab0c8de9ed7162",
}
EARLY_S3_ADDRESS_400 = "4de308a511779fc65fcb8d7d75681c405c714ccf0396229354b1d29af15f4f1b"


def verify_build_profile(row, backend, profile):
    """Check a linked CLI receipt against the selected build job."""
    job = (backend, row["target"], profile)
    expected = CLI_PROFILES.get(job)
    if row["elf_sha256"] in EARLY_S2_BOUNDARY:
        expected = (1, 39063) if job == ("Arduino", "esp32s2", "boundary") else None
    elif row["elf_sha256"] == EARLY_S3_ADDRESS_400:
        expected = (8, 400000) if job == ("Arduino", "esp32s3", "address") else None
    if (row["backend"] != backend or row["profile"] != profile
            or expected != (row["address_mask"], row["bus_hz"])):
        raise ValueError("CLI backend, profile, address mask or rate differs from build definitions")
    # verify_bin checks trace presence and absence against the linked markers.
    if set(row["route_classes"]) not in ({"observe", "volatile-cycle"}, {"observe", "volatile-cycle", "trace"}):
        raise ValueError("invalid image route classes for build definitions")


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
    parser.add_argument("--address-mask", type=int)
    parser.add_argument("--bus-hz", type=int)
    parser.add_argument("--route-class", dest="route_classes", action="append", choices=CLI_CLASSES,
                        help="repeat once per supported route class when producing a build receipt")
    args = parser.parse_args()
    if not re.fullmatch(r"[a-f0-9]{40}", args.revision) or args.image.suffix != ".bin":
        parser.error("expected a full source SHA and an application .bin")
    settings = (args.address_mask, args.bus_hz, args.route_classes)
    if args.record:
        if not args.cli:
            parser.error("--record requires --cli")
        if args.from_receipt and any(value is not None for value in settings):
            parser.error("--from-receipt supplies the address mask, rate and route classes")
        if not args.backend or not args.profile:
            parser.error("--record requires --backend and --profile from the link job")
        if not args.from_receipt and any(value is None for value in settings):
            parser.error("--record requires --from-receipt or --address-mask, --bus-hz and --route-class")
    elif any(value is not None for value in (args.from_receipt, args.backend, args.profile, *settings)):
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
            verify_build_profile(row, args.backend, args.profile)
            append_record(args.record, row)
    except (OSError, ValueError) as error:
        print(f"{args.image}: {error}", file=sys.stderr)
        return 1

    print(f"{args.image.name} target={args.target} revision={args.revision} "
          f"elf_sha256={elf_sha256} bin_sha256={bin_sha256}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
