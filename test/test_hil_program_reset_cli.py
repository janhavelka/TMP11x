"""Rehearse the operator's two general-call reloads without a serial device."""

from contextlib import redirect_stderr
import io
import json
from pathlib import Path
import sys
import unittest

from test_hil_program_cli import OperatorFixture, WITNESS, budget, cli, encoded, hil, native
from test_hil_program_serial import PROGRAM_ROUTES


class ResetOperator(OperatorFixture):
    def setUp(self):
        super().setUp()
        self.scope.update(reload="general-call-reset", participants="75",
                          campaigns="observe,nonvolatile,general-call-reset,traceability-loss")
        self.args.reload = self.scope["reload"]
        self.archive("program-reset", [*PROGRAM_ROUTES, "general-call-reset"])
        self.args.build = self.row["elf_sha256"]
        self.args.flash_sha256 = hil.digest(self.manifest)

    def command(self):
        return super().command() + ["--participants", "75", "--confirm-general-call-reset"]

    def observation(self, request):
        head = self.record()["controller"]
        intent = head["intent"]
        self.assertEqual((head["state"], intent["action"]), ("PENDING", "reset"))
        reset = intent["reset"]
        self.assertEqual(reset["reply"]["aggregate_ack"], "1")
        self.assertEqual(reset["after"]["general_calls"], str(len(self.cycles)))
        self.assertEqual(request, dict(nonce=request["nonce"], physical_unit=self.args.physical_unit,
                                       model="TMP117", address=75, session="37", token=str(len(self.cycles)),
                                       participants="75", idle_req=reset["idle"]["req"],
                                       reset_req=str(reset["request"])))
        self.assertIn(f" {request['reset_req']} program-reset {request['token']} {request['idle_req']} 75 ".encode(),
                      self.port.sent)
        return dict(witnessed_general_call=True)

    def test_pair(self):
        self.prepare(reset=True)
        summary = self.invoke(self.command(), 0)
        self.assertEqual(summary["applicable_rows"], ["X01", "X02"])
        self.assertTrue(summary["selection"]["confirm_general_call_reset"])
        self.assertEqual(self.opens, 1)
        self.assertEqual(self.port.sent.splitlines(keepends=True)[1:], self.requests)
        evidence = summary["evidence"]
        self.assertNotIn("cycles", evidence)
        self.assertTrue(evidence["closed"])
        self.assertEqual((evidence["log_generation"], evidence["log_state"]), (7, "CLEAN"))
        self.assertEqual(len(evidence["resets"]), 2)
        self.assertNotEqual(self.cycles[0]["nonce"], self.cycles[1]["nonce"])
        for i, key in enumerate(("finish", "restore_finish")):
            proof = evidence[key]
            exchange = evidence["resets"][i]
            self.assertEqual(exchange["request"], self.cycles[i])
            witness = json.loads(bytes.fromhex(exchange["reply_hex"]))
            self.assertEqual(witness.pop("nonce"), self.cycles[i]["nonce"])
            self.assertEqual(witness, proof["witness"])
            self.assertEqual(witness["reset_req"], proof["reload"]["terminal"]["reset_req"])
            self.assertTrue(proof["verified"])
        self.assertEqual(evidence["restore_finish"]["journal"], self.record()["visits"][0]["journal"])

    def test_skip_with_reviewed_scope(self):
        self.prepare(reset=True, high=0, data=17476)
        scope = json.loads(self.source.read_bytes())
        self.source.write_bytes(b"Simulated isolated PROGRAM reset pair.")
        review = dict(scope=scope, note="sole participant", grant_sha256=hil.digest(self.source),
                      physical_unit=self.args.physical_unit, bus_hz=100000, trial_cycle=None, poll_ready=False,
                      power_on_image=list(WITNESS), **{k: scope[k] for k in budget.PROGRAM_FIELDS})
        path = self.root / "review"
        cmd = self.command() + ["--grant-interpretation", str(path)]
        i = cmd.index("--witness-dir")
        del cmd[i:i + 2]
        path.write_bytes(encoded(review))
        self.invoke(cmd, 2)
        self.assertEqual(self.opens, 0)
        path.write_bytes(encoded(dict(review, participants="75")))
        result = self.invoke(cmd, 0)["evidence"]
        self.assertTrue(result["closed"])
        self.assertNotIn("resets", result)
        self.assertNotIn(b" program-reset ", self.port.sent)
        self.assertNotIn(b" program-reload ", self.port.sent)
        self.assertEqual(self.cycles, [])

    def test_selection_before_open(self):
        self.prepare(reset=True)
        cmd = self.command()
        power = ["power-cycle" if arg == "general-call-reset" else arg for arg in cmd]
        for invalid in (cmd[:-1], cmd[:-3] + cmd[-1:], cmd + cmd[-1:], cmd + ["--participants=75"],
                        power, power[:-1], power[:-3] + power[-1:]):
            with self.subTest(argv=invalid):
                self.invoke(invalid, 2)
        for flag, size in (("--witness-dir", 2), ("--acknowledge-traceability-loss", 1)):
            invalid = cmd.copy()
            i = invalid.index(flag)
            del invalid[i:i + size]
            self.invoke(invalid, 2)
        finish = super().command("program-finish")
        for invalid in (cmd + ["--capacity", "1"], cmd + ["--segment-action", "general-call-reset"],
                        cmd[:-2] + ["75,75", cmd[-1]], finish, finish + cmd[-3:]):
            with redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                cli.main(invalid)
        for change in (dict(participants="75,75"), dict(exclusive=False), dict(capacity=1),
                       dict(campaigns=self.scope["campaigns"].replace("general-call-reset", "alert-response"))):
            self.source.write_bytes(encoded(dict(self.scope, **change)))
            self.invoke(cmd, 2)
        self.source.write_bytes(encoded(self.scope))
        self.archive("program", PROGRAM_ROUTES)
        self.args.build = self.row["elf_sha256"]
        self.args.flash_sha256 = hil.digest(self.manifest)
        self.invoke(self.command(), 2)
        self.assertEqual(self.opens, 0)
        self.assertEqual(self.record(), self.clean)

    def test_missing_witness_keeps_reset_intent(self):
        self.prepare(reset=True)
        self.reply = lambda fields: None
        summary = self.invoke(self.command(), 3)
        self.assertIn("Timeout", summary["error"])
        evidence = summary["evidence"]
        self.assertEqual(evidence["resets"], [dict(request=self.cycles[0])])
        self.assertFalse(evidence["finish"]["verified"])
        self.assertEqual(evidence["finish"]["reset"], self.record()["controller"]["intent"]["reset"])
        self.assertNotIn("witness", evidence["finish"])
        self.assertNotIn(b" program-reload ", self.port.sent)
        self.held()
        self.reset_port()
        self.invoke(self.command(), 2)
        self.assertEqual(self.opens, 0)

    def test_witness_directory_precedes_output(self):
        self.prepare(reset=True)
        cmd = self.command()
        i = cmd.index("--witness-dir")
        for value in ("", "  "):
            with self.subTest(path=value), self.assertRaises(hil.Blocked):
                cli._parse(cmd[:i] + ["--witness-dir=" + value] + cmd[i + 2:])
        cmd[i + 1] = str(self.root / "output")
        self.invoke(cmd, 2)
        self.assertEqual(self.opens, 0)
        self.assertFalse((self.root / "output").exists())
        self.assertEqual(self.record(), self.clean)

    def test_wrong_witness(self):
        for code, change in ((2, dict(nonce="old")), (3, dict(participants=75)), (3, dict(physical_unit="other")),
                             (3, dict(witnessed_power_cycle=True)), (3, dict(witnessed_general_call=1))):
            with self.subTest(change=change):
                self.cycles.clear()
                self.prepare(reset=True)
                self.reply = lambda fields: encoded(dict(fields, **change))
                evidence = self.invoke(self.command(), code)["evidence"]
                self.assertIn("reply_hex", evidence["resets"][0])
                self.assertNotIn("witness", evidence["finish"])
                self.assertEqual(self.port.sent.count(b" program-reset "), 1)
                self.assertNotIn(b" program-reload ", self.port.sent)
                self.held()

    def test_first_witness_cannot_release_restoration(self):
        self.prepare(reset=True)
        self.reply = lambda fields: encoded(dict(fields, reset_req=self.cycles[0]["reset_req"]))
        evidence = self.invoke(self.command(), 3)["evidence"]
        self.assertTrue(evidence["finish"]["verified"])
        self.assertFalse(evidence["restore_finish"]["verified"])
        self.assertEqual((evidence["log_generation"], evidence["log_state"]), (6, "PENDING"))
        self.assertEqual(self.port.sent.count(b" program-reset "), 2)
        self.assertEqual(self.port.sent.count(b" program-reload "), 1)
        self.assertIsNone(self.held()["restore"])

    def test_lost_readback_after_second_witness(self):
        self.prepare(reset=True)
        reloads = [i for i, req in enumerate(self.requests, 1) if b" program-reload " in req]
        self.responses[reloads[1]] = b""
        evidence = self.invoke(self.command(), 3)["evidence"]
        proof = evidence["restore_finish"]
        self.assertTrue(evidence["finish"]["verified"])
        self.assertFalse(proof["verified"])
        self.assertNotIn("reload", proof)
        self.assertEqual((evidence["log_generation"], evidence["log_state"]), (6, "PENDING"))
        intent = self.record()["controller"]["intent"]
        self.assertEqual(intent["action"], "release")
        self.assertEqual(proof["witness"], intent["witness"])
        self.assertEqual(proof["reset"], intent["reset"])
        self.assertEqual(self.port.sent.splitlines(keepends=True)[1:], self.requests[:reloads[1]])
        self.assertIsNone(self.held()["restore"])
        self.reset_port()
        self.invoke(self.command(), 2)
        self.assertEqual(self.opens, 0)

    def test_power_cycle_veto(self):
        self.reset_veto_script()
        summary = self.invoke(self.command(), 2)
        self.assertIn("cannot use general-call", summary["error"])
        self.assertNotIn(b" program-reset ", self.port.sent)
        self.assertTrue(self.held()["journal"]["program"]["terminal"]["power_cycle_required"])
        self.assertEqual(self.cycles, [])


if __name__ == "__main__":
    native.EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
