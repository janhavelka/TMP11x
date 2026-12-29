"""Use the runner's synchronous request path on a live compiled host fixture."""

import asyncio
import json
from dataclasses import asdict
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from hil_tmp11x_protocol import MODELS, ProtocolError
from hil_tmp11x_runner import _check_ordinary_read, compiled_fixture
from hil_tmp11x_soak import CRITERIA, run_ready_soak
from hil_tmp11x_trace import TraceLimits
from hil_tmp11x_trace_capture import capture_trace
from hil_tmp11x_trace_pages import decode_trace
from hil_tmp11x_trigger import run_trigger_only
from hil_tmp11x_reset import run_reset_unverified


async def exchange(executable, model, library, short_read=False, *, protocol=1):
    async with compiled_fixture(executable, model, library, protocol=protocol,
                                short_at=3 if short_read else None) as session:
        await session.connect(bootstrap_id=17 if short_read else None)
        result = await session.observe("dump" if short_read else "eeprom")
        if short_read:
            assert [r["ptr"] for r in result.rows] == ["15", "0"]
            assert result.terminal["status"] == "I2C_SHORT_TRANSFER"
            assert result.terminal["possible_cleared"] == "57344"
        else:
            shadows = ["5", "6", "7", "8"] if model in {"TMP116", "TMP116N"} else ["5", "6", "8"]
            assert [r["ptr"] for r in result.rows] == ["15", "4", *shadows]
            assert result.terminal["status"] == "OK"
            assert result.terminal["shadows"] == str(len(shadows))
        counts = (await session.observe("xfer")).terminal
        assert counts["status"] == "OK" and counts["saturated"] == counts["data_writes"] == "0"
        assert counts["pointer_writes"] == counts["reads"] == str(3 if short_read else len(result.rows))
        if protocol == 2 and not short_read:
            words = await session.observe("unique-id")
            assert words.terminal["status"] == "OK" and words.terminal["provenance"] == "UNKNOWN"
            for scan in (result, words):
                assert [(r["shadow"], r["ptr"], int(r["raw"])) for r in scan.rows[2:]] == [
                    (str(i), ptr, (int(ptr) - 4) * 0x1111) for i, ptr in enumerate(shadows, 1)
                ]
            counts = (await session.observe("xfer")).terminal
            assert counts["reads"] == counts["pointer_writes"] == str(2 * len(result.rows))
            assert counts["data_writes"] == counts["mux_writes"] == counts["saturated"] == "0"


async def reset_trials(executable, library):
    scope = dict(bus_hz=100000, address_mask=1, verify_scope=lambda: None)
    for model in sorted(MODELS):
        supported = model not in {"TMP116", "TMP116N"}
        for fault in ((None, 1, 2, 3, 4) if supported else (None,)):
            async with compiled_fixture(executable, model, library, protocol=2, live_clock=True,
                                        short_at=fault) as session:
                await session.connect()
                if not supported:
                    try:
                        await run_reset_unverified(session, **scope)
                    except ValueError:
                        assert session.last_request == 0
                    else:
                        raise AssertionError("unsupported reset accepted")
                    continue
                result = await run_reset_unverified(session, **scope)
                assert result["ok"] == (fault is None)
                final = result.get("after", result["before"])
                assert final["reads"] == final["pointer_writes"] == str(fault or 4)
                assert final["data_writes"] == str(int(not fault))
                if fault == 1:
                    assert result["identity"]["status"] == "I2C_SHORT_TRANSFER" and "issue" not in result
                    continue
                row = result["preflight"]
                if fault:
                    assert result["issue"]["status"] == "I2C_SHORT_TRANSFER"
                    assert row["failed_read"] == {2: "15", 3: "4", 4: "1"}[fault]
                    assert row["alert_loss"] == str(int(fault == 4))
                else:
                    assert row["first_source"] == row["last_config_source"] == "7"
                    assert row["observed_flags"] == "57344" and result["issue"]["command_word"] == "2"
                    assert result["health"]["initialized"] == "0" and result["settings"]["trust"] == "UNKNOWN"


async def trigger_trials(executable, library):
    profile = "shutdown 0 1 0 0 alert low threshold unmanaged".split()
    for model in sorted(MODELS):
        guard = 7 if model in {"TMP116", "TMP116N"} else 8
        for fault in (None, guard, guard + 1):
            async with compiled_fixture(executable, model, library, protocol=2, stimulus="shutdown",
                                        short_at=fault) as session:
                await session.connect()
                adoption = await session.run_adopt(*profile)
                result = await run_trigger_only(session, adoption, profile, quiescent="quiescent",
                                                bus_hz=100000, address_mask=1, verify_scope=lambda: None)
                assert result["ok"] == (fault is None)
                assert result["after"]["reads"] == str(guard)
                if fault == guard:
                    assert result["issue"]["status"] == "I2C_SHORT_TRANSFER"
                    assert result["issue"]["completed_at"] == "null" and "config" not in result
                    assert result["after"]["data_writes"] == "0"
                else:
                    assert result["issue"]["acknowledged"] == "1" and result["final"]["data_writes"] == "1"
                    if fault:
                        assert result["config"]["possible_cleared"] == "57344"
                        assert "trigger_ready" not in result["config"]
                    else:
                        assert result["config"]["trigger_ready"] == "1"
                        assert (await session.observe("status")).terminal["trigger_ready"] == "0"
                assert (await session.observe("latest")).terminal["valid"] == "0"


async def retained_trials(executable, library):
    profile = "continuous 0 1 0 0 alert low threshold unmanaged".split()
    for model in sorted(MODELS):
        offset = model not in {"TMP116", "TMP116N"}
        for job in (False, True):
            async with compiled_fixture(executable, model, library, protocol=2,
                                        live_clock=True, retained_temp=True) as session:
                await session.connect()
                if job:
                    assert (await session.run_job("adopt", 3000, *profile)).ok
                else:
                    assert (await session.run_adopt(*profile)).terminal["status"] == "OK"
                pair = await session.run_retained_temp()
                assert pair.ok and pair.retained["offset_state"] == ("0" if offset else "1")
                assert pair.ordinary["raw"] == pair.retained["raw"] == pair.latest["raw"] == "65408"
                assert pair.final["pointer_writes"] == pair.final["reads"] == ("7" if offset else "6")
                assert pair.final["retained_reads"] == "1" and pair.final["data_writes"] == "0"
                assert (await session.run_retained_temp()).final["retained_reads"] == "2"
    for fault in (7, 8):
        async with compiled_fixture(executable, "TMP117", library, protocol=2, live_clock=True,
                                    retained_temp=True, short_at=fault) as session:
            await session.connect()
            await session.run_adopt(*profile)
            pair = await session.run_retained_temp()
            assert not pair.ok and (pair.retained or pair.ordinary)["status"] == "I2C_SHORT_TRANSFER"
            if fault == 7:
                assert pair.retained is None and pair.after_ordinary["retained_reads"] == "0"
            else:
                assert pair.retained["possible_cleared"] == "8192" and pair.final["retained_reads"] == "1"
                assert pair.latest["at"] == pair.ordinary["at"]
    async with compiled_fixture(executable, "TMP119", library, protocol=2, live_clock=True) as session:
        await session.connect()
        await session.run_adopt(*profile)
        try:
            await session.run_retained_temp()
        except ProtocolError as error:
            assert "retained_temp" in str(error) and session.last_request == 5
        else:
            raise AssertionError("runner used a disabled receive hook")


async def power_on_trials(executable, library):
    witness = "witnessed-reload same-target stable-power exclusive no-writes".split()
    profile = "continuous 0 1 0 0 alert low threshold unmanaged".split()
    for model in sorted(MODELS):
        offset = model not in {"TMP116", "TMP116N"}
        selection = ["15", *profile[:-1], "13107"] if offset else ["7", *profile]
        async with compiled_fixture(executable, model, library, protocol=2, live_clock=True) as session:
            await session.connect()
            result = await session.run_power_on_image(*witness, compare=selection)
            assert result.ok and result.comparison["matching_fields"] == selection[0]
            assert result.capture.rows[7]["reg"] == ("OFFSET" if offset else "EEPROM3")
            assert result.capture.terminal["first_source"] == result.capture.terminal["last_config_source"] == "8"
            assert result.after_capture["reads"] == result.after_comparison["reads"] == "9"
            assert result.after_comparison["data_writes"] == result.after_comparison["mux_writes"] == "0"
            assert (await session.observe("settings")).terminal["trust"] == "UNKNOWN"
            campaign = await session.run_observation_campaign()
            assert campaign.ok and campaign.configuration["first_source"] == "8"
            assert (await session.run_adopt(*profile)).terminal["status"] == "OK"
            refused = await session.run_power_on_image(*witness, compare=selection)
            assert not refused.ok and refused.comparison is None
            assert refused.capture.terminal["status"] == "INVALID_CONFIG"
            assert refused.initial["reads"] == refused.after_capture["reads"]
    for n, ptr in enumerate((15, 4, 1, 2, 3, 5, 6, 7, 8), 1):
        async with compiled_fixture(executable, "TMP117", library, protocol=2, live_clock=True, short_at=n) as session:
            await session.connect()
            result = await session.run_power_on_image(*witness, compare=["7", *profile])
            assert not result.ok and result.comparison is None and session.last_request == 3
            end = result.capture.terminal
            assert end["status"] == "I2C_SHORT_TRANSFER" and end["qualified"] == "0"
            assert end["failed_ptr"] == str(ptr) and len(result.capture.rows) == n - 1
            assert end["possible_cleared"] == ("57344" if ptr == 1 else "0")
            assert result.after_capture["reads"] == str(n) and result.after_capture["data_writes"] == "0"


async def adoption_trials(executable, library):
    profile = "continuous 0 1 0 0 alert low threshold unmanaged".split()
    for model in sorted(MODELS):
        offset = model not in {"TMP116", "TMP116N"}
        for job in (False, True):
            async with compiled_fixture(executable, model, library, protocol=2, live_clock=True) as session:
                await session.connect()
                if job:
                    reply = await session.run_job("adopt", 3000, *profile)
                    assert reply.ok and reply.operation["callbacks"] == ("6" if offset else "5")
                    end = reply.retrieval
                else:
                    end = (await session.run_adopt(*profile)).terminal
                assert end["status"] == "OK" and end["live_match"] == "1" and end["defaults_match"] == "0"
                assert end["observed_flags"] == "57344" and end["offset_raw"] == ("13107" if offset else "null")
                assert (await session.observe("health")).terminal["initialized"] == "1"
                assert (await session.run_adopt(*profile)).terminal["status"] == "INVALID_CONFIG"
                counts = (await session.observe("xfer")).terminal
                assert counts["reads"] == ("6" if offset else "5") and counts["data_writes"] == "0"
    for job in (False, True):
        for n, ptr in enumerate((15, 4, 1, 2, 3, 7), 1):
            async with compiled_fixture(executable, "TMP117", library, protocol=2, live_clock=True, short_at=n) as session:
                await session.connect()
                if job:
                    reply = await session.run_job("adopt", 3000, *profile)
                    assert not reply.ok and reply.operation["op_status"] == "I2C_SHORT_TRANSFER"
                    end = reply.retrieval
                else:
                    end = (await session.run_adopt(*profile)).terminal
                    assert end["status"] == "I2C_SHORT_TRANSFER"
                assert end["failed_ptr"] == str(ptr) and end["possible_loss"] == str(int(ptr == 1))
                assert end["live_match"] == "0" and (await session.observe("settings")).terminal["trust"] == "UNKNOWN"
                assert (await session.observe("xfer")).terminal["reads"] == str(n)
                if ptr == 2:
                    campaign = await session.run_observation_campaign()
                    assert campaign.ok, campaign.failure
                    assert campaign.configuration["first_source"] == "6"
    async with compiled_fixture(executable, "TMP119", library, protocol=2, live_clock=True) as session:
        await session.connect()
        cancelled = await session.run_job("adopt", 3000, *profile, cancel_after_steps=0)
        assert cancelled.operation["op_status"] == "CANCELLED" and cancelled.operation["callbacks"] == "0"
        mismatch = await session.run_adopt(*profile[:-1], "-1")
        assert mismatch.terminal["status"] == "CONFIG_MISMATCH" and mismatch.terminal["failed_ptr"] == "7"
        assert (await session.run_job("adopt", 3000, *profile[:-1], "13107")).ok


def relative_fixture_path(executable, library):
    # Exercise the documented build/host/... spelling from outside the binary directory.
    binary = Path(executable).resolve()
    cwd = binary.parent.parent
    result = subprocess.run(
        [sys.executable, "-B", str(ROOT / "tools/hil_tmp11x_runner.py"),
         "--fixture", binary.relative_to(cwd).as_posix(), "--library", library,
         "--model", "TMP116N", "--protocol", "2", "observe"],
        cwd=cwd, capture_output=True, timeout=15)
    assert result.returncode == 0, result.stderr
    final = json.loads(result.stdout)["final"]
    assert final["reads"] == final["pointer_writes"] == "19" and final["data_writes"] == "0"


async def main(executable):
    library = json.loads((ROOT / "library.json").read_text(encoding="utf-8"))["version"]
    relative_fixture_path(executable, library)
    for model in sorted(MODELS):
        await asyncio.wait_for(exchange(executable, model, library), 15)
        await asyncio.wait_for(exchange(executable, model, library, protocol=2), 15)
        await asyncio.wait_for(observation_trial(executable, model, library), 15)
        await asyncio.wait_for(observation_trial(executable, model, library, protocol=2), 15)
        # Fail every attempted word, including the first ID and the final dump
        # word. Only TMP116/N have the additional shadow at 07.
        last = 19 if model in {"TMP116", "TMP116N"} else 18
        for read_number in range(1, last + 1):
            await asyncio.wait_for(observation_trial(executable, model, library, read_number, protocol=2), 15)
    for read_number in range(1, 19):
        await asyncio.wait_for(observation_trial(executable, "TMP117", library, short_at=read_number), 15)
    await asyncio.wait_for(exchange(executable, "TMP117", library, short_read=True), 15)
    await asyncio.wait_for(exchange(executable, "TMP117", library, short_read=True, protocol=2), 15)
    await asyncio.wait_for(job_trials(executable, library), 30)
    await asyncio.wait_for(adoption_trials(executable, library), 30)
    await asyncio.wait_for(power_on_trials(executable, library), 30)
    await asyncio.wait_for(retained_trials(executable, library), 30)
    await asyncio.wait_for(trigger_trials(executable, library), 30)
    await asyncio.wait_for(reset_trials(executable, library), 30)
    await asyncio.wait_for(watch_trials(executable, library), 15)
    await asyncio.wait_for(trace_trial(executable, library), 15)
    await asyncio.wait_for(polling_trial(executable, library), 15)
    await asyncio.wait_for(polling_timestamp_faults(executable, library), 15)
    await asyncio.wait_for(soak_trial(executable, library), 30)
    print("Six model campaigns, short reads, jobs, finite watches, bound-only READY polling and soak verified.")


async def trace_trial(executable, library):
    async with compiled_fixture(executable, "TMP117", library, stimulus="continuous", stimulus_period_us=15500) as session:
        await session.connect()
        identity = (await session.observe("identity")).terminal["raw"]
        caps = (await session.observe("caps")).terminal
        assert caps["trace"] == caps["clock_us"] == "1"
        count, deadline = 690, 710000
        limits = TraceLimits(interval_us=1000, min_spacing_us=1000, max_spacing_us=1000, max_read_us=450,
                             max_clock_us=1, max_skipped_slots=0, min_brackets=41, max_missing=4,
                             period_domain_us=(9750, 26250), requested_polls=count, deadline_us=deadline)
        cell = dict(samples=1, cycle=0, capture_byte_limit=131072, polls=count, interval_us=1000,
                    start_offset_us=1300, deadline_us=deadline, bus_hz=100000, limits=asdict(limits))
        result = await capture_trace(session, cell, identity=identity, expected_config=0, verify_scope=lambda: True)
        assert result["capture_complete"] and result["schedule_qualified"] and result["capture_bytes"] <= 131072
        assert result["admission"]["trace_req"] == result["admission"]["req"]
        assert result["verdict"] == "PASS" and result["usable_brackets"] >= 41, result
        rows = result["publication"]
        assert sum(r["kind"] == "window" for r in rows) == 32
        # One microsecond early puts poll 2 in poll 1's slot. The modified
        # spacing and duration bounds alone still allow these timestamps.
        shifted = [dict(r) for r in rows]
        shifted[1].update(min_spacing_us="999", max_spacing_us="1001", max_separation_us="1451", late_starts="1")
        poll = next(r for r in shifted if r["kind"] == "window" and r["poll"] == "2")
        poll.update(start_us="1999", end_us="2449")
        try:
            decode_trace("OK", len(result["pages"]), shifted)
        except ProtocolError as error:
            assert "slot" in str(error)
        else:
            raise AssertionError("accepted two polls in one slot")
        # One microsecond late stays in slot 2. A second late poll could
        # lie outside the windows and READY brackets.
        poll.update(start_us="2001", end_us="2451")
        for late in (1, 2):
            shifted[1]["late_starts"] = str(late)
            decode_trace("OK", len(result["pages"]), shifted)
        # Even with no visible late polls, non-integral slot spacing
        # requires one somewhere. Constant 1 ms spacing preserves phase.
        jitter = [rows[0], shifted[1], *rows[2:]]
        for publication, late, reason in ((shifted, 0, "late"), (shifted, count, "late"),
                                          (jitter, 0, "on-time"), (rows, 1, "fixed")):
            damaged = [publication[0], {**publication[1], "late_starts": str(late)}, *publication[2:]]
            try:
                decode_trace("OK", len(result["pages"]), damaged)
            except ProtocolError as error:
                assert reason in str(error)
            else:
                raise AssertionError(f"accepted contradictory late start count {late}")
        # A window can publish the same physical poll as a READY bracket.
        ready = {row["poll"] for row in rows if row["kind"] == "ready"}
        conflict = [dict(row) for row in rows]
        next(row for row in conflict if row["kind"] == "window" and row["poll"] in ready)["read_detail"] = "99"
        # The longest spacing plus a 450 us read exceeds the reported 1450 us separation.
        impossible = dict(rows[1], min_spacing_us="750", max_spacing_us="1250", late_starts="1")
        for damaged in (rows[:-1], [*rows[:-1], rows[-2]], [*rows[:-1], {**rows[-1], "cleared": "0"}],
                        [rows[0], {**rows[1], "max_read_us": "449"}, *rows[2:]], conflict,
                        [rows[0], dict(rows[1], max_read_us="900"), *rows[2:]],
                        [*rows[:-1], dict(rows[-1], possible_cleared="57344")], [rows[0], impossible, *rows[2:]]):
            try:
                decode_trace("OK", len(result["pages"]), damaged)
            except ProtocolError:
                pass
            else:
                raise AssertionError("accepted incomplete or conflicting trace")
        assert result["release"]["status"] == "OK"
        assert result["xfer_delta"] == result["published_xfer_delta"] == dict(
            reads=count, pointer_writes=count, mux_writes=0, data_writes=0, saturated=False)
        assert (await session.observe("xfer")).terminal["reads"] == str(count + 3)

        overflow = dict(cell, polls=1600, deadline_us=1650000,
                        limits=dict(cell["limits"], requested_polls=1600, deadline_us=1650000))
        limited = await capture_trace(session, overflow, identity=identity, expected_config=0, verify_scope=lambda: True)
        assert limited["capture_status"] == "WORK_LIMIT" and limited["verdict"] == "INCONCLUSIVE"
        full = limited["publication"]
        assert (full[0]["ready"], full[0]["brackets"]) == ("97", "96")
        for damaged in ([dict(rows[0], ready=str(len(ready) + 1)), *rows[1:]],
                        [dict(full[0], ready="30000"), *full[1:]],
                        [*full[:3], dict(full[3], raw=str(int(full[3]["raw"]) & ~0x2000)), *full[4:]]):
            try:
                decode_trace("WORK_LIMIT", (len(damaged) + 7) // 8, damaged)
            except ProtocolError:
                pass
            else:
                raise AssertionError("accepted inconsistent READY overflow")

    async with compiled_fixture(executable, "TMP117", library, stimulus="continuous", stimulus_period_us=15500,
                                short_at=4) as session:
        await session.connect()
        identity = (await session.observe("identity")).terminal["raw"]
        partial = await capture_trace(session, cell, identity=identity, expected_config=0, verify_scope=lambda: True)
        assert partial["reason"] == "partial_capture" and not partial["capture_complete"]
        assert partial["continuity_lost"] and partial["profile_after"] is None
        assert not partial["schedule_qualified"] and partial["capture_status"] == "I2C_SHORT_TRANSFER"
        assert partial["xfer_delta"]["reads"] == 2 and partial["release"]["status"] == "OK"
        assert partial["publication"][3]["possible_cleared"] == "57344"
        damaged = [dict(row) for row in partial["publication"]]
        for row in damaged:
            if row.get("read_status") == "I2C_SHORT_TRANSFER":
                row["read_status"] = "I2C_NOT_STARTED"
        try:
            decode_trace("I2C_NOT_STARTED", len(partial["pages"]), damaged)
        except ProtocolError:
            pass
        else:
            raise AssertionError("accepted a write refusal for a CONFIG read")


async def polling_trial(executable, library):
    async with compiled_fixture(executable, "TMP117", library, live_clock=True, stimulus="continuous") as session:
        await session.connect()
        baseline = await session.run_observation_campaign()
        result = await session.run_polling_campaign(baseline)
        assert result["ok"], result["failure"]
        assert result["nominal_cycle_ms"] == 250
        assert len(result["series"]) == 3 and len(result["ready_spacing"]["intervals_ms"]) == 2
        assert all(pair["temp"]["counts"] == "-128" for pair in result["series"])
        assert result["latest"]["status"] == "MEASUREMENT_NOT_READY"
        checks = result["checkpoints"]
        assert int(checks["final"]["reads"]) - int(checks["initial"]["reads"]) == 6 + len(result["polls"]) + 3
        assert all(end["data_writes"] == end["mux_writes"] == end["saturated"] == "0" for end in checks.values())

    async with compiled_fixture(executable, "TMP117", library, stimulus="shutdown") as session:
        await session.connect()
        baseline = await session.run_observation_campaign()
        result = await session.run_polling_campaign(baseline)
        assert not result["ok"] and result["failure"].startswith("NOT RUN")
        assert not result["polls"] and result["checkpoints"]["profile"]["data_writes"] == "0"


async def soak_trial(executable, library):
    criteria = {**CRITERIA, "min_c": -40.0}
    async with compiled_fixture(executable, "TMP117", library, live_clock=True, stimulus="continuous") as session:
        await session.connect()
        baseline = await session.run_observation_campaign()
        assert (await session.run_polling_campaign(baseline))["ok"]
        rows, result = [], {}
        await run_ready_soak(session, baseline, 12, result, check_read=_check_ordinary_read,
                             sleep=session._poll_sleep, snapshot_ms=1000, sink=rows.append, criteria=criteria)
        assert result["ok"], result.get("failure")
        assert result["samples"] == len(rows) == 12 and "open_window" not in result
        assert [row["i"] for row in rows] == list(range(12))
        assert all(row["counts"] == -128 for row in rows)
        assert rows[0]["interval_ms"] is None
        assert all(abs(row["interval_ms"] - 250) <= 0.35 * 250 + 1 for row in rows[1:])
        windows = result["windows"]
        assert sum(window["samples"] for window in windows) == 12 and len(windows) >= 3
        assert sum(window["polls"] for window in windows) == result["polls"]
        assert all(window["temp_c_min"] == window["temp_c_max"] == window["temp_c_mean"] == -1 for window in windows)
        snapshots = result["checkpoints"]
        assert len(snapshots) == len(windows) + 1
        assert all(end["data_writes"] == end["mux_writes"] == end["saturated"] == "0" for end in snapshots)
        # Every CONFIG poll plus one TEMP per sample, plus the first CONFIG read of the soak.
        assert int(snapshots[-1]["reads"]) - int(snapshots[0]["reads"]) == 1 + result["polls"] + 12

    async with compiled_fixture(executable, "TMP117", library, live_clock=True, stimulus="continuous") as session:
        await session.connect()
        baseline = await session.run_observation_campaign()
        rows, result = [], {}
        await session.run_soak_campaign(baseline, 3, result, snapshot_ms=1000, sink=rows.append)
        assert not result["ok"] and result["failure"] == "temperature -1.0000 C outside 0.0..60.0 C"
        assert len(rows) == 1 and result["open_window"]["samples"] == 1

    async with compiled_fixture(executable, "TMP117", library, stimulus="shutdown") as session:
        await session.connect()
        baseline = await session.run_observation_campaign()
        result = {}
        await session.run_soak_campaign(baseline, 3, result)
        assert result["failure"].startswith("NOT RUN") and result["samples"] == 0


async def polling_timestamp_faults(executable, library):
    for backwards in (True, False):
        async with compiled_fixture(executable, "TMP117", library, stimulus="continuous") as session:
            await session.connect()
            baseline = await session.run_observation_campaign()
            request = session._request
            temp_words = 0

            async def change_last_temp(command):
                nonlocal temp_words
                reply = await request(command)
                if command == "read":
                    temp_words += 1
                    if temp_words == 4:  # Clear experiment, then three READY/TEMP pairs.
                        tick = int(reply.terminal["at"])
                        reply.terminal["at"] = "0" if backwards else str(tick + 250)
                return reply

            session._request = change_last_temp
            try:
                result = await session.run_polling_campaign(baseline)
            except ProtocolError as error:
                assert backwards and "clock moved backwards" in str(error), error
            else:
                assert not backwards and not result["ok"] and "TEMP followed READY" in result["failure"]


async def observation_trial(executable, model, library, short_at=None, *, protocol=1):
    async with compiled_fixture(executable, model, library, short_at=short_at, protocol=protocol) as session:
        await session.connect()
        campaign = await session.run_observation_campaign()
        assert campaign.ok == (short_at is None), campaign.failure
        assert campaign.version["model"] == model and campaign.version["addr"] == "72"
        assert campaign.initial["reads"] == campaign.initial["pointer_writes"] == "0"
        tmp116 = model in {"TMP116", "TMP116N"}
        pointers = [15, 4, 5, 6, 7, 8] if tmp116 else [15, 4, 5, 6, 8]
        if short_at is None or short_at >= 4:
            command = "unique-id" if protocol == 2 else "eeprom"
            assert campaign.eeprom.terminal["cmd"] == command and command in campaign.checkpoints
            assert campaign.eeprom.terminal.get("provenance") == ("UNKNOWN" if protocol == 2 else None)
        reads = short_at or (19 if tmp116 else 18)
        assert campaign.final["reads"] == campaign.final["pointer_writes"] == str(reads)
        for snapshot in (campaign.initial, campaign.final):
            assert snapshot["data_writes"] == snapshot["mux_writes"] == snapshot["saturated"] == "0"
        if short_at:
            assert "I2C_SHORT_TRANSFER" in campaign.failure, campaign.failure
            if short_at == 1:
                assert campaign.identity["raw"] == campaign.final["id"] == "null"
                assert campaign.capabilities is None
            elif short_at == 2:
                assert campaign.configuration["possible_cleared"] == "57344"
                assert campaign.configuration["alert_loss"] == "1"
            elif short_at == 3:
                assert campaign.temperature["possible_cleared"] == "8192"
            elif short_at <= 3 + len(pointers):
                assert len(campaign.eeprom.rows) == short_at - 4
                assert campaign.eeprom.terminal["failed_ptr"] == str(pointers[short_at - 4])
                assert campaign.registers is None
            else:
                index = short_at - 4 - len(pointers)
                assert len(campaign.registers.rows) == index
                assert campaign.registers.terminal["failed_ptr"] == str([15, 0, 1, 2, 3, 4, 5, 6, 7, 8][index])
        else:
            id_word = "4374" if tmp116 else "279"
            assert campaign.initial["id"] == "null"
            assert campaign.identity["raw"] == campaign.final["id"] == id_word
            assert campaign.identity["revision"] == ("null" if tmp116 else "0")
            caps = campaign.capabilities
            assert caps["offset"] == caps["addressed_reset"] == str(int(not tmp116))
            assert caps["eeprom_words"] == ("4" if tmp116 else "3")
            assert campaign.configuration["high"] == campaign.configuration["ready"] == "1"
            assert campaign.temperature["counts"] == "-128" and campaign.temperature["fresh"] == "null"
            assert campaign.registers.rows[8]["reg"] == ("EEPROM3" if tmp116 else "OFFSET")


async def watch_trials(executable, library):
    for short_at in (None, 2):
        async with compiled_fixture(executable, "TMP117", library, live_clock=True, short_at=short_at) as session:
            await session.connect()
            reply = await session.run_watch(3, 5)
            assert reply.ok == (short_at is None)
            assert reply.samples[0]["counts"] == "-128" and reply.samples[0]["fresh"] == "null"
            last = reply.samples[-1]
            assert last["remaining"] == ("0" if short_at is None else "1")
            if short_at:
                assert last["status"] == "I2C_SHORT_TRANSFER" and last["possible_cleared"] == "8192"
            end = (await session.observe("xfer")).terminal
            assert end["data_writes"] == end["saturated"] == "0"
            assert end["pointer_writes"] == end["reads"] == str(len(reply.samples))


async def job_trials(executable, library):
    async with compiled_fixture(executable, "TMP117", library, live_clock=True) as session:
        await session.connect()
        refused = await session.run_job("read", 1000)
        assert refused.admission["status"] == "NOT_INITIALIZED" and refused.operation is None
        refused_watch = await session.run_oneshot_watch(2, 1, 1000)
        assert refused_watch.admission["status"] == "NOT_INITIALIZED" and not refused_watch.samples
        assert (await session.observe("xfer")).terminal["data_writes"] == "0"
        cancelled = await session.run_job("init", 1000, cancel_after_steps=1)
        assert not cancelled.ok and cancelled.operation["callbacks"] == "1"
        assert cancelled.operation["op_status"] == "CANCELLED" and cancelled.retrieval["status"] == "OK"
        assert cancelled.operation["last_ptr"] == "15" and cancelled.operation["write_possible"] == "0"

        assert (await session.run_job("init", 3000)).ok
        watch = await session.run_watch(2, 1)
        assert watch.ok and all(s["source"] == "LATEST" and s["fresh"] == "0" for s in watch.samples)
        latest = await session.run_job("read", 3000)
        assert latest.ok and latest.operation["counts"] == "-128" and latest.operation["fresh"] == "0"
        fresh = await session.run_job("tryfresh", 100)
        assert not fresh.ok and fresh.operation["op_status"] == "OPERATION_TIMEOUT"
        assert fresh.operation["valid"] == "0" and fresh.retrieval["status"] == "OK"
        profile = ("shutdown", "0", "1", "-128", "256", "alert", "low", "threshold", "unmanaged")
        before = (await session.observe("xfer")).terminal
        partial = await session.run_job("configure", 3000, *profile, cancel_after_steps=9)
        after = (await session.observe("xfer")).terminal
        assert partial.operation["op_status"] == "CANCELLED" and partial.retrieval["status"] == "OK"
        assert partial.control["write_possible"] == partial.operation["write_possible"] == "1"
        assert int(after["data_writes"]) > int(before["data_writes"])
        assert (await session.run_job("recover", 3000)).ok
        assert (await session.run_job("configure", 3000, *profile)).ok
        shot = await session.run_job("oneshot", 3000)
        assert shot.ok and shot.operation["fresh"] == "1" and shot.operation["write_possible"] == "1"
        finished = await session.run_oneshot_watch(2, 1, 3000, stop_after_samples=2)
        assert finished.ok and len(finished.samples) == 2 and finished.published_write
        assert finished.stop.terminal["active"] == "0" and not finished.stop.rows
        stopped = await session.run_oneshot_watch(2, 60000, 3000, stop_after_samples=1)
        assert not stopped.ok and stopped.stop.terminal["completed"] == "1"
        assert not stopped.stop.rows and stopped.stop.terminal["write_possible"] == "1"
        interrupted = await session.run_oneshot_watch(2, 60000, 3000, stop_after_samples=0)
        assert not interrupted.ok and interrupted.stop.terminal["active"] == "1"
        if interrupted.samples:  # First shot finished before the host's stop reached the fixture.
            assert interrupted.stop.terminal["completed"] == "1" and interrupted.published_write
        else:
            op, = interrupted.stop.rows
            assert op["op_status"] in {"OK", "CANCELLED"} and op["write_possible"] == interrupted.stop.terminal["write_possible"]
        assert (await session.run_job("recover", 3000)).ok

    async with compiled_fixture(executable, "TMP117", library, short_at=1) as session:
        await session.connect()
        failed = await session.run_job("init", 1000)
        assert not failed.ok and failed.retrieval["status"] == "OK"
        assert failed.operation["op_status"] == failed.operation["last_physical_status"] == "I2C_SHORT_TRANSFER"


if __name__ == "__main__":
    asyncio.run(main(sys.argv[1]))
