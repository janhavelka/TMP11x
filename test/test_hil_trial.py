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
import hil_tmp11x_restoration as restoration


class TrialTests(unittest.TestCase):
    def test_witnessed_close_on_a_quiet_boot(self):
        async def run():
            from hil_tmp11x_trial import Trial
            library = json.loads((ROOT / "library.json").read_text())["version"]
            async with compiled_fixture(self.executable, "TMP117", library, live_clock=True) as session:
                await session.connect()
                bus = (await session.observe("bus")).terminal
                identity = (await session.observe("identity")).terminal
                trial = Trial(session, None, lambda: True, qualified_id=identity, qualified_bus=bus,
                              fields=set(), name="observe")
                baseline = {**await trial.snapshot(), "model": "TMP117", "address": 72, "id": identity["raw"],
                            "boot": session.session + 1}
                record = {"baseline": baseline, "mask": int(bus["authorized_mask"])}
                result = await restoration.restore(session, bus, record, lambda: True, witnessed=True)
                self.assertEqual((result["restoration"], result["restore_steps"]), ("PASS", []))
                self.assertEqual(session._last_counts["data_writes"], 0)
                baseline["hardware"]["cycle"] ^= 1
                with self.assertRaisesRegex(ValueError, "attributable readback"):
                    await restoration.restore(session, bus, record, lambda: True, witnessed=True)
                self.assertEqual(session._last_counts["data_writes"], 0)
        asyncio.run(run())

    def test_guarded_resume_of_an_interrupted_setter(self):
        async def run(fault, path):
            from hil_tmp11x_trial import Trial
            library = json.loads((ROOT / "library.json").read_text())["version"]
            async with compiled_fixture(self.executable, "TMP117", library, live_clock=True) as session:
                await session.connect()
                begin = (await session._bounded(session._request, "begin")).terminal
                self.assertEqual(begin["status"], "OK")
                bus = (await session.observe("bus")).terminal
                identity = (await session.observe("identity")).terminal
                d = restoration.Disposition(path, {"fixture": "host"}, int(bus["authorized_mask"]))
                def persist(baseline):
                    d.begin("volatile-cycle", 1, baseline, session._last_counts["data_writes"])
                trial = Trial(session, persist, lambda: True, qualified_id=identity, qualified_bus=bus,
                              fields={"cycle"}, name="volatile-cycle")
                session.restoration_checkpoint = d.checkpoint
                await trial.capture()
                await trial.change("cycle", "3", cycle=3)
                del session.restoration_checkpoint
                held = json.loads(path.read_bytes())
                original_writes = held["data_writes"]
                if fault == "writes":
                    held["data_writes"] -= 1
                elif fault == "mask":
                    held["mask"] ^= 2
                elif fault == "boot":
                    held["baseline"]["boot"] += 1
                elif fault == "id":
                    held["baseline"]["id"] = "0"
                elif fault == "missing_shadow":
                    self.assertEqual(held["baseline"]["dump"].pop()["reg"], "EEPROM3")
                elif fault == "readback":
                    held["last_verified"]["hardware"]["cycle"] = 4
                if fault:
                    with self.assertRaises(ValueError):
                        await restoration.restore(session, bus, held, lambda: fault != "scope")
                    counters = (await session.observe("xfer")).terminal
                    self.assertEqual(int(counters["data_writes"]), original_writes)
                else:
                    outcome = await restoration.restore(session, bus, held, lambda: True)
                    self.assertEqual(outcome["restoration"], "PASS")
                    self.assertEqual(restoration.state(outcome["restoration_readback"]), restoration.state(held["baseline"]))
                    self.assertEqual([x["command"] for x in outcome["restore_steps"]],
                                     ["cycle " + str(held["baseline"]["hardware"]["cycle"])])
        for fault in (None, "writes", "mask", "boot", "id", "missing_shadow", "readback", "scope"):
            with self.subTest(fault=fault), tempfile.TemporaryDirectory() as directory:
                asyncio.run(run(fault, Path(directory) / "restoration.json"))

    async def trial(self, fault=None, model="TMP117", align=True, end=False, protocol=1):
        executable = self.executable
        library = json.loads((ROOT / "library.json").read_text())["version"]
        async with compiled_fixture(executable, model, library, live_clock=True, protocol=protocol) as session:
            await session.connect()
            if align:
                # Prepare the profile in the fixture, independent of host poll cadence.
                begin = (await session._bounded(session._request, "begin")).terminal
                self.assertEqual((begin["status"], begin["profile_trust"]), ("OK", "VERIFIED"), begin)
                if end:
                    self.assertEqual((await session._bounded(session._request, "end")).terminal["status"], "OK")
            commands = []
            qualified_bus = (await session.observe("bus")).terminal
            identity_reply = await session.observe("identity")
            qualified_id = identity_reply.terminal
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
                    nonlocal cycle_requests, scope_ok, fault
                    commands.append(command)
                    if command == "identity" and fault == "cached_guard" and path.exists():
                        return identity_reply
                    if command == "version" and path.exists() and (
                            (fault == "outside_before_trial" and cycle_requests == 0)
                            or (fault == "outside_before_restore" and cycle_requests == 1)):
                        # Another owner made a real guarded change through this adapter.
                        other = await original_request("cycle", "5")
                        self.assertEqual(other.terminal["status"], "OK")
                    if command in ("cycle", "begin"):
                        self.assertTrue(path.is_file())
                    if command == "cycle":
                        cycle_requests += 1
                        if ((cycle_requests == 1 and fault in ("extra_at_trial", "extra_at_refusal"))
                                or (cycle_requests == 2 and fault == "extra_at_restore")):
                            other = await original_request("cycle", "5")
                            self.assertEqual(other.terminal["status"], "OK")
                    if command == "dump" and fault == "disconnect" and cycle_requests:
                        raise ProtocolError("foreign boot/session")
                    reply = await original_request(command, *args)
                    if command == "cycle" and fault == "replaced":
                        scope_ok = False
                    if command == "dump" and fault == "incomplete" and not cycle_requests:
                        reply.rows.pop()
                    if command == "dump" and fault in (
                            ("shadow", cycle_requests), ("shadow_busy", cycle_requests)):
                        register = "EEPROM3" if model.startswith("TMP116") else "EEPROM1"
                        word = next(row for row in reply.rows if row["reg"] == register)
                        word["raw"] = str(int(word["raw"]) ^ 1)
                        if fault == ("shadow_busy", cycle_requests):
                            config = next(row for row in reply.rows if row["reg"] == "CONFIG")
                            config["raw"] = str(int(config["raw"]) | 0x1000)
                            # The next snapshot would look normal if replay were attempted.
                            fault = None
                    if command == "dump" and fault == "readback" and cycle_requests == 1:
                        # The primary verification sees a complete but stale cycle.
                        # The next snapshot and restore use the actual fixture again.
                        fault_row = reply.rows[2]
                        fault_row["raw"] = str(int(fault_row["raw"]) & ~0x0380)
                    if command == "cycle" and fault == "restore" and cycle_requests == 2:
                        reply.terminal["status"] = "CONFIG_DIRTY"
                    if command == "cycle" and fault in ("primary_status", "extra_at_refusal") and cycle_requests == 1:
                        reply.terminal["status"] = "CONFIG_MISMATCH"
                    if command == "cycle" and fault == "failed_new_id" and cycle_requests == 1:
                        reply.terminal.update(status="CONFIG_MISMATCH", id="4375")
                    if command == "cycle" and fault == ("trial_write" if cycle_requests == 1 else "restore_write"):
                        reply.terminal["write_possible"] = "0"
                    if command == "dump" and fault == "no_restore_verify" and cycle_requests == 2:
                        reply.rows.pop()
                    if command == "health" and (
                            (fault == "outside_trial_readback" and cycle_requests == 1)
                            or (fault == "outside_after_restore" and cycle_requests == 2)):
                        other = await original_request("cycle", "5")
                        self.assertEqual(other.terminal["status"], "OK")
                    return reply

                session._request = capture
                result = await run_cycle_trial(session, 3, persist, scope,
                                               qualified_id=qualified_id, qualified_bus=qualified_bus)
                self.assertEqual("discover" in commands, False)
                if path.exists():
                    self.assertEqual(json.loads(path.read_text()), result["baseline"])
                return result, commands

    def test_success(self):
        for model in ("TMP116N", "TMP117"):
            result, commands = asyncio.run(self.trial(model=model))
            self.assertEqual((result["primary"], result["restoration"]), ("PASS", "PASS"), result)
            self.assertEqual(commands.count("cycle"), 2)
            self.assertIsNone(result["baseline"]["desired"]["managed_offset"])
            self.assertEqual(result["baseline"]["hardware"]["offset_counts"], None if model == "TMP116N" else 0x3333)

    def test_shadow_change_blocks_replay_and_closure(self):
        for model in ("TMP116", "TMP116N", "TMP117", "TMP117M", "TMP117N", "TMP119"):
            for protocol in (1, 2):
                for after, primary in ((1, "FAIL"), (2, "PASS")):
                    with self.subTest(model=model, protocol=protocol, after=after):
                        result, commands = asyncio.run(self.trial(("shadow", after), model, protocol=protocol))
                        self.assertTrue(result["continuity_lost"])
                        self.assertEqual((result["primary"], result["restoration"]), (primary, "BLOCKED"))
                        self.assertEqual(commands.count("cycle"), after)

    def test_shadow_change_precedes_profile_refusal(self):
        result, commands = asyncio.run(self.trial(("shadow_busy", 1), protocol=2))
        self.assertTrue(result["continuity_lost"])
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "BLOCKED"))
        self.assertEqual(commands.count("cycle"), 1)

    def test_start_bound_only(self):
        result, commands = asyncio.run(self.trial(end=True))
        self.assertEqual((result["primary"], result["restoration"]), ("PASS", "PASS"), result)
        self.assertEqual(commands.count("begin"), 1)
        self.assertEqual(commands.count("end"), 1)

    def test_preflight_has_no_writes(self):
        for fault, align in ((None, False), ("disk", True), ("incomplete", True),
                             ("new_identity", True), ("new_bus", True), ("cached_guard", True)):
            result, commands = asyncio.run(self.trial(fault, align=align))
            self.assertEqual((result["primary"], result["restoration"]), ("BLOCKED", "NOT RUN"), result)
            self.assertFalse({"begin", "cycle", "end"}.intersection(commands))

    def test_primary_and_restore_are_independent(self):
        for fault, expected in (("readback", ("FAIL", "PASS")), ("restore", ("PASS", "FAIL")),
                                ("no_restore_verify", ("PASS", "FAIL")), ("trial_write", ("FAIL", "PASS")),
                                ("restore_write", ("PASS", "FAIL")), ("primary_status", ("FAIL", "PASS"))):
            result, _ = asyncio.run(self.trial(fault))
            self.assertEqual((result["primary"], result["restoration"]), expected, result)

    def test_no_replay_after_continuity_loss(self):
        for fault in ("replaced", "disconnect", "failed_new_id"):
            result, commands = asyncio.run(self.trial(fault))
            self.assertTrue(result["continuity_lost"], result)
            self.assertEqual(result["restoration"], "BLOCKED")
            self.assertEqual(commands.count("cycle"), 1)

    def test_unattributed_write_ends_exclusive_trial(self):
        for fault, writes, primary, restoration in (
                ("outside_before_trial", 0, "BLOCKED", "NOT RUN"),
                ("extra_at_trial", 1, "FAIL", "BLOCKED"),
                ("extra_at_refusal", 1, "FAIL", "BLOCKED"),
                ("outside_trial_readback", 1, "FAIL", "BLOCKED"),
                ("outside_before_restore", 1, "PASS", "BLOCKED"),
                ("extra_at_restore", 2, "PASS", "BLOCKED"),
                ("outside_after_restore", 2, "PASS", "BLOCKED")):
            with self.subTest(fault=fault):
                result, commands = asyncio.run(self.trial(fault))
                self.assertEqual((result["primary"], result["restoration"]), (primary, restoration))
                self.assertTrue(result["continuity_lost"])
                self.assertEqual(commands.count("cycle"), writes)


if __name__ == "__main__":
    TrialTests.executable = sys.argv.pop(1)
    unittest.main()
