"""Verify the finite v2 recipes and inject faults on the same compiled fixture pipes."""

import asyncio
import json
import subprocess
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from hil_tmp11x_exercise import EXERCISES, run_exercise
from hil_tmp11x_protocol import ProtocolError
from hil_tmp11x_runner import FixtureSession, compiled_fixture

LIBRARY = json.loads((ROOT / "library.json").read_bytes())["version"]


class FixtureExercises(unittest.TestCase):
    def run_recipe(self, name):
        command = [sys.executable, "-B", str(ROOT / "tools/hil_tmp11x_runner.py"),
                   "--fixture", self.fixture, "--library", LIBRARY, "--model", self.model,
                   "--protocol", "2", "exercise", name]
        run = subprocess.run(command, capture_output=True, timeout=45)
        if self.model in ("TMP116", "TMP116N") and name in ("offset", "reset", "reset-marker"):
            self.assertEqual(run.returncode, 2)
            self.assertIn(b"TMP116/N has no", run.stderr)
            self.assertEqual(run.stdout, b"")
            return
        self.assertEqual(run.returncode, 0, (run.stderr, run.stdout[-1200:]))
        data = json.loads(run.stdout)
        self.assertEqual((data["exercise"], data["source"], data["physical"], data["ok"]),
                         (name, "compiled-fixture", "NOT RUN", True))
        passive = data["passive"]
        session = passive["session"]["session"]
        self.assertEqual(passive["session"]["model"], "TMP117")
        self.assertEqual(passive["binding"]["bind"]["model"], self.model)
        self.assertEqual(passive["xfer"]["reads"], "0")
        if name == "discover":
            discovery = data["discovery"]
            candidate, = discovery["reply"]["rows"]
            self.assertEqual((candidate["candidate_model"], candidate["candidate_addr"]), (self.model, "72"))
            self.assertEqual((discovery["after"]["reads"], discovery["after"]["data_writes"]), ("1", "0"))
            return
        observed = data["observation"]
        self.assertEqual((observed["version"]["session"], observed["version"]["protocol"]), (session, "2"))
        self.assertEqual(observed["eeprom"]["terminal"]["cmd"], "unique-id")
        self.assertEqual(observed["final"]["data_writes"], "0")
        if name == "checks":
            checks = data["checks"]
            status = "UNSUPPORTED" if self.model in ("TMP116", "TMP116N") else "OK"
            self.assertEqual(checks["read-offset"]["status"], status)
            self.assertEqual(checks["after_invalidation"]["data_writes"], "0")
            self.assertEqual(checks["refused"]["status"], "NOT_INITIALIZED")
            return
        if name == "watch":
            windows = data["watch"]["windows"]
            self.assertEqual([(w["reads"], w["data_writes"]) for w in windows], [(2, 0), (1, 0)])
            return
        outcome = data["trial"]
        if name in ("trace", "trace-bind"):
            self.assertEqual(len(outcome["captures"]), 2)
            for record in outcome["captures"].values():
                trial = record["outcome"]
                trace = trial["trace"]
                self.assertTrue(trace["capture_complete"] and trace["schedule_qualified"])
                self.assertEqual(trace["xfer_delta"]["reads"], record["cell"]["polls"])
                self.assertEqual(trace["xfer_delta"]["data_writes"], 0)
                self.assertEqual(trial["restoration"], "PASS" if name == "trace" else "NOT RUN")
            return
        self.assertEqual((outcome["primary"], outcome["restoration"]), ("PASS", "PASS"))
        baseline, final = outcome["baseline"], outcome["restoration_readback"]
        self.assertEqual(str(baseline["boot"]), session)
        self.assertEqual((final["hardware"], final["desired"]), (baseline["hardware"], baseline["desired"]))
        self.assertEqual((final["hardware"]["low_counts"], final["hardware"]["high_counts"]), (-32768, 24576))
        if name == "jobs":
            cancel, jobs = data["cancel"], outcome["jobs"]
            self.assertEqual(cancel["stale"]["status"], "TOKEN_MISMATCH")
            self.assertEqual(cancel["operation"]["op_status"], "CANCELLED")
            self.assertEqual(cancel["duplicate"]["status"], "RESULT_NOT_AVAILABLE")
            self.assertEqual(int(cancel["after"]["reads"]) - int(cancel["before"]["reads"]), 2)
            self.assertEqual(jobs["stopped_watch"], {"samples": 2, "write_possible": "0"})
            self.assertEqual((jobs["oneshot"]["writes"], jobs["oneshot"]["fresh"]), (2, "1"))
        elif name == "avg":
            self.assertEqual([t["samples"] for t in outcome["avg"]["timing"]], [1, 8, 32, 64])
            self.assertTrue(outcome["avg"]["abort"]["fresh_block_after_resume"])
        elif name == "cycle":
            self.assertEqual(outcome["trial_readback"]["hardware"]["cycle"], 2)
        elif name == "reset-marker":
            marker = outcome["reset_marker"]
            self.assertEqual((marker["stored_raw"], marker["marker_counts"], marker["write_attempts"]),
                             (0x6000, 0x6001, 1))
            self.assertEqual(data["power_on_image"]["initial"]["reads"], "0")
            self.assertEqual(final["initialized"], 0)
        elif name == "soak-oneshot":
            self.assertEqual([w["data_writes"] for w in outcome["soak"]["windows"]], [4, 2])

    def test_recipes(self):
        expected = ("checks", "discover", "jobs", "watch", "soak-oneshot", "mode", "cycle", "avg", "limits",
                    "offset", "recover", "reset", "reset-marker", "trace", "trace-bind")
        self.assertCountEqual(expected, EXERCISES)
        for name in expected:
            with self.subTest(name=name):
                self.run_recipe(name)

    def test_select_boot(self):
        for options in (("--protocol", "1"), ("--protocol", "2", "--boot-default", "1")):
            result = subprocess.run([self.fixture, "--boot-default", "1", *options],
                                    input=b"", capture_output=True, timeout=5)
            self.assertEqual((result.returncode, result.stdout), (2, b""))

        async def reject():
            async with compiled_fixture(self.fixture, self.model, LIBRARY, protocol=2, boot_default=True) as session:
                await session.connect()
                wrong = "TMP119" if self.model != "TMP119" else "TMP117"
                for model, mask in ((wrong, 1), (self.model, 8)):
                    with self.assertRaises(ProtocolError):
                        await session.bind_selected(model, bus_hz=100000, address_mask=mask, verify_scope=lambda: True)
                self.assertEqual(session.last_request, 0)
                with self.assertRaisesRegex(ProtocolError, "scope denied"):
                    await session.bind_selected(self.model, bus_hz=100000, address_mask=1, verify_scope=lambda: False)
                self.assertEqual(session.last_request, 0)

        asyncio.run(reject())

    def test_faults(self):
        original = FixtureSession._request
        for fault, message in (("probe", "transfer count"), ("verify", "status"),
                               ("read-offset", "offset_counts"), ("caps", "retained_temp")):
            with self.subTest(fault=fault):
                async def corrupt(session, command, *args, **kwargs):
                    reply = await original(session, command, *args, **kwargs)
                    if command == fault:
                        if fault == "probe":
                            await original(session, "identity")  # One extra, unattributed target read.
                        elif fault == "verify":
                            reply.terminal["status"] = "CONFIG_MISMATCH"
                        elif fault == "read-offset":
                            reply.terminal["offset_counts"] = "1"  # Illegal even as a field on TMP116/N.
                        else:
                            reply.terminal["retained_temp"] = "0"
                    return reply

                if fault == "read-offset" and self.model in ("TMP116", "TMP116N"):
                    message = "unsupported OFFSET"
                with patch.object(FixtureSession, "_request", corrupt), self.assertRaisesRegex(ProtocolError, message):
                    asyncio.run(run_exercise(self.fixture, self.model, LIBRARY, "checks"))

    def test_interrupted_restore(self):
        original = FixtureSession._request
        commands = []

        async def lose_reply(session, command, *args, **kwargs):
            commands.append((command, *args))
            reply = await original(session, command, *args, **kwargs)
            if commands[-1] == ("mode", "continuous"):
                raise ProtocolError("lost restoration reply")
            return reply

        with patch.object(FixtureSession, "_request", lose_reply):
            result = asyncio.run(run_exercise(self.fixture, self.model, LIBRARY, "mode"))
        self.assertFalse(result["ok"])
        trial = result["trial"]
        self.assertEqual((trial["restoration"], trial["restoration_error"]), ("BLOCKED", "lost restoration reply"))
        self.assertIsNone(trial["restoration_readback"])
        self.assertEqual(commands[-1], ("mode", "continuous"))
        self.assertEqual(commands.count(commands[-1]), 1)


if __name__ == "__main__":
    FixtureExercises.fixture, FixtureExercises.model = sys.argv[1:3]
    unittest.main(argv=[sys.argv[0], *sys.argv[3:]])
