"""PROGRAM rehearsal over the compiled fixture. No serial device or owner ledger."""

import asyncio
from copy import deepcopy
from hashlib import sha256
import json
import multiprocessing
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hil_tmp11x_budget as budget
import hil_tmp11x_program as program
import hil_tmp11x_runner as runner
import hil_tmp11x_serial as hil


LIBRARY = json.loads((ROOT / "library.json").read_bytes())["version"]
SCOPE = dict(fixture="host-fixture", port="pipe", address="0x48", route="direct", peers="none",
             model="TMP117", exclusive="yes", physical_unit="fake1", reload="power-cycle",
             campaigns="observe,nonvolatile,traceability-loss,power-cycle",
             program_words="2:1200,8:42330", restore_words="2:0,8:17476", cycle_budget="2:2,8:2")


def lose_process(args, token, step, after):
    """Exit either just before sending a confirmed poll or after the fake answered it."""
    request = runner.FixtureSession._request
    polls = 0

    async def interrupt(session, command, *fields, **kw):
        nonlocal polls
        if command == "job" and fields[:2] == ("program-step", token):
            polls += 1
            if polls == step:
                if after:
                    await request(session, command, *fields, **kw)
                os._exit(17)
        return await request(session, command, *fields, **kw)

    with patch.object(runner.FixtureSession, "_request", interrupt):
        asyncio.run(program.run_fixture(args, lambda: hil.check_grant(Path(args.grant).read_bytes(), args)))


class ProgramFixture(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory(dir=ROOT / "build")
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.source = self.root / "scope"
        self.n = 0

    def prepare(self, *, consent=True, **changes):
        self.n += 1
        self.output = self.root / str(self.n)
        self.ledger = self.output / "simulated-ledger.json"
        scope = {**SCOPE, **changes}
        self.source.write_bytes(json.dumps(scope).encode())
        self.argv = ["program-fixture", "--executable", str(EXE), "--library", LIBRARY,
                     "--output", str(self.output), "--grant", str(self.source), "--confirm-nonvolatile"]
        if consent:
            self.argv.append("--acknowledge-traceability-loss")
        for key in ("model", "physical_unit", *budget.PROGRAM_FIELDS):
            self.argv.extend(("--" + key.replace("_", "-"), scope[key]))
        self.args = hil.parser(program_fixture=True).parse_args(self.argv)

    def verify(self):
        return hil.check_grant(self.source.read_bytes(), self.args)

    def recorded_visit(self):
        visit, = json.loads(self.ledger.read_bytes())["units"]["fake1"]["visits"]
        return visit

    def visit(self):
        visit = self.recorded_visit()
        self.assertFalse(visit["closed"])
        self.assertIsNone(visit["program"])
        self.assertEqual(visit["charged"], visit["cost"]["reserve"])
        with self.assertRaisesRegex(ValueError, "outstanding"):
            budget.preview(self.ledger, visit["grant"]["scope"])
        return visit

    def execute(self, **kw):
        result = asyncio.run(program.run_fixture(self.args, self.verify, **kw))
        self.assertEqual(result, json.loads((self.output / "result.json").read_bytes()))
        self.assertEqual(result["physical"], "NOT RUN")
        self.assertEqual(result["visit"], self.visit()["id"])
        return result

    def command(self, *extra):
        return subprocess.run([sys.executable, "-B", ROOT / "tools/hil_tmp11x_runner.py", *self.argv, *extra],
                              capture_output=True, timeout=20)

    def pair(self, **kw):
        self.args.restore_after_reload = True
        result = asyncio.run(program.run_fixture(self.args, self.verify, **kw))
        visit = self.recorded_visit()
        self.assertEqual(result, json.loads((self.output / "result.json").read_bytes()))
        self.assertEqual(result["physical"], "NOT RUN")
        self.assertEqual(result["visit"], visit["id"])
        self.assertEqual(result["ok"], visit["closed"])
        self.assertEqual(result["closed"], visit["closed"])
        return result, visit

    def validate(self, result, events):
        return program._check_result(runner.Reply(**result["result"]), result["steps"][-1]["reply"],
                                     "TMP117", {"2": 1200, "8": 42330}, self.visit()["before"], events)


class ProgramRestart(ProgramFixture):
    def prepare(self, **kw):
        super().prepare(**kw)
        self.args.restart_before_reload = True

    def test_controller_epochs_and_restoration(self):
        for model in sorted(hil.MODELS):
            self.prepare(model=model, program_words="1:2044,2:0,7:65535,8:123",
                         restore_words="1:1024,2:0,7:13107,8:17476", cycle_budget="1:4,2:4,7:4,8:4")
            result, visit = self.pair()
            self.assertTrue(result["closed"])
            original = visit["journal"]["program"]
            restored = visit["journal"]["restore"]
            boot = result["program_finish"]["restart"]
            self.assertEqual(original["restart"], boot)
            self.assertEqual(boot["id"], "null")
            self.assertEqual(boot["result_req"], str(original["terminal"]["result_request"]))
            self.assertEqual(int(boot["session"]), int(original["session"]) % program.U64_MAX + 1)
            self.assertEqual(boot["session"], restored["session"])
            self.assertEqual((original["token"], restored["token"]), (1, 1))
            self.assertEqual(original["reload"]["token"], boot["restart_req"])
            self.assertEqual(original["reload"]["guard_at"], "18")
            self.assertEqual(original["reload"]["checked"], "386")
            self.assertEqual(original["terminal"]["skipped"], 4)
            self.assertEqual(restored["reload"]["token"], "1")
            self.assertEqual(visit["charged"], {"1": 2, "2": 0, "7": 2, "8": 2})
            self.assertEqual(budget.preview(self.ledger, visit["grant"]["scope"])["spent"]["8"], 2)

    def test_opt_in_and_skipped_session(self):
        self.prepare()
        self.assertNotEqual(self.command("--restart-before-reload").returncode, 0)
        self.assertFalse(self.output.exists())
        result = self.command("--restart-before-reload", "--restore-after-reload")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(json.loads(result.stdout)["restore_finish"]["after"]["writes"], 4)
        self.prepare(program_words="2:0,8:17476")
        result, visit = self.pair()
        self.assertTrue(visit["closed"])
        self.assertNotIn("restart", result["program_finish"])
        self.assertNotIn("restart_request", visit["journal"]["program"])

    def test_interrupted_job_only_verifies(self):
        for timeout, cancel in ((53, None), (1000, 11)):
            self.prepare()
            self.args.job_timeout_ms = timeout
            self.args.cancel_after_steps = cancel
            result, visit = self.pair()
            self.assertFalse(result["ok"])
            self.assertNotIn("restoration", result)
            entry = visit["journal"]["program"]
            self.assertEqual(entry["terminal"]["status"], "CANCELLED" if cancel else "OPERATION_TIMEOUT")
            self.assertEqual(entry["terminal"]["failed"], 4)
            self.assertEqual(entry["terminal"]["power_cycle_required"], not cancel)
            self.assertEqual(entry["reload"]["checked"], "4")
            self.assertEqual(entry["reload"]["readback_2"], "1200")
            self.assertEqual(result["program_finish"]["writes"], 0)
            self.assertEqual(entry["writes"][-1]["after"], {"15": 279, "5": 4369, "6": 8738, "8": 17476})
            self.assertEqual(entry["interrupted_after"]["2"], 1200)
            self.visit()

    def test_inconsistent_restart_evidence(self):
        self.prepare()
        job, visit = self.pair()
        finish = job["program_finish"]
        reply = runner.Reply(**deepcopy(finish["reload"]))
        reply.rows[1].update(pending_high="1", first_source="9", first_at="130", first_mode="1",
                             first_generation="0")
        with self.assertRaises(runner.ProtocolError):
            program._check_reload(reply, job, "TMP117", finish["cycle"], 4, restart=finish["restart"])
        entry = visit["journal"]["program"]
        entry["restart_request"] = 1
        entry["restart"]["restart_req"] = entry["reload"]["token"] = "1"
        visit["program"]["journal_sha256"] = budget.digest(budget.encoded(entry))
        with self.assertRaisesRegex(ValueError, "restart"):
            budget._completed_charges(visit, visit["grant"]["scope"], budget._load(self.ledger)["fake1"])

    def test_short_reads_after_restart(self):
        for read in (20, 21, 22, 23, 24, 33):
            with self.subTest(read=read):
                self.prepare()
                result, visit = self.pair(short_at=read)
                self.assertNotIn("restoration", result)
                self.visit()
                entry = visit["journal"]["program"]
                self.assertEqual(entry["restart"]["restore_status"], "OK")
                if 21 <= read <= 24:
                    self.assertEqual(entry["reload"]["failed_ptr"], ("15", "4", "2", "8")[read - 21])
                    self.assertEqual(entry["reload"]["checked"], "4" if read == 24 else "0")
                    self.assertEqual(entry["reload"]["eeprom_unsafe"], "1")

    def test_untrusted_boot_never_reaches_idle(self):
        receive = runner.FixtureSession._receive
        send = runner.FixtureSession._send
        for change in ("session", "id", "result_req", "restart_req", "restore_status", "eeprom_unsafe", "grant"):
            self.prepare()
            sent = []

            async def altered(session):
                row = await receive(session)
                if row["type"] == "session" and "restart_req" in row:
                    if change == "grant":
                        self.source.write_bytes(self.source.read_bytes() + b"\n")
                    else:
                        row[change] = "279" if change == "id" else "0"
                return row

            async def track(session, frame):
                sent.append(frame)
                await send(session, frame)

            with self.subTest(change=change), patch.object(runner.FixtureSession, "_receive", altered), \
                    patch.object(runner.FixtureSession, "_send", track), self.assertRaises(ValueError):
                self.pair()
            self.assertTrue(any(b" fixture-restart " in f for f in sent))
            self.assertFalse(any(b" program-idle " in f for f in sent))
            entry = self.visit()["journal"]["program"]
            self.assertIn("restart_request", entry)
            self.assertNotIn("restart", entry)


class ProgramPair(ProgramFixture):
    def test_paired_cli_and_reload_evidence(self):
        self.prepare()
        completed = self.command("--restore-after-reload")
        self.assertEqual(completed.returncode, 0, completed.stderr)
        result = json.loads(completed.stdout)
        self.assertTrue(result["closed"])
        visit = self.recorded_visit()
        self.assertEqual(visit["charged"], {"2": 2, "8": 2})
        self.assertEqual(visit["before"]["8"], visit["restore"]["after"]["8"])
        self.assertEqual(visit["before_restore"]["8"], 42330)
        self.assertEqual(visit["before_restore"], visit["program"]["after"])
        self.assertEqual(result["restore_finish"]["after"]["reads"], 66)
        self.assertEqual(result["restore_finish"]["after"]["writes"], 8)
        for phase, token, raw in (("program", "1", "42330"), ("restore", "2", "17476")):
            finish = result[phase + "_finish"]
            cycle = finish["cycle"]
            self.assertEqual(cycle["token"], token)
            self.assertEqual(cycle["simulated"], "1")
            end = finish["reload"]["terminal"]
            self.assertEqual((end["token"], end["cycle_req"], end["readback_8"]), (token, cycle["req"], raw))
            self.assertEqual((end["checked"], end["mismatched"], end["reloaded_locked"]), ("260", "0", "1"))
        with self.assertRaisesRegex(ValueError, "insufficient"):
            budget.preview(self.ledger, visit["grant"]["scope"])

    def test_exit_at_each_possible_location(self):
        for phase, token in (("program", "1"), ("restore", "2")):
            for step, ptr in ((11, 2), (19, 8)):
                for after in (False, True):
                    with self.subTest(phase=phase, ptr=ptr, after=after):
                        self.prepare()
                        self.args.restore_after_reload = True
                        child = multiprocessing.get_context("spawn").Process(
                            target=lose_process, args=(self.args, token, step, after))
                        child.start()
                        child.join(20)
                        if child.is_alive():
                            child.terminate()
                            child.join()
                        self.assertEqual(child.exitcode, 17)
                        visit = self.recorded_visit()
                        self.assertFalse(visit["closed"])
                        self.assertEqual(visit["charged"], {"2": 2, "8": 2})
                        self.assertIsNone(visit[phase])
                        entry = visit["journal"][phase]
                        self.assertIsNone(entry["terminal"])
                        self.assertEqual(entry["token"], int(token))
                        w = entry["writes"][-1]
                        self.assertEqual((w["kind"], w["pointer"], w["step"]), ("location", ptr, step))
                        self.assertEqual(w["request"], entry["admission_request"] + 2 * step)
                        self.assertEqual(w["before"], {"15": 279, "5": 4369, "6": 8738,
                                                       "8": 17476 if phase == "program" else 42330})
                        self.assertIsNone(w["observed"])
                        self.assertIsNone(w["after"])
                        self.assertTrue(all(i["observed"]["transfer"] for i in entry["writes"][:-1]))
                        with self.assertRaisesRegex(ValueError, "outstanding"):
                            budget.preview(self.ledger, visit["grant"]["scope"])

    def test_changed_journal_stops_dispatch(self):
        self.prepare()
        send = runner.FixtureSession._send
        polls = 0

        async def change(session, frame):
            nonlocal polls
            if b" job program-step " in frame:
                polls += 1
                if polls == 11:
                    units = budget._load(self.ledger)
                    entry = units["fake1"]["visits"][0]["journal"]["program"]
                    entry["writes"][-1]["before"]["8"] += 1
                    budget._publish(self.ledger, units)
            await send(session, frame)

        with patch.object(runner.FixtureSession, "_send", change):
            result = self.execute()
        self.assertIn("journal changed", result["stopped"])
        self.assertEqual((polls, result["plan"]["failed"]), (11, 4))
        visit = self.visit()
        self.assertIsNone(visit["journal"]["program"]["terminal"])

    def test_completed_history_and_new_epoch(self):
        self.prepare(cycle_budget="2:4,8:4")
        _, visit = self.pair()
        scope = visit["grant"]["scope"]
        self.assertEqual(budget.preview(self.ledger, scope)["spent"]["2"], 2)
        first = self.ledger
        self.prepare(cycle_budget="2:4,8:4")
        _, other = self.pair()
        self.assertEqual(other["before"], visit["before"])
        self.assertNotEqual(other["id"], visit["id"])
        self.assertNotEqual(other["journal"]["program"]["session"], visit["journal"]["program"]["session"])
        original = budget._load(first)
        for change in ("drop", "swap", "postimage", "tick"):
            units = deepcopy(original)
            saved = units["fake1"]["visits"][0]
            if change == "drop":
                del saved["journal"]
            elif change == "swap":
                saved["journal"] = other["journal"]
            elif change == "postimage":
                saved["journal"]["program"]["writes"][2]["after"]["8"] += 1
            else:
                saved["journal"]["restore"]["terminal"]["last_possible_write_ms"] += 1
            budget._publish(first, units)
            with self.subTest(change=change), self.assertRaisesRegex(ValueError, "journal"):
                budget.preview(first, scope)

    def test_lost_postimage_retains_reload(self):
        self.prepare()
        send = runner.FixtureSession._send
        reloaded = False

        async def disconnect(session, frame):
            nonlocal reloaded
            if b" program-reload " in frame:
                reloaded = True
            if b" power-on-image " in frame and reloaded:
                raise ConnectionError("lost capture")
            await send(session, frame)

        with patch.object(runner.FixtureSession, "_send", disconnect), self.assertRaises(ConnectionError):
            self.pair()
        entry = self.visit()["journal"]["program"]
        self.assertEqual(entry["reload"]["checked"], "260")
        self.assertIsNone(entry["writes"][-1]["after"])

    def test_pair_on_all_models_and_verified_skips(self):
        for model in sorted(hil.MODELS):
            self.prepare(model=model, program_words="1:2044,2:0,3:32768,5:0,6:65535,7:65534,8:123",
                         restore_words="1:1024,2:0,3:0,5:4369,6:8738,7:13107,8:17476",
                         cycle_budget="1:2,2:2,3:2,5:2,6:2,7:2,8:2")
            result, visit = self.pair()
            self.assertTrue(result["closed"])
            for phase in ("program", "restore"):
                self.assertEqual(visit[phase]["issued"], 490)
                self.assertEqual(visit[phase]["skipped"], 4)
                end = result[phase + "_finish"]["reload"]["terminal"]
                self.assertEqual(end["route_may_clear"], "57344")
                self.assertNotIn("readback_2", end)
                self.assertEqual(end["readback_7"], "65534" if phase == "program" else "13107")
                entry = visit["journal"][phase]
                job = result if phase == "program" else result["restoration"]
                self.assertEqual(entry["session"], job["admission"]["session"])
                self.assertEqual(entry["reload"], end)
                history = entry["terminal"]
                self.assertEqual(history["issued"], 490)
                self.assertEqual(history["last_possible_write_ms"], int(job["result"]["terminal"]["last_possible_write_ms"]))
                self.assertEqual(history["unlock"], dict(status="OK", detail=0))
                data = [5, 6, 7, 8] if model.startswith("TMP116") else [5, 6, 8]
                self.assertEqual([o["pointer"] for o in history["originals"]], [15, *data, 4])
                self.assertEqual(history["originals"][0]["revision_valid"], 7 not in data)
                self.assertEqual([w["pointer"] for w in entry["writes"]], [1, 4, 1, 3, 5, 6, 7, 8])
                before = visit["before" if phase == "program" else "before_restore"]
                for w in entry["writes"][2:]:
                    self.assertEqual(w["kind"], "location")
                    self.assertTrue(w["observed"]["transfer"])
                    self.assertEqual(w["request"], int(job["steps"][w["step"] - 1]["reply"]["req"]))
                    self.assertEqual(w["target"], history["words"][str(w["pointer"])])
                    for label, image in (("before", before), ("after", visit[phase]["after"])):
                        self.assertEqual(w[label], {str(p): image[str(p)] for p in (15, *data)})
            self.assertEqual(visit["charged"]["2"], 0)
            self.assertEqual(sum(visit["charged"].values()), 12)
        finish = result["program_finish"]
        reply = runner.Reply(**deepcopy(finish["reload"]))
        reply.terminal["readback_1"] = str(0x0ffc)  # Stored bits still match 0x07fc.
        with self.assertRaisesRegex(runner.ProtocolError, "one-shot"):
            program._check_reload(reply, result, model, finish["cycle"], 8)
        for value in ("null", "0", finish["reload"]["terminal"]["guard_at"]):
            reply = runner.Reply(**deepcopy(finish["reload"]))
            reply.rows[1]["last_config_at"] = value
            with self.assertRaises(runner.ProtocolError):
                program._check_reload(reply, result, model, finish["cycle"], 8)
        reply = runner.Reply(**deepcopy(finish["reload"]))
        reply.rows[1]["therm_high"] = "1"
        with self.assertRaisesRegex(runner.ProtocolError, "therm_high"):
            program._check_reload(reply, result, model, finish["cycle"], 8)
        self.prepare(program_words="2:0,8:17476")
        result, visit = self.pair()
        self.assertTrue(result["closed"])
        self.assertEqual(visit["charged"], {"2": 0, "8": 0})
        for phase in ("program", "restore"):
            self.assertNotIn("cycle", result[phase + "_finish"])
            self.assertEqual(result[phase + "_finish"]["after"]["writes"], 0)
            self.assertEqual(visit["journal"][phase]["writes"], [])

    def test_interrupted_pair_keeps_hold(self):
        for read in (19, 20, 21, 22, 23, 24, 33, 42, 52, 53, 57, 66):
            with self.subTest(read=read):
                self.prepare()
                result, visit = self.pair(short_at=read)
                self.assertFalse(visit["closed"])
                self.assertEqual(visit["charged"], {"2": 2, "8": 2})
                self.assertIsNone(visit["restore"])
                self.assertEqual(visit["program"] is None, read <= 33)
                self.assertEqual("restoration" in result, read > 42)
                if read in (24, 57):
                    phase = "program" if read == 24 else "restore"
                    finish = result[phase + "_finish"]
                    end = finish["reload"]["terminal"]
                    self.assertEqual(visit["journal"][phase]["reload"], end)
                    self.assertIsNone(visit["journal"][phase]["writes"][-1]["after"])
                    self.assertEqual((end["failed_ptr"], end["checked"], end["eeprom_unsafe"]), ("8", "4", "1"))
                    self.assertNotIn("readback_8", end)
                if read in (20, 53):
                    self.assertNotIn("cycle", result["program_finish" if read == 20 else "restore_finish"])
                with self.assertRaisesRegex(ValueError, "outstanding"):
                    budget.preview(self.ledger, visit["grant"]["scope"])

    def test_complete_mismatch_records_words_without_restoring(self):
        self.prepare()
        request = runner.FixtureSession._request

        async def old_word(session, command, *args, **kw):
            reply = await request(session, command, *args, **kw)
            if command == "program-reload":
                reply.terminal.update(readback_8="17476", mismatched="256", status="CONFIG_MISMATCH", detail="256")
            elif command == "power-on-image":
                reply.rows[-1]["raw"] = "17476"
            return reply

        with patch.object(runner.FixtureSession, "_request", old_word):
            result, visit = self.pair()
        self.assertFalse(result["ok"])
        self.assertNotIn("restoration", result)
        self.assertIsNone(visit["program"])
        self.assertEqual(visit["charged"], {"2": 2, "8": 2})
        entry = visit["journal"]["program"]
        self.assertEqual(entry["reload"]["mismatched"], "256")
        self.assertEqual(entry["writes"][-1]["after"]["8"], 17476)

    def test_corrupted_reload_evidence(self):
        self.prepare()
        result, _ = self.pair()
        finish = result["program_finish"]
        for index, key, value in ((0, "issued", "4"), (0, "target_8", "0"), (0, "last_possible_write_ms", "0"),
                                  (1, "last_config_source", "8"), (-1, "cycle_req", "1"), (-1, "checked", "4"),
                                  (-1, "readback_8", "0"), (-1, "readback_7", "0"), (-1, "guard_raw", "32768"),
                                  (-1, "guard_at", "0"), (-1, "guard_at", result["result"]["rows"][0]["last_at"]),
                                  (-1, "eeprom_unsafe", "1"), (-1, "mismatched", "4"), (-1, "failed_ptr", "8")):
            reply = runner.Reply(**deepcopy(finish["reload"]))
            (reply.terminal if index == -1 else reply.rows[index])[key] = value
            with self.subTest(key=key), self.assertRaises(runner.ProtocolError):
                program._check_reload(reply, result, "TMP117", finish["cycle"], 4)
        reply = runner.Reply(**deepcopy(finish["reload"]))
        reply.terminal.update(readback_8="0", mismatched="256", status="CONFIG_MISMATCH", detail="256")
        self.assertFalse(program._check_reload(reply, result, "TMP117", finish["cycle"], 4))

    def test_renew_authority_before_each_cycle_and_restoration(self):
        send = runner.FixtureSession._send
        for boundary in ("first cycle", "second cycle", "restore", "lost reply"):
            self.prepare()
            starts = cycles = 0

            async def intercept(session, frame):
                nonlocal starts, cycles
                if b" job start program " in frame:
                    starts += 1
                    if starts == 2:
                        self.assertEqual(self.recorded_visit()["before_restore"]["8"], 42330)
                if b" fixture-power-cycle " in frame:
                    cycles += 1
                await send(session, frame)
                if b" program-idle " in frame and boundary == ("first cycle" if starts == 1 else "second cycle"):
                    self.source.write_bytes(self.source.read_bytes() + b"\n")
                if starts == 2 and b" job program-step " in frame and boundary == "restore":
                    units = budget._load(self.ledger)
                    units["fake1"]["visits"][-1]["charged"]["8"] = 1
                    budget._publish(self.ledger, units)
                if b" fixture-power-cycle " in frame and boundary == "lost reply":
                    raise ConnectionError("lost reply")

            with patch.object(runner.FixtureSession, "_send", intercept):
                if boundary == "restore":
                    result, visit = self.pair()
                    self.assertIn("reservation", result["restoration"]["stopped"])
                    self.assertIsNone(visit["restore"])
                else:
                    with self.assertRaises(ConnectionError if boundary == "lost reply" else ValueError):
                        self.pair()
                    self.assertFalse(self.recorded_visit()["closed"])
                    self.assertEqual(self.recorded_visit()["charged"], {"2": 2, "8": 2})
            self.assertEqual(starts, 1 if boundary in ("first cycle", "lost reply") else 2)
            self.assertEqual(cycles, 0 if boundary == "first cycle" else 1)


class Program(ProgramFixture):
    def test_cli_and_grant_formats(self):
        for fmt in ("json", "key-value", "prose"):
            self.prepare()
            if fmt == "key-value":
                self.source.write_text("\n".join(f"{key}={value}" for key, value in SCOPE.items()))
            if fmt == "prose":
                self.source.write_bytes(b"Rehearse both fake1 locations and their restoration over native pipes.")
                review = dict(grant_sha256=sha256(self.source.read_bytes()).hexdigest(), scope=SCOPE,
                              note="Native fixture only", bus_hz=100000, poll_ready=False, trial_cycle=None)
                review.update({key: SCOPE[key] for key in ("physical_unit", *budget.PROGRAM_FIELDS)})
                path = self.root / "review"
                path.write_bytes(json.dumps(review).encode())
                self.argv.extend(("--grant-interpretation", str(path)))
            completed = self.command()
            self.assertEqual(completed.returncode, 0, (completed.stdout, completed.stderr))
            result = json.loads(completed.stdout)
            self.assertEqual(result["plan"], dict(selected=260, skipped=0, issued=260, failed=0, completed=260,
                                                  ambiguous=0, awaiting_reload=True, power_cycle_required=False))
            self.assertEqual(self.visit()["charged"], {"2": 2, "8": 2})
            self.assertEqual(self.command().returncode, 2)  # Cannot reopen a previous output directory.

    def test_all_models_and_full_selection(self):
        for model in sorted(hil.MODELS):
            self.prepare(model=model, program_words="1:2044,2:32767,3:32768,5:0,6:65535,7:65534,8:123",
                         restore_words="1:1024,2:0,3:0,5:4369,6:8738,7:13107,8:17476",
                         cycle_budget="1:2,2:2,3:2,5:2,6:2,7:2,8:2")
            result = self.execute()
            self.assertTrue(result["ok"])
            self.assertEqual(result["plan"]["completed"], 494)
            self.assertEqual(result["result"]["terminal"]["shadows"], "4" if model.startswith("TMP116") else "3")
            self.assertEqual(result["steps"][-1]["writes"], 9)

    def test_skips_and_offset(self):
        self.prepare(consent=False, campaigns="observe,nonvolatile,power-cycle", program_words="2:0,7:65535",
                     restore_words="2:0,7:13107", cycle_budget="2:2,7:2")
        result = self.execute()
        self.assertEqual((result["plan"]["skipped"], result["plan"]["issued"]), (4, 128))
        self.prepare(program_words="8:17476", restore_words="8:17476", cycle_budget="8:2")
        result = self.execute()
        self.assertEqual(result["plan"]["skipped"], 256)
        self.assertEqual(result["steps"][-1]["writes"], 0)
        self.assertFalse(result["plan"]["awaiting_reload"])

    def test_preflight_refusals(self):
        self.prepare()
        self.argv.remove("--confirm-nonvolatile")
        self.assertEqual(self.command().returncode, 2)
        self.assertEqual(self.command("--confirm-non").returncode, 2)
        self.assertFalse(self.output.exists())
        for change in (dict(consent=False), dict(campaigns="observe,nonvolatile,power-cycle"),
                       dict(cycle_budget="2:1,8:2"), dict(exclusive="no"), dict(port="COM1")):
            self.prepare(**change)
            with patch.object(program, "compiled_fixture") as launch, self.assertRaises(ValueError):
                self.execute()
            launch.assert_not_called()
        self.prepare(restore_words="2:1,8:17476")
        with self.assertRaisesRegex(ValueError, "restoration differs"):
            self.execute()
        self.assertFalse(json.loads(self.ledger.read_bytes())["units"]["fake1"]["visits"])
        self.prepare()
        with self.assertRaisesRegex(ValueError, "incomplete PROGRAM preimage"):
            self.execute(short_at=5)

    def test_inverted_therm_profile_precedes_reservation(self):
        for program_words, restore_words in (("1:1040,2:0,3:1", "1:1024,2:0,3:0"),
                                             ("1:1024,2:0,3:0", "1:1040,2:0,3:1")):
            self.prepare(consent=False, program_words=program_words, restore_words=restore_words,
                         cycle_budget="1:2,2:2,3:2")
            with self.assertRaisesRegex(ValueError, "THERM"):
                self.execute()
            self.assertFalse(self.output.exists())

    def test_partial_originals_and_idle_failure(self):
        self.prepare()
        result = self.execute(short_at=12)
        self.assertEqual(result["result"]["terminal"]["failed_ptr"], "6")
        self.assertEqual(result["steps"][-1]["writes"], 0)
        self.prepare()
        result = self.execute(short_at=15)
        op = result["result"]["rows"][0]
        self.assertEqual(op["possible_cleared"], "57344")
        op["possible_cleared"] = "0"
        with self.assertRaisesRegex(runner.ProtocolError, "possible_cleared"):
            self.validate(result, "RRRRRWR")
        self.prepare()
        result = self.execute(short_at=19)
        self.assertEqual(result["result"]["rows"][0]["op_status"], "I2C_SHORT_TRANSFER")
        self.assertEqual((result["plan"]["completed"], result["plan"]["failed"]), (4, 256))
        self.assertFalse(result["plan"]["awaiting_reload"])

    def test_deadlines_preserve_timed_idle(self):
        for ms, issued, completed, power, idle in ((2, 0, 0, False, False), (53, 4, 0, True, False),
                                                   (54, 4, 4, False, False), (67, 260, 4, True, False),
                                                   (68, 260, 260, False, True)):
            self.prepare()
            self.args.job_timeout_ms = ms
            result = self.execute()
            self.assertEqual(result["result"]["rows"][0]["op_status"], "OPERATION_TIMEOUT")
            plan = result["plan"]
            history = self.visit()["journal"]["program"]["terminal"]
            self.assertEqual(history["status"], "OPERATION_TIMEOUT")
            self.assertEqual({key: history[key] for key in plan}, plan)
            self.assertEqual((plan["issued"], plan["completed"], plan["power_cycle_required"],
                              plan["awaiting_reload"]), (issued, completed, power, idle))
            if ms == 54:
                taken = result["result"]
                taken["rows"][0]["last_at"] = taken["terminal"]["last_possible_write_ms"]
                with self.assertRaisesRegex(runner.ProtocolError, "programming wait"):
                    self.validate(result, "RRRRRWRRWRWR")

    def test_refused_next_write_requires_completed_prefix(self):
        self.prepare()
        self.args.cancel_after_steps = 18
        result = self.execute()
        # Replace cancellation after the first idle proof with a callback
        # refusing the next word. No new physical transfer can be reported.
        op = result["result"]["rows"][0]
        result["steps"][-1]["reply"].update(status="I2C_NOT_STARTED")
        op.update(op_status="I2C_NOT_STARTED", callbacks="13", target_attempts="12",
                  write_refused_detail="0", last_raw="null")
        for key in ("last_ptr", "last_at", "last_cleared", "last_trust", "last_generation", "last_startup_proven"):
            del op[key]
        terminal = result["result"]["terminal"]
        terminal.update(failed="256")
        self.assertEqual(self.validate(result, "RRRRRWRRWRWR")["completed"], 4)
        terminal.update(completed="0", failed="260")
        with self.assertRaisesRegex(runner.ProtocolError, "location masks"):
            self.validate(result, "RRRRRWRRWRWR")

    def test_lost_location_acknowledgement(self):
        self.prepare()
        self.args.cancel_after_steps = 11
        result = self.execute()
        result["steps"][-1]["reply"].update(status="I2C_TIMEOUT", detail="-17")
        result["result"]["rows"][0].update(op_status="I2C_TIMEOUT", op_detail="-17",
                                          last_physical_status="I2C_TIMEOUT", last_detail="-17")
        terminal = result["result"]["terminal"]
        terminal.update(ambiguous="4", power_cycle_required="1")
        self.assertEqual(self.validate(result, "RRRRRWRRWRW")["ambiguous"], 4)
        for key in ("ambiguous", "power_cycle_required"):
            old = terminal[key]
            terminal[key] = "0"
            with self.assertRaises(runner.ProtocolError):
                self.validate(result, "RRRRRWRRWRW")
            terminal[key] = old

    def test_changed_scope_or_reservation_stops_before_next_step(self):
        send = runner.FixtureSession._send
        for change in ("grant", "reservation", "loss"):
            self.prepare()
            steps = 0

            async def intercept(session, frame):
                nonlocal steps
                if b" job start program " in frame:
                    self.assertEqual(self.visit()["before"]["8"], 17476)
                if b" job program-step " in frame:
                    steps += 1
                    if steps == 11:
                        if change == "grant":
                            self.source.write_bytes(self.source.read_bytes() + b"\n")
                        elif change == "reservation":
                            self.ledger.with_name(self.ledger.name + ".lock").touch()
                        else:
                            await send(session, frame)
                            raise ConnectionError("lost reply")
                await send(session, frame)

            with patch.object(runner.FixtureSession, "_send", intercept):
                if change == "loss":
                    with self.assertRaises(ConnectionError):
                        self.execute()
                    self.assertFalse((self.output / "result.json").exists())
                    self.visit()
                else:
                    result = asyncio.run(program.run_fixture(self.args, self.verify))
                    self.assertTrue(result["stopped"])
                    self.assertEqual(result["result"]["rows"][0]["op_status"], "CANCELLED")
                    self.assertEqual(result["plan"]["failed"], 4)
            self.assertEqual(steps, 11)

    def test_stale_counters_stop_before_next_poll(self):
        receive = runner.FixtureSession._receive
        for stale in (10, 11, 18, 19):
            self.prepare()
            polls = 0

            async def altered(session):
                nonlocal polls
                row = await receive(session)
                if row["cmd"] == "job" and row.get("status") == "IN_PROGRESS":
                    polls += 1
                if row["cmd"] == "xfer" and polls == stale:
                    if stale in (10, 18):
                        row["reads"] = row["pointer_writes"] = str(int(row["reads"]) - 1)
                    else:
                        row["data_writes"] = str(int(row["data_writes"]) - 1)
                return row

            with self.subTest(stale=stale):
                with patch.object(runner.FixtureSession, "_receive", altered), self.assertRaises(runner.ProtocolError):
                    self.execute()
                self.assertEqual(polls, stale)
                writes = self.visit()["journal"]["program"]["writes"]
                self.assertEqual(len(writes), 2 + int(stale >= 11) + int(stale >= 19))
                if stale in (11, 19):
                    self.assertIsNone(writes[-1]["observed"])

    def test_bad_step_stops_dispatch_and_holds_both_charges(self):
        receive = runner.FixtureSession._receive
        for fault in ("token", "extra_read", "early_write"):
            self.prepare()
            polls = 0

            async def altered(session):
                nonlocal polls
                row = await receive(session)
                if row["cmd"] == "job" and row.get("status") == "IN_PROGRESS":
                    polls += 1
                    if fault == "token":
                        row["token"] = "2"
                if row["cmd"] == "xfer" and polls:
                    if fault == "extra_read":
                        row.update(reads="11", pointer_writes="11")
                    elif fault == "early_write":
                        row.update(reads="9", pointer_writes="9", data_writes="1")
                return row

            with patch.object(runner.FixtureSession, "_receive", altered), self.assertRaises(runner.ProtocolError):
                self.execute()
            self.assertEqual(polls, 1)
            self.assertFalse((self.output / "result.json").exists())
            self.assertEqual(self.visit()["charged"], {"2": 2, "8": 2})

    def test_corrupted_success_never_establishes_completion(self):
        self.prepare()
        result = self.execute()
        for index, key, value in ((0, "token", "2"), (0, "callbacks", "13"), (0, "last_raw", "0"),
                                  (0, "last_cleared", "57344"),
                                  (0, "last_at", "181"), (1, "raw", "4375"), (2, "ptr", "7"),
                                  (3, "raw", "0"), (5, "unlocked", "1"), (-1, "target_8", "0"),
                                  (-1, "target_7", "0"), (-1, "selected", "4"), (-1, "issued", "4"),
                                  (-1, "completed", "4"), (-1, "ambiguous", "4"), (-1, "failed", "4"),
                                  (-1, "skipped", "4"), (-1, "unlock_status", "null"),
                                  (-1, "power_cycle_required", "1"), (-1, "awaiting_reload", "0")):
            altered = deepcopy(result)
            reply = altered["result"]
            (reply["terminal"] if index == -1 else reply["rows"][index])[key] = value
            with self.subTest(key=key), self.assertRaises(runner.ProtocolError):
                self.validate(altered, "RRRRRWRRWRWRWR")


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
