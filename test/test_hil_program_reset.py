"""Protected PROGRAM general-call verification on a compiled fake and a port double."""

import asyncio
from copy import deepcopy
from hashlib import sha256
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

from test_hil_program_restore import PairedFixture, WITNESS, budget, encoded, native, program_and_restore
from test_hil_program_serial import hil
import hil_tmp11x_program_serial as program
from hil_tmp11x_owner import _history


class ResetPair(PairedFixture):
    def setUp(self):
        super().setUp()
        self.scope.update(reload="general-call-reset", participants="75",
                          campaigns="observe,nonvolatile,general-call-reset,traceability-loss")
        self.args.reload = self.scope["reload"]
        self.args.participants = "75"
        self.args.confirm_general_call_reset = True
        # Fault cases substitute archive checks. The complete pair verifies a temporary archive.
        self.image = dict(self.row, profile="program-reset",
                          route_classes=[*self.row["route_classes"], "general-call-reset"])
        self.witnesses = []

    def setup_pair(self, **kw):
        self.prepare(reset=True, **kw)
        self.witnesses.clear()
        self.resets = [i for i, req in enumerate(self.requests, 1) if b" program-reset " in req]

    async def observe(self, request):
        self.assertTrue(self.port.is_open)
        for path in (self.pin, self.path):
            self.assertTrue(path.with_name(path.name + ".lock").exists())
        record = self.record()
        self.assertEqual(self.checkpoint(record), self.pin.read_bytes())
        head = record["controller"]
        intent = head["intent"]
        index = len(self.witnesses)
        req = self.resets[index]
        self.assertEqual((head["state"], head["generation"], intent["action"]), ("PENDING", 3 + 3 * index, "reset"))
        self.assertEqual(intent["reset"]["after"]["general_calls"], str(index + 1))
        self.assertEqual(request, dict(physical_unit=self.args.physical_unit, model="TMP117", address=75,
                                       session="37", token=str(index + 1), idle_req=str(req - 2),
                                       reset_req=str(req), participants="75"))
        self.witnesses.append(request)
        return dict(request, witnessed_general_call=True, same_target=True, stable_power=True,
                    exclusive=True, no_writes=True)

    def run_pair(self, **changes):
        options = dict(witness=WITNESS, power_cycle=None, reset_witness=self.observe)
        options.update(changes)
        def image(args, inventory):
            return deepcopy(self.image), args.image, "c" * 64

        with patch.object(program, "_verified_application", side_effect=image), \
                patch.object(program, "check_program_files", return_value=self.args.flash_sha256):
            try:
                return asyncio.run(program_and_restore(self.args, self.log, **options))
            finally:
                self.assertFalse(self.port.is_open)
                self.assertLessEqual(self.opens, 1)

    def test_pair(self):
        self.archive("program-reset", self.image["route_classes"])
        self.args.build = self.row["elf_sha256"]
        self.args.flash_sha256 = hil.digest(self.manifest)
        self.setup_pair()
        self.assertEqual(len(self.resets), 2)

        def verify_intent():
            self.respond()
            if self.port.sent.endswith(b"\n") and b" program-reset " in self.port.sent.splitlines()[-1]:
                intent = self.record()["controller"]["intent"]
                self.held()
                self.assertEqual(intent["action"], "reset")
                self.assertNotIn("reply", intent["reset"])
                self.assertEqual(intent["reset"]["request"], self.resets[len(self.witnesses)])

        self.port.after_write = verify_intent
        job = asyncio.run(program_and_restore(self.args, self.log, witness=WITNESS, power_cycle=None,
                                              reset_witness=self.observe))
        self.assertFalse(self.port.is_open)
        self.assertEqual(self.opens, 1)
        self.assertEqual(self.port.sent.splitlines(keepends=True)[1:], self.requests)
        self.assertEqual((job["closed"], job["log_generation"], job["log_state"]), (True, 7, "CLEAN"))
        self.assertEqual((job["restore_finish"]["reads"], job["restore_finish"]["writes"]), (66, 8))
        self.assertEqual(len(self.witnesses), 2)
        record = self.record()
        _history(record)
        visit, = record["visits"]
        self.assertEqual(self.pin.read_bytes(), self.checkpoint(record))
        self.assertEqual(visit["charged"], {"2": 2, "8": 2})
        self.assertEqual(visit["restore"]["after"]["8"], 17476)
        for index, phase in enumerate(("program", "restore")):
            entry = visit["journal"][phase]
            release = entry["release"]
            self.assertEqual(release["reset"]["reply"]["log_generation"], str(3 + 3 * index))
            self.assertEqual(release["witness"]["reset_req"], entry["reload"]["reset_req"])
            self.assertEqual(entry["reload"]["checked"], "260")
            self.assertEqual([s["state"] for s in visit["log"][phase]], ["DISPATCH", "PENDING", "CLEAN"])
        with self.assertRaisesRegex(ValueError, "insufficient"):
            budget.preview(self.path, job["grant"]["scope"])

    def test_skip_and_partial_skip(self):
        for data, charge in ((17476, 0), (42330, 2)):
            self.setup_pair(high=0, data=data)
            job = self.run_pair()
            self.assertTrue(job["closed"])
            self.assertEqual(len(self.witnesses), charge)
            self.assertEqual(job["log_generation"], 7 if charge else 5)
            self.assertEqual(self.record()["visits"][0]["charged"], {"2": 0, "8": charge})

    def test_separate_authority_before_open(self):
        self.setup_pair()
        with self.assertRaises(ValueError):
            asyncio.run(program_and_restore(self.args, self.log, witness=WITNESS, power_cycle=None,
                                            reset_witness=self.observe))  # Actual power-cycle receipt.
        for changes in (dict(power_cycle=self.cycle), dict(reset_witness=None)):
            with self.assertRaises(ValueError):
                self.run_pair(**changes)
        with patch.object(self.args, "capacity", 1, create=True), self.assertRaises(ValueError):
            self.run_pair()
        for key, value in (("confirm_general_call_reset", 1), ("participants", "75,75"),
                           ("confirm_nonvolatile", False), ("acknowledge_traceability_loss", False)):
            with patch.object(self.args, key, value), self.assertRaises(ValueError):
                self.run_pair()
        for change in (dict(profile="program"), dict(profile="broadcast"),
                       dict(route_classes=self.row["route_classes"]),
                       dict(route_classes=[*self.image["route_classes"], "alert-response"])):
            with patch.dict(self.image, change), self.assertRaises(ValueError):
                self.run_pair()
        for change in (dict(exclusive=False), dict(participants="75,75"), dict(physical_unit="another"),
                       dict(campaigns=self.scope["campaigns"].replace("general-call-reset", "alert-response"))):
            self.source.write_bytes(encoded(dict(self.scope, **change)))
            with self.assertRaises(ValueError):
                self.run_pair()
        self.assertEqual(self.opens, 0)
        self.assertEqual(self.record(), self.clean)

    def test_power_cycle_veto(self):
        self.reset_veto_script()
        with self.assertRaisesRegex(ValueError, "cannot use general-call"):
            self.run_pair()
        self.assertTrue(self.held()["journal"]["program"]["terminal"]["power_cycle_required"])
        for cmd in (b" program-idle ", b" program-reset ", b" program-reload "):
            self.assertNotIn(cmd, self.port.sent)

    def test_bad_preimage_counters_block_capture_or_admission(self):
        for req in (3, 5):
            with self.subTest(req=req):
                self.setup_pair()
                self.alter(req, "detail=0", "detail=1")
                with self.assertRaises(ValueError):
                    self.run_pair()
                self.assertEqual(len(self.port.sent.splitlines()), req + 1)
                self.assertFalse(self.record()["visits"])

    def test_lost_reply_blocks_restart(self):
        for index in (0, 1):
            for offset in (-2, 0, 1, 2, 4):
                with self.subTest(job=index, offset=offset):
                    self.setup_pair()
                    cutoff = self.resets[index] + offset
                    self.responses[cutoff] = b""
                    with self.assertRaises((ValueError, asyncio.TimeoutError)):
                        self.run_pair()
                    self.assertEqual(len(self.port.sent.splitlines()), cutoff + 1)
                    self.held()
                    head = self.record()["controller"]
                    self.assertEqual(head["state"], "CLEAN" if offset == 4 else "PENDING")
                    if offset in (0, 1, 2):
                        self.assertEqual(head["intent"]["action"], "release" if offset == 2 else "reset")
                    self.reset_port()
                    with patch("secrets.randbelow", return_value=56), self.assertRaises(ValueError):
                        self.run_pair()
                    self.assertEqual(self.opens, 0)

    def test_reserved_guard_bits_are_preserved_across_reset(self):
        self.setup_pair()
        result = self.resets[0] - 4
        self.alter(result, "EEPROM_UL ptr=4 raw=0", "EEPROM_UL ptr=4 raw=16383")
        self.alter(result, "last_raw=32768", "last_raw=49151")
        self.alter(self.resets[0] + 2, "guard_raw=0", "guard_raw=123")
        self.assertTrue(self.run_pair()["closed"])
        entry = self.record()["visits"][0]["journal"]["program"]
        self.assertEqual(entry["terminal"]["originals"][-1]["raw"], 16383)
        self.assertEqual(entry["reload"]["guard_raw"], "123")

    def test_false_evidence_stops_the_pair(self):
        for offset, old, new in (
                (-4, "last_raw=32768", "last_raw=16383"), (-4, "last_raw=32768", "last_raw=49152"),
                (-4, "EEPROM_UL ptr=4 raw=0", "EEPROM_UL ptr=4 raw=32768"),
                (-2, "idle_verified=1", "idle_verified=0"), (-1, "general_calls=0", "general_calls=1"),
                (0, "attempted=1", "attempted=0"), (0, "aggregate_ack=1", "aggregate_ack=0"),
                (0, "log_generation=3", "log_generation=4"), (1, "general_calls=1", "general_calls=0"),
                (1, "alert_responses=0", "alert_responses=1"), (1, "data_writes=4", "data_writes=5"),
                (2, "reset_req=", "idle_req="), (2, "guard_raw=0", "guard_raw=16384"),
                (2, "guard_raw=0", "guard_raw=32768"), (2, "guard_raw=0", "guard_raw=65536"),
                (2, "checked=260", "checked=4"), (2, "readback_8=42330", "readback_8=42331"),
                (3, "general_calls=1", "general_calls=2"), (4, "alert_loss=1", "alert_loss=0")):
            with self.subTest(offset=offset, field=old):
                self.setup_pair()
                self.alter(self.resets[0] + offset, old, new)
                with self.assertRaises(ValueError):
                    self.run_pair()
                self.held()
                self.assertEqual(self.port.sent.count(b" program-reset "), int(offset >= 0))
                self.assertEqual(self.port.sent.count(b" program-reload "), int(offset >= 2))
                self.assertEqual(self.port.sent.count(b" job start "), 1)

    def test_witness_cannot_cross_jobs(self):
        async def stale(request):
            witness = await self.observe(request)
            if len(self.witnesses) == 1:
                self.first = witness
            return self.first

        self.setup_pair()
        with self.assertRaisesRegex(ValueError, "reset witness"):
            self.run_pair(reset_witness=stale)
        self.assertEqual(self.port.sent.count(b" program-reload "), 1)
        self.assertTrue(self.held()["program"]["verified"])
        self.assertEqual(self.record()["controller"]["intent"]["action"], "reset")

    def test_authority_lost_during_observation(self):
        async def revoke(request):
            witness = await self.observe(request)
            self.source.write_bytes(encoded(dict(self.scope, exclusive=False)))
            return witness

        self.setup_pair()
        with self.assertRaises(ValueError):
            self.run_pair(reset_witness=revoke)
        self.assertNotIn(b" program-reload ", self.port.sent)
        self.assertEqual(self.held()["log"]["program"][-1]["state"], "PENDING")
        self.assertEqual(self.record()["controller"]["intent"]["action"], "reset")

    def test_authority_changes(self):
        for grant in (True, False):
            self.setup_pair()

            def change():
                self.respond()
                if self.port.sent.endswith(self.requests[self.resets[0] - 2]):
                    if grant:
                        self.source.write_bytes(self.source.read_bytes() + b" ")
                    else:
                        self.image["elf_sha256"] = "d" * 64

            self.port.after_write = change
            with self.assertRaises(ValueError):
                self.run_pair()
            self.assertNotIn(b" program-reset ", self.port.sent)
            self.held()

    def test_reconstruct_both_releases(self):
        self.setup_pair()
        self.run_pair()
        for missing in ("protected", "controller", "journal", "log"):
            record = self.record()
            visit, = record["visits"]
            del (record if missing in record else visit)[missing]
            scope = dict(visit["grant"]["scope"], cycle_budget="2:4,8:4")
            with self.subTest(missing=missing), self.assertRaises(ValueError):
                budget._budget({self.args.physical_unit: record}, scope, {"2": 4, "8": 4})
        for phase in ("program", "restore"):
            for key, change in (("reply", dict(transfer_detail="1")), ("before", dict(general_calls="2")),
                                ("idle", dict(session="12")), ("after", dict(reads="0")),
                                ("reply", dict(participants="75,75")), ("witness", dict(same_target=1)),
                                ("witness", dict(physical_unit="other")), ("witness", dict(reset_req="1"))):
                record = self.record()
                visit, = record["visits"]
                entry = visit["journal"][phase]
                release = entry["release"]
                (release if key == "witness" else release["reset"])[key].update(change)
                visit["log"][phase][-1] = deepcopy(release)
                visit[phase]["journal_sha256"] = sha256(encoded(entry)).hexdigest()
                with self.assertRaises(ValueError):
                    _history(record)

    def test_counter_totals_must_match_write_intents(self):
        self.setup_pair()
        self.run_pair()
        intents = self.record()["visits"][0]["journal"]["restore"]["writes"]
        for i in range(len(intents)):
            record = self.record()
            visit, = record["visits"]
            entry = visit["journal"]["restore"]
            entry["writes"][i]["reads"] = intents[i]["reads"] - 1
            visit["restore"]["journal_sha256"] = sha256(encoded(entry)).hexdigest()
            with self.subTest(intent=i), self.assertRaises(ValueError):
                _history(record)
        for key, wire, value in (("result_writes", "data_writes", 1), ("result_reads", "reads", 1),
                                 ("result_reads", "reads", intents[-1]["reads"])):
            record = self.record()
            visit, = record["visits"]
            entry = visit["journal"]["restore"]
            entry["terminal"][key] = value
            visit["log"]["restore"][1]["terminal_sha256"] = sha256(encoded(entry["terminal"])).hexdigest()
            for name in ("before", "after"):
                snapshot = entry["release"]["reset"][name]
                if wire == "reads":
                    snapshot["reads"] = snapshot["pointer_writes"] = str(value + 1)
                else:
                    snapshot[wire] = str(value)
            visit["log"]["restore"][-1] = deepcopy(entry["release"])
            visit["restore"]["journal_sha256"] = sha256(encoded(entry)).hexdigest()
            with self.subTest(field=key, value=value), self.assertRaises(ValueError):
                _history(record)


if __name__ == "__main__":
    native.EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
