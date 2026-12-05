#!/usr/bin/env python3
"""Check that firmware receipts reject changes outside the ELF descriptor."""

import hashlib
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[1]


class FirmwareImageTests(unittest.TestCase):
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
