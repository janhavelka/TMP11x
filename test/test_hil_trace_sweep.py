"""Rehearse the stock serial entry point through pipes to a deterministic MCU fixture."""

import argparse
import asyncio
import contextlib
from hashlib import sha256
import io
import json
import math
from pathlib import Path
import queue
import subprocess
import sys
import tempfile
import threading
import unittest
from unittest.mock import patch
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hil_tmp11x_serial as hil
from hil_tmp11x_runner import ObservationSession


class FixturePort:
    """Only transport and host sleeps are virtual. Admission and publication use stock code."""

    def __init__(self, executable, source, elf):
        self.exe = executable
        self.image_args = ["--image-revision", source, "--image-elf", elf]
        self.lines = queue.Queue()
        self.buffer = b""
        self.tick_ms = 0

    def __enter__(self):
        self.proc = subprocess.Popen([self.exe, "--profile", "closure", *self.image_args],
                                     stdin=subprocess.PIPE, stdout=subprocess.PIPE)

        def receive():
            for line in self.proc.stdout:
                self.lines.put(line)

        self.reader = threading.Thread(target=receive, daemon=True)
        self.reader.start()
        return self

    def __exit__(self, *_):
        self.proc.stdin.close()
        try:
            self.proc.wait(timeout=5)
        finally:
            if self.proc.poll() is None:
                self.proc.kill()
                self.proc.wait()
            self.reader.join(5)
            self.proc.stdout.close()

    def write(self, data):
        self.tick_ms += 1
        self.proc.stdin.write(self.tick_ms.to_bytes(4, "little") + data)
        self.proc.stdin.flush()
        return len(data)

    def read(self, size):
        if not self.buffer:
            try:
                self.buffer = self.lines.get(timeout=0.005)
            except queue.Empty:
                return b""
        chunk, self.buffer = self.buffer[:size], self.buffer[size:]
        return chunk

    async def sleep(self, seconds):
        self.tick_ms += math.ceil(1000 * seconds)
        await asyncio.sleep(.002)


class TraceSweep(unittest.TestCase):
    def setUp(self):
        if self.evidence_dir:
            self.root = self.evidence_dir / self._testMethodName
            self.root.mkdir(parents=True, exist_ok=False)
        else:
            tmp = tempfile.TemporaryDirectory()
            self.addCleanup(tmp.cleanup)
            self.root = Path(tmp.name)
        self.docs = self.root / "review/docs"
        self.docs.mkdir(parents=True)
        self.grant = self.root / "synthetic-scope.txt"
        self.grant.write_bytes(b"Host-only trace rehearsal on the compiled fixture over pipes.")
        self.review = self.root / "interpretation.json"
        self.image = self.root / "synthetic.bin"
        self.inventory = self.docs / "synthetic-images.json"
        self.source, self.elf = "a" * 40, hil.digest(Path(self.executable))
        if self.closure_bin:
            self.assertEqual(self._testMethodName, "test_primary_closure",
                             "--closure-bin applies only to TraceSweep.test_primary_closure")
            from hil_tmp11x_images import INVENTORY, load_inventory
            row, = [r for r in load_inventory(INVENTORY) if r["bin_sha256"] == hil.digest(self.closure_bin)]
            self.assertEqual((row["backend"], row["target"], row["bus_hz"], row["address_mask"], row["protocol"]),
                             ("IDF", "esp32s3", 400000, 8, 1))
            self.assertIn("trace", row["route_classes"])
            self.source, self.elf, self.image, self.inventory = row["source"], row["elf_sha256"], self.closure_bin, INVENTORY
        self.scope = {"fixture": "host-rehearsal", "port": "PIPE", "model": "TMP117", "address": 75,
                      "route": "direct", "peers": "none", "exclusive": True,
                      "campaigns": ["observe", "trace", "volatile-trace"]}
        self.common = ["--fixture", "host-rehearsal", "--port", "PIPE", "--baud", "115200", "--model", "TMP117",
                       "--address", "0x4B", "--route", "direct", "--peers", "none", "--package", "simulated",
                       "--supply", "unknown", "--add0", "simulated", "--alert", "open", "--bus-hz", "400000",
                       "--library", json.loads((ROOT / "library.json").read_bytes())["version"],
                       "--firmware", self.source, "--build", self.elf, "--target", "esp32s3", "--timeout", "8",
                       "--image", str(self.image), "--grant", str(self.grant), "--grant-interpretation", str(self.review),
                       "--output", str(self.root / "raw"), "--archive-raw"]
        (self.docs / "cli-protocol.md").write_text("synthetic run of the v1 protocol")
        for key, value in (("ROOT", self.docs.parent), ("HANDOFF", ROOT / "docs/firmware-cli-handoff.md"),
                           ("INVENTORY", self.inventory)):
            patcher = patch.object(hil, key, value)
            patcher.start()
            self.addCleanup(patcher.stop)

    def receipt(self, classes):
        payload = bytearray(256)
        payload[0], payload[12], payload[23] = 0xe9, 9, 1
        payload[32:36] = bytes.fromhex("3254cdab")
        payload[0xb0:0xd0] = bytes.fromhex(self.elf)
        payload.extend(self.source.encode() + b"\0route_may_clear\0ready_at_admission\0write_attempts\0")
        if "trace" in classes:
            payload.extend(b"trace-ready\0trace-page\0trace-release\0max_separation_us\0")
        self.image.write_bytes(payload + sha256(payload).digest())
        self.inventory.write_text(json.dumps([{"source": self.source, "backend": "IDF", "target": "esp32s3",
                                               "profile": "synthetic-closure", "protocol": 1, "address_mask": 8,
                                               "bus_hz": 400000, "route_classes": classes, "elf_sha256": self.elf,
                                               "bin_sha256": hil.digest(self.image)}]))

    def invoke(self, mode, options):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            code = hil.main([mode, *self.common, *options])
        return code, json.loads(out.getvalue())

    def authorize(self, options):
        code, dry = self.invoke("dry-run", options)
        self.assertEqual(code, 0, dry)
        plan = dry["trace_plan"]
        review = {"scope": self.scope, "note": "compiled fixture only", "bus_hz": 400000, "trial_cycle": None,
                  "poll_ready": False, "grant_sha256": hil.digest(self.grant), "trace_plan": plan}
        if plan["repetitions"] > 1:
            review["repeat"] = plan["repetitions"]
        if plan["selection"] == "avg":
            review["campaign"] = ["avg"]
        self.review.write_text(json.dumps(review))
        return plan

    def test_denied_before_open(self):
        options = ["--trace-sweep", "guarded", "--repeat", "20"]
        self.receipt(["observe", "volatile-cycle", "trace"])
        self.authorize(options)
        with patch.object(hil, "open_port", side_effect=AssertionError) as port:
            self.receipt(["observe", "volatile-cycle"])
            code, result = self.invoke("serial", options)
            self.assertEqual((code, result["physical"]), (3, "NOT RUN"))
            self.receipt(["observe", "trace"])
            code, result = self.invoke("serial", options)
            self.assertEqual(code, 2)
            self.assertIn("volatile-cycle", result["reason"])
            self.receipt(["observe", "trace", "volatile-cycle"])
            for changed in (["--repeat", "19"], ["--trace-exposure-us", "900000"], ["--trace-seed", "1"],
                            ["--trace-intervals-us", "500,1000"], ["--trace-sweep", "bind-only"]):
                with self.subTest(changed=changed):
                    altered = options.copy()
                    if changed[0] in altered:
                        altered[altered.index(changed[0]) + 1] = changed[1]
                    else:
                        altered.extend(changed)
                    code, result = self.invoke("serial", altered)
                    self.assertEqual(code, 2)
                    self.assertIn("trace_plan", result["reason"])
            self.scope["campaigns"].remove("volatile-trace")
            self.authorize(options)
            self.assertIn("volatile-trace", self.invoke("serial", options)[1]["reason"])
            port.assert_not_called()

    def run_pipe(self, options, expected_exit=0, *, short_at=None):
        plan = self.authorize(options)
        transport = FixturePort(self.executable, self.source, self.elf)
        if short_at is not None:
            transport.image_args.extend(["--short-at", str(short_at)])
        revision = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, capture_output=True, text=True, check=True)
        with patch.object(hil, "open_port", return_value=transport), \
                patch.object(hil.subprocess, "run", return_value=revision), \
                patch.object(ObservationSession, "_poll_sleep", staticmethod(transport.sleep)):
            code, result = self.invoke("serial", options)
        path = Path(result["summary"])
        summary = json.loads(path.read_bytes())
        self.assertEqual(code, expected_exit, (result, summary.get("error"), summary.get("trace_sweep")))
        archive, = self.docs.glob("hil/*/*/manifest.json")
        manifest = json.loads(archive.read_bytes())
        self.assertEqual(manifest["external"]["transcript.jsonl"]["sha256"], hil.digest(path.with_name("transcript.jsonl")))
        self.assertEqual(summary["plan"]["trace_plan"], plan)
        return plan, summary, path, manifest

    def test_primary_closure(self):
        if not self.closure_bin:
            self.receipt(["observe", "volatile-cycle", "trace"])
        plan, summary, path, manifest = self.run_pipe(["--trace-sweep", "guarded", "--repeat", "20", "--trace-seed", "69"])
        self.assertEqual(summary["image"]["backend"], "IDF")
        cell, = summary["trace_sweep"]
        self.assertTrue(cell["qualification"]["schedule_qualified"])
        self.assertEqual((cell["verdict"], len(cell["repetitions"]), plan["capture_count"]), ("PASS", 20, 21))
        tokens = set()
        polls = 0
        for entry in [cell["qualification"], *cell["repetitions"]]:
            self.assertEqual((entry["capture_complete"], entry["restoration"]), (True, "PASS"))
            artifact = path.with_name(entry["evidence"])
            self.assertEqual(hil.digest(artifact), manifest["external"][artifact.name]["sha256"])
            outcome = json.loads(artifact.read_bytes())["outcome"]
            trace = outcome["trace"]
            self.assertGreaterEqual(trace["usable_brackets"], 41)
            self.assertEqual(trace["xfer_delta"]["data_writes"], 0)
            self.assertEqual(trace["polls"], plan["cells"][0]["polls"])
            self.assertEqual(outcome["baseline"]["hardware"], outcome["restoration_readback"]["hardware"])
            self.assertEqual(outcome["restoration_readback"]["initialized"], 0)
            self.assertEqual(trace["verdict"], "PASS")
            tokens.add(trace["admission"]["trace_req"])
            polls += trace["polls"]
        self.assertEqual((polls, len(tokens)), (plan["trace_poll_budget"], 21))

    def test_partial_and_failed_repetitions(self):
        opts = ["--trace-sweep", "guarded", "--repeat", "3"]
        self.receipt(["observe", "volatile-cycle", "trace"])
        plan = self.authorize(opts)
        for middle, restored, expected in (("PASS", "PASS", "INCONCLUSIVE"), ("FAIL", "PASS", "FAIL"),
                                           ("FAIL", "BLOCKED", "INCONCLUSIVE")):
            with self.subTest(middle=middle, restored=restored):
                attempts = iter([("PASS", True, "PASS"), ("PASS", True, "PASS"),
                                 (middle, middle == "FAIL", restored), ("PASS", True, "PASS")])
                async def run_trial(*args, **kwargs):
                    verdict, complete, restore = next(attempts)
                    return {"primary": "PASS", "restoration": restore, "trace": {
                        "verdict": verdict, "capture_complete": complete, "schedule_qualified": complete}}
                run = self.root / (middle + restored)
                run.mkdir()
                summary = {"primary": "PASS", "suites": {}, "restorations": {}}
                with patch("hil_tmp11x_trace_sweep.sweep_trial", side_effect=run_trial):
                    action = hil.run_sweep(None, plan, SimpleNamespace(identity={}), {}, {}, summary, run,
                                           lambda: True, None)
                    if restored == "BLOCKED":
                        with self.assertRaises(hil.Blocked):
                            asyncio.run(action)
                    else:
                        asyncio.run(action)
                self.assertEqual(summary["trace_sweep"][0]["verdict"], expected)

    def test_bind_only(self):
        self.scope.update(campaigns=["observe", "trace"], exclusive=False)
        self.receipt(["observe", "trace"])
        _, summary, path, _ = self.run_pipe(["--trace-sweep", "bind-only", "--trace-intervals-us", "10000"])
        rep, = summary["trace_sweep"][0]["repetitions"]
        self.assertEqual((rep["verdict"], rep["reason"], rep["restoration"]), ("PASS", "cycle_cadence_only", "NOT RUN"))
        raw = json.loads(path.with_name(rep["evidence"]).read_bytes())
        self.assertEqual(raw["outcome"]["trace"]["xfer_delta"]["data_writes"], 0)
        self.assertFalse(any(path.parent.glob("baseline*")))

    def test_guarded_avg(self):
        self.scope["campaigns"] = ["observe", "trace", "volatile-avg"]
        self.receipt(["observe", "volatile-cycle", "trace"])
        _, summary, path, manifest = self.run_pipe(["--campaign", "avg", "--avg-timing", "trace"])
        entry, = summary["avg_trace_files"]
        self.assertEqual(entry["sha256"], manifest["external"][entry["evidence"]]["sha256"])
        outcome = json.loads(path.with_name(entry["evidence"]).read_bytes())
        self.assertEqual((outcome["restoration"], outcome["avg"]["abort"]["verdict"]), ("PASS", "PASS"))
        timing = outcome["avg"]["timing"]
        self.assertEqual([r["samples"] for r in timing], [1, 8, 32, 64])
        self.assertTrue(all(r["method"] == "firmware-trace" and r["verdict"] == "PASS" for r in timing))
        self.assertTrue(all("publication" not in r for r in summary["campaigns"]["avg"]["avg"]["timing"]))

    def test_short_capture_read_holds_guarded_sweep(self):
        self.receipt(["observe", "volatile-cycle", "trace"])
        # The closure fixture has 96 reads before trace admission. Fail poll two.
        _, summary, path, _ = self.run_pipe(["--trace-sweep", "guarded"], expected_exit=2, short_at=98)
        cell, = summary["trace_sweep"]
        self.assertEqual(cell["repetitions"], [])
        outcome = json.loads(path.with_name(cell["qualification"]["evidence"]).read_bytes())["outcome"]
        trace = outcome["trace"]
        self.assertEqual((trace["polls"], trace["capture_status"]), (2, "I2C_SHORT_TRANSFER"))
        self.assertEqual(trace["xfer_delta"], trace["published_xfer_delta"])
        self.assertEqual(trace["publication"][3]["possible_cleared"], "57344")
        self.assertIsNone(trace["profile_after"])
        self.assertTrue(outcome["continuity_lost"])
        self.assertEqual((outcome["restore_steps"], summary["restoration"]), ([], "BLOCKED"))
        held, = self.docs.glob("hil/*/*/restoration.json")
        self.assertEqual(json.loads(held.read_bytes())["status"], "OPEN")

    def test_inconsistent_capture_holds_guarded_sweep(self):
        from hil_tmp11x_trace_pages import read_trace_pages

        async def changed_counts(*args):
            page = await read_trace_pages(*args)
            if page is not None:
                page["xfer_delta"]["data_writes"] = 1
            return page

        self.receipt(["observe", "volatile-cycle", "trace"])
        with patch("hil_tmp11x_trace_capture.read_trace_pages", side_effect=changed_counts):
            _, summary, path, _ = self.run_pipe(["--trace-sweep", "guarded"], expected_exit=2)
        cell, = summary["trace_sweep"]
        self.assertEqual(cell["repetitions"], [])
        self.assertEqual(cell["qualification"]["reason"], "inconsistent_transfer_counts")
        self.assertEqual(summary["restoration"], "BLOCKED")
        held, = self.docs.glob("hil/*/*/restoration.json")
        self.assertEqual(json.loads(held.read_bytes())["status"], "OPEN")
        qualification = json.loads(path.with_name(cell["qualification"]["evidence"]).read_bytes())["outcome"]
        self.assertEqual(qualification["restore_steps"], [])
        self.assertTrue(qualification["trace"]["publication"])


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("fixture")
    parser.add_argument("--evidence-dir", type=Path)
    parser.add_argument("--closure-bin", type=Path, help="rehearse with the imported 400 kHz S3 IDF application")
    args, unittest_args = parser.parse_known_args()
    TraceSweep.executable, TraceSweep.evidence_dir, TraceSweep.closure_bin = args.fixture, args.evidence_dir, args.closure_bin
    unittest.main(argv=[sys.argv[0], *unittest_args])
