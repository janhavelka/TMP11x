"""Witnessed THIGH marker, addressed reset and restoration through a compiled CLI pipe."""

import asyncio
import contextlib
from dataclasses import asdict
from datetime import datetime, timedelta
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from hil_tmp11x_campaigns import run_campaign
from hil_tmp11x_power_on import WITNESS
from hil_tmp11x_protocol import ProtocolError, U32_MAX
from hil_tmp11x_restoration import Disposition, state
from hil_tmp11x_runner import compiled_fixture
from hil_tmp11x_trial import _profile
from test_hil_serial import FakePort, FIELDS, MARKER, MARKER_SCOPE, SerialSetup, grant, hil

LIBRARY = json.loads((ROOT / "library.json").read_text())["version"]
OBSERVATIONS = {"version", "bus", "xfer", "identity", "dump", "settings", "health"}


class MarkerUnitTests(SerialSetup):
    def setUp(self):
        super().setUp()
        self.install_v2("volatile-cycle", "addressed-reset")
        self.original.write_bytes(grant(MARKER_SCOPE))
        self.archive = self.root / "docs/hil"
        self.label = MARKER_SCOPE["physical_unit"]
        git = patch.object(hil.subprocess, "run")
        git.start().return_value.stdout = "a" * 40
        self.addCleanup(git.stop)

        async def interrupt(args, wire, summary, run, verify_scope, *, disposition, held):
            summary["active_suite"] = "volatile-reset-marker"
            baseline = {"hardware": {"high_counts": 24576}, "desired": {"high_counts": 24576},
                        "initialized": 0, "trust": "UNKNOWN", "dump": [{"reg": "EEPROM1", "raw": "100"}],
                        "marker_counts": 24577}
            disposition.begin(summary["active_suite"], 1, baseline, 0)
            raise KeyboardInterrupt

        with patch.object(hil, "open_port", return_value=FakePort([])), patch.object(hil, "run_session", interrupt), \
                contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(hil.main([*self.argv, "--physical-unit", self.label, *MARKER]), 1)
        path, = self.archive.glob("*/*/restoration.json")
        self.record = json.loads(path.read_bytes())
        self.assertEqual(self.record["status"], "OPEN")

    def test_hold_follows_unit_to_another_fixture_before_open(self):
        moved = dict(MARKER_SCOPE, fixture="other fixture", port="other-port")
        self.original.write_bytes(grant(moved))
        args = self.with_options("--fixture", moved["fixture"], "--port", moved["port"],
                                 "--physical-unit", self.label, *MARKER)
        with patch.object(hil, "open_port", side_effect=hil.Blocked("unexpected open")) as opened, \
                contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(hil.main(args), 2)
        opened.assert_not_called()
        self.assertIn(self.record["baseline_sha256"], json.loads(out.getvalue())["reason"])
        self.assertEqual(self.record["unit"]["physical_unit"], self.label)

    def test_restore_selection_requires_the_held_unit_before_open(self):
        digest = self.record["baseline_sha256"]
        self.original.write_bytes(b"Restore the captured marker baseline on the named fixture.")
        for label in (None, "another-device", self.label):
            scope = dict(FIELDS, campaigns="observe,volatile-restore", exclusive=True)
            review = dict(scope=scope, note="exclusive simulated repair", grant_sha256=hil.digest(self.original),
                          bus_hz=100000, poll_ready=False, trial_cycle=None, restore_baseline=digest)
            args = [*self.argv, "--restore-baseline", digest, "--grant-interpretation", str(self.root / "review")]
            if label:
                scope["physical_unit"] = review["physical_unit"] = label
                args.extend(["--physical-unit", label])
            (self.root / "review").write_text(json.dumps(review))
            with self.subTest(label=label), contextlib.redirect_stdout(io.StringIO()), \
                    patch.object(hil, "open_port", side_effect=hil.Blocked("mock open")) as opened:
                self.assertEqual(hil.main(args), 2)
                self.assertEqual(opened.call_count, int(label == self.label))

    def test_witness_requires_the_held_unit_even_with_matching_shadows(self):
        later = datetime.fromisoformat(self.record["opened_utc"]) + timedelta(seconds=1)
        for label in (None, "another-device", self.label):
            fixture = dict(FIELDS, address=72)
            if label:
                fixture["physical_unit"] = label
            path = self.archive / "2026-12-22-fixture" / str(label) / "summary.json"
            path.parent.mkdir(parents=True)
            hil.write_json(path, {"utc": later.isoformat(), "fixture": fixture, "trial": {
                "restoration": "PASS", "restoration_readback": self.record["baseline"]}})
            digest = hil.digest(path)
            hil.write_json(path.with_name("manifest.json"), {"sha256": {"summary.json": digest}})
            with self.subTest(label=label):
                if label == self.label:
                    hil.restoration.verify_witness(self.archive, digest, self.record)
                else:
                    with self.assertRaises(ValueError):
                        hil.restoration.verify_witness(self.archive, digest, self.record)


class ResetMarkerTests(unittest.TestCase):
    async def marker(self, *, model="TMP117", fault=None, short_at=None, protocol=2):
        async with compiled_fixture(self.executable, model, LIBRARY, protocol=protocol,
                                    stimulus="continuous", stimulus_period_us=15500, reset_image="defaults",
                                    short_at=short_at) as session:
            await session.connect()
            bus = (await session.observe("bus")).terminal
            image = None
            if protocol == 2 and model not in {"TMP116", "TMP116N"} and fault != "missing":
                image = await session.run_power_on_image(*WITNESS, fresh=True)
                self.assertTrue(image.ok)
            observation = await session.run_observation_campaign()
            self.assertTrue(observation.ok)
            initial = _profile(observation.registers, model, observation.identity["raw"], protocol=protocol)
            if fault == "different":
                image.capture.rows[3].update(raw="24577", counts="24577")
            elif fault == "one-shot":
                image.capture.rows[2]["raw"] = str(0x0e20)
            elif fault == "unlocked":
                image.capture.rows[1]["raw"] = str(0x8000)
            elif fault == "early":
                image.capture.rows[1]["startup_proven"] = "0"
            elif fault in ("session", "addr", "model"):
                image.capture.rows[3][fault] = {"session": "0", "addr": "73", "model": "TMP119"}[fault]
            elif fault == "prior-write":
                image.initial["data_writes"] = "1"
            original = session._request
            calls = []
            persisted = None
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "restoration.json"
                disposition = Disposition(path, {"model": model, "address": 72}, int(bus["authorized_mask"]))

                def persist(baseline):
                    nonlocal persisted
                    persisted = session.last_request, session.decoder.previous_seq, session._last_counts["reads"]
                    self.assertEqual(session._last_counts["data_writes"], 0)
                    disposition.begin("volatile-reset-marker", 1, baseline, 0)

                def scope():
                    return not (fault == "withdrawn" and "limits -32768 24577" in calls)

                async def capture(command, *args, **kwargs):
                    if command in ("limits", "reset", "recover", "adopt", "end"):
                        held = json.loads(path.read_bytes())
                        self.assertEqual(held["status"], "OPEN")
                        self.assertEqual(held["baseline"]["power_on_image"], asdict(image))
                        self.assertEqual(held["baseline"]["marker_counts"], 24577)
                    calls.append(" ".join((command, *args)))
                    reply = await original(command, *args, **kwargs)
                    if fault == "headroom" and calls[-4:] == ["dump", "settings", "health", "xfer"]:
                        session.last_request = U32_MAX - 82
                    if fault == "extra-write" and command == "limits":
                        self.assertEqual((await original("recover")).terminal["status"], "OK")
                    if command == "reset":
                        if fault == "ambiguous":
                            reply.terminal["status"] = "I2C_TIMEOUT"
                        elif fault == "lost":
                            raise ProtocolError("lost reply after reset dispatch")
                        elif fault == "no-reload":
                            # Simulate the alternate silicon outcome at the reply boundary.
                            reply.terminal.update(status="OK", detail="0", profile_trust="UNKNOWN")
                        elif fault == "wrong-id":
                            reply.terminal["id"] = "4375"
                        elif fault == "misattributed":
                            reply.terminal["write_attempts"] = "0"
                        elif fault == "wrong-field":
                            reply.terminal["detail"] = "1"
                    if command == "dump" and "reset" in calls:
                        if fault == "no-reload":
                            next(row for row in reply.rows if row["reg"] == "THIGH").update(raw="24577", counts="24577")
                        if fault == "shadow":
                            next(row for row in reply.rows if row["ptr"] == "5")["raw"] = "9"
                        if fault == "bad-final" and "end" in calls:
                            next(row for row in reply.rows if row["reg"] == "THIGH").update(raw="0", counts="0")
                    if "reset" in calls and command in ("health", "settings", "identity"):
                        occurrence = calls[calls.index("reset"):].count(command)
                        if fault == "online" and command == "health" and occurrence == 1:
                            reply.terminal["online"] = "1"
                        if fault == "affected" and command == "settings" and occurrence == 1:
                            reply.terminal["affected"] = "1"
                        if fault == "trust" and command == "settings" and occurrence == 2:
                            reply.terminal["trust"] = "VERIFIED"
                        if fault == "generation" and command == "identity" and occurrence == 2:
                            reply.terminal["generation"] = "999"
                    return reply

                session._request = capture
                session.restoration_checkpoint = disposition.checkpoint
                outcome = await run_campaign(session, "reset-marker", persist, scope,
                                             qualified_id=observation.identity, qualified_bus=bus,
                                             fixture={"reset_image": initial, "power_on_image": image})
                disposition.finish(outcome)
                record = json.loads(path.read_bytes()) if path.exists() else None
                if fault == "bad-final":
                    self.assertEqual(calls.count("dump"), 8)  # No second read after failed restoration.
                    self.assertEqual(outcome["restoration_readback"]["hardware"]["high_counts"], 0)
                if outcome["restoration"] == "PASS":
                    request, seq, reads = persisted
                    self.assertEqual((session.last_request - request, session.decoder.previous_seq - seq), (83, 153))
                    self.assertEqual(session._last_counts["reads"] - reads, 124)
                writes = session._last_counts["data_writes"]
                actions = [c for c in calls if c.split()[0] not in OBSERVATIONS]
                return outcome, actions, record, writes

    def test_witnessed_reload_and_guarded_restoration(self):
        for model in ("TMP117", "TMP117M", "TMP117N", "TMP119"):
            with self.subTest(model=model):
                result, actions, record, writes = asyncio.run(self.marker(model=model))
                self.assertEqual((result["primary"], result["restoration"]), ("PASS", "PASS"), result)
                self.assertEqual(actions, ["adopt continuous 4 8 -32768 24576 alert low threshold unmanaged",
                                           "limits -32768 24577", "reset", "recover", "limits -32768 24576", "end"])
                self.assertEqual((record["status"], writes), ("VERIFIED", 13))
                self.assertEqual(record["readback"], state(record["baseline"]))
                self.assertEqual(result["trial_readback"]["hardware"]["high_counts"], 24577)
                marker = result["reset_marker"]
                self.assertEqual((marker["stored_raw"], marker["marker_counts"]), (0x6000, 0x6001))
                self.assertEqual((marker["status"], marker["write_attempts"]), ("CONFIG_MISMATCH", 1))
                self.assertEqual(marker["readback"]["hardware"], record["baseline"]["hardware"])
                self.assertEqual(marker["readback"]["desired"]["high_counts"], 24577)
                self.assertEqual((marker["readback"]["initialized"], marker["readback"]["trust"]), (0, "DIRTY"))
                self.assertEqual([step["write_attempts"] for step in result["restore_steps"]], [4, 4, 0])

    def test_refuse_before_baseline(self):
        for options in ({"model": "TMP116"}, {"model": "TMP116N"}, {"protocol": 1},
                        *({"fault": f} for f in ("missing", "different", "session", "addr", "model", "prior-write",
                                                "one-shot", "unlocked", "early", "headroom"))):
            with self.subTest(options=options):
                result, actions, record, writes = asyncio.run(self.marker(**options))
                self.assertIn(result["primary"], ("NOT RUN", "BLOCKED"))
                self.assertEqual((result["restoration"], actions, record, writes), ("NOT RUN", [], None, 0))
                if options.get("fault") == "one-shot":
                    self.assertIn("one-shot MOD", result["primary_error"])

    def test_ambiguity_prevents_dependent_writes(self):
        for fault in ("withdrawn", "extra-write", "ambiguous", "lost", "no-reload", "wrong-id",
                      "misattributed", "wrong-field", "shadow", "online", "affected", "trust"):
            with self.subTest(fault=fault):
                result, actions, record, _ = asyncio.run(self.marker(fault=fault))
                self.assertEqual((result["primary"], result["restoration"], record["status"]),
                                 ("FAIL", "BLOCKED", "OPEN"), result)
                self.assertEqual(actions[-1], "limits -32768 24577" if fault in ("withdrawn", "extra-write") else "reset")
                self.assertLessEqual(actions.count("reset"), 1)
                self.assertEqual(result["restore_steps"], [])
                if fault == "no-reload":
                    self.assertIn("did not return the witnessed profile", result["primary_error"])

    def test_marker_recovery_rechecks_generation_before_dispatch(self):
        result, actions, record, writes = asyncio.run(self.marker(fault="generation"))
        self.assertEqual((result["primary"], result["restoration"], record["status"]), ("PASS", "BLOCKED", "OPEN"))
        self.assertEqual((actions[-1], writes), ("reset", 5))
        self.assertTrue(result["continuity_lost"])
        self.assertEqual(result["restore_steps"], [{"command": "recover", "status": "FAIL"}])

    def test_interrupted_profile_readbacks_and_final_drift_keep_hold(self):
        # Compiled short reads at THIGH during marker verification, reset,
        # explicit replay and the final full dump. The last case changes a
        # complete final readback after all commands reported success.
        for options, terminal in (({"short_at": 64}, "limits -32768 24577"), ({"short_at": 84}, "reset"),
                                  ({"short_at": 115}, "recover"), ({"short_at": 155}, "end"),
                                  ({"fault": "bad-final"}, "end")):
            with self.subTest(options=options):
                result, actions, record, _ = asyncio.run(self.marker(**options))
                self.assertEqual(actions[-1], terminal)
                self.assertEqual(result["primary"], "PASS" if terminal in ("recover", "end") else "FAIL")
                self.assertIn(result["restoration"], ("FAIL", "BLOCKED"))
                self.assertEqual(record["status"], "OPEN")


if __name__ == "__main__":
    ResetMarkerTests.executable = sys.argv.pop(1)
    unittest.main()
