#!/usr/bin/env python3
"""Check that firmware receipts reject changes outside the ELF descriptor."""

import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest

from hil_tmp11x_images import INVENTORY, accepted_image, load_inventory, verify_build_profile

ROOT = Path(__file__).resolve().parents[1]
TRACE_ROUTES = ["--route-class", "observe", "--route-class", "volatile-cycle", "--route-class", "trace"]
V2_ROUTES = ["observe", "volatile-cycle", "trace", "addressed-reset", "trigger-only", "retained-temp"]
V2_TAG = (b"TMP11X-CLI:2:IDF:esp32s3:retained:8:100000:"
          b"addressed-reset,observe,retained-temp,trace,trigger-only,volatile-cycle\0")


def route_options(classes):
    return [arg for name in classes for arg in ("--route-class", name)]


def fixture_application(elf, revision):
    payload = bytearray(256)
    payload[:4] = b"\xe9\x01\x02\x2f"  # S3, DIO, 4 MiB at 80 MHz
    payload[12], payload[23] = 9, 1
    payload[32:36] = bytes.fromhex("3254cdab")
    payload[0xb0:0xd0] = hashlib.sha256(elf).digest()
    payload.extend(revision.encode() + b"\0route_may_clear\0ready_at_admission\0write_attempts\0")
    legacy = payload + hashlib.sha256(payload).digest()
    payload.extend(b"trace-ready\0trace-page\0trace-release\0max_separation_us\0")
    return legacy, payload, payload + hashlib.sha256(payload).digest()


def fixture_check(image):
    """Create a trace-capable S3 application and return its checker command."""
    revision = "a" * 40
    elf = b"\x7fELFcli"
    image.write_bytes(fixture_application(elf, revision)[2])
    image.with_suffix(".elf").write_bytes(elf)
    image.with_suffix(".map").write_bytes(b"map")
    return [sys.executable, "-B", ROOT / "tools/check_firmware_image.py", image,
            "--target", "esp32s3", "--revision", revision, "--cli"]


def fixture_v2(image, tag=V2_TAG, *, profile="retained", backend="IDF", elf_tag=None, omit=None,
               scratch=False, segment=b"", omit_elf=None):
    """Keep the shared route table even for a missing or narrower board declaration."""
    check = fixture_check(image)
    elf = b"\x7fELFcli" + (tag if elf_tag is None else elf_tag) + segment
    if omit_elf:
        elf = elf.replace(omit_elf + b"\0", b"")
    payload = fixture_application(elf, "a" * 40)[1]
    payload.extend(b"unique-id\0adopt\0power-on-image\0compare-defaults\0cycle\0oneshot\0"
                   b"trigger-only\0reset\0reset-unverified\0read-retained\0")
    if scratch:
        payload.extend(b"scratch-write\0scratch_write\0SHADOW RAW acknowledge-traceability-loss\0")
    payload.extend(segment)
    if omit:
        payload = payload.replace(omit + b"\0", b"")
    payload.extend(tag)
    image.with_suffix(".elf").write_bytes(elf)
    image.write_bytes(payload + hashlib.sha256(payload).digest())
    return [*check, "--backend", backend, "--profile", profile]


def fixture_table(entries, readonly=()):
    rows = b"".join(struct.pack("<HBBII16sI", 0x50aa, kind, sub, start, size, name, 2 if name in readonly else 0)
                    for kind, sub, start, size, name in entries)
    trailer = b"\xeb\xeb" + b"\xff" * 14 + hashlib.md5(rows).digest()
    return (rows + trailer).ljust(0xc00, b"\xff")


def fixture_ota():
    # First-slot OTA selection and CRC emitted by the pinned Arduino package.
    ota = bytearray(b"\xff" * 8192)
    ota[:4], ota[28:32], ota[4096:4100] = (1).to_bytes(4, "little"), bytes.fromhex("9a984347"), bytes(4)
    return ota


def fixture_idf_args():
    files = {"0x0": "bootloader/bootloader.bin", "0x8000": "partition_table/partition-table.bin",
             "0x10000": "tmp11x_observation.bin"}
    args = {"flash_files": files,
            "flash_settings": {"flash_mode": "dio", "flash_size": "4MB", "flash_freq": "80m"},
            "write_flash_args": ["--flash_mode", "dio", "--flash_size", "4MB", "--flash_freq", "80m"],
            "extra_esptool_args": {"after": "hard_reset", "before": "default_reset", "stub": True, "chip": "esp32s3"}}
    for key, (offset, path) in zip(("bootloader", "partition-table", "app"), files.items()):
        args[key] = {"offset": offset, "file": path, "encrypted": "false"}
    return args


def program_table(arduino):
    entries = ([(1, 2, 0x9000, 0x5000, b"nvs"), (1, 0, 0xe000, 0x2000, b"otadata"),
                (0, 16, 0x10000, 0x140000, b"app0")] if arduino else
               [(1, 2, 0x9000, 0x6000, b"nvs"), (1, 1, 0xf000, 0x1000, b"phy_init"),
                (0, 0, 0x10000, 0x100000, b"factory")])
    entries.extend([(64, 0, 0x290000, 0x100000, b"tmp11x_log"), (64, 1, 0x390000, 4096, b"tmp11x_unit"),
                    (64, 2, 0x391000, 4096, b"tmp11x_first")])
    if arduino:
        entries.append((1, 3, 0x3f0000, 0x10000, b"coredump"))
    return fixture_table(entries, (b"tmp11x_unit",))


PROGRAM_ROUTES = [*V2_ROUTES[:-1], "nonvolatile", "traceability-loss"]


def fixture_program(image, backend, classes=PROGRAM_ROUTES, extra=b"", profile="program", **kw):
    out = image.parent
    arduino = backend == "Arduino"
    table = program_table(arduino)
    partitions = out / ("partitions.bin" if arduino else "partition_table/partition-table.bin")
    grammar = (b"start program MS MASK MODE CYCLE AVG COUNT COUNT ALERT POL PIN OFFSET "
               b"DATA DATA DATA DATA confirm-nonvolatile LOSS\0program-step TOKEN confirm-nonvolatile\0"
               b"acknowledge-traceability-loss\0program-idle\0TOKEN same-target exclusive sole-alias\0"
               b"program-reload\0TOKEN ID witnessed-power-cycle same-target stable-power exclusive no-writes\0"
               b"B2 %llu %s %s 75 100000\0tmp11x_unit\0tmp11x_log\0tmp11x_first\0"
               b"physical_unit\0program_blocked\0log_state\0log_generation\0")
    if profile == "program-reset":
        grammar = grammar.replace(b"witnessed-power-cycle", b"witnessed-general-call")
        grammar += (b"program-reset\0TOKEN ID PARTICIPANTS same-target exclusive sole-alias confirm-general-call-reset\0"
                    b"program_reset\0general_calls\0alert_responses\0participants\0" b"75\0reset_req\0aggregate_ack\0"
                    b"idle_req\0attempted\0transfer_status\0transfer_detail\0")
    tag = f"TMP11X-CLI:2:{backend}:esp32s3:{profile}:8:100000:" + ",".join(sorted(classes))
    redirect = b"__wrap_esp_vfs_register_fs\0/dev/secondary\0" if arduino else b""
    cmd = fixture_v2(image, tag.encode() + b"\0", profile=profile, backend=backend,
                     segment=grammar + extra + redirect, **kw)
    app = image.read_bytes()
    header = app[:24] + b"fixture bootloader"
    loader = header + hashlib.sha256(header).digest()
    (out / ("bootloader.bin" if arduino else "bootloader/bootloader.bin")).write_bytes(loader)
    partitions.write_bytes(table)
    if arduino:
        ota = fixture_ota()
        (out / "boot_app0.bin").write_bytes(ota)
        merged = loader.ljust(0x8000, b"\xff") + table.ljust(0x6000, b"\xff") + ota + app
        (out / "firmware.factory.bin").write_bytes(merged)
    return [*cmd, "--protocol", "2", *route_options(classes)]


class FirmwareImageTests(unittest.TestCase):
    def test_historical_inventory(self):
        rows = {r["elf_sha256"]: r for r in load_inventory(INVENTORY)}
        for row in rows.values():
            with self.subTest(elf=row["elf_sha256"]):
                verify_build_profile(row, row["backend"], row["profile"], row["protocol"])
        historical = [row for row in rows.values() if row["protocol"] == 1]
        self.assertEqual(len(historical), 52)
        self.assertEqual(sum("trace" in row["route_classes"] for row in historical), 4)
        bench = rows["945c1d895de3c2689cd91bc0aa60cf3fefe555b792d859665d235a579922fb74"]
        self.assertEqual((bench["source"], bench["address_mask"], bench["bus_hz"], bench["backend"]),
                         ("0e3db4c7796a0e5312c30718352111b4325f0252", 8, 100000, "IDF"))
        hosted = rows["e39b9b9d0a6abf85d7c17ee683ff1b8941cd6ead9f55ae6f89ab0c8de9ed7162"]
        self.assertEqual((hosted["source"], hosted["address_mask"], hosted["bus_hz"], hosted["target"]),
                         ("208715c34b7e8e320be593c616f58643beb6ba11", 1, 39063, "esp32s2"))
        # Stage 43 linked these non-CLI profiles at the same hosted revision.
        self.assertNotIn("2678f0b8df91e8340822592e52a266807cf7f8b211e69dddaef84118b54ae78b", rows)
        self.assertNotIn("6b540059368555495f102c77b29c7c7fe215f8422ce029a8f74955653172c472", rows)

    def test_reviewed_v2_inventory(self):
        inventory = load_inventory(INVENTORY)
        # The earlier v2 builds could continue applying settings after a revision change.
        self.assertNotIn("d0cf6e7843fd06c7e351ece95bdab032089ac12c", {r["source"] for r in inventory})
        # Stage 75 lacks the S3 backlog check and the one-shot reload refusals.
        self.assertNotIn("675d8cb960abc2445f2ff257eaae22eb6badf583", {r["source"] for r in inventory})
        rows = [r for r in inventory
                if r["source"] == "b62529f080cd0f4656db17c29209ba3ba8eea0d5"]
        # These are the reviewed jobs at this revision, independent of future CI changes.
        s3 = {"address", "bench", "retained", "dedicated", "program", "program-reset", "broadcast", "ara"}
        jobs = {("Arduino", "esp32s2"): {"default", "boundary", "bench"},
                ("Arduino", "esp32s3"): {"default", "boundary"} | s3,
                ("IDF", "esp32s2"): {"basic", "address"},
                ("IDF", "esp32s3"): {"basic", "two-address"} | s3}
        self.assertCountEqual([(r["backend"], r["target"], r["profile"]) for r in rows],
                              [(*board, profile) for board, profiles in jobs.items() for profile in profiles])
        for key in ("elf_sha256", "bin_sha256"):
            self.assertEqual(len({r[key] for r in rows}), 25)
        for row in rows:
            verify_build_profile(row, row["backend"], row["profile"], 2)
            self.assertTrue({"observe", "volatile-cycle", "trace", "addressed-reset", "trigger-only"}
                            <= set(row["route_classes"]))

    def test_historical_settings_are_specific_to_the_linked_image(self):
        for row in load_inventory(INVENTORY):
            if row["backend"] != "Arduino":
                continue
            if row["target"] == "esp32s2" and row["profile"] == "boundary":
                changed = {**row, "address_mask": 8 if row["address_mask"] == 1 else 1}
            elif row["profile"] == "address":
                changed = {**row, "bus_hz": 400000 if row["bus_hz"] == 100000 else 100000}
            else:
                continue
            with self.subTest(elf=row["elf_sha256"]), self.assertRaisesRegex(ValueError, "build definitions"):
                verify_build_profile(changed, "Arduino", row["profile"], row["protocol"])

    def test_receipt_import_and_image_selection(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            out = Path(directory)
            image = out / "firmware.bin"
            receipt = out / "image-receipt.json"
            inventory = out / "accepted-images.json"
            revision = "a" * 40
            elf = b"\x7fELFcli"
            legacy, payload, binary = fixture_application(elf, revision)
            image.write_bytes(binary)
            image.with_suffix(".elf").write_bytes(elf)
            image.with_suffix(".map").write_text("cli link")
            check = [sys.executable, "-B", ROOT / "tools/check_firmware_image.py", image,
                     "--target", "esp32s3", "--revision", revision, "--cli", "--profile", "address", "--backend", "IDF"]
            create = [*check, "--address-mask", "8", "--bus-hz", "100000", "--record"]
            subprocess.run([*create, receipt, *TRACE_ROUTES], check=True, capture_output=True)
            import_cmd = [*check, "--record", inventory, "--from-receipt", receipt]
            for _ in range(2):
                subprocess.run(import_cmd, check=True, capture_output=True)
            row, = load_inventory(inventory)
            self.assertEqual(row["route_classes"], ["observe", "volatile-cycle", "trace"])
            args = SimpleNamespace(firmware=revision, target="esp32s3", build=row["elf_sha256"], route="direct",
                                   address=0x4b, bus_hz=100000, trial_cycle=None, image=image)
            self.assertEqual(accepted_image(args, inventory), {**row, "path": str(image.resolve()),
                             "inventory_sha256": hashlib.sha256(inventory.read_bytes()).hexdigest()})
            for key, wrong in (("firmware", "f" * 40), ("build", "e" * 64), ("target", "esp32s2"),
                               ("address", 0x48), ("route", "mux"), ("bus_hz", 39063)):
                with self.subTest(key=key), self.assertRaises(ValueError):
                    accepted_image(SimpleNamespace(**{**vars(args), key: wrong}), inventory)
            # A historical receipt can still be imported against its exact binary.
            legacy_row = {**row, "route_classes": ["observe", "volatile-cycle"],
                          "bin_sha256": hashlib.sha256(legacy).hexdigest()}
            image.write_bytes(legacy)
            legacy_receipt = out / "legacy-receipt.json"
            subprocess.run([*create, legacy_receipt, "--route-class", "observe",
                            "--route-class", "volatile-cycle"], check=True, capture_output=True)
            self.assertEqual(load_inventory(legacy_receipt), [legacy_row])
            historical = out / "historical.json"
            subprocess.run([*check, "--record", historical, "--from-receipt", legacy_receipt],
                           check=True, capture_output=True)
            self.assertEqual(load_inventory(historical), [legacy_row])
            receipt.write_text(json.dumps([{**legacy_row, "route_classes": row["route_classes"]}]))
            refused = subprocess.run([*check, "--record", historical, "--from-receipt", receipt], capture_output=True)
            self.assertIn(b"trace class disagrees", refused.stderr)
            self.assertEqual(load_inventory(historical), [legacy_row])
            image.write_bytes(binary)
            original = inventory.read_bytes()
            # A second receipt cannot assign another route class to the same image.
            limited = {**row, "route_classes": ["observe", "trace"]}
            receipt.write_text(json.dumps([limited]))
            self.assertNotEqual(subprocess.run(import_cmd, capture_output=True).returncode, 0)
            self.assertEqual(inventory.read_bytes(), original)
            with self.assertRaisesRegex(ValueError, "volatile-cycle"):
                accepted_image(SimpleNamespace(**{**vars(args), "trial_cycle": 2}), receipt)
            with self.assertRaisesRegex(ValueError, "volatile-cycle"):
                accepted_image(SimpleNamespace(**{**vars(args), "trace_sweep": "guarded"}), receipt)
            receipt.write_text(json.dumps([{**row, "bin_sha256": "0" * 64}]))
            self.assertNotEqual(subprocess.run(import_cmd, capture_output=True).returncode, 0)
            image.write_bytes(b"other image")
            with self.assertRaisesRegex(ValueError, "BIN SHA-256"):
                accepted_image(args, inventory)
            # Even a record with this changed BIN digest must identify its embedded ELF.
            payload[0xb0] ^= 1
            mixed = payload + hashlib.sha256(payload).digest()
            image.write_bytes(mixed)
            receipt.write_text(json.dumps([{**row, "bin_sha256": hashlib.sha256(mixed).hexdigest()}]))
            with self.assertRaisesRegex(ValueError, "linked ELF"):
                accepted_image(args, receipt)

    def test_receipt_requires_explicit_route_classes(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            image = Path(directory) / "firmware.bin"
            receipt = image.with_name("image-receipt.json")
            check = fixture_check(image)
            create = [*check, "--record", receipt, "--backend", "Arduino", "--profile", "bench",
                      "--address-mask", "8", "--bus-hz", "400000"]
            for classes, reason in (([], b"--route-class"), (["observe"], b"trace class disagrees"),
                                    (["trace"], b"invalid image route classes"),
                                    (["observe", "trace", "trace"], b"invalid image route classes"),
                                    (["observe", "trace", "unknown"], b"invalid choice")):
                with self.subTest(classes=classes):
                    options = route_options(classes)
                    result = subprocess.run([*create, *options], capture_output=True)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(reason, result.stderr)
                    self.assertFalse(receipt.exists())
            subprocess.run([*create, *TRACE_ROUTES], check=True, capture_output=True)
            inventory = image.with_name("inventory.json")
            refused = subprocess.run([*check, "--backend", "Arduino", "--profile", "bench",
                                      "--record", inventory, "--from-receipt", receipt,
                                      "--route-class", "observe"], capture_output=True)
            self.assertNotEqual(refused.returncode, 0)
            self.assertIn(b"--from-receipt supplies", refused.stderr)
            self.assertFalse(inventory.exists())

    def test_first_import_checks_independent_link_job(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            image = Path(directory) / "tmp11x_observation.bin"
            receipt = image.with_name("image-receipt.json")
            inventory = image.with_name("inventory.json")
            check = fixture_check(image)
            job = ["--backend", "IDF", "--profile", "address"]
            for profile, mask, hz in (("address", "1", "100000"), ("address", "8", "400000"),
                                      ("boundary", "3", "1000"), ("unknown", "8", "100000")):
                with self.subTest(profile=profile, mask=mask, hz=hz):
                    result = subprocess.run([*check, "--backend", "IDF", "--profile", profile, "--record", receipt,
                                             "--address-mask", mask, "--bus-hz", hz, *TRACE_ROUTES], capture_output=True)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(b"build definitions", result.stderr)
                    self.assertFalse(receipt.exists())
            subprocess.run([*check, *job, "--record", receipt, "--address-mask", "8", "--bus-hz", "100000",
                            *TRACE_ROUTES], check=True, capture_output=True)
            original, = load_inventory(receipt)
            load = [*check, "--from-receipt", receipt, "--record", inventory]
            for incomplete in ([], job[:2], job[2:]):
                with self.subTest(options=incomplete):
                    result = subprocess.run([*load, *incomplete], capture_output=True)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(b"--backend and --profile", result.stderr)
                    self.assertFalse(inventory.exists())
            for change in ({"backend": "Arduino"}, {"profile": "bench", "bus_hz": 400000},
                           {"profile": "unknown"}, {"address_mask": 1}, {"bus_hz": 400000},
                           {"route_classes": ["observe", "trace"]}):
                with self.subTest(change=change):
                    receipt.write_text(json.dumps([{**original, **change}]))
                    result = subprocess.run([*load, *job], capture_output=True)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(b"build definitions", result.stderr)
                    self.assertFalse(inventory.exists())

    def test_scratch_excluded_from_legacy_and_ordinary_links(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            image = Path(directory) / "firmware.bin"
            receipt = image.with_name("receipt.json")
            create = ["--record", receipt, "--address-mask", "8", "--bus-hz", "100000"]
            for protocol, in_elf in ((1, False), (1, True), (2, True)):
                with self.subTest(protocol=protocol, in_elf=in_elf):
                    if protocol == 1:
                        check = [*fixture_check(image), "--backend", "Arduino", "--profile", "address", *TRACE_ROUTES]
                        elf = b"\x7fELFcli" + (b"scratch_write\0" if in_elf else b"")
                        payload = fixture_application(elf, "a" * 40)[1]
                        if not in_elf:
                            payload.extend(b"SHADOW RAW acknowledge-traceability-loss\0")
                        image.with_suffix(".elf").write_bytes(elf)
                        image.write_bytes(payload + hashlib.sha256(payload).digest())
                    else:
                        check = [*fixture_v2(image, elf_tag=V2_TAG + b"scratch-write\0"),
                                 "--protocol", "2", *route_options(V2_ROUTES)]
                    result = subprocess.run([*check, *create], capture_output=True)
                    self.assertIn(b"scratch", result.stderr)
                    self.assertFalse(receipt.exists())

    def test_v2_creation_checks_linked_capabilities(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            image = Path(directory) / "firmware.bin"
            receipt = image.with_name("receipt.json")
            create = ["--record", receipt, "--address-mask", "8", "--bus-hz", "100000"]
            options = ["--protocol", "2", *route_options(V2_ROUTES)]
            for tag, elf, omit in ((b"", None, None), (V2_TAG, b"", None), (b"", V2_TAG, None),
                                   (V2_TAG, V2_TAG + V2_TAG.replace(b"IDF", b"Arduino"), None),
                                   (V2_TAG * 2, None, None), (V2_TAG[:-1], None, None),
                                   (V2_TAG.replace(b"IDF", b"Arduino"), None, None),
                                   (V2_TAG.replace(b"retained:", b"address:"), None, None),
                                   (V2_TAG.replace(b"esp32s3", b"esp32s2"), None, None),
                                   (V2_TAG.replace(b":8:", b":1:"), None, None),
                                   (V2_TAG.replace(b"100000", b"400000"), None, None),
                                   (V2_TAG.replace(b"retained-temp,", b""), None, None),
                                   (V2_TAG, None, b"trigger-only"), (V2_TAG, None, b"reset-unverified"),
                                   (V2_TAG, None, b"max_separation_us"), (V2_TAG, None, b"read-retained"),
                                   (V2_TAG, None, b"unique-id"), (V2_TAG, None, b"cycle")):
                with self.subTest(tag=tag, elf=elf, omit=omit):
                    check = fixture_v2(image, tag, elf_tag=elf, omit=omit)
                    result = subprocess.run([*check, *create, *options], capture_output=True)
                    self.assertEqual(result.returncode, 1, result.stderr)
                    self.assertFalse(receipt.exists())
            check = fixture_v2(image)
            for flags in (TRACE_ROUTES, ["--protocol", "1", *TRACE_ROUTES], ["--protocol", "2", *TRACE_ROUTES],
                          [*options, "--route-class", "observe"]):
                result = subprocess.run([*check, *create, *flags], capture_output=True)
                self.assertNotEqual(result.returncode, 0)
                self.assertFalse(receipt.exists())
            # A matching tag cannot change the independent profile table.
            check = fixture_v2(image, V2_TAG.replace(b"100000", b"400000"))
            result = subprocess.run([*check, *create[:-1], "400000", *options], capture_output=True)
            self.assertIn(b"build definitions", result.stderr)
            self.assertFalse(receipt.exists())

    def test_retained_permission_requires_the_named_job(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            image = Path(directory) / "firmware.bin"
            receipt = image.with_name("receipt.json")
            create = ["--record", receipt, "--address-mask", "8", "--bus-hz", "100000"]
            # Even consistent ELF, BIN and job arguments cannot change the
            # independently defined permission of either 100 kHz profile.
            for profile, tag, classes in (
                    ("address", V2_TAG.replace(b"retained:", b"address:"), V2_ROUTES),
                    ("retained", V2_TAG.replace(b"retained-temp,", b""), V2_ROUTES[:-1])):
                check = fixture_v2(image, tag, profile=profile)
                result = subprocess.run([*check, *create, "--protocol", "2", *route_options(classes)],
                                        capture_output=True)
                self.assertIn(b"retained-temp permission", result.stderr)
                self.assertFalse(receipt.exists())
            check = fixture_check(image)
            result = subprocess.run([*check, *create, "--backend", "IDF", "--profile", "retained",
                                     *TRACE_ROUTES], capture_output=True)
            self.assertIn(b"retained-temp permission", result.stderr)
            self.assertFalse(receipt.exists())

    def test_other_profiles_exclude_program_and_fixture_controls(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            image = Path(directory) / "firmware.bin"
            receipt = image.with_name("receipt.json")
            for profile, classes in (("address", V2_ROUTES[:-1]), ("retained", V2_ROUTES),
                                     ("dedicated", [*V2_ROUTES[:-1], "scratch-write", "traceability-loss"])):
                tag = f"TMP11X-CLI:2:IDF:esp32s3:{profile}:8:100000:" + ",".join(sorted(classes))
                for marker in (b"program-step TOKEN", b"confirm-nonvolatile", b"program-idle", b"program-reset",
                               b"fixture-power-cycle", b"program-reload", b"fixture-restart", b"72,72,73",
                               b"confirm-general-call-reset", b"confirm-alert-response"):
                    cmd = fixture_v2(image, tag.encode() + b"\0", profile=profile, scratch=profile == "dedicated")
                    payload = image.read_bytes()[:-32] + marker + b"\0"
                    image.write_bytes(payload + hashlib.sha256(payload).digest())
                    result = subprocess.run([*cmd, "--protocol", "2", *route_options(classes), "--record", receipt,
                                             "--address-mask", "8", "--bus-hz", "100000"], capture_output=True)
                    reason = (b"unselected segment grammar" if marker in
                              (b"confirm-general-call-reset", b"confirm-alert-response") else b"host-only CLI grammar")
                    self.assertIn(reason, result.stderr)
                    self.assertFalse(receipt.exists())

    def test_direct_segment_receipts_require_one_specific_action(self):
        for profile, action, other in (("broadcast", "general-call-reset", "alert-response"),
                                       ("ara", "alert-response", "general-call-reset")):
            with self.subTest(profile=profile), tempfile.TemporaryDirectory(dir=ROOT / "build") as directory:
                image = Path(directory) / "firmware.bin"
                receipt = image.with_name("receipt.json")
                inventory = image.with_name("inventory.json")
                classes = [*V2_ROUTES[:-1], action]
                args = ["--record", receipt, "--address-mask", "8", "--bus-hz", "100000"]
                prefix = "PARTICIPANTS CAPACITY " if profile == "ara" else "PARTICIPANTS "
                grammar = (prefix + "exclusive confirm-" + action).encode() + b"\0"
                segment = grammar + b"75\0general_calls\0alert_responses\0general_call_reset\0alert_response\0"

                def create(routes=classes, **kwargs):
                    tag = f"TMP11X-CLI:2:IDF:esp32s3:{profile}:8:100000:" + ",".join(sorted(routes))
                    check = fixture_v2(image, tag.encode() + b"\0", profile=profile,
                                       segment=kwargs.pop("segment", segment), **kwargs)
                    return [*check, "--protocol", "2", *route_options(routes)]

                for change in (dict(omit=grammar[:-1]), dict(omit=b"general_calls"), dict(omit=b"alert_response"),
                               dict(omit=b"75"), dict(scratch=True), dict(segment=segment + b"72,72,73"),
                               dict(segment=segment + b"confirm-nonvolatile"),
                               dict(segment=segment + b"confirm-" + other.encode()),
                               dict(elf_tag=b"confirm-" + other.encode()), dict(routes=classes[:-1]),
                               dict(routes=classes[:-1] + [other]), dict(routes=classes + [other])):
                    with self.subTest(change=change):
                        result = subprocess.run([*create(**change), *args], capture_output=True)
                        self.assertEqual(result.returncode, 1, result.stderr)
                        self.assertFalse(receipt.exists())
                cmd = create()
                subprocess.run([*cmd, *args], capture_output=True, check=True)
                load = [*cmd, "--from-receipt", receipt, "--record", inventory]
                for wrong in ("dedicated", "address", "retained", "ara" if profile == "broadcast" else "broadcast"):
                    refused = subprocess.run([wrong if x == profile else x for x in load], capture_output=True)
                    self.assertEqual(refused.returncode, 1, refused.stderr)
                    self.assertFalse(inventory.exists())
                subprocess.run(load, capture_output=True, check=True)
                row, = load_inventory(inventory)
                self.assertEqual(row["route_classes"], classes)
                with self.assertRaisesRegex(ValueError, "segment permission"):
                    verify_build_profile(dict(row, protocol=1, route_classes=V2_ROUTES[:3]), "IDF", profile, 1)
                # Linked capability alone cannot open a serial segment campaign.
                serial = SimpleNamespace(firmware=row["source"], target=row["target"], build=row["elf_sha256"],
                                         image=image, address=75, bus_hz=100000, route="direct", segment_action=action)
                with self.assertRaisesRegex(ValueError, "no admitted"):
                    accepted_image(serial, inventory)
                del serial.segment_action
                serial.trial_cycle = None
                with self.assertRaisesRegex(ValueError, "segment profile"):
                    accepted_image(serial, inventory)

    def test_scratch_isolated_to_dedicated_job(self):
        routes = [*V2_ROUTES[:-1], "scratch-write", "traceability-loss"]
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            image = Path(directory) / "firmware.bin"
            receipt = image.with_name("receipt.json")
            inventory = image.with_name("inventory.json")

            def create(profile, classes, scratch, omit=None):
                tag = f"TMP11X-CLI:2:IDF:esp32s3:{profile}:8:100000:" + ",".join(sorted(classes))
                check = fixture_v2(image, tag.encode() + b"\0", profile=profile, scratch=scratch, omit=omit)
                return [*check, "--protocol", "2", *route_options(classes)]

            settings = ["--record", receipt, "--address-mask", "8", "--bus-hz", "100000"]
            for profile, classes, scratch, omit in (
                    ("address", V2_ROUTES[:-1], True, None),
                    ("retained", V2_ROUTES, True, None), ("address", routes, True, None),
                    ("dedicated", routes[:-1], True, None), ("dedicated", routes[:-2] + routes[-1:], True, None),
                    ("dedicated", routes, False, None), ("dedicated", routes, True, b"scratch-write"),
                    ("dedicated", routes, True, b"SHADOW RAW acknowledge-traceability-loss")):
                cmd = create(profile, classes, scratch, omit)
                result = subprocess.run([*cmd, *settings], capture_output=True)
                self.assertIn(b"scratch", result.stderr)
                self.assertFalse(receipt.exists())
            command = create("dedicated", routes, True)
            subprocess.run([*command, *settings], capture_output=True, check=True)
            load = [*command, "--from-receipt", receipt, "--record", inventory]
            for selector in ("address", "retained"):
                altered = [selector if token == "dedicated" else token for token in load]
                self.assertNotEqual(subprocess.run(altered, capture_output=True).returncode, 0)
                self.assertFalse(inventory.exists())
            subprocess.run(load, capture_output=True, check=True)
            self.assertEqual(load_inventory(inventory), load_inventory(receipt))

    def test_v2_first_import_and_runner_recheck(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            image = Path(directory) / "firmware.bin"
            receipt = image.with_name("receipt.json")
            inventory = image.with_name("inventory.json")
            check = fixture_v2(image)
            options = ["--protocol", "2", *route_options(V2_ROUTES)]
            subprocess.run([*check, "--record", receipt, "--address-mask", "8", "--bus-hz", "100000",
                            *options], check=True, capture_output=True)
            row, = load_inventory(receipt)
            self.assertEqual(row["protocol"], 2)
            self.assertEqual(row["route_classes"], V2_ROUTES)
            args = SimpleNamespace(firmware=row["source"], target=row["target"], build=row["elf_sha256"],
                                   image=image, address=0x4b, bus_hz=100000, route="direct", trial_cycle=None)
            load = [*check, "--from-receipt", receipt, "--record", inventory]
            for flags in ([], ["--protocol", "2"], options[:-2], [*options, "--route-class", "trace"],
                          [*options, "--address-mask", "8"], [*options, "--bus-hz", "100000"]):
                with self.subTest(flags=flags):
                    self.assertNotEqual(subprocess.run([*load, *flags], capture_output=True).returncode, 0)
                    self.assertFalse(inventory.exists())
            for change in ({"protocol": 1, "route_classes": V2_ROUTES[:3]}, {"backend": "Arduino"},
                           {"profile": "bench", "bus_hz": 400000}, {"address_mask": 1}, {"bus_hz": 400000},
                           *({"route_classes": [r for r in V2_ROUTES if r != name]} for name in V2_ROUTES)):
                with self.subTest(change=change):
                    receipt.write_text(json.dumps([{**row, **change}]))
                    result = subprocess.run([*load, *options], capture_output=True)
                    self.assertEqual(result.returncode, 1, result.stderr)
                    self.assertFalse(inventory.exists())
                    with self.assertRaises(ValueError):
                        accepted_image(args, receipt)
            # Even matching the importer's classes to a narrowed receipt must fail against the link.
            narrowed = [name for name in V2_ROUTES if name != "trigger-only"]
            receipt.write_text(json.dumps([{**row, "route_classes": narrowed}]))
            result = subprocess.run([*load, "--protocol", "2", *route_options(narrowed)], capture_output=True)
            self.assertIn(b"linked CLI profile", result.stderr)
            self.assertFalse(inventory.exists())
            receipt.write_text(json.dumps([row]))
            wrong_profile = load.copy()
            wrong_profile[load.index("--profile") + 1] = "address"
            self.assertIn(b"build definitions", subprocess.run([*wrong_profile, *options], capture_output=True).stderr)
            self.assertFalse(inventory.exists())
            for _ in range(2):
                subprocess.run([*load, "--protocol", "2", *route_options(reversed(V2_ROUTES))],
                               check=True, capture_output=True)
            self.assertEqual(load_inventory(inventory), [row])
            self.assertEqual(accepted_image(args, inventory)["route_classes"], V2_ROUTES)

    def test_ordinary_board_receipt(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            image = Path(directory) / "firmware.bin"
            receipt = image.with_name("receipt.json")
            inventory = image.with_name("inventory.json")
            tag = V2_TAG.replace(b"retained:", b"address:").replace(b"retained-temp,", b"")
            check = fixture_v2(image, tag, profile="address")
            job = ["--protocol", "2", *TRACE_ROUTES, "--route-class", "trigger-only",
                   "--route-class", "addressed-reset"]
            subprocess.run([*check, *job, "--record", receipt, "--address-mask", "8", "--bus-hz", "100000"],
                           check=True, capture_output=True)
            load = [*job, "--record", inventory, "--from-receipt", receipt]
            for backend, profile in (("Arduino", "address"), ("IDF", "bench"), ("IDF", "retained")):
                # The S3 Arduino address job has the same mask and rate as IDF.
                other = [*check[:-4], "--backend", backend, "--profile", profile]
                refused = subprocess.run([*other, *load], capture_output=True)
                self.assertIn(b"build definitions", refused.stderr)
                self.assertFalse(inventory.exists())
            subprocess.run([*check, *load], check=True, capture_output=True)
            row, = load_inventory(inventory)
            args = SimpleNamespace(firmware=row["source"], target=row["target"], build=row["elf_sha256"],
                                   image=image, address=0x4b, bus_hz=100000, route="direct", trial_cycle=None)
            for selection in (dict(campaign=["reset"]), dict(reset_unverified=True),
                              dict(trigger_only="quiescent"), dict(trace_sweep="guarded")):
                accepted_image(SimpleNamespace(**vars(args), **selection), inventory)
            with self.assertRaisesRegex(ValueError, "retained-temp"):
                accepted_image(SimpleNamespace(**vars(args), retained_temp=True), inventory)

    def test_v2_narrow_profile_alongside_v1(self):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            image = Path(directory) / "firmware.bin"
            receipt = image.with_name("receipt.json")
            inventory = image.with_name("inventory.json")
            inventory.write_bytes(INVENTORY.read_bytes())
            tag = b"TMP11X-CLI:2:IDF:esp32s3:address:8:100000:observe\0"
            check = [*fixture_v2(image, tag, profile="address"), "--protocol", "2", "--route-class", "observe"]
            subprocess.run([*check, "--record", receipt, "--address-mask", "8", "--bus-hz", "100000"],
                           check=True, capture_output=True)
            load = [*check, "--record", inventory, "--from-receipt", receipt]
            subprocess.run(load, check=True, capture_output=True)
            row, = load_inventory(receipt)
            self.assertEqual(load_inventory(inventory), [*load_inventory(INVENTORY), row])
            # Even the matching import selector and a visible read-retained command cannot enable the adapter.
            receipt.write_text(json.dumps([{**row, "route_classes": ["observe", "retained-temp"]}]))
            prior = inventory.read_bytes()
            result = subprocess.run([*load, "--route-class", "retained-temp"], capture_output=True)
            self.assertIn(b"retained-temp permission", result.stderr)
            self.assertEqual(inventory.read_bytes(), prior)

    def test_program_storage_tables(self):
        from check_fixture_flash import PROGRAM_TABLE_DIGEST

        kinds = {"app": 0, "data": 1, "0x40": 64}
        subtypes = {"factory": 0, "ota_0": 16, "ota": 0, "phy": 1, "nvs": 2, "coredump": 3,
                    "0x00": 0, "0x01": 1, "0x02": 2}
        for backend in ("Arduino", "IDF"):
            path = ROOT / "examples/esp32" / f"program-{backend.lower()}.csv"
            entries = []
            end = 0x9000
            for line in path.read_text(encoding="ascii").splitlines():
                if not line.strip() or line.lstrip().startswith("#"):
                    continue
                label, kind, subtype, offset, length, flags = map(str.strip, line.split(","))
                self.assertEqual(flags, "readonly" if label == "tmp11x_unit" else "")
                start, size = int(offset, 0), int(length, 0)
                self.assertGreaterEqual(start, end)
                end = start + size
                self.assertLessEqual(end, 4 << 20)
                entries.append((kinds[kind], subtypes[subtype], start, size, label.encode("ascii")))
            self.assertIn((64, 0, 0x290000, 0x100000, b"tmp11x_log"), entries)
            self.assertIn((64, 1, 0x390000, 4096, b"tmp11x_unit"), entries)
            self.assertIn((64, 2, 0x391000, 4096, b"tmp11x_first"), entries)
            self.assertEqual(sum(kind == 0 for kind, *_ in entries), 1)  # No fallback app.
            table = fixture_table(entries, (b"tmp11x_unit",))
            self.assertEqual(table, program_table(backend == "Arduino"))
            self.assertEqual(hashlib.sha256(table).hexdigest(), PROGRAM_TABLE_DIGEST[backend])

    def test_program_receipts_need_owner_grammar_and_flash_set(self):
        self.check_program_receipts("program", PROGRAM_ROUTES)

    def test_program_reset_receipts_need_owner_grammar_and_flash_set(self):
        self.check_program_receipts("program-reset", [*PROGRAM_ROUTES, "general-call-reset"])

    def check_program_receipts(self, profile, routes):
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        for backend in ("IDF", "Arduino"):
            with self.subTest(backend=backend), tempfile.TemporaryDirectory(dir=build) as directory:
                out = Path(directory)
                arduino = backend == "Arduino"
                image = out / ("firmware.bin" if arduino else "tmp11x_observation.bin")
                receipt = out / "image-receipt.json"
                inventory = out / "inventory.json"
                record = ["--record", receipt, "--address-mask", "8", "--bus-hz", "100000"]
                table = program_table(arduino)
                if not arduino:
                    (out / "bootloader").mkdir()
                    (out / "partition_table").mkdir()
                    (out / "flasher_args.json").write_text(json.dumps(fixture_idf_args()))
                partitions = out / ("partitions.bin" if arduino else "partition_table/partition-table.bin")

                def create(**kw):
                    return fixture_program(image, backend, profile=profile, classes=kw.pop("classes", routes), **kw)

                invalid = (dict(classes=routes[:-1]), dict(classes=routes[:-2]), dict(classes=routes + ["scratch-write"]),
                           dict(omit=b"tmp11x_first"), dict(omit=b"program-step TOKEN confirm-nonvolatile"),
                           dict(omit=b"program-idle"), dict(omit=b"log_generation"), dict(scratch=True),
                           dict(extra=b"fixture-power-cycle"), dict(extra=b"fixture-restart"),
                           dict(extra=b"alert-response"), dict(extra=b"--reset-pair"))
                if profile == "program-reset":
                    for marker in (b"idle_req", b"attempted", b"transfer_status", b"transfer_detail"):
                        invalid += (dict(omit=marker), dict(omit_elf=marker))
                    invalid += (dict(extra=b"general-call-reset\0"), dict(omit=b"program-reset"),
                                dict(omit=b"program_reset"), dict(omit=b"75"),
                                dict(omit=b"general_calls"), dict(omit=b"alert_responses"), dict(omit=b"reset_req"),
                                dict(omit=b"aggregate_ack"), dict(omit=b"confirm-general-call-reset"),
                                dict(omit=b"TOKEN ID witnessed-general-call same-target stable-power exclusive no-writes"),
                                dict(extra=b"witnessed-power-cycle"), dict(extra=b"general_call_reset\0"),
                                dict(extra=b"PARTICIPANTS exclusive confirm-general-call-reset\0"))
                else:
                    invalid += (dict(extra=b"general-call-reset"), dict(extra=b"program-reset\0"),
                                dict(extra=b"program_reset\0"), dict(extra=b"witnessed-general-call"))
                for change in invalid:
                    with self.subTest(change=change):
                        failed = subprocess.run([*create(**change), *record], capture_output=True)
                        self.assertEqual(failed.returncode, 1, failed.stderr)
                        self.assertFalse(receipt.exists())
                if arduino:
                    failed = subprocess.run([*create(omit=b"/dev/secondary"), *record], capture_output=True)
                    self.assertIn(b"USB console redirect", failed.stderr)
                cmd = create()
                partitions.write_bytes(program_table(not arduino))
                failed = subprocess.run([*cmd, *record], capture_output=True)
                self.assertIn(b"partition table", failed.stderr)
                self.assertFalse(receipt.exists())
                partitions.write_bytes(table)
                bypass = subprocess.run([*cmd, "--record", inventory, *record[2:]], capture_output=True)
                self.assertIn(b"image-receipt.json", bypass.stderr)
                self.assertFalse(inventory.exists())
                subprocess.run([*cmd, *record], capture_output=True, check=True)
                self.assertIn(b"fresh", subprocess.run([*cmd, *record], capture_output=True).stderr)
                load = [*cmd, "--from-receipt", receipt, "--record", inventory]
                self.assertNotEqual(subprocess.run(load, capture_output=True).returncode, 0)
                self.assertFalse(inventory.exists())
                subprocess.run([sys.executable, "-B", ROOT / "tools/check_fixture_flash.py", out, backend,
                                profile, "a" * 40, "--record"], capture_output=True, check=True)
                manifest = out / "flash-set.json"
                saved = manifest.read_bytes()
                other = "program" if profile == "program-reset" else "program-reset"
                wrong = [other if arg == profile else arg for arg in load]
                self.assertEqual(subprocess.run(wrong, capture_output=True).returncode, 1)
                self.assertFalse(inventory.exists())
                manifest.write_bytes(b"{}")
                self.assertIn(b"manifest", subprocess.run(load, capture_output=True).stderr)
                self.assertFalse(inventory.exists())
                manifest.write_bytes(saved)
                subprocess.run(load, capture_output=True, check=True)
                row, = load_inventory(inventory)
                self.assertEqual(row["route_classes"], routes)
                for key, value in (("address_mask", 1), ("bus_hz", 400000), ("profile", "dedicated"),
                                   ("target", "esp32s2"), ("protocol", 1)):
                    with self.assertRaises(ValueError):
                        verify_build_profile({**row, key: value}, backend, profile, 2)
                serial = SimpleNamespace(build=row["elf_sha256"], firmware=row["source"], target=row["target"],
                                         image=image, address=75, bus_hz=100000, route="direct")
                with self.assertRaisesRegex(ValueError, "owner exchange"):
                    accepted_image(serial, inventory)
                serial.segment_action = "general-call-reset"
                serial.mode = "serial"
                with self.assertRaisesRegex(ValueError, "owner exchange"):
                    accepted_image(serial, inventory)

    def test_program_layout_only(self):
        from check_fixture_flash import _layout

        app = fixture_application(b"\x7fELFcli", "a" * 40)[2]
        header = app[:24] + b"fixture bootloader"
        loader = header + hashlib.sha256(header).digest()
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        for backend in ("Arduino", "IDF"):
            with self.subTest(backend=backend), tempfile.TemporaryDirectory(dir=build) as directory:
                out = Path(directory)
                arduino = backend == "Arduino"
                table = program_table(arduino)
                if arduino:
                    boot, partitions, image = "bootloader.bin", "partitions.bin", "firmware.bin"
                    ota = fixture_ota()
                    (out / "boot_app0.bin").write_bytes(ota)
                    merged = loader.ljust(0x8000, b"\xff") + table.ljust(0x6000, b"\xff") + ota + app
                    factory = out / "firmware.factory.bin"
                    factory.write_bytes(merged)
                else:
                    (out / "bootloader").mkdir()
                    (out / "partition_table").mkdir()
                    boot = "bootloader/bootloader.bin"
                    partitions, image = "partition_table/partition-table.bin", "tmp11x_observation.bin"
                    args = fixture_idf_args()
                    flasher = out / "flasher_args.json"
                    flasher.write_text(json.dumps(args))
                (out / boot).write_bytes(loader)
                (out / partitions).write_bytes(table)
                (out / image).write_bytes(app)
                check = [sys.executable, "-B", ROOT / "tools/check_fixture_flash.py", out, backend]
                probe = [*check, "--program-layout-only"]
                result = subprocess.run(probe, capture_output=True, check=True)
                self.assertIn(b"Firmware unqualified", result.stdout)
                for cmd in (check, [*probe, "--record"], [*probe, "address", "a" * 40],
                            [*check, "program", "a" * 40, "--record"]):
                    self.assertNotEqual(subprocess.run(cmd, capture_output=True).returncode, 0)
                self.assertFalse((out / "flash-set.json").exists())
                with self.assertRaisesRegex(ValueError, "partition table"):
                    _layout(out, backend, program=False)

                def reject(path, data, message):
                    original = path.read_bytes()
                    path.write_bytes(data)
                    with self.assertRaisesRegex(ValueError, message):
                        _layout(out, backend, program=True)
                    path.write_bytes(original)

                reject(out / partitions, program_table(not arduino), "partition table")
                reject(out / boot, bytes(0x8001), "overlapping")
                reject(out / image, bytes(1 + (0x140000 if arduino else 0x100000)), "reserved")
                reject(out / image, app[:-1], "application")
                if arduino:
                    reject(factory, merged[:0x8000] + bytes(len(table)) + merged[0x8c00:], "factory image")
                    reject(factory, merged.ljust(4 << 20, b"\xff"), "factory image")
                else:
                    for change in (dict(erase_all=True), dict(app=dict(args["app"], offset="0x390000")),
                                   dict(flash_files={**args["flash_files"], "0x290000": "other.bin"}),
                                   dict(extra_esptool_args=dict(args["extra_esptool_args"], erase_all=True)),
                                   dict(write_flash_args=[*args["write_flash_args"], "--erase-all"])):
                        reject(flasher, json.dumps({**args, **change}).encode(), "flasher arguments")
                    reject(flasher, b'{"flash_files":{},' + flasher.read_bytes()[1:], "duplicate")

    def test_archived_idf_flash_set(self):
        revision = "a" * 40
        elf = b"\x7fELFcli"
        _, _, app = fixture_application(elf, revision)
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            out = Path(directory)
            (out / "bootloader").mkdir()
            (out / "partition_table").mkdir()
            header = app[:24] + b"fixture bootloader"
            boot = out / "bootloader/bootloader.bin"
            boot.write_bytes(header + hashlib.sha256(header).digest())
            # IDF 5.5.5 partitions_singleapp.csv as serialized by gen_esp32part.py.
            table = out / "partition_table/partition-table.bin"
            table.write_bytes(fixture_table([(1, 2, 0x9000, 0x6000, b"nvs"), (1, 1, 0xf000, 0x1000, b"phy_init"),
                                             (0, 0, 0x10000, 0x100000, b"factory")]))
            app_name = "tmp11x_observation"
            (out / (app_name + ".bin")).write_bytes(app)
            (out / (app_name + ".elf")).write_bytes(elf)
            (out / (app_name + ".map")).write_bytes(b"map")
            (out / "flasher_args.json").write_text(json.dumps(fixture_idf_args()))
            subprocess.run([sys.executable, "-B", ROOT / "tools/check_firmware_image.py", out / (app_name + ".bin"),
                            "--target", "esp32s3", "--revision", revision, "--cli", "--record", out / "image-receipt.json",
                            "--profile", "address", "--backend", "IDF", "--address-mask", "8", "--bus-hz", "100000",
                            *TRACE_ROUTES],
                           check=True, capture_output=True)
            check = [sys.executable, "-B", ROOT / "tools/check_fixture_flash.py", out, "IDF", "address", revision]
            refused = subprocess.run([*check[:-2], "--program-layout-only"], capture_output=True)
            self.assertNotEqual(refused.returncode, 0)
            self.assertIn(b"partition table", refused.stderr)
            receipt = out / "image-receipt.json"
            original = receipt.read_bytes()
            receipt.write_bytes(original.replace(b'"protocol": 1', b'"protocol": 2'))
            refused = subprocess.run([*check, "--record"], capture_output=True)
            self.assertIn(b"linked CLI profile", refused.stderr)
            self.assertFalse((out / "flash-set.json").exists())
            receipt.write_bytes(original)
            subprocess.run([*check, "--record"], check=True, capture_output=True)
            subprocess.run(check, check=True, capture_output=True)
            self.assertNotEqual(subprocess.run([*check[:-2], "bench", revision], capture_output=True).returncode, 0)
            retained = [*check[:-2], "retained", revision]
            self.assertIn(b"does not qualify", subprocess.run(retained, capture_output=True).stderr)
            for path, replacement, message in ((boot, boot.read_bytes()[:-1], b"bootloader"),
                                               (table, bytes(0xc00), b"partition table"),
                                               (out / (app_name + ".map"), b"foreign map", b"differs from its manifest"),
                                               (out / "flasher_args.json", b"{}", b"flasher arguments")):
                with self.subTest(path=path):
                    saved = path.read_bytes()
                    path.write_bytes(replacement)
                    result = subprocess.run(check, capture_output=True)
                    self.assertNotEqual(result.returncode, 0)
                    self.assertIn(message, result.stderr)
                    path.write_bytes(saved)

            # Keep the qualified S3 layout and replace the synthetic application.
            receipt.unlink()
            (out / "flash-set.json").unlink()
            job = fixture_v2(out / (app_name + ".bin"))
            subprocess.run([*job, "--protocol", "2", *route_options(V2_ROUTES), "--address-mask", "8",
                            "--bus-hz", "100000", "--record", receipt], check=True, capture_output=True)
            subprocess.run([*retained, "--record"], check=True, capture_output=True)
            subprocess.run(retained, check=True, capture_output=True)
            self.assertIn(b"does not qualify", subprocess.run(check, capture_output=True).stderr)

    def test_arduino_fixture_flash_set(self):
        from check_fixture_flash import describe

        revision = "a" * 40
        elf = b"\x7fELFcli"
        _, _, app = fixture_application(elf, revision)
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            out = Path(directory)
            header = app[:24] + b"fixture bootloader"
            loader = header + hashlib.sha256(header).digest()
            table = fixture_table([(1, 2, 0x9000, 0x5000, b"nvs"), (1, 0, 0xe000, 0x2000, b"otadata"),
                                   (0, 16, 0x10000, 0x140000, b"app0"), (0, 17, 0x150000, 0x140000, b"app1"),
                                   (1, 130, 0x290000, 0x160000, b"spiffs"), (1, 3, 0x3f0000, 0x10000, b"coredump")])
            ota = fixture_ota()
            merged = bytearray(b"\xff" * (0x10000 + len(app)))
            for name, offset, data in (("bootloader.bin", 0, loader), ("partitions.bin", 0x8000, table),
                                       ("boot_app0.bin", 0xe000, ota), ("firmware.bin", 0x10000, app)):
                (out / name).write_bytes(data)
                merged[offset:offset + len(data)] = data
            (out / "firmware.factory.bin").write_bytes(merged)
            (out / "firmware.elf").write_bytes(elf)
            (out / "firmware.map").write_bytes(b"map")
            subprocess.run([sys.executable, "-B", ROOT / "tools/check_firmware_image.py", out / "firmware.bin",
                            "--target", "esp32s3", "--revision", revision, "--cli", "--record", out / "image-receipt.json",
                            "--profile", "bench", "--backend", "Arduino", "--address-mask", "8", "--bus-hz", "400000",
                            *TRACE_ROUTES],
                           check=True, capture_output=True)
            self.assertEqual(describe(out, "Arduino", "bench", revision)["files"]["boot_app0.bin"]["offset"], "0xe000")
            refused = subprocess.run([sys.executable, "-B", ROOT / "tools/check_fixture_flash.py",
                                      out, "Arduino", "--program-layout-only"], capture_output=True)
            self.assertNotEqual(refused.returncode, 0)
            self.assertIn(b"partition table", refused.stderr)
            merged[0xc000] = 0  # Unexpected bytes between the table and OTA data.
            (out / "firmware.factory.bin").write_bytes(merged)
            with self.assertRaisesRegex(ValueError, "factory image"):
                describe(out, "Arduino", "bench", revision)
            (out / "boot_app0.bin").write_bytes(bytes(8192))
            with self.assertRaisesRegex(ValueError, "OTA boot data"):
                describe(out, "Arduino", "bench", revision)

    def test_malformed_inventory(self):
        row = load_inventory(INVENTORY)[0]
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            path = Path(directory) / "inventory.json"
            path.write_bytes(b"[" * 11000 + b"]" * 11000)
            with self.assertRaisesRegex(ValueError, "nesting limit"):
                load_inventory(path)
            for key, value in (("protocol", 3), ("protocol", True), ("protocol", 2.0), ("bus_hz", 0), ("address_mask", 16),
                               ("source", "bad"), ("elf_sha256", 1), ("bin_sha256", None),
                               ("backend", "minimal"), ("route_classes", ["observe", "bus-wide"]),
                               *(("route_classes", ["observe", name]) for name in V2_ROUTES[3:])):
                path.write_text(json.dumps([{**row, key: value}]))
                with self.subTest(key=key, value=value), self.assertRaises(ValueError):
                    load_inventory(path)
            for data in (json.dumps([row, row]), json.dumps([row, {**row, "profile": "different"}]),
                         json.dumps([row]).replace('"protocol": 1', '"protocol": 2, "protocol": 1')):
                path.write_text(data)
                with self.assertRaisesRegex(ValueError, "duplicate"):
                    load_inventory(path)

    def test_bin_integrity(self):
        revision = "a" * 40
        elf = b"\x7fELFtest"
        payload = bytearray(256)
        payload[0] = 0xe9
        payload[12] = 2  # ESP32-S2
        payload[23] = 1  # Appended SHA-256 present
        payload[32:36] = bytes.fromhex("3254cdab")
        payload[0xb0:0xd0] = hashlib.sha256(elf).digest()
        payload.extend(revision.encode() + b"\0")
        trailer = hashlib.sha256(payload).digest()
        damaged = payload.copy()
        damaged[240] ^= 1
        unflagged = payload.copy()
        unflagged[23] = 0

        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            image = Path(directory) / "firmware.bin"
            image.with_suffix(".elf").write_bytes(elf)
            image.with_suffix(".map").write_text("test map", encoding="ascii")
            for case, contents, expected in (
                ("intact", payload + trailer, 0),
                ("changed payload", damaged + trailer, 1),
                ("missing trailer", payload, 1),
                ("missing flag", unflagged + hashlib.sha256(unflagged).digest(), 1),
            ):
                with self.subTest(case=case):
                    image.write_bytes(contents)
                    result = subprocess.run(
                        [sys.executable, "-B", ROOT / "tools/check_firmware_image.py", image,
                         "--target", "esp32s2", "--revision", revision],
                        capture_output=True, text=True, check=False)
                    self.assertEqual(result.returncode, expected, result.stderr)
                    if expected:
                        self.assertIn("appended BIN SHA-256", result.stderr)


if __name__ == "__main__":
    unittest.main()
