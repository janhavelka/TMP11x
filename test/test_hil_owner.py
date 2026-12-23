"""Direct owner rehearsal against the compiled CLI and interrupted ledger transactions."""

import asyncio
from copy import deepcopy
from hashlib import sha256
import json
import multiprocessing
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

from test_hil_program import LIBRARY, SCOPE, ROOT
import hil_tmp11x_budget as budget
import hil_tmp11x_program as program
import hil_tmp11x_runner as runner
import hil_tmp11x_serial as hil
from hil_tmp11x_owner import Owner, _check_release
from hil_tmp11x_protocol import checksum


UNIT = "native-unit.1"
DIRECT = dict(SCOPE, physical_unit=UNIT, address="0x4B", campaigns=SCOPE["campaigns"] + ",provision-log")


def frame(body):
    data = body.encode("ascii")
    return data + b" *" + checksum(data) + b"\n"


def crash(args, action):
    original = Owner.acknowledge

    def interrupt(owner, reply, journal):
        if action == ("poll" if "token" in reply else "result"):
            os._exit(17)
        original(owner, reply, journal)

    with patch.object(Owner, "acknowledge", interrupt):
        asyncio.run(program.run_fixture(args, lambda: hil.check_grant(Path(args.grant).read_bytes(), args)))


class DirectOwner(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory(dir=ROOT / "build")
        self.addCleanup(work.cleanup)
        self.root = Path(work.name)
        self.source = self.root / "scope"
        self.n = 0
        self.prepare()

    def prepare(self, **changes):
        self.n += 1
        output = self.root / str(self.n)
        self.path = output / "simulated-ledger.json"
        scope = dict(DIRECT, **changes)
        self.source.write_bytes(json.dumps(scope).encode())
        argv = ["program-fixture", "--executable", str(EXE), "--library", LIBRARY,
                "--output", str(output), "--grant", str(self.source), "--confirm-nonvolatile",
                "--acknowledge-traceability-loss", "--provision-log"]
        for key in ("model", "physical_unit", *budget.PROGRAM_FIELDS):
            argv.extend(("--" + key.replace("_", "-"), scope[key]))
        self.args = hil.parser(program_fixture=True).parse_args(argv)

    def grant(self):
        return hil.check_grant(self.source.read_bytes(), self.args)

    def execute(self):
        result = asyncio.run(program.run_fixture(self.args, self.grant))
        self.assertEqual(result["physical"], "NOT RUN")
        self.assertFalse(result["closed"])
        self.assertEqual(self.record()["visits"][0]["charged"], {"2": 2, "8": 2})
        return result

    def record(self):
        return budget._load(self.path)[UNIT]

    def test_direct(self):
        for model in budget.MODELS:
            with self.subTest(model=model):
                self.prepare(model=model)
                result = self.execute()
                self.assertEqual((result["log_generation"], result["log_state"]), (3, "PENDING"))
                self.assertEqual(Owner(self.path, self.grant()).generation, 3)

    def test_no_unlock(self):
        for cancel, generation in ((0, 1), (1, 3), (None, 3)):
            self.prepare(program_words=DIRECT["restore_words"])
            self.args.cancel_after_steps = cancel
            result = self.execute()
            self.assertEqual((result["log_generation"], result["log_state"]), (generation, "CLEAN"))
            self.assertIsNone(self.record()["visits"][0]["journal"]["program"]["terminal"]["unlock"])
            self.assertEqual(Owner(self.path, self.grant()).generation, generation)

    def test_explicit_authority(self):
        fields = "\n".join(f"{key}={value}" for key, value in DIRECT.items())
        self.assertEqual(hil.check_grant(fields.encode(), self.args)["scope"], self.grant()["scope"])
        raw = b"Provision the direct native fixture and rehearse this selection."
        review = dict(grant_sha256=sha256(raw).hexdigest(), scope=DIRECT, note="Native only", bus_hz=100000,
                      poll_ready=False, trial_cycle=None, provision_log=True)
        review.update({key: DIRECT[key] for key in ("physical_unit", *budget.PROGRAM_FIELDS)})
        self.assertEqual(hil.check_grant(raw, self.args, json.dumps(review).encode())["scope"], self.grant()["scope"])
        for source, interpreted in ((raw + b"!", review), (raw, dict(review, provision_log=1)),
                                    (raw, dict(review, scope=dict(DIRECT, campaigns=SCOPE["campaigns"])))):
            with self.assertRaises(hil.Blocked):
                hil.check_grant(source, self.args, json.dumps(interpreted).encode())
        for changes in (dict(address=72), dict(physical_unit="another"), dict(campaigns=SCOPE["campaigns"])):
            self.prepare(**changes)
            with self.assertRaises(hil.Blocked):
                self.grant()
        self.prepare()
        self.args.restore_after_reload = True
        with self.assertRaises(hil.Blocked):
            self.grant()
        self.args.provision_log = False
        self.source.write_bytes(json.dumps(dict(DIRECT, address=72)).encode())
        with self.assertRaises(hil.Blocked):
            self.grant()

    def test_lost_enrollment_and_concurrent_claim(self):
        self.path.parent.mkdir()
        grant = self.grant()
        budget.enroll(self.path, UNIT, "TMP117", dict.fromkeys(budget.LOCATIONS, 0))
        with self.assertRaises(ValueError):
            Owner(self.path, grant)
        with budget._locked(self.path), self.assertRaises(FileExistsError):
            Owner(self.path, grant, provision=True)
        owner = Owner(self.path, grant, provision=True)
        self.assertEqual(self.record()["controller"]["intent"]["action"], "provision")
        for provision in (True, False):
            with self.assertRaises(ValueError):
                Owner(self.path, grant, provision=provision)
        with self.assertRaises(ValueError):
            budget.preview(self.path, grant["scope"])
        boot = self.banner(owner)
        for change in (dict(session="0"), dict(physical_unit="another"), dict(model="TMP117N"),
                       dict(log_generation="2"), dict(program_blocked="1"), dict(eeprom_unsafe="1"),
                       dict(restore_status="EEPROM_UNSAFE"), dict(result_req="17")):
            with self.assertRaises(ValueError):
                deepcopy(owner).boot(dict(boot, **change))
        owner.boot(boot)
        with self.assertRaises(ValueError):
            Owner(self.path, grant, provision=True)
        second, stale = Owner(self.path, grant), Owner(self.path, grant)
        pending = self.banner(second)
        with self.assertRaises(ValueError):
            Owner(self.path, grant)
        second.boot(pending)
        with self.assertRaises(ValueError):
            stale.boot(self.banner(stale))
        with self.assertRaisesRegex(ValueError, "repeated boot challenge"):
            Owner(self.path, grant).authorize(frame(f"B2 {owner.session} {UNIT} TMP117 75 100000"))
        with patch("secrets.randbelow", return_value=owner.session - 1), self.assertRaises(ValueError):
            Owner(self.path, grant)

    def test_process_loss(self):
        for action in ("poll", "result"):
            self.prepare()
            child = multiprocessing.get_context("spawn").Process(target=crash, args=(self.args, action))
            child.start()
            child.join(30)
            if child.is_alive():
                child.terminate()
                child.join()
            self.assertEqual(child.exitcode, 17)
            record = self.record()
            self.assertEqual(record["controller"]["intent"]["action"], action)
            self.assertEqual(record["visits"][0]["charged"], {"2": 2, "8": 2})
            with self.assertRaises(ValueError):
                Owner(self.path, self.grant())

    def test_stale_snapshot_before_unlock(self):
        original = Owner.acknowledge
        prepare = Owner.prepare

        def capture(owner, *args):
            self.saved = self.path.read_bytes()
            prepare(owner, *args)

        def rollback(owner, reply, journal):
            original(owner, reply, journal)
            self.path.write_bytes(self.saved)

        with patch.object(Owner, "prepare", capture), patch.object(Owner, "acknowledge", rollback):
            with self.assertRaisesRegex(ValueError, "controller authority changed"):
                self.execute()
        self.assertEqual(self.record()["visits"][0]["journal"]["program"]["writes"], [])

    def test_durable_dispatch_ignores_stale_ack(self):
        original = Owner.acknowledge

        def interrupt(owner, reply, journal):
            if reply["log_state"] == "DISPATCH":
                original(owner, reply, journal)
                self.old = reply
                with self.assertRaises(ValueError):
                    Owner(self.path, self.grant())
            else:
                original(owner, self.old, journal)

        with patch.object(Owner, "acknowledge", interrupt), self.assertRaises(ValueError):
            self.execute()
        self.assertEqual(self.record()["controller"]["intent"]["action"], "result")
        with self.assertRaises(ValueError):
            Owner(self.path, self.grant())

    def banner(self, owner):
        owner.authorize(frame(f"B2 {owner.session} {UNIT} TMP117 75 100000"))
        return dict(cmd="null", type="session", req="0", protocol="2", last_req="0", id="null",
                    model="TMP117", addr="75", physical_unit=UNIT, program_blocked="0",
                    session=str(owner.session), log_generation=str(owner.generation), log_state=owner.state)

    def restart(self):
        self.execute()
        visit = self.record()["visits"][0]
        self.journal, self.visit = visit["journal"], visit["id"]
        self.entry = self.journal["program"]
        self.owner = Owner(self.path, self.grant())
        token = str(self.entry["terminal"]["result_request"])
        boot = dict(self.banner(self.owner), result_req=token, restore_status="OK", eeprom_unsafe="1")
        for change in (dict(result_req="1"), dict(restore_status="EEPROM_UNSAFE"), dict(eeprom_unsafe="0")):
            with self.assertRaises(ValueError):
                deepcopy(self.owner).boot(dict(boot, **change))
        self.owner.boot(boot)
        common = dict(token=token, session=str(self.owner.session), type="end", model="TMP117", addr="75",
                      status="OK", detail="0")
        idle = dict(common, cmd="program-idle", req="1", idle_verified="1")
        for invalid, witness in ((dict(idle, session=self.entry["session"]), True), (idle, False),
                                 (dict(idle, token="1"), True), (dict(idle, req="2"), True)):
            with self.assertRaises(ValueError):
                self.owner.prepare(self.visit, "program", self.journal, "release", 2, idle=invalid, witnessed=witness)
        self.owner.prepare(self.visit, "program", self.journal, "release", 2, idle=idle, witnessed=True)
        return dict(common, cmd="program-reload", req="2", idle_req="1", checked="260", mismatched="0",
                    reloaded_locked="1", eeprom_unsafe="0", log_generation="4", log_state="CLEAN",
                    id="279", raw="279", compatible="1", guard_raw="16383", guard_at="15", failed_ptr="null",
                    readback_2="1200", readback_8="42330")

    def test_restart_release_and_reconciliation(self):
        reply = self.restart()
        with self.assertRaises(ValueError):
            Owner(self.path, self.grant())
        for key in ("readback_2", "guard_raw", "idle_req", "token", "checked", "failed_ptr", "eeprom_unsafe",
                    "log_generation", "session", "reloaded_locked", "detail", "mismatched"):
            rejected = deepcopy(self.owner)
            with self.subTest(key=key), self.assertRaises(ValueError):
                rejected.acknowledge(dict(reply, **{key: "32768" if key == "guard_raw" else "9"}), self.journal)
            with self.assertRaises(ValueError):
                rejected.acknowledge(reply, self.journal)
        self.assertEqual(self.record()["controller"]["intent"]["action"], "release")
        self.owner.acknowledge(reply, self.journal)
        self.assertEqual(Owner(self.path, self.grant()).generation, 4)
        visit = self.record()["visits"][0]
        # An issued CONFIG needs a plausible reload in addition to matching stored bits.
        issued_config = deepcopy(visit)
        step = issued_config["log"]["program"][-1]
        history = issued_config["journal"]["program"]["terminal"]
        history["issued"] |= 2
        history["words"]["1"] = 0x0620
        valid = dict(reply, checked="262", readback_1="1568")
        _check_release(valid, step, "program", issued_config, protected=False)
        with self.assertRaisesRegex(ValueError, "one-shot"):
            _check_release(dict(valid, readback_1="3616"), step, "program", issued_config, protected=False)
        before = visit["before"]
        after = {**before, "2": 1200, "8": 42330}
        updated = deepcopy(self.journal)
        for write in updated["program"]["writes"]:
            if write["kind"] == "location":
                write["after"] = budget.trace_words("TMP117", after)
        budget.check_reservation(self.path, self.grant(), self.visit, before, journal=self.journal,
                                 update=updated, controller=self.owner.snapshot)
        result = budget.reconcile(self.path, self.grant(), self.visit, "program", issued=260, skipped=0,
                                  ambiguous=0, failed=0, after=after, journal=updated)
        self.assertTrue(result["verified"])
        budget.begin_restore(self.path, self.grant(), self.visit, after, journal=updated)
        self.assertEqual(self.record()["visits"][0]["charged"], {"2": 2, "8": 2})
        self.assertEqual(Owner(self.path, self.grant()).generation, 4)
        restoration = dict(updated, restore=dict(session=str(self.owner.session), token=1,
                                                admission_request=5, writes=[], terminal=None))
        budget.check_reservation(self.path, self.grant(), self.visit, before, journal=updated,
                                 program=result, before_restore=after, update=restoration,
                                 controller=self.owner.snapshot)
        self.owner.prepare(self.visit, "restore", restoration, "poll", 6)
        self.assertEqual(self.record()["controller"]["intent"]["generation"], 5)
        with self.assertRaises(ValueError):
            Owner(self.path, self.grant())

    def test_failed_publication_never_sends_poll(self):
        publish = budget._publish

        def fail(path, units):
            head = units[UNIT].get("controller", {})
            if (head.get("intent") or {}).get("action") == "poll":
                with patch("os.fsync", side_effect=OSError("cannot flush")):
                    publish(path, units)
            publish(path, units)

        request = runner.FixtureSession._request

        async def watch(session, command, *args, **kw):
            self.assertNotEqual(args[:1], ("program-step",))
            return await request(session, command, *args, **kw)

        with patch.object(budget, "_publish", fail), patch.object(runner.FixtureSession, "_request", watch):
            with self.assertRaisesRegex(OSError, "cannot flush"):
                self.execute()
        self.assertEqual(self.record()["controller"]["generation"], 1)
        self.assertEqual(self.record()["visits"][0]["charged"], {"2": 2, "8": 2})

    def test_release_mismatch_keeps_charges_and_stale_history_blocks(self):
        reply = dict(self.restart(), status="CONFIG_MISMATCH", mismatched="4", detail="4", readback_2="1199")
        self.owner.acknowledge(reply, self.journal)
        self.assertEqual(Owner(self.path, self.grant()).state, "CLEAN")
        self.assertEqual(self.record()["visits"][0]["charged"], {"2": 2, "8": 2})
        original = self.record()
        for fault in ("generation", "unit", "model", "log", "reload", "terminal"):
            record = deepcopy(original)
            visit = record["visits"][0]
            head = record["controller"]
            if fault == "log":
                visit["log"].clear()
                head.update(generation=1)
            elif fault == "reload":
                visit["journal"]["program"]["reload"]["guard_raw"] = "32768"
            elif fault == "terminal":
                visit["journal"]["program"]["terminal"]["issued"] = 0
            else:
                head[fault] = 1
            budget._publish(self.path, {UNIT: record})
            with self.subTest(fault=fault), self.assertRaises(ValueError):
                Owner(self.path, self.grant())


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
