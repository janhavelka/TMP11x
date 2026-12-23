"""Rehearse the external boot exchange on the same powered fake across controller replacement."""

import asyncio
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from test_hil_owner import LIBRARY, DIRECT, ROOT, UNIT, Owner, budget, frame, hil, program, runner


class Boot(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory(dir=ROOT / "build")
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.source = self.root / "grant"
        self.prepare()

    def prepare(self, **changes):
        scope = dict(DIRECT, **changes)
        self.source.write_bytes(json.dumps(scope).encode())
        output = self.root / scope["model"]
        argv = ["program-fixture", "--executable", str(EXE), "--library", LIBRARY,
                "--output", str(output), "--grant", str(self.source), "--confirm-nonvolatile",
                "--acknowledge-traceability-loss", "--provision-log", "--restart-before-reload",
                "--restore-after-reload"]
        for key in ("model", "physical_unit", *budget.PROGRAM_FIELDS):
            argv.extend(("--" + key.replace("_", "-"), scope[key]))
        self.args = hil.parser(program_fixture=True).parse_args(argv)
        self.path = output / "simulated-ledger.json"

    def grant(self):
        return hil.check_grant(self.source.read_bytes(), self.args)

    def execute(self, **kwargs):
        return asyncio.run(program.run_fixture(self.args, self.grant, **kwargs))

    def record(self):
        return budget._load(self.path)[UNIT]

    def test_boot_transcript(self):
        # Only the challenge nonce is nondeterministic. Both endpoints still
        # validate the actual line before we compare the transcript.
        lines = []
        read = asyncio.StreamReader.readline
        send = runner.FixtureSession._send

        async def receive(reader):
            line = await read(reader)
            if line.startswith(b"B2 ") or b" type=session " in line:
                lines.append(line)
            return line

        async def reply(session, data):
            if data.startswith(b"A2 "):
                lines.append(data)
            await send(session, data)

        with patch.object(asyncio.StreamReader, "readline", receive), patch.object(
                runner.FixtureSession, "_send", reply), patch("secrets.randbelow", side_effect=[36, 37]):
            self.assertTrue(self.execute()["closed"])
        self.assertEqual(len(lines), 6)
        for offset, fixed in ((0, "42"), (3, "43")):
            for i in (offset, offset + 1):
                marker, _, fields = lines[i].decode("ascii").split(" ", 2)
                lines[i] = frame(f"{marker} {fixed} " + fields.split(" *")[0])
        golden = (ROOT / "test/cli/program-boot.golden").read_text(encoding="ascii")
        self.assertEqual(b"".join(lines).decode("ascii"), golden)

    def test_controller_replacement_and_verified_restoration(self):
        for model in sorted(budget.MODELS):
            with self.subTest(model=model):
                self.prepare(model=model)
                result = self.execute()
                self.assertEqual(result["physical"], "NOT RUN")
                self.assertTrue(result["ok"] and result["closed"])
                self.assertEqual((result["log_generation"], result["log_state"]), (7, "CLEAN"))
                visit, = self.record()["visits"]
                entry = visit["journal"]["program"]
                boot = entry["direct_boot"]
                self.assertEqual(boot["model"], model)
                self.assertEqual(boot["physical_unit"], UNIT)
                self.assertNotEqual(boot["session"], entry["session"])
                self.assertEqual(boot["result_req"], result["result"]["terminal"]["req"])
                self.assertEqual(boot["result_req"], entry["reload"]["token"])
                self.assertEqual(boot["session"], visit["journal"]["restore"]["session"])
                for phase, base in (("program", 2), ("restore", 5)):
                    steps = visit["log"][phase]
                    self.assertEqual([s["generation"] for s in steps], list(range(base, base + 3)))
                    self.assertEqual([s["state"] for s in steps], ["DISPATCH", "PENDING", "CLEAN"])
                    reload = visit["journal"][phase]["reload"]
                    self.assertEqual(reload["idle_req"], steps[2]["idle"]["req"])
                    self.assertEqual(reload["checked"], "260")
                    self.assertEqual(reload["readback_8"], "42330" if phase == "program" else "17476")
                    self.assertTrue(visit[phase]["verified"])
                self.assertEqual(visit["charged"], {"2": 2, "8": 2})
                self.assertEqual(Owner(self.path, self.grant()).generation, 7)
                with self.assertRaisesRegex(ValueError, "insufficient"):
                    budget.preview(self.path, self.grant()["scope"])

    def test_refuse_before_cli(self):
        # A partial line at EOF, a queued Q2 request or a stale boot reply cannot
        # reach the command parser. The only possible output is the challenge.
        args = [EXE, "--clock", "fixed", "--protocol", "2", "--program-mask", "260", "--first-use", "1"]
        for payload in (b"", b"A2 1 ", b"x" * 258, frame("Q2 0 1 version"),
                        frame("A2 0 native-unit.1 TMP117 75 100000 37 provision 1 CLEAN")):
            run = subprocess.run(args, input=payload, capture_output=True, timeout=10)
            self.assertEqual(run.returncode, 1)
            self.assertEqual(len(run.stdout.splitlines()), 1)
            self.assertTrue(run.stdout.startswith(b"B2 "))
        run = subprocess.run([*args, "--session", "37"], input=b"", capture_output=True, timeout=10)
        self.assertEqual(run.returncode, 2)
        self.assertFalse(run.stdout)

    def test_pipelined_command_blocks_provisioning(self):
        send = runner.FixtureSession._send

        async def pipeline(session, data):
            self.assertTrue(data.startswith(b"A2 "))
            await send(session, data + frame("Q2 0 1 version"))

        with patch.object(runner.FixtureSession, "_send", pipeline), self.assertRaisesRegex(
                runner.ProtocolError, "EOF"):
            self.execute()
        self.assertEqual(self.record()["controller"]["intent"]["action"], "provision")
        with self.assertRaises(ValueError):
            Owner(self.path, self.grant())

    def test_stale_or_partial_challenge(self):
        budget.enroll(self.root / "ledger", UNIT, "TMP117", dict.fromkeys(budget.LOCATIONS, 0))
        owner = Owner(self.root / "ledger", self.grant(), provision=True)
        body = f"B2 42 {UNIT} TMP117 75 100000"
        for line in (b"", frame(body)[:-1], frame(body).replace(b"42", b"43", 1), frame(body + " "),
                     frame(body.replace("42", "0")), frame(body.replace("42", "042")),
                     frame(body.replace(UNIT, "other")), frame(body.replace("117", "117M")),
                     frame(body.replace("75", "72")), frame(body.replace("100000", "400000"))):
            with self.assertRaises(ValueError):
                owner.authorize(line)
        answer = owner.authorize(frame(body))
        self.assertEqual(answer, frame(f"A2 42 {UNIT} TMP117 75 100000 {owner.session} provision 1 CLEAN"))
        with self.assertRaises(ValueError):
            owner.authorize(frame(body))

    def test_changed_authority_before_open(self):
        authorize = Owner.authorize
        send = runner.FixtureSession._send
        answers = []

        def change(owner, line):
            answer = authorize(owner, line)
            if not owner.provision:
                self.source.write_bytes(b"")
            return answer

        async def watch(session, data):
            if data.startswith(b"A2 "):
                answers.append(data)
            await send(session, data)

        with patch.object(Owner, "authorize", change), patch.object(runner.FixtureSession, "_send", watch):
            with self.assertRaises(hil.Blocked):
                self.execute()
        self.assertEqual(len(answers), 1)
        self.assertEqual(self.record()["controller"]["state"], "PENDING")
        self.assertEqual(self.record()["controller"]["intent"]["action"], "open")
        self.assertFalse(self.record()["visits"][0]["closed"])

    def test_missing_power_witness(self):
        send = runner.FixtureSession._send

        async def lose(session, data):
            if data == b"\x02":
                session.writer.close()
            else:
                await send(session, data)

        with patch.object(runner.FixtureSession, "_send", lose), self.assertRaisesRegex(
                runner.ProtocolError, "missing native bench power witness"):
            self.execute()
        self.assertEqual(self.record()["controller"]["state"], "PENDING")
        self.assertIsNone(self.record()["controller"]["intent"])
        self.assertFalse(self.record()["visits"][0]["closed"])

    def test_lost_release(self):
        accept = Owner.acknowledge

        def lose(owner, reply, journal):
            if reply["cmd"] == "program-reload":
                raise OSError("lost release ACK")
            accept(owner, reply, journal)

        with patch.object(Owner, "acknowledge", lose), self.assertRaisesRegex(OSError, "lost release"):
            self.execute()
        self.assertEqual(self.record()["controller"]["intent"]["action"], "release")
        self.assertEqual(self.record()["visits"][0]["charged"], {"2": 2, "8": 2})
        with self.assertRaises(ValueError):
            Owner(self.path, self.grant())

    def test_cut_readback(self):
        result = self.execute(short_at=23)  # 19 reads, fresh idle, identity, guard, THIGH
        self.assertFalse(result["closed"] or result["ok"])
        self.assertNotIn("restoration", result)
        self.assertEqual(result["program_finish"]["reload"]["terminal"]["reloaded_locked"], "0")
        self.assertEqual(self.record()["controller"]["intent"]["generation"], 4)
        with self.assertRaises(ValueError):
            Owner(self.path, self.grant())

    def test_no_unlock_needs_no_restart(self):
        self.prepare(program_words=DIRECT["restore_words"])
        result = self.execute()
        self.assertTrue(result["closed"])
        self.assertNotIn("restart", result["program_finish"])
        self.assertEqual(Owner(self.path, self.grant()).generation, 5)
        self.assertEqual(self.record()["visits"][0]["charged"], {"2": 0, "8": 0})

    def test_cancel_after_unlock_retains_reservations(self):
        for model, step, issued in (("TMP117", 9, 0), ("TMP117M", 11, 4)):
            self.prepare(model=model)
            self.args.cancel_after_steps = step
            result = self.execute()
            self.assertFalse(result["ok"] or result["closed"])
            self.assertNotIn("restoration", result)
            self.assertEqual(result["plan"]["issued"], issued)
            self.assertEqual(result["program_finish"]["reload"]["terminal"]["checked"], str(issued))
            self.assertEqual((result["log_generation"], result["log_state"]), (4, "CLEAN"))
            visit = self.record()["visits"][0]
            self.assertIn("interrupted_after", visit["journal"]["program"])
            self.assertEqual(visit["charged"], {"2": 2, "8": 2})
            self.assertIsNone(visit["program"])
            self.assertEqual(Owner(self.path, self.grant()).generation, 4)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
