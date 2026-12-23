"""Exercise the dedicated executable over pipes. No serial port or fixture grant."""

import json
from pathlib import Path
import subprocess
import sys
import unittest

from test_golden import trial

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from hil_tmp11x_protocol import MODELS, ProtocolError
from hil_tmp11x_runner import compiled_fixture
from hil_tmp11x_scratch import run_scratch


DEDICATED, ORDINARY = sys.argv[1:]
LIBRARY = json.loads((ROOT / "library.json").read_bytes())["version"]
ACK = "acknowledge-traceability-loss"


class ScratchTests(unittest.IsolatedAsyncioTestCase):
    def test_wire(self):
        args = ["--protocol", "2", "--scratch-word", "3"]
        trial(DEDICATED, "scratch", args, protocol=2)
        trial(DEDICATED, "scratch-fault", [*args, "--model", "TMP116N", "--short-at", "6"], protocol=2)
        for exe, options in ((ORDINARY, args), (DEDICATED, []), (DEDICATED, args[2:]),
                             (DEDICATED, [*args, "--retained-temp", "1"]), (DEDICATED, [*args[:-1], "4"])):
            result = subprocess.run([exe, *options], input=b"", capture_output=True, timeout=5)
            self.assertEqual(result.returncode, 2)
            self.assertFalse(result.stdout)
        for exe in (ORDINARY, DEDICATED):
            binary = Path(exe).read_bytes()
            for marker in (b"scratch-write\0", b"SHADOW RAW acknowledge-traceability-loss\0"):
                self.assertEqual(marker in binary, exe == DEDICATED)

    async def issue(self, model="TMP117", index=3, raw=42330, *, short_at=None, scope=lambda: True, save=None):
        async with compiled_fixture(DEDICATED, model, LIBRARY, protocol=2, scratch_word=index,
                                    short_at=short_at) as session:
            await session.connect()
            return await run_scratch(session, [str(index), str(raw), ACK], bus_hz=100000, address_mask=1,
                                     verify_scope=scope, save_preimage=save)

    async def test_raw_words(self):
        for model in sorted(MODELS):
            pointers = [5, 6, 7, 8] if model in ("TMP116", "TMP116N") else [5, 6, 8]
            for i, pointer in enumerate(pointers, 1):
                raw = [0, 65535, 32768, 1][i - 1]
                result = await self.issue(model, i, raw)
                self.assertTrue(result["ok"])
                self.assertEqual(result["final"]["reads"], str(3 * (len(pointers) + 2)))
                self.assertEqual(result["final"]["data_writes"], "1")
                self.assertEqual(result["issue"]["rows"][i]["ptr"], str(pointer))
                self.assertEqual(result["postimage"]["rows"][i + 1]["raw"], str(raw))

    async def test_partial_scans(self):
        for position in range(1, 16):
            result = await self.issue(short_at=position)
            self.assertFalse(result["ok"])
            stage = (position - 1) // 5
            partial = result[("preimage", "issue", "postimage")[stage]]
            self.assertEqual(len(partial["rows"]), (position - 1) % 5)
            self.assertEqual(partial["terminal"]["status"], "I2C_SHORT_TRANSFER")
            counts = result[("before", "after", "final")[stage]]
            self.assertEqual(counts["reads"], str(position))
            self.assertEqual(counts["data_writes"], str(int(stage == 2)))
            self.assertEqual("issue" in result, stage > 0)
            self.assertEqual("postimage" in result, stage > 1)

    async def test_preimage_and_consent(self):
        events = []

        def capture(record):
            events.append(record["before"]["data_writes"])

        def scope():
            events.append("check")
            return len(events) < 3

        with self.assertRaisesRegex(ProtocolError, "mutation scope"):
            await self.issue(scope=scope, save=capture)
        self.assertEqual(events, ["check", "0", "check"])

        def failed(_):
            raise OSError("no space")

        with self.assertRaisesRegex(OSError, "no space"):
            await self.issue(save=failed)
        with self.assertRaisesRegex(ProtocolError, "not saved"):
            await self.issue(save=lambda _: False)


if __name__ == "__main__":
    unittest.main(argv=sys.argv[:1])
