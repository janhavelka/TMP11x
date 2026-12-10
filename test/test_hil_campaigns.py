"""Exercise the stage 41 volatile campaigns, finite soaks and polling verdicts on the compiled fixture."""

import asyncio
import json
import sys
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import hil_tmp11x_trial
from hil_tmp11x_campaigns import (period_bounds, run_absent_campaign, run_campaign, run_oneshot_soak,
                                  run_reboot_recovery, run_watch_soak)
from hil_tmp11x_protocol import ProtocolError
from hil_tmp11x_runner import FixtureSession, compiled_fixture

LIBRARY = json.loads((ROOT / "library.json").read_text())["version"]
MUTATIONS = {"begin", "end", "mode", "cycle", "avg", "limits", "alert", "offset", "oneshot", "recover", "watch"}
FIXTURE_CRITERIA = {"min_c": -10.0, "max_c": 60.0, "max_step_c": 1.0}


class CampaignTests(unittest.TestCase):
    async def campaign(self, name, *, model="TMP117", fault=None, begin=True, soak=None, setup=(), window=2,
                       interval=100, fixture=None, reset_image=None):
        async with compiled_fixture(self.executable, model, LIBRARY, stimulus="continuous",
                                    stimulus_period_us=15500, reset_image=reset_image) as session:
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
                    nonlocal scope_ok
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
                    if fault == "partial" and commands[-1] == "offset unmanaged":
                        reply.terminal["status"] = "CONFIG_MISMATCH"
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
                                                qualified_bus=bus, fixture=fixture)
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

        def without_offset(*args):
            profile = original(*args)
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

    def test_failed_recover_is_restored_by_recovery(self):
        result, commands = asyncio.run(self.campaign("recover", fault="invalidate_check"))
        self.assertEqual((result["primary"], result["restoration"]), ("FAIL", "PASS"), result)
        self.assertEqual([step["command"] for step in result["restore_steps"]], ["recover"])
        self.assertTrue(result["restoration_readback"]["initialized"])

    def test_addressed_reset_reloads_the_power_on_image(self):
        defaults = {"mode": 0, "cycle": 4, "avg_code": 1, "alert_mode": 0, "polarity": 0, "pin": 0,
                    "low_counts": -32768, "high_counts": 24576, "offset_counts": 0}
        result, commands = asyncio.run(self.campaign("reset", reset_image="defaults",
                                                     fixture={"reset_image": defaults}))
        self.assertRestored(result)
        reset = result["reset"]
        self.assertEqual((reset["write_attempts"], reset["initialized_after"], reset["hardware_after"]),
                         (1, 0, defaults))
        self.assertEqual(reset["status"], "CONFIG_MISMATCH")
        self.assertEqual([step["command"] for step in result["restore_steps"]], ["recover", "alert alert low threshold"])
        # Without a reload the registers keep the changed routing: a device failure.
        result, _ = asyncio.run(self.campaign("reset", fixture={"reset_image": defaults}))
        self.assertEqual(result["primary"], "FAIL", result)
        self.assertIn("power-on image", result["primary_error"])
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

            async def reconnect():
                if fault == "no_port":
                    raise OSError("the serial port did not return after the reboot")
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
