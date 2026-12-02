"""Exercise volatile cycle trials over the compiled fixture's real byte stream."""

import asyncio
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from hil_tmp11x_protocol import ProtocolError
from hil_tmp11x_runner import compiled_fixture
from hil_tmp11x_trial import run_cycle_trial


class TrialTests(unittest.IsolatedAsyncioTestCase):
    async def trial(self, fault=None, model="TMP117", align=True, end=False):
        executable = self.executable
        library = json.loads((ROOT / "library.json").read_text())["version"]
        async with compiled_fixture(executable, model, library, live_clock=True) as session:
            await session.connect()
            if align:
                self.assertTrue((await session.run_job("init", 3000)).ok)
                if end:
                    self.assertEqual((await session._request("end")).terminal["status"], "OK")
            commands = []
            qualified_bus = (await session.observe("bus")).terminal
            qualified_id = (await session.observe("identity")).terminal
            if fault == "new_identity":
                qualified_id = dict(qualified_id, raw="4375", id="4375", revision="1")
            if fault == "new_bus":
                qualified_bus = dict(qualified_bus, bus_hz="1000")
            scope_ok = True
            cycle_requests = 0
            original_request = session._request
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "baseline.json"

                def persist(baseline):
                    if fault == "disk":
                        raise OSError("baseline unavailable")
                    with path.open("x", encoding="utf-8") as file:
                        json.dump(baseline, file)
                        file.flush()
                        os.fsync(file.fileno())

                def scope():
                    if not scope_ok:
                        raise ValueError("fixture replacement")

                async def capture(command, *args):
                    nonlocal cycle_requests, scope_ok
                    commands.append(command)
                    if command in ("cycle", "begin"):
                        self.assertTrue(path.is_file())
                    if command == "cycle":
                        cycle_requests += 1
                    if command == "dump" and fault == "disconnect" and cycle_requests:
                        raise ProtocolError("foreign boot/session")
                    reply = await original_request(command, *args)
                    if command == "cycle" and fault == "replaced":
                        scope_ok = False
                    if command == "dump" and fault == "incomplete" and not cycle_requests:
                        reply.rows.pop()
                    if command == "dump" and fault == "readback" and cycle_requests == 1:
                        # The primary verification sees a complete but stale cycle.
                        # The next snapshot and restore use the actual fixture again.
                        fault_row = reply.rows[2]
                        fault_row["raw"] = str(int(fault_row["raw"]) & ~0x0380)
                    if command == "cycle" and fault == "restore" and cycle_requests == 2:
                        reply.terminal["status"] = "CONFIG_DIRTY"
                    if command == "cycle" and fault == ("trial_write" if cycle_requests == 1 else "restore_write"):
                        reply.terminal["write_possible"] = "0"
                    if command == "dump" and fault == "no_restore_verify" and cycle_requests == 2:
                        reply.rows.pop()
                    return reply

                session._request = capture
                result = await run_cycle_trial(session, 3, persist, scope,
                                               qualified_id=qualified_id, qualified_bus=qualified_bus)
                self.assertEqual("discover" in commands, False)
                if path.exists():
                    self.assertEqual(json.loads(path.read_text()), result["baseline"])
                return result, commands

    async def test_success(self):
        for model in ("TMP116N", "TMP117"):
            result, commands = await self.trial(model=model)
            self.assertEqual((result["primary"], result["restoration"]), ("PASS", "PASS"), result)
            self.assertEqual(commands.count("cycle"), 2)
            self.assertIsNone(result["baseline"]["desired"]["managed_offset"])
            self.assertEqual(result["baseline"]["hardware"]["offset_counts"], None if model == "TMP116N" else 0x3333)

    async def test_start_bound_only(self):
        result, commands = await self.trial(end=True)
        self.assertEqual((result["primary"], result["restoration"]), ("PASS", "PASS"), result)
        self.assertEqual(commands.count("begin"), 1)
        self.assertEqual(commands.count("end"), 1)

    async def test_preflight_has_no_writes(self):
        for fault, align in ((None, False), ("disk", True), ("incomplete", True),
                             ("new_identity", True), ("new_bus", True)):
            result, commands = await self.trial(fault, align=align)
            self.assertEqual((result["primary"], result["restoration"]), ("BLOCKED", "NOT RUN"), result)
            self.assertFalse({"begin", "cycle", "end"}.intersection(commands))

    async def test_primary_and_restore_are_independent(self):
        for fault, expected in (("readback", ("FAIL", "PASS")), ("restore", ("PASS", "FAIL")),
                                ("no_restore_verify", ("PASS", "FAIL")), ("trial_write", ("FAIL", "PASS")),
                                ("restore_write", ("PASS", "FAIL"))):
            result, _ = await self.trial(fault)
            self.assertEqual((result["primary"], result["restoration"]), expected, result)

    async def test_no_replay_after_continuity_loss(self):
        for fault in ("replaced", "disconnect"):
            result, commands = await self.trial(fault)
            self.assertTrue(result["continuity_lost"], result)
            self.assertEqual(result["restoration"], "BLOCKED")
            self.assertEqual(commands.count("cycle"), 1)


if __name__ == "__main__":
    TrialTests.executable = sys.argv.pop(1)
    unittest.main()
