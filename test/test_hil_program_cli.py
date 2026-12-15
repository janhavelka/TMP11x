"""Exercise the stock operator entry point with a private archive and serial double."""

import asyncio
from contextlib import redirect_stderr, redirect_stdout
import io
import json
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

from test_hil_program_restore import PairedFixture, WITNESS, budget, encoded, native
from test_hil_program_serial import hil
import hil_tmp11x_program_cli as cli


class OperatorFixture(PairedFixture):
    def setUp(self):
        super().setUp()
        self.exchange = self.root / "observer"
        self.exchange.mkdir()
        (self.root / "docs").mkdir()
        (self.root / "docs/cli-protocol.md").write_bytes((hil.ROOT / "docs/cli-protocol.md").read_bytes())
        self.cycles = []
        self.reply = lambda fields: encoded(fields)
        self.publish = cli.replace_json
        for item in (patch.object(hil, "ROOT", self.root), patch.object(cli, "replace_json", self.observer)):
            item.start()
            self.addCleanup(item.stop)

    def observer(self, path, data):
        self.publish(path, data)
        if path.name != "request.json":
            return
        self.assertTrue(self.port.is_open)
        for file in (self.pin, self.path):
            self.assertTrue(file.with_name(file.name + ".lock").exists())
        request = json.loads(path.read_bytes())
        self.assertEqual(request["nonce"], path.parent.name)
        self.assertIn(self.exchange, path.parents)
        self.assertIn(f" {request['idle_req']} program-idle {request['token']} ".encode(), self.port.sent)
        self.cycles.append(request)
        raw = self.reply(dict(request, same_target=True, stable_power=True, exclusive=True, no_writes=True,
                              **self.observation(request)))
        if raw is not None:
            asyncio.get_running_loop().call_soon((path.parent / "witness.json").write_bytes, raw)

    def observation(self, request):
        self.assertEqual(set(request), {"nonce", "physical_unit", "address", "model", "session", "token", "idle_req"})
        return dict(witnessed_power_cycle=True)

    def command(self, mode="program-dispatch"):
        keys = ("fixture port baud model address route peers bus_hz physical_unit grant library firmware build "
                "image target flash_sha256 ledger checkpoint program_words restore_words reload cycle_budget timeout")
        cmd = [mode, "--package", "fake", "--supply", "3.3V", "--add0", "SCL", "--alert", "unused",
               "--confirm-nonvolatile", "--acknowledge-traceability-loss", "--output", str(self.root / "output"),
               "--witness-dir", str(self.exchange)]
        for key in keys.split():
            cmd.extend(["--" + key.replace("_", "-"), str(getattr(self.args, key))])
        if mode == "program-dispatch":
            cmd.extend(["--job-timeout-ms", "30000", "--power-on-image", *WITNESS])
        return cmd

    def invoke(self, cmd, code):
        out = io.StringIO()
        with patch.object(sys, "argv", ["hil_tmp11x_runner.py", *cmd]), redirect_stdout(out):
            rc = native.runner.main()
        self.assertFalse(self.port.is_open)
        self.assertEqual(rc, code, out.getvalue())
        reply = json.loads(out.getvalue())
        self.assertEqual(reply["physical"], ("PASS", "FAIL", "BLOCKED", "INCONCLUSIVE")[code])
        if "summary" not in reply:
            return reply
        path = Path(reply["summary"])
        summary = json.loads(path.read_bytes())
        self.assertEqual(summary["physical"], reply["physical"])
        if self.opens:
            archive = self.root / "docs/hil" / path.parent.parent.name / path.parent.name
            hashes = json.loads((archive / "manifest.json").read_bytes())["sha256"]
            for name in ("summary.json", "transcript.jsonl"):
                self.assertEqual(hashes[name], hil.digest(path.parent / name))
                self.assertEqual(hashes[name], hil.digest(archive / name))
            lines = (archive / "transcript.jsonl").read_text().splitlines()
            sent = b"".join(bytes.fromhex(r["hex"]) for r in map(json.loads, lines) if r["dir"] == "tx")
            self.assertEqual(sent, self.port.sent)
        return summary


class Operator(OperatorFixture):
    def test_operator_pair(self):
        self.prepare()
        result = self.invoke(self.command(), 0)
        self.assertEqual(self.opens, 1)
        self.assertEqual(self.port.sent.splitlines(keepends=True)[1:], self.requests)
        evidence = result["evidence"]
        self.assertTrue(evidence["closed"])
        self.assertEqual(evidence["restore_finish"]["journal"], self.record()["visits"][0]["journal"])
        self.assertEqual([r["token"] for r in self.cycles], ["1", "2"])
        self.assertNotEqual(self.cycles[0]["nonce"], self.cycles[1]["nonce"])
        self.assertEqual(evidence["image"]["flash_sha256"], self.args.flash_sha256)

    def test_skip_with_reviewed_scope(self):
        self.prepare(high=0, data=17476)
        scope = json.loads(self.source.read_bytes())
        self.source.write_bytes(b"Unit test only. Test double and simulated data.")
        review = dict(scope=scope, note="one test", grant_sha256=hil.digest(self.source),
                      physical_unit=self.args.physical_unit, bus_hz=100000, trial_cycle=None, poll_ready=False,
                      **{k: scope[k] for k in budget.PROGRAM_FIELDS})
        path = self.root / "review"
        cmd = self.command()
        i = cmd.index("--witness-dir")
        del cmd[i:i + 2]
        cmd.extend(["--grant-interpretation", str(path)])
        path.write_bytes(encoded(review))
        self.invoke(cmd, 2)
        self.assertEqual(self.opens, 0)
        path.write_bytes(encoded(dict(review, power_on_image=list(WITNESS))))
        self.assertTrue(self.invoke(cmd, 0)["evidence"]["closed"])
        self.assertEqual(self.cycles, [])
        self.assertNotIn(b"program-reload", self.port.sent)

    def test_required_and_disjoint_options(self):
        for mode, extra in (("program-finish", ["--power-on-image", *WITNESS]),
                            ("program-dispatch", ["--provision-log"]),
                            ("program-dispatch", ["--segment-action", "general-call-reset"]),
                            ("program-finish", ["--job-timeout-ms", "1000"])):
            with self.subTest(extra=extra), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                cli.main(self.command(mode) + extra)
        for flag in ("--confirm-nonvolatile", "--physical-unit", "--cycle-budget", "--power-on-image",
                     "--reload", "--ledger", "--checkpoint", "--flash-sha256"):
            cmd = self.command()
            cmd.remove(flag)
            with self.subTest(flag=flag), redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                cli.main(cmd)
        self.assertEqual(self.opens, 0)

    def test_preflight(self):
        for key, value in (("--grant", "-"), ("--baud", "0"), ("--timeout", "nan"),
                           ("--witness-dir", str(self.root / "missing")), ("--flash-sha256", "0" * 64),
                           ("--restore-words", "2:7,8:17476"), ("--cycle-budget", "2:1,8:2"),
                           ("--physical-unit", "other"), ("--power-on-image", "unwitnessed"),
                           ("--checkpoint", str(self.path)), ("--job-timeout-ms", "0"),
                           ("--acknowledge-traceability-loss", None), ("--witness-dir", None)):
            cmd = self.command()
            i = cmd.index(key)
            if value is None:
                del cmd[i:i + (2 if key == "--witness-dir" else 1)]
            else:
                cmd[i + 1] = value
            with self.subTest(key=key):
                self.invoke(cmd, 2)
        self.invoke(self.command("program-finish"), 2)
        self.invoke(self.command() + ["--port=double"], 2)
        self.assertEqual(self.opens, 0)
        self.assertEqual(self.record(), self.clean)

    def test_missing_observer(self):
        self.finish_script()
        self.reply = lambda fields: None
        summary = self.invoke(self.command(), 3)
        self.assertIn("Timeout", summary["error"])
        self.assertEqual(summary["evidence"]["cycles"], [dict(request=self.cycles[0])])
        self.assertNotIn(b"program-reload", self.port.sent)
        self.held()

    def test_unrelated_cycle(self):
        for code, reply in ((2, lambda r: encoded(dict(r, nonce="stale"))),
                            (3, lambda r: encoded(dict(r, stable_power=1))),
                            (2, lambda r: b'{"nonce":"forged",' + encoded(r)[1:])):
            self.finish_script()
            self.reply = reply
            result = self.invoke(self.command(), code)
            self.assertEqual(result["evidence"]["result"]["terminal"]["status"], "OK")
            self.assertEqual(self.record()["controller"]["state"], "PENDING")
            self.assertNotIn(b"program-reload", self.port.sent)
            self.held()

    def test_interruption_then_pending_program(self):
        self.finish_script()
        self.responses[39] = b""
        self.invoke(self.command(), 3)
        self.assertEqual(self.record()["controller"]["state"], "PENDING")
        self.finish_script(restart=True)
        with patch("secrets.randbelow", return_value=56):
            self.invoke(self.command(), 2)
            self.assertEqual(self.opens, 0)
            result = self.invoke(self.command("program-finish"), 3)
        self.assertTrue(result["evidence"]["finish"]["verified"])
        self.assertFalse(result["evidence"]["closed"])
        self.assertNotIn(b" job ", self.port.sent)
        self.assertTrue(self.held()["program"]["verified"])

    def test_interrupt_second_witness(self):
        self.prepare()

        def respond(fields):
            if fields["token"] == "2":
                raise KeyboardInterrupt
            return encoded(fields)

        self.reply = respond
        summary = self.invoke(self.command(), 3)
        evidence = summary["evidence"]
        self.assertTrue(evidence["finish"]["verified"])
        self.assertEqual(evidence["restoration"]["result"]["terminal"]["status"], "OK")
        self.assertEqual(self.port.sent.count(b"program-reload"), 1)
        self.assertIsNone(self.held()["restore"])
        self.assertEqual(self.record()["controller"]["state"], "PENDING")
        self.assertEqual((evidence["log_generation"], evidence["log_state"]), (6, "PENDING"))
        self.pending_restoration()
        self.reply = encoded
        with patch("secrets.randbelow", return_value=56):
            proof = self.invoke(self.command("program-finish"), 0)["evidence"]
        self.assertTrue(proof["closed"])
        self.assertEqual(proof["phase"], "restore")
        self.assertEqual(proof["saved"]["restore"], evidence["restoration"]["journal"]["restore"])
        self.assertNotIn(b" job ", self.port.sent)

    def test_failed_program(self):
        self.finish_script(lost_ack=True)
        summary = self.invoke(self.command(), 1)
        self.assertFalse(summary["evidence"]["closed"])
        self.assertEqual(summary["evidence"]["log_state"], "CLEAN")
        self.held()

    def test_hold_at_exclusive_open(self):
        self.finish_script()
        original = self.port.open

        def acquire():
            original()
            path = self.root / "docs/hil/2026-12-15-isolated/first/restoration.json"
            unit = {name: self.scope[name] for name in hil.restoration.UNIT_FIELDS}
            replace = dict(hardware={}, desired={}, initialized=False, trust="UNKNOWN")
            hil.restoration.Disposition(path, unit, 8).begin("trial", 1, replace, 0)

        self.port.open = acquire
        self.invoke(self.command(), 2)
        self.assertEqual(self.port.sent, b"")
        self.assertEqual(self.record(), self.clean)

    def test_lost_reload_and_postimage(self):
        for req, generation, state in ((41, 3, "PENDING"), (43, 4, "CLEAN")):
            self.finish_script()
            self.responses[req] = b""
            evidence = self.invoke(self.command(), 3)["evidence"]
            self.assertEqual(self.record()["controller"]["state"], state)
            with self.subTest(req=req):
                self.assertEqual((evidence["log_generation"], evidence["log_state"]), (generation, state))
                cycle, = evidence["cycles"]
                self.assertEqual(cycle["request"], self.cycles[-1])
                self.assertEqual(json.loads(bytes.fromhex(cycle["reply_hex"]))["nonce"], self.cycles[-1]["nonce"])
                if state == "CLEAN":
                    self.assertFalse(evidence["finish"]["verified"])
                    self.assertEqual(evidence["finish"]["reload"]["terminal"]["status"], "OK")
            self.held()

    def test_failed_archive(self):
        self.prepare(high=0, data=17476)
        with patch.object(hil, "publish", side_effect=OSError("simulated failure")):
            reply = self.invoke(self.command(), 1)
        summary = json.loads((Path(reply["acquisition_directory"]) / "summary.json").read_bytes())
        self.assertEqual(summary["physical"], "FAIL")
        self.assertTrue(summary["evidence"]["closed"])


if __name__ == "__main__":
    native.EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
