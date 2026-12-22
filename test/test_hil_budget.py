"""Host-only programming grants, paired reservations and interrupted writers."""

import contextlib
from hashlib import sha256
import io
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
from hil_tmp11x_program import _selection
import hil_tmp11x_serial as hil


UNIT = "breakout-17"
PRIOR = dict.fromkeys(("1", "2", "3", "5", "6", "7", "8"), 0)
BEFORE = {"15": 0x0117, "4": 0, "1": 0x6220, "2": 1000, "3": 500,
          "5": 100, "6": 101, "7": 102, "8": 103}
AFTER = {**BEFORE, "1": 0x0220, "2": 1200, "8": 0}
SCOPE = dict(fixture="bench", port="COM17", model="TMP117", address="0x48", route="direct", peers="none",
             campaigns="observe,nonvolatile,power-cycle,traceability-loss", exclusive="yes", physical_unit=UNIT,
             program_words="2:1200,8:0", restore_words="2:1000,8:103", cycle_budget="2:2,8:2", reload="power-cycle")
MASK = (1 << 2) | (1 << 8)
RESET = dict(SCOPE, address="0x4B", participants="75", reload="general-call-reset",
             campaigns="observe,nonvolatile,general-call-reset,traceability-loss")


def selection(scope):
    argv = ["program-budget", "--bus-hz", "100000"]
    for key in ("fixture", "port", "model", "address", "route", "peers", "physical_unit",
                "program_words", "restore_words", "cycle_budget", "reload"):
        argv.extend(("--" + key.replace("_", "-"), scope[key]))
    if "participants" in scope:
        argv.extend(("--participants", scope["participants"]))
    return argv


def reserve_then_exit(path, grant, barrier):
    barrier.wait(timeout=15)
    try:
        budget.reserve(path, grant, BEFORE)
    except FileExistsError:
        return
    except ValueError as exc:
        if "outstanding" not in str(exc):
            raise
        return
    os._exit(17)  # Lose the runner immediately after reservation, before recording a result.


class ProgrammingBudget(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.ledger = self.root / "cycles.json"
        self.source = self.root / "scope"
        self.source.write_bytes(json.dumps(SCOPE).encode())
        self.files = ["--ledger", str(self.ledger), "--grant", str(self.source)]
        budget.enroll(self.ledger, UNIT, "TMP117", PRIOR)
        self.grant = self.checked()

    def checked(self, **changes):
        fields = {**SCOPE, **changes}
        args = hil.parser(budget_only=True).parse_args(selection(fields) + self.files)
        return hil.check_grant(json.dumps(fields).encode(), args)

    def visit(self):
        return json.loads(self.ledger.read_bytes())["units"][UNIT]["visits"][-1]

    def test_one_shot_cannot_authorize_or_close_a_reservation(self):
        initial = self.ledger.read_bytes()
        with self.assertRaisesRegex(ValueError, "one-shot"):
            budget.reserve(self.ledger, self.grant, {**BEFORE, "1": 0x0e20})
        self.assertEqual(self.ledger.read_bytes(), initial)
        token = budget.reserve(self.ledger, self.grant, {**BEFORE, "1": 0x0620})
        reserved = self.ledger.read_bytes()
        with self.assertRaisesRegex(ValueError, "one-shot"):
            self.record(token, after={**AFTER, "1": 0x0e20})
        self.assertEqual(self.ledger.read_bytes(), reserved)

    def test_partial_therm_uses_signed_captured_limits_before_debit(self):
        initial = self.ledger.read_bytes()
        for high, target in ((1000, 499), (1000, 65535), (499, 1000)):
            grant = self.checked(program_words=f"2:{target}", restore_words=f"2:{high}", cycle_budget="2:2")
            with self.subTest(high=high, target=target), self.assertRaisesRegex(ValueError, "THERM"):
                budget.reserve(self.ledger, grant, {**BEFORE, "1": 1040, "2": high})
            self.assertEqual(self.ledger.read_bytes(), initial)
        # ALERT permits crossed thresholds.
        grant = self.checked(program_words="2:499", restore_words="2:1000", cycle_budget="2:2")
        budget.reserve(self.ledger, grant, BEFORE)

    def test_partial_therm_keeps_unselected_high(self):
        before = {**BEFORE, "1": 1024}
        grant = self.checked(program_words="1:1040,3:1", restore_words="1:1024,3:500", cycle_budget="1:2,3:2")
        budget.reserve(self.ledger, grant, before)
        self.assertEqual(_selection("TMP117", {"1": 1040, "3": 1}, before)[:7],
                         ("3", "shutdown", "0", "1", "1", "1000", "therm"))

    def record(self, token, phase="program", **changes):
        result = dict(issued=MASK, skipped=0, failed=0, ambiguous=0, after=AFTER if phase == "program" else BEFORE)
        budget.reconcile(self.ledger, self.grant, token, phase, **{**result, **changes})

    def test_preview_reads_only(self):
        old = self.ledger.read_bytes()
        command = [sys.executable, "-B", str(ROOT / "tools/hil_tmp11x_runner.py"), *selection(SCOPE), *self.files]
        result = json.loads(subprocess.check_output(command))
        self.assertEqual((result["physical"], result["reserved"]), ("NOT RUN", False))
        self.assertEqual(result["estimate"]["reserve"], {"2": 2, "8": 2})
        self.assertEqual(self.ledger.read_bytes(), old)
        with patch.object(hil, "open_port") as opened, contextlib.redirect_stdout(io.StringIO()):
            for change in (dict(physical_unit="another"), dict(restore_words="2:1000,8:0"),
                           dict(cycle_budget="2:3,8:2"), dict(program_words="2:0,8:0")):
                self.assertEqual(hil.main(selection({**SCOPE, **change}) + self.files), 2)
            self.ledger.unlink()
            self.assertEqual(hil.main(selection(SCOPE) + self.files), 2)
            self.assertFalse(self.ledger.exists())
            opened.assert_not_called()

    def test_recheck_prior_spending_before_both_dispatches(self):
        token = budget.reserve(self.ledger, self.grant, BEFORE)
        for restoring in (False, True):
            context = {}
            if restoring:
                self.record(token)
                budget.begin_restore(self.ledger, self.grant, token, AFTER)
                context = dict(program=self.visit()["program"], before_restore=AFTER)
            budget.check_reservation(self.ledger, self.grant, token, BEFORE, **context)
            units = budget._load(self.ledger)
            for ptr, reason in (("8", "insufficient"), ("5", "reservation cost")):
                units[UNIT]["prior"][ptr] = 1
                budget._publish(self.ledger, units)
                with self.assertRaisesRegex(ValueError, reason):
                    budget.check_reservation(self.ledger, self.grant, token, BEFORE, **context)
                units[UNIT]["prior"][ptr] = 0
                budget._publish(self.ledger, units)

    def test_reset_preview_only(self):
        self.source.write_bytes(json.dumps(RESET).encode())
        old = self.ledger.read_bytes()
        with patch.object(hil, "open_port") as opened, contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(hil.main(selection(RESET) + self.files), 0)
            result = json.loads(output.getvalue())
            self.assertEqual((result["physical"], result["reserved"]), ("NOT RUN", False))
            self.assertEqual(result["estimate"]["reserve"], {"2": 2, "8": 2})
            self.assertEqual((result["reload"], result["participants"]), ("general-call-reset", "75"))
            for change in (dict(address="0x48"), dict(peers="73"), dict(cycle_budget="2:2,8:1")):
                scope = dict(RESET, **change)
                self.source.write_bytes(json.dumps(scope).encode())
                self.assertEqual(hil.main(selection(scope) + self.files), 2)
            self.source.write_bytes(json.dumps(RESET).encode())
            fast = selection(RESET)
            fast[fast.index("--bus-hz") + 1] = "400000"
            for argv in (selection(RESET)[:-2], fast, selection(RESET) + ["--participants=75"],
                         selection(RESET) + ["--reload", "general-call-reset"]):
                self.assertEqual(hil.main(argv + self.files), 2)
            self.source.write_bytes(json.dumps(SCOPE).encode())
            self.assertEqual(hil.main(selection(SCOPE) + ["--participants", "75"] + self.files), 2)
            opened.assert_not_called()
        grant = self.checked(**RESET)
        with self.assertRaises(ValueError):
            budget.reserve(self.ledger, grant, BEFORE, journaled=True)
        self.assertEqual(self.ledger.read_bytes(), old)
        budget.reserve(self.ledger, self.grant, BEFORE)
        with self.assertRaisesRegex(ValueError, "outstanding"):
            budget.preview(self.ledger, grant["scope"])

    def test_reset_grant_intersections(self):
        args = hil.parser(budget_only=True).parse_args(selection(RESET) + self.files)
        prose = b"Exclusive unit breakout-17 at 75. Observe, program, lose trace ID, restore, reset by general call."
        review = dict(grant_sha256=sha256(prose).hexdigest(), note="Two writes per word, sole device and alias",
                      poll_ready=False, trial_cycle=None, bus_hz=100000,
                      **{key: RESET[key] for key in ("physical_unit", *budget.PROGRAM_FIELDS, "participants")})
        classes = RESET["campaigns"].split(",")
        denied = [dict(exclusive="no"), dict(participants="75,75"), dict(participants="74"),
                  dict(participants="75,76"), dict(capacity=1), dict(reload="power-cycle"),
                  dict(campaigns=RESET["campaigns"].replace("general-call-reset", "alert-response")),
                  dict(campaigns=SCOPE["campaigns"]), dict(campaigns=RESET["campaigns"] + ",power-cycle")]
        denied.extend(dict(campaigns=",".join(c for c in classes if c != absent)) for absent in classes)
        for change in [{}, *denied]:
            scope = dict(RESET, **change)
            text = "\n".join(f"{key}={value}" for key, value in scope.items()).encode()
            for raw, manual in ((text, None), (json.dumps(scope).encode(), None),
                                (prose, json.dumps(dict(review, scope=scope)).encode())):
                with self.subTest(change=change, raw=raw):
                    if change:
                        with self.assertRaises(hil.Blocked):
                            hil.check_grant(raw, args, manual)
                    else:
                        grant = hil.check_grant(raw, args, manual)
                        self.assertEqual(grant["scope"], dict(RESET, address=75, campaigns=classes))
        incomplete = dict(RESET)
        del incomplete["participants"]
        with self.assertRaises(hil.Blocked):
            hil.check_grant(json.dumps(incomplete).encode(), args)
        for change in (dict(participants="74"), dict(reload="power-cycle"), {}):
            with self.assertRaises(hil.Blocked):
                hil.check_grant(prose if change else prose + b" Changed", args,
                                json.dumps(dict(review, scope=RESET, **change)).encode())
        for mode in ("program-fixture", "program-dispatch", "program-finish", "serial"):
            with patch.object(args, "mode", mode), self.assertRaises(hil.Blocked):
                hil.check_grant(json.dumps(RESET).encode(), args)
        # Pointer 7 needs traceability consent only on the two TMP116 variants.
        for model in sorted(hil.MODELS):
            scope = dict(RESET, model=model, program_words="7:0", restore_words="7:102",
                         cycle_budget="7:2", campaigns="observe,nonvolatile,general-call-reset")
            if model in ("TMP116", "TMP116N"):
                with self.assertRaises(hil.Blocked):
                    self.checked(**scope)
                scope["campaigns"] += ",traceability-loss"
            self.checked(**scope)

    def test_grant_intersections(self):
        args = hil.parser(budget_only=True).parse_args(selection(SCOPE) + self.files)
        prose = b"Exclusive device breakout-17 commissioning. Observe, program both words, restore and power cycle."
        review = dict(grant_sha256=sha256(prose).hexdigest(), note="Two writes per location",
                      poll_ready=False, trial_cycle=None, bus_hz=100000, physical_unit=UNIT,
                      program_words="2:1200,8:0", restore_words="2:1000,8:103", cycle_budget="2:2,8:2",
                      reload="power-cycle")
        changes = [{}, dict(exclusive="no"), dict(program_words="2:1200"), dict(physical_unit="elsewhere"),
                   dict(restore_words="2:1000,8:104"), dict(cycle_budget="2:1,8:2"), dict(reload="general-call-reset")]
        classes = SCOPE["campaigns"].split(",")
        changes.extend(dict(campaigns=",".join(c for c in classes if c != absent)) for absent in classes)
        for change in changes:
            scope = {**SCOPE, **change}
            text = "\n".join(f"{key}={value}" for key, value in scope.items()).encode()
            for raw, manual in ((text, None), (json.dumps(scope).encode(), None),
                                (prose, json.dumps(dict(review, scope=scope)).encode())):
                with self.subTest(change=change, raw=raw):
                    if change:
                        with self.assertRaises(hil.Blocked):
                            hil.check_grant(raw, args, manual)
                    else:
                        grant = hil.check_grant(raw, args, manual)
                        self.assertEqual(grant["grant_sha256"], sha256(raw).hexdigest())
                        self.assertEqual(grant["scope"], self.grant["scope"])
        for change in ({"cycle_budget": "2:1,8:2"}, {"physical_unit": "other"}, {"restore_words": None},
                       {"program_words": ["2:1200", "8:0"]}, {"reload": None}, {}):
            with self.assertRaises(hil.Blocked):
                hil.check_grant(prose if change else prose + b" Changed", args,
                                json.dumps({**review, **change, "scope": SCOPE}).encode())
        for key in ("physical_unit", *budget.PROGRAM_FIELDS):
            raw = f"{key}=restricted".encode()
            with self.assertRaisesRegex(hil.Blocked, "structured"):
                hil.check_grant(raw, args, json.dumps(dict(review, scope=SCOPE, grant_sha256=sha256(raw).hexdigest())).encode())

    def test_all_models_and_word_domains(self):
        for model in sorted(hil.MODELS):
            base = dict(model=model, program_words="7:0", restore_words="7:102", cycle_budget="7:2")
            plain = dict(base, campaigns="observe,nonvolatile,power-cycle")
            if model in ("TMP116", "TMP116N"):
                with self.assertRaises(hil.Blocked):
                    self.checked(**plain)
            else:
                self.checked(**plain)
            self.checked(**base)
            for p in (5, 6, 8):
                with self.assertRaises(hil.Blocked):
                    self.checked(**{**plain, "program_words": f"{p}:0", "restore_words": f"{p}:100",
                                    "cycle_budget": f"{p}:2"})
        for text in ("", "2:00", "2:65536", "4:0", "0:1", "15:123", "2:-1", "2:1,2:2", "8:1,2:1",
                     "2:1,8:2 ", "2:1,8:0,7:1", "2:1,8:1,8:1"):
            with self.assertRaises(hil.Blocked):
                self.checked(program_words=text)
        for text in ("2:1", "2:4294967296,8:2", "2:2,8:02"):
            with self.assertRaises(hil.Blocked):
                self.checked(cycle_budget=text)
        for unit in ("../label", " ", "u\n", "x" * 65):
            with self.assertRaises(hil.Blocked):
                self.checked(physical_unit=unit)

    def test_config_restore_requires_shutdown(self):
        fields = dict(program_words="1:1024", restore_words="1:1536", cycle_budget="1:2")
        for key in ("program_words", "restore_words"):
            for bad in (0x220, 0xC00, 0x401, 0x402, 0x8400):
                with self.assertRaises(hil.Blocked):
                    self.checked(**{**fields, key: f"1:{bad}"})
        budget.reserve(self.ledger, self.checked(**fields), {**BEFORE, "1": 0x6600})

    def test_explicit_enrollment(self):
        for unit, counts in ((UNIT, PRIOR), ("other", {}), ("other", {**PRIOR, "2": True}),
                             ("other", {**PRIOR, "5": -1})):
            with self.assertRaises(ValueError):
                budget.enroll(self.ledger, unit, "TMP117", counts)
        for grant in (self.checked(model="TMP119"), self.checked(physical_unit="other")):
            with self.assertRaises(ValueError):
                budget.reserve(self.ledger, grant, BEFORE)
        budget.enroll(self.ledger, "other", "TMP117", {**PRIOR, "8": 1})
        with self.assertRaisesRegex(ValueError, "pointer 8"):
            budget.reserve(self.ledger, self.checked(physical_unit="other"), BEFORE)

    def test_refusal_before_unlock_is_atomic(self):
        prior = self.ledger.read_bytes()
        for limit in ("2:0,8:2", "2:2,8:1"):
            with self.assertRaisesRegex(ValueError, "insufficient"):
                budget.reserve(self.ledger, self.checked(cycle_budget=limit), BEFORE)
        for bad in ({"15": 0x1116}, {"4": 0x8000}, {"4": 0x4000}, {"1": 0x1000},
                    {"2": 1}, {"8": 104}, {"5": False}, {"6": -1}, {"3": 65536}):
            with self.assertRaises(ValueError):
                budget.reserve(self.ledger, self.grant, {**BEFORE, **bad})
        for key in BEFORE:
            with self.assertRaises(ValueError):
                budget.reserve(self.ledger, self.grant, {p: w for p, w in BEFORE.items() if p != key})
        self.assertEqual(self.ledger.read_bytes(), prior)

    def test_moved_unit_and_mutable_words(self):
        token = budget.reserve(self.ledger, self.grant, BEFORE)
        self.assertEqual(self.visit()["charged"], {"2": 2, "8": 2})
        # A timeout and lost ACK still cost a cycle after matching readback.
        self.record(token, ambiguous=256, failed=256)
        budget.begin_restore(self.ledger, self.grant, token, AFTER)
        self.record(token, "restore")
        visit = self.visit()
        self.assertTrue(visit["closed"])
        self.assertEqual(visit["program"]["ambiguous"], 256)
        self.assertEqual([visit["before"], visit["program"]["after"], visit["before_restore"],
                          visit["restore"]["after"]], [BEFORE, AFTER, AFTER, BEFORE])
        changed = {**BEFORE, "15": 0x2117, "5": 456, "8": 987}
        moved = dict(fixture="mobile", port="COM20", address="0x4B", restore_words="2:1000,8:987")
        with self.assertRaisesRegex(ValueError, "insufficient"):
            budget.reserve(self.ledger, self.checked(**moved), changed)
        expanded = self.checked(**moved, cycle_budget="2:4,8:4")
        cost = budget.preview(self.ledger, expanded["scope"])
        self.assertEqual(cost["device_total"], 4)
        self.assertEqual(cost["spent"], {**PRIOR, "2": 2, "8": 2})
        budget.reserve(self.ledger, expanded, changed)
        budget.enroll(self.ledger, "different", "TMP117", PRIOR)
        budget.reserve(self.ledger, self.checked(physical_unit="different"), BEFORE)

    def test_reconcile_only_proven_skips(self):
        self.grant = self.checked(program_words="2:1200,8:103")
        token = budget.reserve(self.ledger, self.grant, BEFORE)
        after = {**BEFORE, "2": 1200}
        self.record(token, issued=4, skipped=256, after=after)
        budget.begin_restore(self.ledger, self.grant, token, after)
        self.record(token, "restore", issued=4, skipped=256)
        self.assertEqual(self.visit()["charged"], {"2": 2, "8": 0})

    def test_no_replay_or_missing_debit(self):
        token = budget.reserve(self.ledger, self.grant, BEFORE)
        for bad in (dict(issued=True), dict(issued=16), dict(issued=-1), dict(skipped=4),
                    dict(issued=4, skipped=256), dict(ambiguous=256), dict(failed=4, ambiguous=256)):
            with self.assertRaises(ValueError):
                self.record(token, **bad)
        with self.assertRaises(ValueError):
            self.record(token, "restore")
        self.record(token)
        with self.assertRaises(ValueError):
            self.record(token)
        with self.assertRaises(ValueError):
            self.record(token, "restore")
        for grant, identity, before in ((self.checked(port="COM18"), token, AFTER),
                                        (self.grant, "bad", AFTER), (self.grant, token, BEFORE)):
            with self.assertRaises(ValueError):
                budget.begin_restore(self.ledger, grant, identity, before)
        budget.begin_restore(self.ledger, self.grant, token, AFTER)
        with self.assertRaises(ValueError):
            budget.begin_restore(self.ledger, self.grant, token, AFTER)
        with self.assertRaisesRegex(ValueError, "outstanding"):
            budget.reserve(self.ledger, self.grant, BEFORE)
        self.record(token, "restore", after={**BEFORE, "6": 123})
        self.assertFalse(self.visit()["closed"])
        with self.assertRaises(ValueError):
            self.record(token, "restore")

    def test_reconcile_rechecks_charges_under_lock(self):
        token = budget.reserve(self.ledger, self.grant, BEFORE)
        for phase in ("program", "restore"):
            units = budget._load(self.ledger)
            visit = units[UNIT]["visits"][0]
            visit["charged"]["8"] = 1
            budget._publish(self.ledger, units)
            with self.assertRaisesRegex(ValueError, "reservation"):
                self.record(token, phase)
            self.assertIsNone(self.visit()[phase])
            visit["charged"]["8"] = 2
            budget._publish(self.ledger, units)
            self.record(token, phase)
            if phase == "program":
                budget.begin_restore(self.ledger, self.grant, token, AFTER)

    def test_partial_or_mismatched_program_holds(self):
        for i, bad in enumerate((dict(issued=4, failed=256), dict(after={**AFTER, "15": 0x2117}),
                                 dict(after={**AFTER, "5": 1}))):
            self.ledger = self.root / f"{i}.json"
            budget.enroll(self.ledger, UNIT, "TMP117", PRIOR)
            token = budget.reserve(self.ledger, self.grant, BEFORE)
            self.record(token, **bad)
            with self.assertRaises(ValueError):
                budget.begin_restore(self.ledger, self.grant, token, AFTER)
            self.assertEqual(self.visit()["charged"], {"2": 2, "8": 2})

    def test_storage_errors_and_corruption(self):
        old = self.ledger.read_bytes()
        for operation in ("os.fsync", "os.replace"):
            with patch(operation, side_effect=OSError("disk fault")), self.assertRaises(OSError):
                budget.reserve(self.ledger, self.grant, BEFORE)
            self.assertEqual(self.ledger.read_bytes(), old)
        lock = self.ledger.with_name("cycles.json.lock")
        lock.touch()
        with self.assertRaisesRegex(ValueError, "locked"):
            budget.preview(self.ledger, self.grant["scope"])
        with self.assertRaises(FileExistsError):
            budget.reserve(self.ledger, self.grant, BEFORE)
        self.assertTrue(lock.exists())
        lock.unlink()
        for damaged in (old[:15], old.replace(b'"2": 0', b'"2": 1'), old.replace(b'"2": 0', b'"2": 1, "2": 0')):
            self.ledger.write_bytes(damaged)
            with self.assertRaises(ValueError):
                budget.reserve(self.ledger, self.grant, BEFORE)
            self.assertEqual(self.ledger.read_bytes(), damaged)

    def test_understated_history_with_valid_checksum(self):
        token = budget.reserve(self.ledger, self.grant, BEFORE)
        self.record(token)
        budget.begin_restore(self.ledger, self.grant, token, AFTER)
        self.record(token, "restore")
        original = self.ledger.read_bytes()
        expanded = self.checked(cycle_budget="2:4,8:4")
        for field, key in (("charged", "8"), ("program", "issued"), ("restore", "verified"),
                           ("before", "2"), ("before_restore", "2")):
            units = json.loads(original)["units"]
            units[UNIT]["visits"][0][field][key] = 0
            budget._publish(self.ledger, units)
            with self.subTest(field=field), self.assertRaises(ValueError):
                budget.reserve(self.ledger, expanded, BEFORE)

    def test_failed_result_publication_retains_both_charges(self):
        token = budget.reserve(self.ledger, self.grant, BEFORE)
        with patch("os.replace", side_effect=OSError("interrupted")), self.assertRaises(OSError):
            self.record(token)
        self.assertIsNone(self.visit()["program"])
        self.assertEqual(self.visit()["charged"], {"2": 2, "8": 2})
        with self.assertRaises(ValueError):
            budget.begin_restore(self.ledger, self.grant, token, AFTER)
        with self.assertRaisesRegex(ValueError, "outstanding"):
            budget.reserve(self.ledger, self.grant, BEFORE)

    def test_concurrent_processes_and_interrupted_runner(self):
        ctx = multiprocessing.get_context("spawn")
        barrier = ctx.Barrier(2)
        children = [ctx.Process(target=reserve_then_exit, args=(self.ledger, self.grant, barrier)) for _ in range(2)]
        try:
            for child in children:
                child.start()
            for child in children:
                child.join(25)
            self.assertCountEqual([c.exitcode for c in children], [0, 17])
        finally:
            for child in children:
                if child.is_alive():
                    child.terminate()
                    child.join()
        self.assertEqual(self.visit()["charged"], {"2": 2, "8": 2})
        with self.assertRaisesRegex(ValueError, "outstanding"):
            budget.reserve(self.ledger, self.checked(port="COM18", cycle_budget="2:8,8:8"), BEFORE)


if __name__ == "__main__":
    unittest.main()
