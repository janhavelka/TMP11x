"""Exercise the stage 41 volatile campaigns, finite soaks and polling verdicts on the compiled fixture."""

import asyncio
import json
import sys
import tempfile
import unittest
from dataclasses import asdict, replace
from fractions import Fraction
from pathlib import Path
from types import SimpleNamespace
from unittest.mock import AsyncMock, patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hil_tmp11x_trial
from hil_tmp11x_campaigns import (_avg_abort, _ready_period, period_bounds, run_absent_campaign, run_campaign, run_oneshot_soak,
                                  run_reboot_recovery, run_watch_soak)
from hil_tmp11x_protocol import MODELS, ProtocolError, encode_request
from hil_tmp11x_runner import FixtureSession, WatchReply, compiled_fixture
from hil_tmp11x_trace import ReadyRead, TraceLimits, TraceSummary, estimate_trace, fit_periods
from hil_tmp11x_trace_capture import capture_trace

LIBRARY = json.loads((ROOT / "library.json").read_text())["version"]
MUTATIONS = {"begin", "end", "mode", "cycle", "avg", "limits", "alert", "offset", "oneshot", "recover", "reset", "watch"}
FIXTURE_CRITERIA = {"min_c": -10.0, "max_c": 60.0, "max_step_c": 1.0}


class CampaignTests(unittest.TestCase):
    async def campaign(self, name, *, model="TMP117", fault=None, begin=True, soak=None, setup=(), window=2,
                       interval=100, fixture=None, reset_image=None, trace_cells=None, protocol=1, reset_fault=None):
        async with compiled_fixture(self.executable, model, LIBRARY, stimulus="continuous",
                                    stimulus_period_us=15500, reset_image=reset_image, protocol=protocol) as session:
            await session.connect()
            if begin:
                # Bring the fixture's power-on words and the desired profile into agreement.
                begun = (await session._bounded(session._request, "begin")).terminal
                self.assertEqual((begun["status"], begun["profile_trust"]), ("OK", "VERIFIED"), begun)
            for command in setup:
                self.assertEqual((await session._bounded(session._request, *command)).terminal["status"], "OK")
            bus = (await session.observe("bus")).terminal
            identity = (await session.observe("identity")).terminal
            commands = []
            original = session._request
            if fault in ("cancel_trace", "unwritten_drift"):
                # Put the two virtual-time frames in the same pipe write. The
                # independent owner can otherwise finish before Python wakes.
                clock = session.writer
                send = clock.write
                queued_stop = None

                def queue_cancellation(frame):
                    nonlocal queued_stop
                    if b" trace-ready " in frame:
                        token = int(frame.split()[2])
                        queued_stop = encode_request(session.session, token + 1, "stop")
                        clock.pipe.write(clock.timed_frame(frame) + clock.timed_frame(queued_stop))
                    elif queued_stop is not None:
                        self.assertEqual(frame, queued_stop)
                        queued_stop = None  # The normal request now consumes its queued terminal.
                    else:
                        send(frame)

                clock.write = queue_cancellation
            scope_ok = True
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "baseline.json"

                def persist(baseline):
                    with path.open("x", encoding="utf-8") as file:
                        json.dump(baseline, file)

                def scope():
                    if not scope_ok:
                        raise ValueError("grant withdrawn")

                async def capture(command, *args, **kwargs):
                    nonlocal scope_ok, reset_fault
                    commands.append(" ".join((command, *args)))
                    if command in MUTATIONS - {"watch"}:
                        # Every possible write follows the durable baseline.
                        self.assertTrue(path.is_file(), command)
                    if fault == "withdrawn" and command == "dump":
                        scope_ok = False
                    if fault == "lost" and command == "dump" and any(c.startswith("mode ") for c in commands):
                        raise ProtocolError("foreign boot/session")
                    watches = sum(c.startswith("watch") for c in commands)
                    if fault == "extra_write" and command == "watch" and watches == 2:
                        # Another owner writes CONFIG through this adapter inside the second window.
                        other = await original("cycle", "4")
                        self.assertEqual(other.terminal["status"], "OK")
                    if fault == "withdrawn_window" and command == "identity" and watches == 1:
                        scope_ok = False
                    if fault == "invalidate_check" and command == "health" \
                            and commands[-3:-1] == ["invalidate", "xfer"]:
                        # The device was invalidated, but the check fails before the campaign recovers it.
                        reply = await original(command, *args, **kwargs)
                        reply.terminal["initialized"] = "1"
                        return reply
                    reply = await original(command, *args, **kwargs)
                    if reset_fault and command == reset_fault[0] and "reset" in commands:
                        # Change only the first matching reply, leaving all later checks intact.
                        record = reply.rows[0] if command == "dump" else reply.terminal
                        if isinstance(reset_fault[1], int):
                            record["reads"] = record["pointer_writes"] = str(int(record["reads"]) + reset_fault[1])
                        else:
                            record.update(reset_fault[1])
                        reset_fault = None
                    if fault == "reset_drift" and command == "settings" and "reset" in commands \
                            and commands[commands.index("reset"):].count("settings") == 2:
                        reply.terminal["pin"] = "0"
                    if fault == "extra_job_read" and command == "job" and args[0] == "result" \
                            and reply.rows[0].get("read_kind") == "ONE_SHOT":
                        self.assertEqual((await original("identity")).terminal["status"], "OK")
                    if fault == "partial" and commands[-1] == "offset unmanaged":
                        reply.terminal["status"] = "CONFIG_MISMATCH"
                    if fault == "no_trace" and command == "caps":
                        reply.terminal["trace"] = "0"
                    if fault == "extra_trace_read" and command == "trace-page":
                        for row in reply.rows:
                            if row["kind"] == "transfers":
                                row["reads"] = str(int(row["reads"]) + 1)
                    if fault in ("cancel_trace", "unwritten_drift") and command == "trace-ready":
                        stopped = await original("stop")
                        self.assertEqual(stopped.terminal["capture_status"], "CANCELLED")
                    if fault == "unwritten_drift" and command == "settings" and any(
                            cmd.startswith("trace-release ") for cmd in commands):
                        reply.terminal["polarity"] = str(1 - int(reply.terminal["polarity"]))
                    return reply

                session._request = capture
                if soak == "watch":
                    result = {}
                    await run_watch_soak(session, 5, interval, result, window_samples=window, criteria=FIXTURE_CRITERIA)
                elif soak == "oneshot":
                    result = await run_oneshot_soak(session, 5, interval, persist, scope, qualified_id=identity,
                                                    qualified_bus=bus, window_samples=window,
                                                    criteria=FIXTURE_CRITERIA)
                else:
                    result = await run_campaign(session, name, persist, scope, qualified_id=identity,
                                                qualified_bus=bus, fixture=fixture, trace_cells=trace_cells)
                if path.exists():
                    self.assertEqual(json.loads(path.read_text()), result["baseline"])
                return result, commands

    def assertRestored(self, result):
        self.assertEqual((result["primary"], result["restoration"]), ("PASS", "PASS"), result)
        baseline, final = result["baseline"], result["restoration_readback"]
        self.assertEqual((final["hardware"], final["desired"]), (baseline["hardware"], baseline["desired"]))

    def test_mode_and_managed_oneshot(self):
        result, commands = asyncio.run(self.campaign("mode"))
        self.assertRestored(result)
        self.assertEqual([c for c in commands if c.split()[0] in ("mode", "oneshot")],
                         ["mode shutdown", "oneshot 640", "oneshot 640", "oneshot 640", "mode continuous"])
        self.assertEqual([shot["write_attempts"] for shot in result["mode"]["shots"]], [2, 2, 2])
        # The synthetic device keeps MOD=11 after a shot; the readback is recorded, not assumed.
        self.assertEqual(result["mode"]["mod_after_shot"], [3, 3, 3])
        self.assertTrue(any("MOD readback during a shot" in item for item in result["not_run"]))

    def test_averaging_timing_and_partial_block_abort(self):
        result, commands = asyncio.run(self.campaign("avg"))
        self.assertRestored(result)
        timing = result["avg"]["timing"]
        self.assertEqual([t["samples"] for t in timing], [1, 8, 32, 64])
        for t in timing:
            self.assertEqual(t["verdict"], "PASS", t)
            low, high = t["per_conversion_ms"]
            self.assertLessEqual(low, 15.5)
            self.assertGreaterEqual(high, 15.5)
        abort = result["avg"]["abort"]
        self.assertFalse(abort["ready_after_shutdown"])
        self.assertEqual(abort["temp_after"], abort["temp_counts"])
        # Shutdown landed mid-block and the next block after resume was a full one.
        self.assertTrue(0.25 * abort["block_ms"] < abort["shutdown_phase_ms"][0] <= abort["shutdown_phase_ms"][1]
                        < 0.75 * abort["block_ms"], abort)
        self.assertTrue(abort["fresh_block_after_resume"], abort)
        self.assertEqual(result["inconclusive"], [])
        self.assertEqual(commands.count("avg 8"), 2)

    def trace_avg_cells(self):
        cells = []
        for samples in (1, 8, 32, 64):
            interval, count = 1000 * samples, 180
            deadline = (count + 1) * interval
            limits = TraceLimits(interval, interval, 450, 1, 0, 7, 1, (samples * 9750, samples * 26250),
                                 count, deadline, interval)
            cells.append(dict(samples=samples, cycle=0, polls=count, interval_us=interval, deadline_us=deadline,
                              capture_byte_limit=131072, bus_hz=100000, start_offset_us=2500, limits=asdict(limits)))
        return cells

    def test_trace_avg_releases_before_fresh_abort_anchor(self):
        cells = self.trace_avg_cells()

        async def late_publication(session, cell, **options):
            measured = await capture_trace(session, cell, **options)
            if cell["samples"] == 64:
                # The last boundary read has already consumed READY. Emulate a
                # delayed return from the publication that latches a new READY.
                await session._poll_sleep(2.5)
            return measured

        with patch("hil_tmp11x_campaigns.capture_trace", late_publication):
            result, commands = asyncio.run(self.campaign("avg", trace_cells=cells))
        self.assertRestored(result)
        for timing in result["avg"]["timing"]:
            self.assertTrue(timing["capture_complete"] and timing["schedule_qualified"])
            self.assertEqual((timing["method"], timing["verdict"]), ("firmware-trace", "PASS"))
            self.assertEqual(timing["xfer_delta"]["data_writes"], 0)
        anchor = result["avg"]["abort"]["anchor"]
        self.assertEqual(anchor["first_ready"], 1)
        self.assertLess(anchor["first_at"], anchor["clear_at"])
        self.assertLess(anchor["clear_at"], anchor["ready_at"])
        self.assertEqual(anchor["width_ms"], anchor["ready_at"] - anchor["before_clear_at"] + 1)
        self.assertEqual(result["avg"]["abort"]["verdict"], "PASS")
        self.assertEqual(sum(cmd.startswith("trace-release ") for cmd in commands), 4)

    def test_cancelled_trace_avg_restores_without_retry_or_abort(self):
        result, commands = asyncio.run(self.campaign("avg", fault="cancel_trace", trace_cells=self.trace_avg_cells()))
        self.assertRestored(result)
        self.assertTrue(result["inconclusive"])
        self.assertEqual(result["avg"]["timing"][0]["reason"], "partial_capture")
        self.assertEqual(result["avg"]["abort"]["verdict"], "NOT RUN")
        self.assertEqual(sum(cmd.startswith("trace-ready ") for cmd in commands), 1)

        # Already at the reviewed profile: a failed measurement closes the
        # unchanged preimage by readback without making any setter call.
        result, commands = asyncio.run(self.campaign("avg", setup=[("cycle", "0"), ("avg", "1")],
                                                    fault="cancel_trace", trace_cells=self.trace_avg_cells()))
        self.assertRestored(result)
        self.assertFalse(any(c.split()[0] in MUTATIONS for c in commands))

    def test_trace_contradictory_counts_hold_the_preimage(self):
        result, commands = asyncio.run(self.campaign("avg", fault="extra_trace_read", trace_cells=self.trace_avg_cells()))
        self.assertTrue(result["continuity_lost"])
        self.assertEqual(result["restoration"], "BLOCKED")
        trace = result["avg"]["timing"][0]
        self.assertEqual(trace["reason"], "inconsistent_transfer_counts")
        self.assertNotEqual(trace["xfer_delta"]["reads"], trace["published_xfer_delta"]["reads"])
        self.assertTrue(trace["publication"])
        released = next(i for i, c in enumerate(commands) if c.startswith("trace-release "))
        self.assertFalse(any(c.split()[0] in MUTATIONS for c in commands[released:]))
        self.assertEqual(result["restore_steps"], [])
        result, commands = asyncio.run(self.campaign("avg", setup=[("cycle", "0"), ("avg", "1")],
                                                    fault="unwritten_drift", trace_cells=self.trace_avg_cells()))
        self.assertEqual(result["restoration"], "BLOCKED")
        self.assertIn("cannot verify unwritten baseline", result["restoration_error"])
        self.assertFalse(any(c.split()[0] in MUTATIONS for c in commands))

    def test_abort_rejects_midpoint_with_unresolved_anchor_width(self):
        trial = SimpleNamespace(guard_at=1150, sleep=AsyncMock(), temperature=AsyncMock(return_value=(0, {"at": "655"})),
                                change=AsyncMock(return_value={"dump": [{"at": "1180"}]}),
                                config=AsyncMock(side_effect=[{"at": "100", "ready": "1"}, {"at": "500", "ready": "0"},
                                                              {"at": "650", "ready": "1"}]))
        abort = asyncio.run(_avg_abort(trial, [990, 994]))
        self.assertEqual(abort["verdict"], "INCONCLUSIVE")
        # Taking the READY tick as the onset would place the setter 500–530 ms into this block.
        self.assertEqual(abort["shutdown_phase_ms"], [499, 1081])
        self.assertNotIn("ready_after_shutdown", abort)

    def test_abort_censored_first_ready_after_resume(self):
        for config_at, raw, expected in ((2615, 0, "resume readback could have consumed the first READY"),
                                         (2122, 0x2000, "resume readback could have consumed the first READY"),
                                         (2122, 0, "an earlier READY after resume could have been missed or coalesced")):
            trial = SimpleNamespace(sleep=AsyncMock(), temperature=AsyncMock(return_value=(123, {"at": "31"})),
                                    config=AsyncMock(side_effect=[{"at": str(t), "ready": str(r)} for t, r in
                                                                  [(10, 1), (11, 0), (30, 1), (533, 0), (2100, 0),
                                                                   (3590, 0), (3600, 0), (3610, 1)]]))

            async def change(command, selection, **changes):
                if selection == "shutdown":
                    trial.guard_at = 530
                    return {"dump": [{"at": "532"}]}
                trial.guard_at = 2110
                return {"dump": [{"reg": "DEVICE_ID", "at": "2120"}, {"reg": "TEMP", "at": "2121"},
                                 {"reg": "CONFIG", "at": str(config_at), "raw": str(raw)}]}

            trial.change = change
            abort = asyncio.run(_avg_abort(trial, [990, 994]))
            self.assertEqual((abort["verdict"], abort["reason"]), ("INCONCLUSIVE", expected))

    def test_trace_avg_capability_refusal_is_bus_silent(self):
        result, commands = asyncio.run(self.campaign("avg", begin=False, fault="no_trace",
                                                    trace_cells=self.trace_avg_cells()))
        self.assertEqual((result["primary"], result["restoration"]), ("BLOCKED", "NOT RUN"))
        self.assertEqual(commands, ["caps"])

    def test_alert_latches_and_therm_hysteresis(self):
        result, commands = asyncio.run(self.campaign("limits"))
        self.assertRestored(result)
        limits = result["limits"]
        temp = limits["temp_counts"]
        self.assertEqual(temp, -128)
        self.assertIn(f"limits {temp - 1024} {temp - 256}", commands)
        for key, high, low in (("alert_high", 1, 0), ("alert_high_rearmed", 1, 0), ("alert_low", 0, 1),
                               ("therm_high", 1, 0), ("therm_release", 0, 0)):
            ready = int(limits[key]["ready"])
            self.assertEqual((ready >> 15 & 1, ready >> 14 & 1, ready >> 13 & 1), (high, low, 1), key)
        # Alert-mode reads acknowledge; therm HIGH survives the following read.
        self.assertEqual(int(limits["alert_high"]["immediate"]) & 0xe000, 0)
        self.assertEqual(int(limits["therm_high"]["immediate"]) & 0xe000, 0x8000)
        self.assertIn("therm_hysteresis_hold", limits)
        # Polarity and DATA_READY routing are register settings here; their pin level stays NOT RUN.
        self.assertEqual([(r["polarity"], r["pin"], r["config"] & 0x1c) for r in limits["routing"]],
                         [(1, 0, 0x08), (0, 1, 0x04), (1, 1, 0x0c)])
        # Ordered default limits are restored before the comparator leaves therm mode.
        restore = [step["command"] for step in result["restore_steps"]]
        self.assertEqual(restore, ["limits -32768 24576", "alert alert low threshold"])

    def test_offset_capture_and_exact_restore(self):
        result, _ = asyncio.run(self.campaign("offset"))
        self.assertRestored(result)
        self.assertEqual(result["offset"]["shift_counts"], 128)
        self.assertEqual([step["command"] for step in result["restore_steps"]], ["offset 0", "offset unmanaged"])
        self.assertIsNone(result["restoration_readback"]["desired"]["managed_offset"])

    def test_offset_refusals_write_nothing(self):
        result, commands = asyncio.run(self.campaign("offset", model="TMP116N"))
        self.assertEqual((result["primary"], result["restoration"]), ("NOT RUN", "NOT RUN"), result)
        self.assertFalse(any(c.split()[0] in MUTATIONS for c in commands))

        original = hil_tmp11x_trial._profile

        def without_offset(*args, **kwargs):
            profile = original(*args, **kwargs)
            profile["offset_counts"] = None
            return profile

        with patch.object(hil_tmp11x_trial, "_profile", without_offset):
            result, commands = asyncio.run(self.campaign("offset"))
        self.assertEqual(result["primary"], "NOT RUN")
        self.assertIn("preimage", result["primary_error"])
        self.assertFalse(any(c.split()[0] in MUTATIONS for c in commands))

    def test_partial_offset_restore_is_reported(self):
        result, _ = asyncio.run(self.campaign("offset", fault="partial"))
        self.assertEqual((result["primary"], result["restoration"]), ("PASS", "FAIL"), result)
        self.assertEqual(result["restore_steps"], [{"command": "offset 0", "status": "OK"},
                                                   {"command": "offset unmanaged", "status": "FAIL"}])

    def test_recovery_after_invalidate(self):
        result, commands = asyncio.run(self.campaign("recover"))
        self.assertRestored(result)
        self.assertEqual(result["recover"]["after_invalidate"], {"initialized": "0", "trust": "UNKNOWN"})
        self.assertLess(commands.index("invalidate"), commands.index("recover"))
        self.assertTrue(any("power loss" in item for item in result["not_run"]))

    def test_bound_only_profile_mismatch_blocks_before_writes(self):
        # The fixture's power-on words differ from the default profile, so initialization would change them.
        result, commands = asyncio.run(self.campaign("recover", begin=False))
        self.assertEqual((result["primary"], result["restoration"]), ("BLOCKED", "NOT RUN"), result)
        self.assertFalse(any(c.split()[0] in MUTATIONS for c in commands))

    def test_scope_withdrawal_and_continuity_loss(self):
        result, commands = asyncio.run(self.campaign("mode", fault="withdrawn"))
        self.assertEqual((result["primary"], result["restoration"]), ("BLOCKED", "NOT RUN"), result)
        self.assertFalse(any(c.split()[0] in MUTATIONS for c in commands))
        result, commands = asyncio.run(self.campaign("mode", fault="lost"))
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "BLOCKED"), result)
        self.assertTrue(result["continuity_lost"])
        self.assertEqual([c for c in commands if c.startswith("mode")], ["mode shutdown"])

    def test_finite_watch_and_oneshot_soaks(self):
        result, commands = asyncio.run(self.campaign(None, soak="watch"))
        self.assertTrue(result["ok"], result)
        self.assertEqual([w["samples"] for w in result["windows"]], [2, 2, 1])
        self.assertEqual({(w["data_writes"], w["reads"] - w["samples"]) for w in result["windows"]}, {(0, 0)})
        result, commands = asyncio.run(self.campaign(None, soak="oneshot"))
        self.assertRestored(result)
        soak = result["soak"]
        self.assertEqual((soak["samples"], [w["data_writes"] for w in soak["windows"]]), (5, [4, 4, 2]))
        self.assertEqual([c for c in commands if c.startswith("watch")],
                         ["watch 2 100 --oneshot 640", "watch 2 100 --oneshot 640", "watch 1 100 --oneshot 640"])
        # Each mutating window is preceded by its own guard and identity read.
        watch_indices = [i for i, c in enumerate(commands) if c.startswith("watch")]
        for index in watch_indices:
            self.assertEqual(commands[index - 2:index], ["identity", "xfer"])
        self.assertGreaterEqual(soak["interval_gap_ms"][0], 99)

    def test_soak_interval_holds_across_single_sample_windows(self):
        for kind in ("watch", "oneshot"):
            result, _ = asyncio.run(self.campaign(None, soak=kind, window=1, interval=200))
            soak = result if kind == "watch" else result["soak"]
            self.assertTrue(soak["ok"], soak)
            self.assertEqual(len(soak["windows"]), 5)
            self.assertGreaterEqual(soak["interval_gap_ms"][0], 199, kind)

    def test_oneshot_soak_stops_on_unattributed_write_or_withdrawn_scope(self):
        result, commands = asyncio.run(self.campaign(None, soak="oneshot", fault="extra_write"))
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "BLOCKED"), result)
        self.assertTrue(result["continuity_lost"])
        self.assertNotIn("mode continuous", commands)
        result, commands = asyncio.run(self.campaign(None, soak="oneshot", fault="withdrawn_window"))
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "BLOCKED"), result)
        self.assertEqual(sum(c.startswith("watch") for c in commands), 1)

    def test_oneshot_soak_stops_after_lost_write_access(self):
        # Substitute only the watch window. The fixture still owns the
        # baseline, shutdown, counter checks and any restoration commands.
        for status, physical in (("I2C_NOT_STARTED", "OK"), ("OPERATION_TIMEOUT", "OK"),
                                 ("OPERATION_TIMEOUT", "I2C_BUS")):
            with self.subTest(status=status, physical=physical):
                reply = WatchReply({"req": "7", "id": "279", "remaining": "2"}, [], oneshot=True)
                sample = dict(type="watch", cmd="watch", req="7", id="279", index="0", remaining="1",
                              done="1", status=status, detail="0", op_status=status, op_detail="0",
                              token="1", kind="READ", read_kind="ONE_SHOT", valid="0", write_possible="0",
                              campaign_write_possible="0", callbacks="3" if physical == "OK" else "1",
                              last_physical_status=physical, last_detail="0", last_raw="null",
                              cleared="57344" if physical == "OK" else "0", possible_cleared="0", observed_flags="0")
                if physical == "OK":
                    sample.update(write_refused_detail="0", target_attempts="2")
                reply.accept_sample(sample)
                with patch("hil_tmp11x_campaigns.watch_window", return_value=reply) as window:
                    result, commands = asyncio.run(self.campaign(None, soak="oneshot"))
                window.assert_awaited_once()
                self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "BLOCKED"))
                self.assertIn("before target START" if physical == "OK" else "transport fault",
                              result["primary_error"])
                self.assertTrue(result["continuity_lost"])
                self.assertEqual([c for c in commands if c.split()[0] in MUTATIONS], ["mode shutdown"])

    def test_failed_shot_cannot_account_for_unissued_writes(self):
        # Stop real jobs after the guard or shutdown and report expiry at
        # that boundary. A second shutdown can fit the two-write ceiling.
        async def interrupted(session, count, *args, identity):
            job = await session.run_job("oneshot", 1000, cancel_after_steps=steps)
            self.assertEqual(job.operation["callbacks"], str(steps))
            if extra_write:
                other = await session.run_job("oneshot", 1000, cancel_after_steps=3)
                self.assertEqual(other.operation["write_possible"], "1")
            return SimpleNamespace(samples=[dict(job.operation, status="OPERATION_TIMEOUT",
                                                 op_status="OPERATION_TIMEOUT")])

        for steps in (1, 3):
            for extra_write in (False, True):
                with self.subTest(steps=steps, extra_write=extra_write), \
                        patch("hil_tmp11x_campaigns.watch_window", interrupted):
                    result, commands = asyncio.run(self.campaign(None, soak="oneshot", window=5))
                    self.assertEqual(result["primary"], "FAIL")
                    window = result["soak"]["windows"][0]
                    self.assertEqual(window["data_writes"], (steps == 3) + extra_write)
                    self.assertEqual(result["continuity_lost"], extra_write)
                    self.assertEqual(result["restoration"], "BLOCKED" if extra_write else "PASS")
                    self.assertEqual("mode continuous" in commands, not extra_write)

    def test_job_stops_on_transfer_outside_callback_count(self):
        result, commands = asyncio.run(self.campaign("jobs", fault="extra_job_read"))
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "BLOCKED"))
        self.assertTrue(result["continuity_lost"])
        self.assertNotIn("mode continuous", commands)

    def test_failed_recover_is_restored_by_recovery(self):
        result, commands = asyncio.run(self.campaign("recover", fault="invalidate_check"))
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "PASS"), result)
        self.assertEqual([step["command"] for step in result["restore_steps"]], ["recover"])
        self.assertTrue(result["restoration_readback"]["initialized"])

    def test_addressed_reset_compares_the_initial_registers(self):
        defaults = {"mode": 0, "cycle": 4, "avg_code": 1, "alert_mode": 0, "polarity": 0, "pin": 0,
                    "low_counts": -32768, "high_counts": 24576, "offset_counts": 0}
        result, commands = asyncio.run(self.campaign("reset", reset_image="defaults",
                                                     fixture={"reset_image": defaults}))
        self.assertRestored(result)
        reset = result["reset"]
        self.assertEqual((reset["write_attempts"], reset["initialized_after"], reset["hardware_after"]),
                         (1, 0, defaults))
        self.assertEqual((reset["status"], reset["trust_after"]), ("CONFIG_MISMATCH", "DIRTY"))
        self.assertEqual([step["command"] for step in result["restore_steps"]], ["recover", "alert alert low threshold"])
        v2, _ = asyncio.run(self.campaign("reset", protocol=2, reset_image="defaults",
                                         fixture={"reset_image": defaults}))
        self.assertRestored(v2)
        for record in (reset, v2["reset"]):
            self.assertEqual(record["counters_after"]["id"], record["reset_reply"]["id"])
            self.assertEqual(record["reset_reply"]["write_possible"], "1")

        def check_blocked(fault, image):
            with self.subTest(fault=fault, image=image):
                failed, trace = asyncio.run(self.campaign("reset", reset_image=image,
                                                         fixture={"reset_image": defaults}, reset_fault=fault))
                self.assertEqual((failed["primary"], failed["restoration"]), ("FAIL", "BLOCKED"))
                self.assertTrue(failed["continuity_lost"])
                following = trace[trace.index("reset") + 1:]
                self.assertFalse(any(c.split()[0] in MUTATIONS for c in following))

        for fault in (("xfer", {"id": "4375"}), ("reset", {"write_possible": "0"}),
                      ("xfer", -1), ("xfer", 249),  # Six or 256 reads, outside the verified reset budget.
                      ("reset", {"status": "NOT_BOUND"}), ("reset", {"status": "OPERATION_TIMEOUT"}),
                      ("reset", {"write_attempts": "0"}), ("reset", {"route_may_clear": "0"}),
                      ("reset", {"detail": "2"}), ("reset", {"status": "OK", "detail": "0"}),
                      ("reset", {"profile_trust": "VERIFIED"}), ("settings", {"pin": "0", "polarity": "0"}),
                      ("dump", {"trust": "VERIFIED"}), ("dump", {"startup_proven": "0"}),
                      ("dump", {"generation": "999"}), ("dump", {"ptr": "1"}),
                      ("settings", {"dirty_reason": "0"}), ("settings", {"affected": "2"}),
                      ("settings", {"verified_fields": "7"}), ("health", {"online": "1"}),
                      ("settings", {"trust": "VERIFIED"}), ("health", {"initialized": "1"})):
            check_blocked(fault, "defaults")

        # A second snapshot just before recovery must still match the completed comparison.
        for fault in (dict(fault="reset_drift"), dict(reset_fault=("identity", {"detail": "4375"}))):
            with self.subTest(fault=fault):
                drift, trace = asyncio.run(self.campaign("reset", protocol=2, reset_image="defaults",
                                                         fixture={"reset_image": defaults}, **fault))
                self.assertEqual((drift["primary"], drift["restoration"]), ("PASS", "BLOCKED"))
                self.assertTrue(drift["continuity_lost"])
                self.assertFalse(any(c.split()[0] in MUTATIONS for c in trace[trace.index("reset") + 1:]))

        # Retaining the changed routing fails the comparison. The first read
        # does not establish which values were stored in EEPROM.
        result, _ = asyncio.run(self.campaign("reset", fixture={"reset_image": defaults}))
        self.assertEqual(result["primary"], "FAIL", result)
        self.assertEqual(result["restoration"], "PASS")
        self.assertIn("initial register", result["primary_error"])
        self.assertNotIn("power-on", result["primary_error"])
        for fault in (("reset", {"profile_trust": "DIRTY"}), ("settings", {"trust": "DIRTY"}),
                      ("settings", {"affected": "1"}),
                      ("health", {"initialized": "1"})):
            check_blocked(fault, None)
        for model, image in (("TMP116N", defaults), ("TMP117", dict(defaults, cycle=5))):
            result, commands = asyncio.run(self.campaign("reset", model=model, fixture={"reset_image": image}))
            self.assertEqual(result["primary"], "NOT RUN", result)
            self.assertFalse(any(c.split()[0] in MUTATIONS for c in commands))

    def test_jobs_fresh_reads_and_stopped_watch(self):
        result, commands = asyncio.run(self.campaign("jobs"))
        self.assertRestored(result)
        jobs = result["jobs"]
        self.assertGreaterEqual(jobs["read_fresh"]["attempts"], 1)
        for kind in ("read", "tryfresh", "recover", "configure", "init"):
            self.assertEqual(jobs[kind]["status"], "OK", kind)
        self.assertEqual((jobs["read"]["writes"], jobs["tryfresh"]["writes"], jobs["tryfresh"]["fresh"]), (0, 0, "1"))
        self.assertEqual((jobs["cancel"]["status"], jobs["cancel"]["writes"], jobs["cancel"]["callbacks"]),
                         ("CANCELLED", 0, 0))
        self.assertEqual((jobs["oneshot"]["writes"], jobs["oneshot"]["fresh"]), (2, "1"))
        self.assertEqual(jobs["stopped_watch"]["samples"], 2)
        self.assertIn("job cancel", commands)
        self.assertEqual(commands[-1], "xfer")

    def test_empty_address_fails_visibly_without_writes(self):
        async def run():
            async with compiled_fixture(self.executable, "TMP117", LIBRARY, live_clock=True, absent=True) as session:
                await session.connect()
                return await run_absent_campaign(session)
        result = asyncio.run(run())
        self.assertTrue(result["ok"], result)
        self.assertEqual(set(result["commands"].values()), {"I2C_NACK_ADDR"})
        self.assertEqual(result["reads"], {"identity": 1, "config": 1, "read": 1})
        # With a device present the same suite fails: identity succeeds.
        async def present():
            async with compiled_fixture(self.executable, "TMP117", LIBRARY, live_clock=True) as session:
                await session.connect()
                return await run_absent_campaign(session)
        self.assertFalse(asyncio.run(present())["ok"])

    def test_inverted_alert_limits_restore_comparator_first(self):
        result, _ = asyncio.run(self.campaign("limits", setup=(("limits", "2000", "1000"),)))
        self.assertRestored(result)
        self.assertEqual([step["command"] for step in result["restore_steps"]],
                         ["alert alert low threshold", "limits 2000 1000"])


class RebootRecoveryTests(unittest.TestCase):
    async def recover(self, fault=None, require_new_boot=False):
        async with compiled_fixture(CampaignTests.executable, "TMP117", LIBRARY, stimulus="continuous",
                                    stimulus_period_us=15500) as session:
            await session.connect()
            # Align the fixture's words with the default profile, then start bound-only like a fresh boot.
            for command in ("begin", "end"):
                self.assertEqual((await session._bounded(session._request, command)).terminal["status"], "OK")
            bus = (await session.observe("bus")).terminal
            identity = (await session.observe("identity")).terminal
            await session._bounded(session._request, "xfer")
            persisted = []

            if fault == "lost_before_reboot":
                request = session._request
                cycles = 0

                async def fail_then_replace(command, *args):
                    nonlocal cycles
                    reply = await request(command, *args)
                    if command == "cycle":
                        cycles += 1
                        self.assertEqual(cycles, 1)
                        reply.terminal["status"] = "CONFIG_MISMATCH"
                    if command == "dump" and cycles:
                        row = next(r for r in reply.rows if r["reg"] == "EEPROM1")
                        row["raw"] = str(int(row["raw"]) ^ 1)
                    return reply

                session._request = fail_then_replace

            async def reconnect():
                if fault == "lost_before_reboot":
                    self.fail("failed setter must prevent reboot")
                if fault == "no_port":
                    raise OSError("the serial port did not return after the reboot")
                if fault in ("unrelated", "lost_cycle"):
                    change = ("avg", "1") if fault == "unrelated" else ("cycle", "4")
                    changed = await session._bounded(session._request, *change)
                    self.assertEqual(changed.terminal["status"], "OK")
                # Emulate the lost MCU state on the same pipes: bound-only with default settings.
                for command in () if fault == "same_boot" else (("end",), ("bind", "TMP117", "0x48")):
                    reply = await session._bounded(session._request, *command)
                    self.assertEqual(reply.terminal["status"], "OK", command)
                if fault == "changed":
                    other = await session._bounded(session._request, "begin")
                    self.assertEqual(other.terminal["status"], "OK")
                fresh = FixtureSession(session.reader, session.writer, session.expected)
                fresh._poll_sleep = session._poll_sleep
                await fresh.connect(bootstrap_id=12345)
                return fresh

            return await run_reboot_recovery(session, reconnect, persisted.append, lambda: None,
                                             qualified_id=identity, qualified_bus=bus, require_new_boot=require_new_boot), persisted

    def test_volatile_state_survives_and_begin_restores(self):
        result, persisted = asyncio.run(self.recover())
        self.assertEqual((result["primary"], result["restoration"]), ("PASS", "PASS"), result)
        reboot = result["reboot"]
        self.assertEqual((reboot["changed_cycle"], reboot["hardware_after_reboot"]["cycle"]), (5, 5))
        self.assertEqual(reboot["initialized_after_reboot"], 0)
        self.assertGreater(reboot["begin_write_attempts"], 0)
        self.assertEqual(len(persisted), 1)
        self.assertEqual(result["restoration_readback"]["initialized"], 0)

    def test_lost_port_or_changed_state_is_reported(self):
        result, _ = asyncio.run(self.recover("no_port"))
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "BLOCKED"), result)
        self.assertTrue(result["continuity_lost"])
        # Initialization after the reboot rewrote the cycle: the new boot is not bound-only.
        result, _ = asyncio.run(self.recover("changed"))
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "FAIL"), result)
        self.assertIn("bound-only", result["restoration_error"])

    def test_continuity_lost_restoring_before_reboot(self):
        result, _ = asyncio.run(self.recover("lost_before_reboot"))
        self.assertIn("CONFIG_MISMATCH", result["primary_error"])
        self.assertIn("EEPROM", result["restoration_error"])
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "BLOCKED"))
        self.assertTrue(result["continuity_lost"])

    def test_reboot_blocks_unexplained_changes(self):
        result, _ = asyncio.run(self.recover("unrelated"))
        self.assertTrue(result["continuity_lost"])
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "BLOCKED"))
        self.assertNotIn("begin_write_attempts", result["reboot"])
        result, _ = asyncio.run(self.recover("lost_cycle"))
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "PASS"))

    def test_missing_reboot_is_restored_in_the_same_boot(self):
        # The reset command left the MCU running: the old boot answers and restores the cycle.
        result, _ = asyncio.run(self.recover("same_boot", require_new_boot=True))
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "PASS"), result)
        self.assertFalse(result["reboot"]["new_boot"])
        self.assertIn("new boot", result["primary_error"])
        readback = result["restoration_readback"]
        self.assertEqual((readback["initialized"], readback["hardware"]["cycle"]), (0, 4))


class PeriodBoundTests(unittest.TestCase):
    def brackets(self, period, poll, count, phase=0.3):
        """Simulate READY polls every ``poll`` ms against blocks every ``period`` ms."""
        readies, t, last = [], phase, None
        ends = [k * period for k in range(1, count + 1)]
        for end in ends:
            while t < end:
                last, t = t, t + poll
            readies.append((int(t), int(last) if last is not None else None))
        return readies

    def test_coarse_polling_cannot_alias_the_period(self):
        # 10.5 ms polls against 16 ms blocks alternate 10/21 ms gaps, as on the IDF console.
        found = period_bounds(self.brackets(16.0, 10.5, 41), 1)
        self.assertIsNotNone(found)
        self.assertLessEqual(found[0], 16.0)
        self.assertGreaterEqual(found[1], 16.0)
        self.assertLess(found[1] - found[0], 1.0)

    def test_fine_polling_gives_tight_bounds(self):
        found = period_bounds(self.brackets(15.8, 2.5, 41), 1)
        self.assertLess(found[1] - found[0], 0.2)
        found = period_bounds(self.brackets(1004.0, 20.0, 6), 64)
        self.assertTrue(found[0] <= 1004.0 <= found[1])

    def test_console_criterion_uses_selected_model_and_cleared_brackets(self):
        trial = SimpleNamespace(session=SimpleNamespace(expected=SimpleNamespace(model=None)), last_wait_polls=2)
        polls = [({"at": at}, before) for at, before in self.brackets(13.2, 1, 42)]
        for model in MODELS:
            trial.session.expected.model = model
            with self.subTest(model=model), patch("hil_tmp11x_campaigns._ready", side_effect=polls):
                result = asyncio.run(_ready_period(trial, 1, 40, 17.5))
                self.assertEqual(result["method"], "console-polled")
                self.assertEqual(result["verdict"], "FAIL" if model in ("TMP116", "TMP116N") else "PASS")
        trial.last_wait_polls = 1
        with patch("hil_tmp11x_campaigns._ready", side_effect=polls):
            self.assertEqual(asyncio.run(_ready_period(trial, 1, 40, 17.5))["verdict"], "INCONCLUSIVE")


class TracePeriodTests(unittest.TestCase):
    def setUp(self):
        self.limits = TraceLimits(interval_us=1000, max_spacing_us=1100, max_read_us=150,
                                  max_clock_us=2, max_skipped_slots=0, min_brackets=41,
                                  max_missing=4, period_domain_us=(9750, 26250),
                                  requested_polls=1000, deadline_us=1200000, min_spacing_us=900)

    def capture(self, period=13200, count=42, lost=None):
        # A stale READY on the first read, followed by blocks of a known period.
        # Omit an indication to model a set lost to a coincident CONFIG read.
        ready = [ReadyRead(0, 0, 100, None, None, 0x2000, None)]
        for i in range(1, count):
            index = (i * period + 999) // 1000
            start = index * 1000
            if i != lost:
                ready.append(ReadyRead(index, start, start + 100, start - 1000, start - 900, 0x2000, 0))
        polls = ready[-1].index + 1
        summary = TraceSummary("OK", 6, polls, len(ready), 1000, 1, 0, 1000, 100, 1100, polls, 1200000, 1000)
        self.limits = replace(self.limits, requested_polls=polls)
        return summary, ready

    def estimate(self, summary, ready, *, model="TMP117", **changes):
        kwargs = {"pages": tuple(range(summary.page_count)), "limits": self.limits,
                  "xfer_delta": {"pointer_writes": summary.polls, "reads": summary.polls,
                                 "data_writes": 0, "mux_writes": 0, "saturated": False}}
        return estimate_trace(model, 1, summary, ready, **(kwargs | changes))

    def test_exact_empty_singleton_disjoint_and_exhausted(self):
        self.assertEqual(fit_periods([(0, 0), (13500, 13500)], (13500, 17000), 0).intervals,
                         ((13500, 13500),))
        self.assertFalse(fit_periods([(0, 0), (17001, 17001)], (13500, 17000), 0).intervals)
        fits = fit_periods([(0, 0), (31, 31), (62, 62)], (10, 31), 4)
        points = [Fraction(31, 3), Fraction(31, 2), Fraction(31)]
        self.assertEqual(fits.intervals, tuple((p, p) for p in points))
        self.assertEqual((fits.assignments, fits.missing_range), (3, (0, 4)))
        # Budget exhaustion after finding a solution cannot publish a partial feasible set.
        exhausted = fit_periods([(0, 0), (31, 31)], (10, 31), 4, search_budget=1)
        self.assertTrue(exhausted.exhausted)
        self.assertEqual((exhausted.intervals, exhausted.missing_range), ((), None))

    def test_model_specific_limits_and_41_usable_brackets(self):
        summary, ready = self.capture()
        for model in MODELS:
            with self.subTest(model=model):
                result = self.estimate(summary, ready, model=model)
                self.assertEqual(result["verdict"], "FAIL" if model in ("TMP116", "TMP116N") else "PASS", result)
                self.assertEqual((result["observed_ready"], result["usable_brackets"]), (42, 41))
                low, high = map(Fraction, result["block_period_intervals_us"][0])
                self.assertLessEqual(low, 13200)
                self.assertGreaterEqual(high, 13200)
        summary, ready = self.capture(period=13500)
        result = self.estimate(summary, ready, model="TMP116N")
        self.assertEqual((result["verdict"], result["reason"]), ("INCONCLUSIVE", "straddles_derived_limit"))
        ready = [replace(r, raw=r.raw | 0x200, previous_raw=(0x200 if r.index else None)) for r in ready]
        result = self.estimate(summary, ready, cycle=4)
        self.assertEqual(result["reason"], "cycle_cadence_only")
        self.assertNotIn("block_period_divided_by_avg_us", result)

    def test_missing_set_inside_long_zero_run(self):
        summary, ready = self.capture(period=16000, count=43, lost=22)
        result = self.estimate(summary, ready)
        self.assertTrue(result["short_gap"])
        self.assertEqual(result["verdict"], "PASS")
        self.assertEqual((result["observed_ready"], result["inferred_missing_between_usable"]), (42, [1, 1]))
        self.assertEqual(result["candidate_missing_gaps"],
                         [{"from_ready_poll": 21 * 16, "to_ready_poll": 23 * 16, "missing": [1, 1]}])
        limited = self.estimate(summary, ready, limits=replace(self.limits, max_missing=0))
        self.assertEqual(limited["reason"], "empty_feasible_set")

    def test_alias_drift_gap_equality_and_budget(self):
        summary, ready = self.capture(count=5, period=24000)
        limits = replace(self.limits, min_brackets=4, max_missing=3)
        alias = self.estimate(summary, ready, limits=limits)
        self.assertEqual((alias["reason"], alias["inferred_missing_between_usable"]),
                         ("unresolved_count_alias", [0, 3]))
        self.assertEqual(len(alias["block_period_intervals_us"]), 2)
        # Only the last onset drifts; there is no constant period or phase.
        ready[-1] = replace(ready[-1], index=100, start_us=100000, end_us=100100,
                            previous_start_us=99000, previous_end_us=99100)
        drift = self.estimate(replace(summary, requested_polls=101, polls=101), ready,
                              limits=replace(limits, requested_polls=101))
        self.assertEqual(drift["reason"], "empty_feasible_set")
        summary, ready = self.capture()
        limits = replace(self.limits, max_spacing_us=10000)
        # Even equality after quantization cannot establish the strict short-gap condition.
        long_gap = replace(summary, max_spacing_us=9648, max_gap_us=9748)
        self.assertEqual(self.estimate(long_gap, ready, limits=limits)["reason"], "minimum_period_gap_unresolved")
        self.assertEqual(self.estimate(summary, ready, search_budget=1)["reason"], "search_exhausted")

    def test_partial_and_malformed_evidence_never_fails_device(self):
        summary, ready = self.capture()
        cases = [
            (replace(summary, capture_status="DEADLINE"), ready, {}, "partial_capture"),
            (summary, ready, {"pages": (0, 1, 2, 4, 5)}, "incomplete_publication"),
            (summary, ready, {"pages": (0, 1, 2, 3, 5, 5)}, "incomplete_publication"),
            (summary, ready[:-1], {}, "incomplete_publication"),
            (replace(summary, requested_polls=summary.polls+1), ready, {}, "incomplete_publication"),
            (summary, ready, {"xfer_delta": {"reads": summary.polls, "pointer_writes": summary.polls,
                                             "data_writes": 1, "mux_writes": 0,
                                             "saturated": False}}, "inconsistent_transfer_counts"),
            (summary, ready, {"xfer_delta": {"reads": summary.polls, "pointer_writes": summary.polls,
                                             "data_writes": 0, "mux_writes": 0,
                                             "saturated": True}}, "inconsistent_transfer_counts"),
            (replace(summary, max_read_us=600), ready, {}, "schedule_quality"),
            (replace(summary, skipped_slots=1), ready, {}, "schedule_quality"),
            (replace(summary, clock_resolution_us=0), ready, {}, "schedule_quality"),
            (summary, [ready[0], ready[1], *ready[1:-1]], {}, "inconsistent_read_times"),
            (summary, ready, {"limits": replace(self.limits, min_brackets=42)}, "insufficient_usable_brackets"),
            (summary, ready, {"model": "TMP114"}, "unsupported_assumptions"),
            (summary, [ready[0], replace(ready[1], previous_raw=0x400), *ready[2:]], {}, "observed_profile_mismatch"),
        ]
        for s, rows, kwargs, reason in cases:
            with self.subTest(reason=reason):
                result = self.estimate(s, rows, **kwargs)
                self.assertEqual((result["verdict"], result["reason"]), ("INCONCLUSIVE", reason))


class PollingVerdictTests(unittest.TestCase):
    async def poll(self, period_us):
        async with compiled_fixture(CampaignTests.executable, "TMP117", LIBRARY, stimulus="continuous",
                                    stimulus_period_us=period_us) as session:
            await session.connect()
            observation = await session.run_observation_campaign()
            self.assertTrue(observation.ok, observation.failure)
            return await session.run_polling_campaign(observation)

    def test_fast_cycle_passes(self):
        result = asyncio.run(self.poll(15500))
        self.assertEqual((result["verdict"], result["nominal_cycle_ms"]), ("PASS", 15.5), result.get("failure"))

    def test_conversion_between_consecutive_reads_is_inconclusive(self):
        # One conversion per millisecond against a 250 ms nominal cycle: the second CONFIG read sees READY again.
        result = asyncio.run(self.poll(1000))
        self.assertEqual(result["verdict"], "INCONCLUSIVE", result)
        self.assertIn("READY transitions", result["failure"])


if __name__ == "__main__":
    CampaignTests.executable = sys.argv.pop(1)
    unittest.main()
