"""Accepted CLI images and verified build receipts shared by the runner and link jobs."""

import hashlib
import json
import os
from pathlib import Path
import re
import tempfile


INVENTORY = Path(__file__).resolve().parents[1] / "docs/accepted-images.json"
CHIP_IDS = {"esp32s2": 2, "esp32s3": 9, "esp32p4": 18}
V1_CLASSES = ("observe", "volatile-cycle", "trace")
SCRATCH_CLASSES = ("scratch-write", "traceability-loss")
PROGRAM_CLASSES = (*V1_CLASSES, "trigger-only", "addressed-reset", "nonvolatile", "traceability-loss")
PROGRAM_PROFILES = {"program": PROGRAM_CLASSES, "program-reset": (*PROGRAM_CLASSES, "general-call-reset")}
SEGMENT_PROFILES = {"broadcast": "general-call-reset", "ara": "alert-response"}
CLI_CLASSES = (*V1_CLASSES, "trigger-only", "addressed-reset", "retained-temp", *SCRATCH_CLASSES,
               "nonvolatile", *SEGMENT_PROFILES.values())
PROFILE_TAG = b"TMP11X-CLI:"
FIELDS = {"source", "protocol", "backend", "target", "profile", "address_mask", "bus_hz",
          "route_classes", "elf_sha256", "bin_sha256"}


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
    ("Arduino", "esp32s3", "retained"): (8, 100000),
    ("Arduino", "esp32s3", "dedicated"): (8, 100000),
    ("Arduino", "esp32s3", "program"): (8, 100000),
    ("Arduino", "esp32s3", "program-reset"): (8, 100000),
    ("Arduino", "esp32s3", "broadcast"): (8, 100000),
    ("Arduino", "esp32s3", "ara"): (8, 100000),
    ("Arduino", "esp32s3", "bench"): (8, 400000),
    ("IDF", "esp32s2", "basic"): (1, 100000),
    ("IDF", "esp32s2", "address"): (8, 100000),
    ("IDF", "esp32s3", "basic"): (1, 100000),
    ("IDF", "esp32s3", "two-address"): (3, 100000),
    ("IDF", "esp32s3", "address"): (8, 100000),
    ("IDF", "esp32s3", "retained"): (8, 100000),
    ("IDF", "esp32s3", "dedicated"): (8, 100000),
    ("IDF", "esp32s3", "program"): (8, 100000),
    ("IDF", "esp32s3", "program-reset"): (8, 100000),
    ("IDF", "esp32s3", "broadcast"): (8, 100000),
    ("IDF", "esp32s3", "ara"): (8, 100000),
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


def verify_build_profile(row, backend, profile, protocol=1):
    """Check a linked CLI receipt against the selected build job."""
    job = (backend, row["target"], profile)
    expected = CLI_PROFILES.get(job)
    if row["elf_sha256"] in EARLY_S2_BOUNDARY:
        expected = (1, 39063) if protocol == 1 and job == ("Arduino", "esp32s2", "boundary") else None
    elif row["elf_sha256"] == EARLY_S3_ADDRESS_400:
        expected = (8, 400000) if protocol == 1 and job == ("Arduino", "esp32s3", "address") else None
    if (row["protocol"] != protocol or row["backend"] != backend or row["profile"] != profile
            or expected != (row["address_mask"], row["bus_hz"])):
        raise ValueError("CLI protocol, backend, profile, address mask or rate differs from build definitions")
    # The ordinary address job has the same mask and rate as the opt-in job.
    retained = profile == "retained"
    if retained != ("retained-temp" in row["route_classes"]) or (retained and protocol != 2):
        raise ValueError("retained-temp permission differs from build definitions")
    if profile in PROGRAM_PROFILES:
        if protocol != 2 or sorted(row["route_classes"]) != sorted(PROGRAM_PROFILES[profile]):
            raise ValueError("PROGRAM requires the exact direct programming classes")
        return
    if "nonvolatile" in row["route_classes"]:
        raise ValueError("nonvolatile permission requires the PROGRAM profile")
    dedicated = profile == "dedicated"
    if (dedicated and protocol != 2) or any((name in row["route_classes"]) != dedicated for name in SCRATCH_CLASSES):
        raise ValueError("scratch permissions differ from build definitions")
    for job_name, action in SEGMENT_PROFILES.items():
        if (profile == job_name and protocol != 2) or (action in row["route_classes"]) != (profile == job_name):
            raise ValueError("segment permission differs from build definitions")
    if protocol == 1 and set(row["route_classes"]) not in ({"observe", "volatile-cycle"}, set(V1_CLASSES)):
        raise ValueError("invalid image route classes for build definitions")


def _check_linked_profile(image, row, elf):
    """Only the board configuration can attest to the selected protocol and adapter permissions."""
    # Power and restart controls are exclusive to the synthetic fixture.
    program = row["protocol"] == 2 and row["profile"] in PROGRAM_PROFILES
    reset = program and row["profile"] == "program-reset"
    scratch = (b"scratch-write", b"SHADOW RAW acknowledge-traceability-loss", b"scratch_write")
    dedicated = row["protocol"] == 2 and row["profile"] == "dedicated"
    if not dedicated and any(marker in image or (elf is not None and marker in elf) for marker in scratch):
        raise ValueError("firmware profile contains unselected scratch grammar")
    forbidden = (b"fixture-power-cycle", b"fixture-restart", b"--reset-pair", b"72,72,73")
    if reset:
        forbidden += (b"witnessed-power-cycle", b"general_call_reset\0", b"alert_response\0",
                      b"PARTICIPANTS exclusive confirm-general-call-reset")
    else:
        forbidden += (b"program-reset\0", b"program_reset\0", b"witnessed-general-call")
    if not program:
        forbidden += (b"program-step", b"confirm-nonvolatile", b"program-idle", b"program-reload")
    for marker in forbidden:
        if marker in image or (elf is not None and marker in elf):
            raise ValueError("firmware profile contains host-only CLI grammar or unselected PROGRAM commands")
    if program:
        if row["backend"] == "Arduino" and (b"/dev/secondary\0" not in image or
                (elf is not None and b"__wrap_esp_vfs_register_fs\0" not in elf)):
            raise ValueError("PROGRAM requires the Arduino secondary USB console redirect")
        required = (b"start program MS MASK MODE CYCLE AVG COUNT COUNT ALERT POL PIN OFFSET "
                    b"DATA DATA DATA DATA confirm-nonvolatile LOSS", b"program-step TOKEN confirm-nonvolatile",
                    b"acknowledge-traceability-loss", b"program-idle", b"TOKEN same-target exclusive sole-alias",
                    b"program-reload",
                    b"B2 %llu %s %s 75 100000", b"tmp11x_unit", b"tmp11x_first", b"tmp11x_log",
                    b"physical_unit", b"program_blocked", b"log_state", b"log_generation")
        if reset:
            reset_grammar = b"TOKEN ID PARTICIPANTS same-target exclusive sole-alias confirm-general-call-reset"
            required += (b"program-reset", b"program_reset", b"general_calls", b"alert_responses",
                         b"participants", b"75", b"reset_req", b"aggregate_ack",
                         b"idle_req", b"attempted", b"transfer_status", b"transfer_detail", reset_grammar,
                         b"TOKEN ID witnessed-general-call same-target stable-power exclusive no-writes")
        else:
            required += (b"TOKEN ID witnessed-power-cycle same-target stable-power exclusive no-writes",)
        for data in (image,) if elf is None else (image, elf):
            if any(marker + b"\0" not in data for marker in required):
                raise ValueError("missing direct PROGRAM boot, storage or command grammar")
            if reset and b"general-call-reset\0" in data.replace(reset_grammar + b"\0", b""):
                raise ValueError("PROGRAM cannot include the standalone general-call command")
    selected = SEGMENT_PROFILES.get(row["profile"]) if row["protocol"] == 2 else None
    for action in SEGMENT_PROFILES.values():
        if reset and action == "general-call-reset":
            continue  # The PROGRAM command has its own token and idle correlation above.
        confirm = b"confirm-" + action.encode("ascii")
        if action != selected:
            if action.encode("ascii") in image or (elf is not None and action.encode("ascii") in elf):
                raise ValueError("firmware profile contains unselected segment grammar")
            continue
        prefix = b"PARTICIPANTS " + (b"CAPACITY " if action == "alert-response" else b"")
        grammar = prefix + b"exclusive " + confirm + b"\0"
        if grammar not in image or (elf is not None and grammar not in elf):
            raise ValueError("missing linked segment confirmation grammar")
        for marker in (b"general_calls\0", b"alert_responses\0", b"general_call_reset\0", b"alert_response\0",
                       b"75\0"):
            if marker not in image:
                raise ValueError("missing linked segment counters, capabilities or participant")
    if row["protocol"] == 1:
        if PROFILE_TAG in image or (elf is not None and PROFILE_TAG in elf):
            raise ValueError("linked CLI profile cannot be admitted as protocol 1")
        return
    fields = ("protocol", "backend", "target", "profile", "address_mask", "bus_hz")
    classes = row["route_classes"]
    values = [str(row[key]) for key in fields] + [",".join(sorted(classes))]
    tag = PROFILE_TAG + ":".join(values).encode("ascii") + b"\0"
    if image.count(PROFILE_TAG) != 1 or tag not in image:
        raise ValueError("missing, ambiguous or mismatched linked CLI profile")
    # Debug information may repeat the same declaration. Reject conflicting tags.
    if elf is not None and (tag not in elf or elf.count(PROFILE_TAG) != elf.count(tag)):
        raise ValueError("linked CLI profile differs between ELF and BIN")
    # A dedicated build must contain the command and its literal acknowledgement.
    image = image.replace(tag, b"\0")
    if dedicated and any(marker + b"\0" not in image for marker in scratch):
        raise ValueError("scratch grammar differs from linked CLI profile")
    commands = {"observe": ("unique-id", "adopt", "power-on-image", "compare-defaults"),
                "volatile-cycle": ("cycle", "oneshot"), "trigger-only": ("trigger-only",),
                "addressed-reset": ("reset", "reset-unverified"), "retained-temp": ("read-retained",)}
    for name in classes:
        for command in commands.get(name, ()):
            if command.encode("ascii") + b"\0" not in image:
                raise ValueError(f"linked CLI lacks command {command}")


def verify_bin(image, target, source, elf_sha256, cli, *, record=None, elf=None):
    """Verify the descriptor, clean source stamp and esptool trailer of an unsigned BIN."""
    if image[:1] != b"\xe9" or int.from_bytes(image[12:14], "little") != CHIP_IDS[target]:
        raise ValueError(f"image header does not identify {target}")
    if image[32:36] != bytes.fromhex("3254cdab") or image[0xb0:0xd0].hex() != elf_sha256:
        raise ValueError("application descriptor does not match the linked ELF")
    if image[23] != 1 or hashlib.sha256(image[:-32]).digest() != image[-32:]:
        raise ValueError("missing or invalid appended BIN SHA-256")
    image = image[:-32]
    stamp = source.encode("ascii")
    if stamp + b"\0" not in image or stamp + b"-dirty\0" in image:
        raise ValueError("image lacks the clean source revision")
    if cli:
        for field in (b"route_may_clear", b"ready_at_admission", b"write_attempts"):
            if field + b"\0" not in image:
                raise ValueError(f"image lacks CLI field {field.decode()}")
        if record is not None:
            _check_linked_profile(image, record, elf)
            trace = "trace" in record["route_classes"]
            for marker in (b"trace-ready", b"trace-page", b"trace-release", b"max_separation_us"):
                if (trace or record["protocol"] == 1) and (marker + b"\0" in image) != trace:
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
    for key, low, high in (("protocol", 1, 2), ("address_mask", 1, 15), ("bus_hz", 1, 400000)):
        if type(row[key]) is not int or not low <= row[key] <= high:
            raise ValueError(f"invalid image {key}")
    classes = row["route_classes"]
    supported = V1_CLASSES if row["protocol"] == 1 else CLI_CLASSES
    if (not isinstance(classes, list) or "observe" not in classes
            or any(name not in supported for name in classes) or len(set(classes)) != len(classes)):
        raise ValueError("invalid image route classes")
    if row["protocol"] == 2 or row["profile"] in ("retained", "dedicated", *PROGRAM_PROFILES, *SEGMENT_PROFILES):
        verify_build_profile(row, row["backend"], row["profile"], row["protocol"])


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


def append_record(path, row, *, fresh=False):
    """Serialize writers and publish a complete inventory via same-directory replacement."""
    _check_record(row)
    lock = path.with_suffix(path.suffix + ".lock")
    with lock.open("x"):
        pass
    try:
        if fresh and (path.exists() or path.is_symlink()):
            raise ValueError("PROGRAM receipt creation requires a fresh output directory")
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
    """The selected image has no verified trace route."""


def profile_mutation(args):
    """Campaigns using the original volatile-cycle routes and their restoration."""
    return bool(args.trial_cycle is not None or getattr(args, "campaign", None) or getattr(args, "restore_baseline", None)
                or getattr(args, "soak_oneshot", None) is not None or getattr(args, "reboot_recovery", False)
                or getattr(args, "trace_sweep", None) == "guarded")


def mutating(args):
    """Include single commands in exclusive port and outstanding restoration checks."""
    return profile_mutation(args) or bool(getattr(args, "trigger_only", None) or getattr(args, "reset_unverified", False)
                                          or getattr(args, "scratch_write", None) or getattr(args, "segment_action", None))


def selects_reset(args):
    return getattr(args, "reset_unverified", False) or any(
        name in ("reset", "reset-marker") for name in (getattr(args, "campaign", None) or ()))


def check_image_routes(args, image):
    """Enforce image scope before port open and before the first session request."""
    if image.get("profile") in PROGRAM_PROFILES or "nonvolatile" in image["route_classes"]:
        raise ValueError("PROGRAM requires a separate owner exchange before serial access")
    action = getattr(args, "segment_action", None)
    if action:
        if (getattr(args, "mode", None) not in ("serial", "dry-run") or image["protocol"] != 2
                or SEGMENT_PROFILES.get(image.get("profile")) != action or action not in image["route_classes"]
                or image.get("address_mask") != 8 or image.get("target") != "esp32s3" or image.get("bus_hz") != 100000):
            raise ValueError("no admitted direct segment profile for this action")
    elif image.get("profile") in SEGMENT_PROFILES:
        raise ValueError("ordinary serial campaigns cannot verify segment profile counters")
    classes = image["route_classes"]
    if "observe" not in classes:
        raise ValueError("selected image lacks the observe class")
    if getattr(args, "scratch_write", None) and (
            image["protocol"] != 2 or image.get("profile") != "dedicated" or not set(SCRATCH_CLASSES) <= set(classes)):
        raise ValueError("scratch-write requires a dedicated protocol 2 image with scratch-write and traceability-loss")
    if (getattr(args, "trace_sweep", None) or getattr(args, "avg_timing", None) == "trace") and "trace" not in classes:
        raise TraceUnavailable("the selected image has no qualified trace route")
    if profile_mutation(args) and "volatile-cycle" not in classes:
        raise ValueError("volatile-cycle route is outside the accepted image")
    # Historical verified reset is part of the v1 volatile campaign.
    marker = "reset-marker" in (getattr(args, "campaign", None) or ())
    if selects_reset(args) and (image["protocol"] != 1 or marker or getattr(args, "reset_unverified", False)):
        if image["protocol"] != 2 or "addressed-reset" not in classes:
            raise ValueError("addressed reset requires a protocol 2 image with observe and addressed-reset")
    trigger = getattr(args, "trigger_only", None)
    retained = getattr(args, "retained_temp", False)
    if trigger or retained or getattr(args, "adopt", None) or getattr(args, "power_on_image", None):
        if image["protocol"] != 2:
            raise ValueError("selected operation requires a protocol 2 observation image")
        if retained and "retained-temp" not in classes:
            raise ValueError("selected image lacks the retained-temp class")
        if trigger and "trigger-only" not in classes:
            raise ValueError("selected image lacks the trigger-only class")


def _verified_application(args, inventory):
    raw = inventory.read_bytes()
    rows = _parse_inventory(raw)
    row = next((row for row in rows if row["elf_sha256"] == args.build), None)
    if row is None:
        raise ValueError("ELF digest is outside the accepted CLI inventory")
    if (row["source"] != args.firmware or row["target"] != args.target or row["bus_hz"] != args.bus_hz
            or not 0x48 <= args.address <= 0x4b or not row["address_mask"] & (1 << (args.address - 0x48))
            or args.route != "direct"):
        raise ValueError("source, target, bus rate, route or address differs from the accepted image")
    image = args.image.read_bytes()
    if hashlib.sha256(image).hexdigest() != row["bin_sha256"]:
        raise ValueError("selected application BIN SHA-256 differs from the accepted image")
    verify_bin(image, row["target"], row["source"], row["elf_sha256"], cli=True, record=row)
    return row, image, hashlib.sha256(raw).hexdigest()


def accepted_image(args, inventory=INVENTORY):
    row, _, inventory_sha = _verified_application(args, inventory)
    check_image_routes(args, row)
    return {**row, "inventory_sha256": inventory_sha, "path": str(args.image.resolve())}
