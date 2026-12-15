"""Accepted CLI images and verified build receipts shared by the runner and link jobs."""

import hashlib
import json
import os
from pathlib import Path
import re
import tempfile


INVENTORY = Path(__file__).resolve().parents[1] / "docs/accepted-images.json"
CHIP_IDS = {"esp32s2": 2, "esp32s3": 9, "esp32p4": 18}
CLI_CLASSES = ("observe", "volatile-cycle", "trace")
FIELDS = {"source", "protocol", "backend", "target", "profile", "address_mask", "bus_hz",
          "route_classes", "elf_sha256", "bin_sha256"}


def verify_bin(image, target, source, elf_sha256, cli, *, trace=None):
    """Verify the descriptor, clean source stamp and esptool trailer of an unsigned BIN."""
    if image[:1] != b"\xe9" or int.from_bytes(image[12:14], "little") != CHIP_IDS[target]:
        raise ValueError(f"image header does not identify {target}")
    if image[32:36] != bytes.fromhex("3254cdab") or image[0xb0:0xd0].hex() != elf_sha256:
        raise ValueError("application descriptor does not match the linked ELF")
    if image[23] != 1 or hashlib.sha256(image[:-32]).digest() != image[-32:]:
        raise ValueError("missing or invalid appended BIN SHA-256")
    stamp = source.encode("ascii")
    if stamp + b"\0" not in image or stamp + b"-dirty\0" in image:
        raise ValueError("image lacks the clean source revision")
    if cli:
        for field in (b"route_may_clear", b"ready_at_admission", b"write_attempts"):
            if field + b"\0" not in image:
                raise ValueError(f"image lacks CLI field {field.decode()}")
        if trace is not None:
            for marker in (b"trace-ready", b"trace-page", b"trace-release", b"max_separation_us"):
                if (marker + b"\0" in image) != trace:
                    raise ValueError(f"trace class disagrees with binary marker {marker.decode()}")


def _unique_fields(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError("duplicate image record field")
    return result


def _check_record(row):
    if not isinstance(row, dict) or set(row) != FIELDS:
        raise ValueError("image record fields differ from the accepted inventory schema")
    for key, width in (("source", 40), ("elf_sha256", 64), ("bin_sha256", 64)):
        if not isinstance(row[key], str) or not re.fullmatch(rf"[0-9a-f]{{{width}}}", row[key]):
            raise ValueError(f"invalid image {key}")
    if row["backend"] not in ("Arduino", "IDF") or row["target"] not in ("esp32s2", "esp32s3"):
        raise ValueError("unsupported CLI backend or target")
    if not isinstance(row["profile"], str) or not re.fullmatch(r"[a-z0-9][a-z0-9_-]*", row["profile"]):
        raise ValueError("invalid CLI profile name")
    for key, low, high in (("protocol", 1, 1), ("address_mask", 1, 15), ("bus_hz", 1, 400000)):
        if type(row[key]) is not int or not low <= row[key] <= high:
            raise ValueError(f"invalid image {key}")
    classes = row["route_classes"]
    if (not isinstance(classes, list) or "observe" not in classes
            or any(name not in CLI_CLASSES for name in classes) or len(set(classes)) != len(classes)):
        raise ValueError("invalid image route classes")


def _parse_inventory(raw):
    try:
        rows = json.loads(raw.decode("utf-8"), object_pairs_hook=_unique_fields)
    except RecursionError as error:
        raise ValueError("image inventory exceeds JSON nesting limit") from error
    if not isinstance(rows, list) or not rows:
        raise ValueError("expected a nonempty image inventory")
    digests = {key: set() for key in ("elf_sha256", "bin_sha256")}
    for row in rows:
        _check_record(row)
        for key, seen in digests.items():
            if row[key] in seen:
                raise ValueError(f"duplicate inventory {key}")
            seen.add(row[key])
    return rows


def load_inventory(path):
    return _parse_inventory(path.read_bytes())


def append_record(path, row):
    """Serialize writers and publish a complete inventory via same-directory replacement."""
    _check_record(row)
    lock = path.with_suffix(path.suffix + ".lock")
    with lock.open("x"):
        pass
    try:
        rows = load_inventory(path) if path.exists() else []
        if row in rows:
            return
        if any(old[key] == row[key] for old in rows for key in ("elf_sha256", "bin_sha256")):
            raise ValueError("image digest already has a different inventory record")
        rows.append(row)
        fd, name = tempfile.mkstemp(dir=path.parent)
        pending = Path(name)
        try:
            with os.fdopen(fd, "wb") as out:
                out.write((json.dumps(rows, indent=2) + "\n").encode("utf-8"))
            pending.replace(path)
        finally:
            pending.unlink(missing_ok=True)
    finally:
        lock.unlink()


class TraceUnavailable(ValueError):
    """The selected historical image has no verified trace route."""


def profile_mutation(args):
    """Campaigns using the original volatile-cycle routes and their restoration."""
    return bool(args.trial_cycle is not None or getattr(args, "campaign", None) or getattr(args, "restore_baseline", None)
                or getattr(args, "soak_oneshot", None) is not None or getattr(args, "reboot_recovery", False)
                or getattr(args, "trace_sweep", None) == "guarded")


def mutating(args):
    """Include single commands in exclusive port and outstanding restoration checks."""
    return profile_mutation(args) or bool(getattr(args, "trigger_only", None) or getattr(args, "reset_unverified", False))


def selects_reset(args):
    return getattr(args, "reset_unverified", False) or "reset" in (getattr(args, "campaign", None) or ())


def check_reset_image(args, image):
    if not selects_reset(args):
        return
    classes = image["route_classes"]
    # Historical verified reset is part of the v1 volatile campaign. It cannot issue reset-unverified.
    if not getattr(args, "reset_unverified", False):
        if not {"observe", "volatile-cycle"}.issubset(classes):
            raise ValueError("verified reset requires observation and volatile-cycle routes")
        if image["protocol"] == 1:
            return
    if image["protocol"] != 2 or not {"observe", "addressed-reset"}.issubset(classes):
        raise ValueError("addressed reset requires a protocol 2 image with observe and addressed-reset")


def accepted_image(args, inventory=INVENTORY):
    raw = inventory.read_bytes()
    rows = _parse_inventory(raw)
    row = next((row for row in rows if row["elf_sha256"] == args.build), None)
    if row is None:
        raise ValueError("ELF digest is outside the accepted CLI inventory")
    if (row["source"] != args.firmware or row["target"] != args.target or row["bus_hz"] != args.bus_hz
            or not 0x48 <= args.address <= 0x4b or not row["address_mask"] & (1 << (args.address - 0x48))
            or args.route != "direct"):
        raise ValueError("source, target, bus rate, route or address differs from the accepted image")
    # Protocol-v1 images carry every volatile setter route under the volatile-cycle class.
    image = args.image.read_bytes()
    if hashlib.sha256(image).hexdigest() != row["bin_sha256"]:
        raise ValueError("selected application BIN SHA-256 differs from the accepted image")
    verify_bin(image, row["target"], row["source"], row["elf_sha256"], cli=True, trace="trace" in row["route_classes"])
    if (getattr(args, "trace_sweep", None) or getattr(args, "avg_timing", None) == "trace") and "trace" not in row["route_classes"]:
        raise TraceUnavailable("the selected image has no qualified trace route")
    if profile_mutation(args) and "volatile-cycle" not in row["route_classes"]:
        raise ValueError("volatile-cycle route is outside the accepted image")
    check_reset_image(args, row)
    if getattr(args, "trigger_only", None) and (row["protocol"] != 2 or
            not {"observe", "trigger-only"}.issubset(row["route_classes"])):
        raise ValueError("trigger-only requires a protocol 2 image with observe and trigger-only")
    return {**row, "inventory_sha256": hashlib.sha256(raw).hexdigest(), "path": str(args.image.resolve())}
