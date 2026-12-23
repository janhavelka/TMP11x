"""One isolated host segment, two independent action grants. No serial port."""

import asyncio
from copy import deepcopy
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hil_tmp11x_images as images
import hil_tmp11x_runner as runner
import hil_tmp11x_segment as segment
import hil_tmp11x_serial as hil

LIBRARY = json.loads((ROOT / "library.json").read_bytes())["version"]
RESET, SCAN = hil.SEGMENT_ACTIONS


def encoded(value):
    return json.dumps(value).encode()


def selection(action, capacity=None, model="TMP117"):
    argv = ["segment-fixture", "--model", model, "--grant", "-", "--executable", str(EXE),
            "--library", LIBRARY, "--segment-action", action, "--participants", "72,72,73", "--confirm-" + action]
    scope = dict(fixture="host-fixture", port="pipe", address=72, route="direct", peers="73", model=model,
                 exclusive="yes", campaigns="observe," + action, participants="72,72,73")
    if capacity is not None:
        scope["capacity"] = capacity
        argv.extend(("--capacity", str(capacity)))
    return argv, scope


def parse(argv):
    return hil.parser(segment_fixture=True).parse_args(argv)


def rehearse(action, capacity=None, model="TMP117"):
    argv, scope = selection(action, capacity, model)
    args = parse(argv)
    return asyncio.run(segment.run_fixture(args, lambda: hil.check_grant(encoded(scope), args)))


class Segment(unittest.TestCase):
    def test_scopes(self):
        for action, capacity, other in ((RESET, None, SCAN), (SCAN, 3, RESET)):
            argv, scope = selection(action, capacity)
            args = parse(argv)
            grant = hil.check_grant(encoded(scope), args)
            self.assertEqual(grant["grant_sha256"], sha256(encoded(scope)).hexdigest())
            as_text = "\n".join(f"{key}={value}" for key, value in scope.items()).encode()
            self.assertEqual(hil.check_grant(as_text, args)["method"], "key-value")
            original = b"Isolated two chip simulation with an alias. " + action.encode()
            review = dict(scope=scope, note="host only", grant_sha256=sha256(original).hexdigest(),
                          bus_hz=100000, trial_cycle=None, poll_ready=False,
                          segment_action=action, participants="72,72,73")
            if capacity:
                review["capacity"] = capacity
            self.assertEqual(hil.check_grant(original, args, encoded(review))["method"], "reviewed-prose")
            with self.assertRaises(hil.Blocked):
                hil.check_grant(original + b" ", args, encoded(review))
            with self.assertRaises(hil.Blocked):
                hil.check_grant(as_text, args, encoded(dict(review, grant_sha256=sha256(as_text).hexdigest())))
            conflict = original + b"\nsegment_action=" + other.encode()
            with self.assertRaisesRegex(hil.Blocked, "structured"):
                hil.check_grant(conflict, args, encoded(dict(review, grant_sha256=sha256(conflict).hexdigest())))
            for change in (dict(segment_action=other), dict(participants="72,73"), dict(capacity=True)):
                with self.assertRaises(hil.Blocked):
                    hil.check_grant(original, args, encoded({**review, **change}))
            for change in (dict(campaigns="observe," + other), dict(campaigns="observe"), dict(campaigns=action),
                           dict(exclusive="no"), dict(participants="72,73"), dict(participants="72,73,72"),
                           dict(peers="none"), dict(capacity=1), dict(capacity=True), dict(capacity="3"),
                           dict(reload="general-call-reset"), dict(route="mux"), dict(port="COM1")):
                narrow = {**scope, **change}
                with self.subTest(action=action, change=change):
                    with self.assertRaises(hil.Blocked):
                        hil.check_grant(encoded(narrow), args)
                    with self.assertRaises(hil.Blocked):
                        hil.check_grant(original, args, encoded(dict(review, scope=narrow)))
            for key in ("exclusive", "participants", "campaigns", *(() if capacity is None else ("capacity",))):
                with self.assertRaises(hil.Blocked):
                    hil.check_grant(encoded({k: v for k, v in scope.items() if k != key}), args)
            for protocol in (1, 2):
                with self.assertRaisesRegex(ValueError, "no admitted"):
                    images.check_image_routes(args, dict(protocol=protocol, profile="dedicated",
                                                        route_classes=["observe", action]))
            args.mode = "serial"
            with self.assertRaises(hil.Blocked):
                hil.check_grant(encoded(scope), args)

    def test_runner(self):
        for model in sorted(hil.MODELS):
            reset = rehearse(RESET, model=model)
            self.assertTrue(reset["ok"])
            self.assertEqual(reset["after"]["general_calls"], "1")
            self.assertEqual(reset["physical"], "NOT RUN")
            self.assertTrue(rehearse(SCAN, 3, model)["ok"])
        for capacity in range(1, 6):
            evidence = rehearse(SCAN, capacity)
            self.assertEqual(evidence["ok"], capacity >= 3)
            self.assertEqual(len(evidence["reply"]["rows"]), min(capacity, 2))
            self.assertEqual(evidence["after"]["alert_responses"], str(min(3, capacity)))

    def test_grant_changed_before_command(self):
        request = runner.FixtureSession._request
        seen = []

        async def watch(session, command, *args, **kwargs):
            seen.append(command)
            return await request(session, command, *args, **kwargs)

        for action, capacity in ((RESET, None), (SCAN, 3)):
            argv, scope = selection(action, capacity)
            args = parse(argv)
            grants = iter((encoded(scope), encoded(scope) + b" "))
            with patch.object(runner.FixtureSession, "_request", watch), self.assertRaisesRegex(ValueError, "grant changed"):
                asyncio.run(segment.run_fixture(args, lambda: hil.check_grant(next(grants), args)))
            self.assertEqual(seen, ["version", "bus", "caps", "jobs", "xfer"])
            seen.clear()

    def test_changed_boot_identity(self):
        receive = runner.FixtureSession._receive

        async def changed(session):
            record = await receive(session)
            if record["type"] == "session":
                record["id"] = session._last_reported_id = "4374"
            return record

        with patch.object(runner.FixtureSession, "_receive", changed), patch.object(
                runner.FixtureSession, "_request") as request:
            with self.assertRaisesRegex(runner.ProtocolError, "identity"):
                rehearse(RESET)
            request.assert_not_called()

    def test_wire_evidence(self):
        for action, capacity, mutations in (
            (RESET, None, [("terminal", "attempted", "0"), ("terminal", "aggregate_ack", "0"),
                           ("after", "general_calls", "2")]),
            (SCAN, 3, [("terminal", "stop", "WORK_LIMIT"), ("terminal", "callbacks", "2"),
                       ("terminal", "transfer_status", "I2C_NACK"), ("after", "alert_responses", "2"),
                       ("row", "high", "0"), ("row", "raw", "144"), ("row", "listed", "0")]),
        ):
            result = rehearse(action, capacity)
            for where, key, value in mutations + [("after", "reads", "1"), ("after", "data_writes", "1"),
                                                  ("terminal", "participants", "72,73")]:
                changed = deepcopy(result)
                reply = runner.Reply(**changed["reply"])
                record = changed["after"] if where == "after" else reply.terminal if where == "terminal" else reply.rows[0]
                record[key] = value
                with self.subTest(key=key), self.assertRaises(runner.ProtocolError):
                    segment._check_fixture(reply, changed["after"], capacity)

    def test_entrypoint(self):
        for action, capacity, other in ((RESET, None, SCAN), (SCAN, 1, RESET), (SCAN, 3, RESET)):
            argv, scope = selection(action, capacity)
            argv.remove("--confirm-" + action)
            for flag, code in (([], 2), (["--confirm-" + other], 2),
                               (["--confirm-" + action], int(capacity == 1))):
                run = subprocess.run([sys.executable, "-B", runner.__file__, *argv, *flag],
                                     input=encoded(scope), capture_output=True, timeout=10)
                self.assertEqual(run.returncode, code, run.stderr or run.stdout)
                if code != 2:
                    self.assertEqual(json.loads(run.stdout)["ok"], code == 0)


if __name__ == "__main__":
    EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
