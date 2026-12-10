#!/usr/bin/env python3
"""Check that firmware receipts reject changes outside the ELF descriptor."""

import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from types import SimpleNamespace
import unittest

from hil_tmp11x_images import INVENTORY, accepted_image, load_inventory

ROOT = Path(__file__).resolve().parents[1]


class FirmwareImageTests(unittest.TestCase):
    def test_historical_inventory(self):
        rows = {r["elf_sha256"]: r for r in load_inventory(INVENTORY)}
        bench = rows["945c1d895de3c2689cd91bc0aa60cf3fefe555b792d859665d235a579922fb74"]
        self.assertEqual((bench["source"], bench["address_mask"], bench["bus_hz"], bench["backend"]),
                         ("0e3db4c7796a0e5312c30718352111b4325f0252", 8, 100000, "IDF"))
        hosted = rows["e39b9b9d0a6abf85d7c17ee683ff1b8941cd6ead9f55ae6f89ab0c8de9ed7162"]
        self.assertEqual((hosted["source"], hosted["address_mask"], hosted["bus_hz"], hosted["target"]),
                         ("208715c34b7e8e320be593c616f58643beb6ba11", 1, 39063, "esp32s2"))
        # Stage 43 linked these non-CLI profiles at the same hosted revision.
        self.assertNotIn("2678f0b8df91e8340822592e52a266807cf7f8b211e69dddaef84118b54ae78b", rows)
        self.assertNotIn("6b540059368555495f102c77b29c7c7fe215f8422ce029a8f74955653172c472", rows)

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
            payload = bytearray(256)
            payload[0], payload[12], payload[23] = 0xe9, 9, 1
            payload[32:36] = bytes.fromhex("3254cdab")
            payload[0xb0:0xd0] = hashlib.sha256(elf).digest()
            payload.extend(revision.encode() + b"\0route_may_clear\0ready_at_admission\0write_attempts\0")
            legacy = payload + hashlib.sha256(payload).digest()
            payload.extend(b"trace-ready\0trace-page\0trace-release\0max_separation_us\0")
            binary = payload + hashlib.sha256(payload).digest()
            image.write_bytes(binary)
            image.with_suffix(".elf").write_bytes(elf)
            image.with_suffix(".map").write_text("cli link")
            check = [sys.executable, "-B", ROOT / "tools/check_firmware_image.py", image,
                     "--target", "esp32s3", "--revision", revision, "--cli"]
            subprocess.run([*check, "--record", receipt, "--profile", "address", "--backend", "IDF",
                            "--address-mask", "8", "--bus-hz", "100000"], check=True, capture_output=True)
            import_cmd = [*check, "--record", inventory, "--from-receipt", receipt]
            for _ in range(2):
                subprocess.run(import_cmd, check=True, capture_output=True)
            row, = load_inventory(inventory)
            self.assertIn("trace", row["route_classes"])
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
            receipt.write_text(json.dumps([legacy_row]))
            historical = out / "historical.json"
            subprocess.run([*check, "--record", historical, "--from-receipt", receipt], check=True, capture_output=True)
            self.assertEqual(load_inventory(historical), [legacy_row])
            receipt.write_text(json.dumps([{**legacy_row, "route_classes": row["route_classes"]}]))
            refused = subprocess.run([*check, "--record", historical, "--from-receipt", receipt], capture_output=True)
            self.assertIn(b"trace class disagrees", refused.stderr)
            self.assertEqual(load_inventory(historical), [legacy_row])
            image.write_bytes(binary)
            original = inventory.read_bytes()
            # A second receipt cannot assign another route class to the same image.
            limited = {**row, "route_classes": ["observe"]}
            receipt.write_text(json.dumps([limited]))
            self.assertNotEqual(subprocess.run(import_cmd, capture_output=True).returncode, 0)
            self.assertEqual(inventory.read_bytes(), original)
            with self.assertRaisesRegex(ValueError, "volatile-cycle"):
                accepted_image(SimpleNamespace(**{**vars(args), "trial_cycle": 2}), receipt)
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

    def test_malformed_inventory(self):
        row = load_inventory(INVENTORY)[0]
        build = ROOT / "build"
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as directory:
            path = Path(directory) / "inventory.json"
            path.write_bytes(b"[" * 11000 + b"]" * 11000)
            with self.assertRaisesRegex(ValueError, "nesting limit"):
                load_inventory(path)
            for key, value in (("protocol", 2), ("protocol", True), ("bus_hz", 0), ("address_mask", 16),
                               ("source", "bad"), ("elf_sha256", 1), ("bin_sha256", None),
                               ("backend", "minimal"), ("route_classes", ["observe", "bus-wide"])):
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
