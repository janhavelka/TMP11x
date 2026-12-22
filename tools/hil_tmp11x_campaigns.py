"""Stage 41 volatile campaigns and finite soaks on one exclusive direct route.

Each campaign runs inside a :class:`hil_tmp11x_trial.Trial`: it persists the baseline
before the first possible write, attributes every data write to a typed command,
verifies each step by readback and restores the stable profile it changed. A timing
observation that the host cannot resolve is recorded as INCONCLUSIVE, not as a device
failure.
"""

import asyncio
import statistics
from dataclasses import asdict
from fractions import Fraction

from hil_tmp11x_observations import TMP116_MODELS, TRANSPORT_ERRORS, expect
from hil_tmp11x_polling import nominal_cycle_ms
from hil_tmp11x_power_on import check_power_on
from hil_tmp11x_protocol import ProtocolError, U32_MAX, U64_MAX, integer
from hil_tmp11x_restoration import shadows, state
from hil_tmp11x_trace import conversion_criterion_us
from hil_tmp11x_trace_plan import ABORT_CONFIG_POLLS
from hil_tmp11x_trace_capture import capture_trace
from hil_tmp11x_trial import AVERAGING, ContinuityLost, NotRun, Trial, TrialFailure, successful

# Fields each campaign may change and therefore restores.
FIELDS = {"mode": {"mode"}, "avg": {"mode", "cycle", "avg_code"},
          "limits": {"alert_mode", "polarity", "pin", "low_counts", "high_counts"},
          "offset": {"offset"}, "recover": set(), "reset": {"alert_mode", "polarity", "pin"}, "jobs": {"mode"},
          "reset-marker": {"high_counts"}, "soak-oneshot": {"mode"}}
# Scheduling budgets and the exploratory period domain are independent of device acceptance.
BLOCK_BUDGET_PER_SAMPLE_MS = 17.5
CONSOLE_SEARCH_US = (9750, 26250)
MARGIN_COUNTS = 256  # 2 C between the sensor temperature and a test limit.
SAMPLES = (1, 8, 32, 64)
SHOT_WRITES = 2  # Guarded shutdown boundary and trigger (src/Acquisition.cpp).
ONESHOT_WINDOW_MAX = 60  # Shots the firmware may schedule after one host guard.


def _at(record):
    return int(record["at"])


def _elapsed(first, second):
    return _ticks(_at(first), _at(second))


def _ticks(a, b):
    delta = (b - a) & U32_MAX
    if delta >= 1 << 31:
        raise ProtocolError("firmware observation clock moved backwards")
    return delta


def _shot_timeout(hardware):
    # The driver waits the count-scaled maximum active time before polling.
    return int(SAMPLES[hardware["avg_code"]] * BLOCK_BUDGET_PER_SAMPLE_MS) + 500


def _cycle(hardware):
    return nominal_cycle_ms((hardware["cycle"] << 7) | (hardware["avg_code"] << 5))


def _require_continuous(baseline):
    if baseline["hardware"]["mode"]:
        raise NotRun("campaign needs continuous conversions; the baseline is in shutdown")


def _limits_precheck(baseline):
    _require_continuous(baseline)
    if baseline["hardware"]["offset_counts"]:
        # TI leaves the order of offset and comparator open; a calibrated part cannot place limits safely.
        raise NotRun("nonzero hardware offset: comparator placement around TEMP is unresolved")


def _offset_precheck(model):
    def check(baseline):
        if model in TMP116_MODELS:
            raise NotRun("TMP116/N has no hardware offset register")
        _require_continuous(baseline)
        if baseline["hardware"]["offset_counts"] is None:
            raise NotRun("no captured offset preimage; refusing to change calibration")
    return check


async def _ready(trial, limit_ms, poll_s):
    """Return the READY poll and the tick of the read before it (None when unknown)."""
    previous = trial.last_read_at
    polls = await trial.wait_ready(limit_ms, poll_s=poll_s)
    before = _at(polls[-2]) if len(polls) > 1 else previous
    trial.last_read_at = _at(polls[-1])
    trial.last_wait_polls = len(polls)
    return polls[-1], before


async def _temperature(trial):
    counts, temp = await trial.temperature()
    trial.last_read_at = _at(temp)
    return counts, temp


async def mode_campaign(trial, shots=3):
    """Shutdown, managed one-shots with MOD readback after each, then restoration to the baseline mode."""
    evidence = trial.result["mode"] = {"shots": [], "mod_after_shot": []}
    hardware = trial.baseline["hardware"]
    if not hardware["mode"]:
        await trial.change("mode", "shutdown", mode=1)
    timeout = _shot_timeout(hardware)
    for _ in range(shots):
        response = await trial.mutate("oneshot", str(timeout), needs_write=True)
        writes = int(response["write_attempts"])
        if (response.get("valid"), response.get("source"), response.get("fresh")) != ("1", "ONE_SHOT", "1") \
                or writes != SHOT_WRITES:
            raise TrialFailure(f"one-shot lacks a fresh guarded sample with {SHOT_WRITES} attributed writes")
        trial.shot = True  # A completed owned shot: MOD readback after it is an observation.
        evidence["shots"].append({"counts": int(response["counts"]), "at": _at(response), "write_attempts": writes})
        readback = await trial.snapshot()
        evidence["mod_after_shot"].append(readback["mod_bits"])
        trial.compare(readback, 1, dict(trial.changes, mode=1))
    trial.result["not_run"].append("MOD readback during a shot: the CLI owns the instance for the whole "
                                   "one-shot, so CONFIG cannot be read mid-conversion")


LATENCY_MS = 2  # A read samples the register at most this long before its completion tick.


def period_bounds(readies, samples):
    """Bound the conversion period from READY brackets on a common grid.

    ``readies`` holds (READY poll tick, tick of the read before it). Each block ended inside
    (read before - latency, READY poll + 1 tick]. A period P is feasible when some block
    count assignment, increasing with at most 10% of blocks unobserved, puts one grid
    t0 + n*P inside every bracket; a depth-first search tries every admissible count. The
    scan spans 0.75*13 to 1.5*17.5 ms per conversion (excluding the half-period alias) and
    the result is widened outward by one scan step. Ticks are unwrapped from the first READY.
    """
    usable = [(at, before) for at, before in readies if before is not None]
    if len(usable) < 3:
        return None
    origin = usable[0][0]

    def offset(tick):  # Signed 32-bit distance from the first READY poll.
        delta = (tick - origin) & U32_MAX
        return delta - (1 << 32) if delta >= 1 << 31 else delta

    brackets = [(offset(before) - LATENCY_MS, offset(at) + 1) for at, before in usable]
    max_skips = (len(brackets) - 1) // 10
    low, high = (bound * samples / 1000 for bound in CONSOLE_SEARCH_US)
    step = low * 1e-4

    def fits(period):
        def search(index, n_prev, lo, hi, skips):
            if index == len(brackets):
                return True
            left, right = brackets[index]
            for n in range(n_prev + 1, n_prev + 2 + max_skips - skips):
                l, h = max(lo, left - n * period), min(hi, right - n * period)
                if l < h and search(index + 1, n, l, h, skips + n - n_prev - 1):
                    return True
            return False
        left, right = brackets[0]
        return search(1, 0, left, right, 0)

    feasible = []
    period = low
    while period <= high:
        if fits(period):
            feasible.append(period)
        period += step
    return (min(feasible) - step, max(feasible) + step) if feasible else None


async def _ready_period(trial, samples, intervals, block_ms):
    """Bound the constant block period from bracketed READY ticks over several blocks."""
    poll_s = block_ms / 50000
    # The first indication may be stale from before the setter; it only clears the flag.
    await _ready(trial, 3 * block_ms + 50, poll_s)
    readies, cleared = [], 0
    while len(readies) <= intervals:
        ready, before = await _ready(trial, 3 * block_ms + 50, poll_s)
        readies.append((_at(ready), before))
        cleared += trial.last_wait_polls > 1
    gaps = [_ticks(a[0], b[0]) for a, b in zip(readies, readies[1:])]
    widths = [_ticks(before, at) for at, before in readies if before is not None]
    found = period_bounds(readies, samples)
    model = trial.session.expected.model
    lo, hi = (bound / 1000 for bound in conversion_criterion_us(model))
    per = None if found is None else (found[0] / samples, found[1] / samples)
    result = {"method": "console-polled", "model": model, "derived_per_sample_criterion_ms": [lo, hi],
              "samples": samples, "indications": len(readies), "gaps_ms": gaps, "cleared_brackets": cleared,
              "bracket_ms": [min(widths, default=None), max(widths, default=None)],
              "per_conversion_ms": None if per is None else [round(per[0], 3), round(per[1], 3)],
              "period_bounds_ms": None if found is None else [found[0], found[1]]}
    # A READY seen on every poll cannot separate one block from two: require brackets that
    # start with a cleared poll for at least half of the indications.
    if per is not None and cleared * 2 >= len(readies) and lo <= per[0] and per[1] <= hi:
        result["verdict"] = "PASS"
    elif per is not None and cleared * 2 >= len(readies) and (per[1] < lo or per[0] > hi):
        result["verdict"] = "FAIL"
    else:
        result["verdict"] = "INCONCLUSIVE"
    result["period_ms"] = None if found is None else round((found[0] + found[1]) / 2, 3)
    return result


async def avg_campaign(trial, intervals=(40, 12, 6, 5), *, trace_cells=None):
    """Measure active conversion time per averaging count at CONV 0 and abort a block midway."""
    evidence = trial.result["avg"] = {"timing": [], "abort": {"verdict": "NOT RUN", "reason": "AVG 64 pending"}}
    baseline = trial.baseline["hardware"]
    if baseline["mode"]:
        await trial.change("mode", "continuous", mode=0)
    if trial.changes.get("cycle", baseline["cycle"]) != 0:
        await trial.change("cycle", "0", cycle=0)
    for code, count in enumerate(intervals):
        if trial.changes.get("avg_code", baseline["avg_code"]) != code:
            await trial.change("avg", AVERAGING[code], avg_code=code)
        trial.last_read_at = None
        if trace_cells is None:
            timing = await _ready_period(trial, SAMPLES[code], count, SAMPLES[code] * BLOCK_BUDGET_PER_SAMPLE_MS)
        else:
            config = (code << 5 | baseline["alert_mode"] << 4 | baseline["polarity"] << 3 | baseline["pin"] << 2)
            timing = await capture_trace(trial.session, trace_cells[code], identity=trial.identity,
                                         expected_config=config, verify_scope=trial.scope)
        evidence["timing"].append(timing)
        if timing.get("continuity_lost"):
            evidence["abort"] = {"verdict": "NOT RUN", "reason": timing["reason"]}
            trial.result.update(restoration="BLOCKED", restoration_error=timing["reason"])
            raise ContinuityLost(f"trace lost target or counter attribution: {timing['reason']}")
        if timing["verdict"] == "FAIL":
            evidence["abort"] = {"verdict": "NOT RUN", "reason": f"AVG {SAMPLES[code]} cadence failed"}
            if trace_cells is not None and not trial.mutation_attempted:
                await trial.verify_unchanged()
            raise TrialFailure(f"AVG {SAMPLES[code]} cadence outside its model criterion ({timing['method']})")
        if timing["verdict"] == "INCONCLUSIVE":
            reason = timing.get("reason", timing.get("per_conversion_ms"))
            trial.result["inconclusive"].append(f"AVG {SAMPLES[code]} timing unresolved: {reason}")
            if trace_cells is not None and not timing["capture_complete"]:
                evidence["abort"] = {"verdict": "NOT RUN", "reason": "incomplete_trace"}
                if not trial.mutation_attempted:
                    await trial.verify_unchanged()
                return

    last = evidence["timing"][-1]
    if trace_cells is not None:
        bounds_ms = ([float(Fraction(t) / 1000) for t in last["block_period_intervals_us"][0]]
                     if last["verdict"] == "PASS" else None)
    else:
        bounds_ms = last["period_bounds_ms"] if last["verdict"] == "PASS" else None
    abort = evidence["abort"] = await _avg_abort(trial, bounds_ms)
    if abort["verdict"] == "INCONCLUSIVE":
        trial.result["inconclusive"].append(abort["reason"])
    elif abort["verdict"] == "FAIL":
        raise TrialFailure(abort["reason"])


async def _avg_abort(trial, bounds_ms):
    """Anchor shutdown to a new cleared-to-READY transition after publication and release."""
    measured = sum(bounds_ms) / 2 if bounds_ms else 64 * 15.5
    abort = {"block_ms": measured, "block_bounds_ms": bounds_ms, "verdict": "INCONCLUSIVE"}
    if bounds_ms is None:
        return dict(abort, reason="AVG 64 period bounds unavailable")
    first = before_clear = await trial.config()
    prior = await trial.config()
    # The first READY can have been latched throughout a delayed publication.
    # Only an observed clear immediately before READY bounds the new edge.
    for _ in range(ABORT_CONFIG_POLLS["anchor"] - 2):
        await trial.sleep(measured / 50000)
        ready = await trial.config()
        if _elapsed(first, ready) > 3 * measured + 50:
            return dict(abort, reason="no cleared-to-READY phase anchor")
        if prior["ready"] == "0" and ready["ready"] == "1":
            break
        before_clear, prior = prior, ready
    else:
        return dict(abort, reason="no cleared-to-READY phase anchor")
    abort["anchor"] = {"first_at": _at(first), "first_ready": int(first["ready"]), "clear_at": _at(prior),
                       "before_clear_at": _at(before_clear), "ready_at": _at(ready), "tick_quantum_ms": 1,
                       "width_ms": _elapsed(before_clear, ready) + 1}
    counts, _ = await _temperature(trial)
    await trial.sleep(measured / 2000)
    readback = await trial.change("mode", "shutdown", mode=1)
    # The write followed the guard's identity read and preceded the readback dump.
    # Onset lies in [tick before the cleared read, READY tick + 1]. Shutdown
    # lies between the guard tick and the first subsequent dump tick + 1.
    phase = [max(0, _ticks(_at(ready), trial.guard_at) - 1),
             _ticks(_at(before_clear), int(readback["dump"][0]["at"])) + 1]
    abort.update(ready_at=_at(ready), temp_counts=counts, shutdown_phase_ms=phase)
    if not (0.25 * bounds_ms[1] < phase[0] and phase[1] < 0.75 * bounds_ms[0]):
        return dict(abort, reason=f"abort phase {phase} ms is not inside the middle of the block")
    polls = [await trial.config()]
    while _elapsed(polls[0], polls[-1]) < 1.5 * measured:
        if len(polls) >= ABORT_CONFIG_POLLS["shutdown"]:
            return dict(abort, polls=len(polls), watched_ms=_elapsed(polls[0], polls[-1]),
                        reason="shutdown observation did not reach its duration within the poll budget")
        await trial.sleep(measured / 20000)
        polls.append(await trial.config())
    after, _ = await _temperature(trial)
    abort.update(polls=len(polls), watched_ms=_elapsed(polls[0], polls[-1]),
                 ready_after_shutdown=any(p["ready"] == "1" for p in polls), temp_after=after)
    if abort["ready_after_shutdown"] or after != counts:
        return dict(abort, verdict="FAIL", reason="a partial block published DATA_READY or TEMP after shutdown")
    resumed = await trial.change("mode", "continuous", mode=0)
    start = (trial.guard_at, int(resumed["dump"][0]["at"]))
    # The setter and its verification can consume READY before the host's
    # first CONFIG poll. Even the shortest retained partial block requires
    # block_min - phase_max more time under the continuation hypothesis.
    # Keep a late verification inconclusive, including a TEMP that may have
    # swallowed the first indication without exposing its previous value.
    resume_config = next(row for row in resumed["dump"] if row["reg"] == "CONFIG")
    destructive = [row for row in resumed["dump"] if row["reg"] in ("CONFIG", "TEMP")]
    blind_ms = max(_ticks(start[0], _at(row)) for row in destructive) + 1
    abort["resume_readback_window_ms"] = blind_ms
    if int(resume_config["raw"]) & 0x2000 or blind_ms >= bounds_ms[0] - phase[1]:
        return dict(abort, reason="resume readback could have consumed the first READY")
    polls = []
    for _ in range(ABORT_CONFIG_POLLS["resume"]):
        polls.append(await trial.config())
        if _ticks(start[0], _at(polls[-1])) > 3 * measured + 50:
            return dict(abort, reason="first READY after resume was not resolved before cutoff")
        if polls[-1]["ready"] == "1":
            break
        await trial.sleep(measured / 50000)
    else:
        return dict(abort, reason="first READY after resume was not resolved within the poll budget")
    # Use the completion before the last cleared poll to bound its start.
    # A first READY without such a lower bound can only give an upper limit.
    lower = _ticks(start[1], _at(polls[-3])) - 1 if len(polls) >= 3 else 0
    bounds = [max(0, lower), _ticks(start[0], _at(polls[-1])) + 1]
    abort["first_block_after_resume_ms"] = bounds
    # A fresh block completes near one period after resume. Under partial
    # continuation the first edge occurs in [P_min-phase_max,P_max-phase_min].
    # A lost first indication puts the next at least one full period later.
    # A late indication can therefore support neither a first-block PASS nor
    # an early-publication FAIL.
    partial_lo, partial_hi = bounds_ms[0] - phase[1], bounds_ms[1] - phase[0]
    fresh_possible = bounds[0] <= bounds_ms[1] and bounds[1] >= bounds_ms[0]
    partial_possible = bounds[0] <= partial_hi and bounds[1] >= partial_lo
    later_possible = bounds[1] >= partial_lo + bounds_ms[0]
    abort["resume_interpretations"] = {"fresh_first": fresh_possible, "partial_first": partial_possible,
                                        "later_indication_possible": later_possible}
    if fresh_possible and not (partial_possible or later_possible):
        return dict(abort, verdict="PASS", fresh_block_after_resume=True)
    if partial_possible and not (fresh_possible or later_possible):
        return dict(abort, verdict="FAIL", reason=f"the first block after resume took {bounds} ms")
    if later_possible:
        return dict(abort, reason="an earlier READY after resume could have been missed or coalesced")
    return dict(abort, reason=f"first block after resume {bounds} ms is unresolved")


async def limits_campaign(trial, *, alert_wired=False):
    """Alert latch acknowledgement and re-arm, LOW latch and therm hysteresis around the sensor temperature."""
    evidence = trial.result["limits"] = {}
    hardware = trial.baseline["hardware"]
    limit = 3 * _cycle(hardware) + 100
    await _ready(trial, limit, 0.02)
    temp, _ = await _temperature(trial)
    evidence["temp_counts"] = temp
    m = MARGIN_COUNTS
    if not -32768 + 4 * m <= temp <= 32767 - 4 * m:
        raise TrialFailure("sensor temperature leaves no room for test limits")
    polarity = ("low", "high")[hardware["polarity"]]

    async def limits(low, high):
        await trial.change("limits", str(low), str(high), low_counts=low, high_counts=high)

    async def flags(label, high, low, *, cleared_by_read):
        # A block ending between the two reads legitimately sets READY again; use the next block then.
        for _ in range(3):
            ready = (await trial.wait_ready(limit, poll_s=0.02))[-1]
            follow = await trial.config()
            if follow["ready"] == "0":
                break
        else:
            raise TrialFailure(f"{label}: could not separate a block from its acknowledging read")
        evidence[label] = {"ready": ready["raw"], "immediate": follow["raw"], "read_gap_ms": _elapsed(ready, follow)}
        if (ready["high"], ready["low"]) != (str(high), str(low)):
            raise TrialFailure(f"{label}: expected HIGH={high} LOW={low} at READY, read CONFIG {ready['raw']}")
        expected = (0, 0) if cleared_by_read else (high, 0)
        if (follow["high"], follow["low"]) != tuple(map(str, expected)):
            raise TrialFailure(f"{label}: unexpected flags after the acknowledging read ({follow['raw']})")

    # Alert mode: HIGH latches, a CONFIG read acknowledges it and the next conversion re-arms it.
    if hardware["alert_mode"] or hardware["pin"]:
        await trial.change("alert", "alert", polarity, "threshold", alert_mode=0, pin=0)
    await limits(temp - 4 * m, temp - m)
    await flags("alert_high", 1, 0, cleared_by_read=True)
    await flags("alert_high_rearmed", 1, 0, cleared_by_read=True)
    await limits(temp + m, temp + 4 * m)
    await flags("alert_low", 0, 1, cleared_by_read=True)
    # Therm mode: HIGH follows the comparison with hysteresis and survives CONFIG reads.
    await limits(temp - 4 * m, temp - m)
    await trial.change("alert", "therm", polarity, "threshold", alert_mode=1, pin=0)
    await flags("therm_high", 1, 0, cleared_by_read=False)
    # Inside the band HIGH keeps its level unless the guarded limit write itself clears it.
    # TI does not specify that, so a cleared HIGH leaves hold and release undemonstrated.
    await limits(temp - m, temp + m)
    hold = (await trial.wait_ready(limit, poll_s=0.02))[-1]
    evidence["therm_hysteresis_hold"] = {"ready": hold["raw"], "high": hold["high"]}
    if hold["low"] != "0":
        raise TrialFailure("therm mode reported LOW")
    await limits(temp + m, temp + 4 * m)
    if hold["high"] == "1":
        await flags("therm_release", 0, 0, cleared_by_read=False)
    else:
        trial.result["inconclusive"].append("therm HIGH read 0 inside the hysteresis band after the guarded "
                                            "limit write; hold and release are not demonstrated")
    # Polarity and DATA_READY routing as register settings; their pin effect needs a wired ALERT.
    routing = evidence["routing"] = []
    for pol, pin in ((1, 0), (0, 1), (1, 1)):
        readback = await trial.change("alert", "alert", ("low", "high")[pol], ("threshold", "ready")[pin],
                                      alert_mode=0, polarity=pol, pin=pin)
        config = next(int(row["raw"]) for row in readback["dump"] if row["reg"] == "CONFIG")
        routing.append({"polarity": pol, "pin": pin, "config": config})
    trial.result["not_run"].append("ALERT pin level: " + ("the CLI has no pin observation route yet" if alert_wired
                                                        else "the fixture declares ALERT not connected"))


async def offset_campaign(trial, delta=128):
    """Capture the raw offset, apply a managed offset, check the TEMP shift and restore the exact word."""
    hardware = trial.baseline["hardware"]
    original = hardware["offset_counts"]
    step = delta if original + delta <= 32767 else -delta
    target = original + step
    limit = 3 * _cycle(hardware) + 100
    await _ready(trial, limit, 0.02)
    before, _ = await _temperature(trial)
    if not -32768 + 4 * delta <= before <= 32767 - 4 * delta:
        raise TrialFailure("reported temperature leaves no headroom for the offset step")
    await trial.change("offset", str(target), offset_counts=target, managed_offset=target)
    # The first READY after the guarded write may belong to a block started earlier; use the next one.
    await _ready(trial, limit, 0.02)
    await _ready(trial, limit, 0.02)
    after, _ = await _temperature(trial)
    shift = after - before
    trial.result["offset"] = {"original": original, "applied": target, "temp_before": before,
                              "temp_after": after, "shift_counts": shift}
    if abs(shift - step) > 16:
        raise TrialFailure(f"TEMP moved {shift} counts for an offset change of {step}")


async def recover_campaign(trial, *, power_cycle=False):
    """Invalidate state without bus traffic, then recover and verify the replayed profile."""
    evidence = trial.result["recover"] = {}
    await trial.guard()
    before = dict(trial.session._last_counts)
    trial.mutation_attempted = True  # A lifecycle change: restoration must recover if later steps fail.
    successful(await trial.request("invalidate"))
    after = await trial.direct_counters()
    if any(int(after[key]) != before[key] for key in ("pointer_writes", "reads", "data_writes")):
        raise ContinuityLost("invalidate was not bus-silent")
    health = successful(await trial.request("health"))
    settings = successful(await trial.request("settings"))
    evidence["after_invalidate"] = {"initialized": health["initialized"], "trust": settings["trust"]}
    if (health["initialized"], settings["trust"]) != ("0", "UNKNOWN"):
        raise TrialFailure("invalidate left initialization or trust in place")
    response = await trial.mutate("recover")
    evidence["recover_write_attempts"] = int(response["write_attempts"])
    trial.compare(await trial.snapshot(), 1, trial.changes)
    trial.result["not_run"].append(
        "power loss and reconnect: " + ("the runner has no controlled power route yet" if power_cycle
                                        else "the grant names no power-cycle method"))


def _reset_precheck(model, reset_image):
    def check(baseline):
        if model in TMP116_MODELS:
            raise NotRun("TMP116/N has no addressed soft reset")
        if reset_image is None or reset_image != baseline["hardware"]:
            raise NotRun("the reload target is unknown: the session's first registers differ from the baseline")
    return check


async def reset_campaign(trial, *, reset_image):
    """Change the comparator routing, send the typed addressed reset and verify the power-on reload."""
    evidence = trial.result["reset"] = {}
    hardware = trial.baseline["hardware"]
    pol, pin = 1 - hardware["polarity"], 1 - hardware["pin"]
    await trial.change("alert", "alert", ("low", "high")[pol], ("threshold", "ready")[pin],
                       alert_mode=0, polarity=pol, pin=pin)
    before = await trial.guard()
    trial.mutation_attempted = True
    reply = await trial.request("reset")
    response = reply.terminal
    if response["id"] != trial.identity:
        raise ContinuityLost("reset reply target changed")
    after = await trial.direct_counters(after_write=True)
    writes = int(after["data_writes"]) - before
    if response.get("write_attempts") != str(writes) or writes != 1:
        raise ContinuityLost("reset write attempts are not attributed to the reset command")
    if response["status"] not in ("OK", "CONFIG_MISMATCH"):
        successful(reply)
    readback = await trial.snapshot()
    evidence.update(status=response["status"], write_attempts=writes, trust_after=response.get("profile_trust"),
                    initialized_after=readback["initialized"], hardware_after=readback["hardware"],
                    eeprom_ul=next(int(row["raw"]) for row in readback["dump"] if row["reg"] == "EEPROM_UL"))
    if readback["hardware"] != reset_image:
        raise TrialFailure("registers after the addressed reset differ from the power-on image")
    # The driver reports CONFIG_MISMATCH when the reloaded registers differ from the desired profile,
    # which this campaign arranged on purpose.
    if response["status"] != "CONFIG_MISMATCH":
        raise TrialFailure("reset did not report the deliberate difference from the desired profile")
    # The reloaded hardware differs from the desired routing, so the driver must report it as drift.
    if readback["initialized"] or readback["trust"] != "DIRTY":
        raise TrialFailure("the driver kept initialization or did not mark the reloaded profile as drift")


def _profile_args(desired):
    return (("continuous", "shutdown")[desired["mode"]], str(desired["cycle"]), AVERAGING[desired["avg_code"]],
            str(desired["low_counts"]), str(desired["high_counts"]), ("alert", "therm")[desired["alert_mode"]],
            ("low", "high")[desired["polarity"]], ("threshold", "ready")[desired["pin"]],
            "unmanaged" if desired["managed_offset"] is None else str(desired["managed_offset"]))


class MarkerTrial(Trial):
    """One witnessed THIGH reload. Only the expected, attributed drift permits restoration."""

    def qualify(self, baseline, fixture):
        image = fixture.get("power_on_image")
        if image is None or not image.ok or image.comparison is not None:
            raise NotRun("reset-marker needs a fresh witnessed power-on image")
        if (self.expected_writes != 0 or baseline["initialized"] or baseline["desired"]["managed_offset"] is not None
                or fixture.get("reset_image") != baseline["hardware"]):
            raise NotRun("expected the original bound-only profile, unmanaged offset and zero data writes")
        target = self.session.expected
        capture = image.capture
        for event in (image.initial, *capture.rows, capture.terminal, image.after_capture):
            target.check_route(event)
            expect(event, session=self.boot, id="null" if event is image.initial else self.identity)
        for counter, reads in ((image.initial, 0), (image.after_capture, 9)):
            expect(counter, cmd="xfer", status="OK", pointer_writes=reads, reads=reads, retained_reads=0,
                   mux_writes=0, data_writes=0, saturated=0)
        expect(capture.terminal, cmd="power-on-image", qualified=1)
        check_power_on(capture, "null", target.model, 9)
        expect(capture.rows[0], startup_proven=0)
        for row in baseline["dump"]:
            expect(row, startup_proven=1, trust="UNKNOWN")
        if int(image.after_capture["req"]) >= int(self.qualified[0]["req"]):
            raise NotRun("power-on witness must precede the observation campaign")
        # From persistence through the final guard: 83 requests, seven ten-row
        # dumps, eight identity probes and five operations capped at 256 steps.
        if (self.session.last_request + 83 > U32_MAX or self.session.decoder.previous_seq + 83 + 70 > U64_MAX
                or self.session._last_counts["reads"] + 70 + 8 + 5 * 256 >= U32_MAX):
            raise NotRun("insufficient command or counter headroom for reset-marker and restoration")
        live = {row["reg"]: int(row["raw"]) for row in baseline["dump"]}
        for row in capture.rows:
            # Compare stable CONFIG bits. Flags can clear on reads and MOD=10 aliases continuous.
            if row["reg"] == "CONFIG" and int(row["raw"]) & 0x0c00 == 0x0c00:
                raise NotRun("one-shot MOD is not a restorable power-on profile")
            mask = 0x07fc if row["reg"] == "CONFIG" else 0xffff
            if (live[row["reg"]] ^ int(row["raw"])) & mask:
                raise NotRun("witness and live preimage differ at " + row["reg"])
        high = baseline["hardware"]["high_counts"]
        marker = high + 1 if high < 32767 else high - 1
        if baseline["hardware"]["alert_mode"] and marker < baseline["hardware"]["low_counts"]:
            raise NotRun("no different ordered THIGH marker")
        # Capture both the stored image and the original live word in the durable hold.
        self.result["baseline"].update(power_on_image=asdict(image), marker_counts=marker)
        self.result["reset_marker"] = {"stored_raw": int(capture.rows[3]["raw"]),
                                       "original_counts": high, "marker_counts": marker}

    async def _execute(self, primary, precheck):
        target = self.session.expected
        if target.model in TMP116_MODELS or target.protocol != 2:
            raise NotRun("reset-marker requires v2 and an addressed-reset target")
        if not self.bus[1] & (1 << (target.address - 72)):
            raise NotRun("target outside the authorized bus mask")
        await self.capture(precheck)
        # A failed or interrupted marker trial leaves the preimage open. In
        # particular, do not replay a marker after an uncertain reset attempt.
        await primary(self)
        self.result["primary"] = "PASS"
        await self.restore()

    async def checked_snapshot(self, *, ended=False):
        current = await self.snapshot()
        if shadows(current) != shadows(self.baseline):
            raise ContinuityLost("EEPROM shadow words changed during reset-marker")
        for row in current["dump"]:
            expect(row, startup_proven=int(not ended), trust=current["trust"])
        return current

    async def apply(self, command, *args, high):
        step = {"command": " ".join((command, *args)), "status": "FAIL"}
        self.result["restore_steps" if self.restoring else "steps"].append(step)
        end = await self.mutate(command, *args, needs_write=True)
        # Guarded shutdown, both limits, final mode. Calibration stays unmanaged.
        expect(end, write_attempts=4, route_may_clear=0xe000)
        readback = await self.checked_snapshot()
        self.compare(readback, 1, {"high_counts": high})
        step.update(status="OK", write_attempts=4, high_counts=high)
        return readback

    async def measure(self):
        evidence = self.result["reset_marker"]
        await self.guard()
        # Install the captured profile without a writing initializer.
        self.mutation_attempted = True  # Adoption can change software ownership even with zero sensor writes.
        adopted = await self.session.run_adopt(*_profile_args(self.baseline["desired"]), verify_scope=self.scope)
        successful(adopted)
        self.compare(await self.checked_snapshot(), 1, {})
        marker = evidence["marker_counts"]
        low = self.baseline["hardware"]["low_counts"]
        self.result["trial_readback"] = await self.apply("limits", str(low), str(marker), high=marker)
        before = await self.guard()
        reads = self.session._last_counts["reads"]
        reply = await self.request("reset")
        end = reply.terminal
        after = await self.direct_counters(after_write=True)
        writes = int(after["data_writes"]) - before
        evidence.update(status=end["status"], write_attempts=writes, reset_reply=end, counters_after=after)
        if writes != 1 or after["id"] != self.identity or end["id"] != self.identity:
            raise ContinuityLost("unattributed reset write or changed identity")
        expect(end, write_possible=1, write_attempts=1, route_may_clear=0xe000)
        if end["status"] not in ("CONFIG_MISMATCH", "OK"):
            successful(reply)
        # Guard, then ID and guard after the reset wait, then the four profile words.
        if int(after["reads"]) - reads < 7:
            raise ContinuityLost("reset omitted required guard or profile reads")
        observed = evidence["readback"] = await self.checked_snapshot()
        if observed["hardware"] != self.baseline["hardware"]:
            raise TrialFailure("reset did not return the witnessed profile and original THIGH")
        expect(end, status="CONFIG_MISMATCH", detail=2, profile_trust="DIRTY")
        if (observed["initialized"] or observed["trust"] != "DIRTY"
                or observed["desired"] != self.result["trial_readback"]["desired"]):
            raise TrialFailure("reset did not retain the marker as uninitialized, dirty desired settings")
        expect(await self.observe("settings"), affected=4, verified_fields=15, dirty_reason=1)

    async def restore(self):
        self.restoring = True
        await self.guard()
        evidence = self.result["reset_marker"]
        if state(await self.checked_snapshot()) != state(evidence["readback"]):
            raise ContinuityLost("profile changed before restoration")
        # Verified reset retained the marker as the desired target. Recovery
        # explicitly replays it once before the guarded setter can restore THIGH.
        await self.apply("recover", high=evidence["marker_counts"])
        high = evidence["original_counts"]
        await self.apply("limits", str(self.baseline["hardware"]["low_counts"]), str(high), high=high)
        reads = self.session._last_counts["reads"]
        await self.mutate("end")
        if self.session._last_counts["reads"] != reads + 1:  # Only the preceding identity guard.
            raise ContinuityLost("unexpected read across end")
        self.result["restore_steps"].append({"command": "end", "status": "OK", "write_attempts": 0})
        final = self.result["restoration_readback"] = await self.checked_snapshot(ended=True)
        self.compare(final, 0, {})
        await self.guard()
        self.result["restoration"] = "PASS"


# Data writes per job on these profiles: none for reads and cancellation before a transfer,
# the guarded shutdown and trigger for a one-shot. Lifecycle jobs write the whole owned profile.
JOB_WRITES = {"read": 0, "tryfresh": 0, "oneshot": SHOT_WRITES}


def _check_job_continuity(op, context):
    # A logical timeout can mask either a refused write or a physical fault.
    if "write_refused_detail" in op:
        raise ContinuityLost(f"{context} lost its write grant before target START")
    if op.get("op_status") in TRANSPORT_ERRORS or op.get("last_physical_status") in TRANSPORT_ERRORS:
        raise ContinuityLost(f"{context} ended with a transport fault")


def _check_transfer_count(context, callbacks, reads, writes):
    # On the exclusive direct route, after excluding refusals and faults,
    # every callback accounts for exactly one combined read or data write.
    if callbacks != reads + writes:
        raise ContinuityLost(f"{context}: {callbacks} callbacks but {reads} reads and {writes} writes")


async def _job(trial, kind, timeout_ms, *profile, cancel=False, writes=None):
    """Run one cooperative job under owner polling and attribute its writes; return a summary.

    ``writes`` is the exact expected data-write count; lifecycle jobs pass the count their
    synchronous command reported on this profile. A mismatch is lost attribution and blocks
    any restoration write.
    """
    from hil_tmp11x_runner import JOB_KINDS, _check_operation_evidence
    before = await trial.guard()
    counters = dict(trial.session._last_counts)
    trial.mutation_attempted = True
    initial = successful(await trial.request("job", "auto"))["auto"]
    successful(await trial.request("job", "auto", "0" if cancel else "1"))
    admission = successful(await trial.request("job", "start", kind, str(timeout_ms), *profile))
    token = admission["token"]
    try:
        if (admission.get("kind"), admission.get("read_kind")) != JOB_KINDS[kind]:
            raise TrialFailure(f"job {kind} admitted as {admission.get('kind')}/{admission.get('read_kind')}")
        if cancel:
            control = (await trial.request("job", "cancel")).terminal
            if (control["status"], control.get("token")) != ("CANCELLED", token):
                raise TrialFailure("cancel did not identify the admitted job")
        else:
            # A job ends by its own deadline; allow that plus host latency before giving up.
            for _ in range(timeout_ms // 20 + 250):
                state = successful(await trial.request("jobs"))
                if state.get("token") != token:
                    raise TrialFailure("a different job owns the instance")
                if state["state"] != "ACTIVE":
                    break
                await trial.sleep(0.02)
            else:
                raise TrialFailure(f"job {kind} stayed active past its deadline")
    finally:
        # Consume the result so the slot is free whatever happened, then restore owner polling.
        taken = await trial.request("job", "result", token)
        successful(await trial.request("job", "auto", initial))
    successful(taken)
    if len(taken.rows) != 1:
        raise TrialFailure("job result lacks its operation record")
    op = taken.rows[0]
    if (op.get("token"), op.get("kind"), op.get("read_kind")) != (token, *JOB_KINDS[kind]):
        raise TrialFailure("operation record does not match the admitted job")
    _check_operation_evidence(op, JOB_KINDS[kind][1])
    _check_job_continuity(op, f"job {kind}")
    await trial.direct_counters(after_write=True)
    now = trial.session._last_counts
    delta = now["data_writes"] - before
    reads = now["reads"] - counters["reads"]
    callbacks = int(op["callbacks"])
    _check_transfer_count(f"job {kind}", callbacks, reads, delta)
    expected = 0 if cancel else (writes if writes is not None else JOB_WRITES.get(kind))
    if expected is None or delta != expected or (delta > 0) != (op["write_possible"] == "1"):
        raise ContinuityLost(f"job {kind}: {delta} counted writes, expected {expected}")
    return {"status": op["op_status"], "callbacks": callbacks, "writes": delta, "reads": reads,
            "valid": op["valid"], "fresh": op.get("fresh"), "counts": op.get("counts")}


async def jobs_campaign(trial):
    """Synchronous fresh reads, every cooperative job kind, cancellation and a stopped watch."""
    evidence = trial.result["jobs"] = {}
    hardware = trial.baseline["hardware"]
    cycle = _cycle(hardware)
    timeout = int(3 * cycle) + 500
    attempts = 0
    while True:
        attempts += 1
        reply = await trial.request("read", "--fresh")
        end = reply.terminal
        if end["status"] == "OK":
            if (end.get("source"), end.get("fresh")) != ("CONTINUOUS_FRESH", "1"):
                raise TrialFailure("read --fresh returned a sample without fresh evidence")
            break
        if end["status"] != "MEASUREMENT_NOT_READY":
            successful(reply)
        if attempts > 3 * cycle / 50 + 5:
            raise TrialFailure("read --fresh found no new conversion within three cycles")
        await trial.sleep(0.05)
    evidence["read_fresh"] = {"attempts": attempts, "counts": int(end["counts"])}
    for kind in ("read", "tryfresh"):
        evidence[kind] = await _job(trial, kind, timeout)
        if evidence[kind]["status"] != "OK" or evidence[kind]["valid"] != "1":
            raise TrialFailure(f"job {kind} returned {evidence[kind]['status']}")
    evidence["cancel"] = await _job(trial, "tryfresh", timeout, cancel=True)
    cancel = evidence["cancel"]
    if cancel["status"] != "CANCELLED" or cancel["writes"] or cancel["callbacks"] or cancel["reads"]:
        # Counted from after the guard: a job cancelled before its first poll touches nothing.
        raise TrialFailure("cancellation before the first poll reached the bus or reported a result")
    # The synchronous recover on this profile gives the exact write count of a full profile replay.
    replay = int((await trial.mutate("recover"))["write_attempts"])
    trial.compare(await trial.snapshot(), 1, trial.changes)
    desired = trial.baseline["desired"]
    for kind, profile in (("recover", ()), ("configure", _profile_args(desired)), ("init", ())):
        evidence[kind] = await _job(trial, kind, timeout, *profile, writes=replay)
        if evidence[kind]["status"] != "OK":
            raise TrialFailure(f"job {kind} returned {evidence[kind]['status']}")
        trial.compare(await trial.snapshot(), 1, trial.changes)
    if not hardware["mode"]:
        await trial.change("mode", "shutdown", mode=1)
    evidence["oneshot"] = await _job(trial, "oneshot", _shot_timeout(hardware) + 1000)
    if (evidence["oneshot"]["status"], evidence["oneshot"]["fresh"]) != ("OK", "1"):
        raise TrialFailure("one-shot job lacks a fresh sample")
    trial.shot = True
    await trial.guard()
    watch = await trial.session.run_watch(5, 200, stop_after_samples=2)
    stop = watch.stop.terminal if watch.stop is not None else {}
    if (stop.get("status"), stop.get("active")) != ("OK", "1") or len(watch.samples) < 2 \
            or any(s["status"] != "OK" for s in watch.samples) or watch.done:
        raise TrialFailure("the watch was not stopped while active after two good samples")
    evidence["stopped_watch"] = {"samples": len(watch.samples), "write_possible": stop["write_possible"]}
    await trial.direct_counters()


async def run_absent_campaign(session):
    """Address an empty bus address with read-only commands: each must fail visibly with no write.

    An adapter may dispatch the first transfer and then refuse later ones locally with
    I2C_BUS until the application recovers the bus. Each command is bracketed by counters.
    """
    result = {"ok": False, "commands": {}, "reads": {}}

    async def request(*command):
        return (await session._bounded(session._request, *command)).terminal

    start = await request("xfer")
    counts = session._direct_observation_counts(start)
    health = await request("health")
    failures = int(health.get("failures", "0"))
    previous = counts
    for command in ("identity", "config", "read"):
        end = await request(command)
        now = session._direct_observation_counts(await request("xfer"))
        reads = now["reads"] - previous["reads"]
        result["commands"][command], result["reads"][command] = end["status"], reads
        if end["status"] not in TRANSPORT_ERRORS or reads > 1 or now["data_writes"]:
            result["failure"] = f"{command} returned {end['status']} with {reads} reads from an empty address"
            return result
        if command != "identity" and reads == 0 and end["status"] != "I2C_BUS":
            result["failure"] = f"{command} failed locally with {end['status']} instead of a retired bus"
            return result
        previous = now
    if result["reads"]["identity"] != 1:
        result["failure"] = "the first transfer never reached the bus"
        return result
    # Bound-only register diagnostics are health-neutral; record health for the evidence.
    result["health"] = await request("health")
    result["health_failures_before"] = failures
    result["ok"] = True
    return result


PRIMARIES = {"mode": mode_campaign, "avg": avg_campaign, "limits": limits_campaign,
             "offset": offset_campaign, "recover": recover_campaign, "jobs": jobs_campaign}


async def run_campaign(session, name, persist_baseline, verify_scope, *, qualified_id, qualified_bus,
                       fixture=None, trace_cells=None):
    """Run one named campaign; NOT RUN conditions are checked before the baseline and any write.

    ``fixture`` declares capabilities from the grant and wiring: ``alert_wired`` and ``power_cycle``, and
    ``reset_image``, the hardware profile observed before any write in this session.
    Only reset-marker also requires a fresh witnessed ``power_on_image`` preceding that observation.
    """
    fixture = fixture or {}
    if name == "reset-marker":
        if trace_cells is not None:
            raise ValueError("reset-marker runs alone")
        trial = MarkerTrial(session, persist_baseline, verify_scope, qualified_id=qualified_id,
                            qualified_bus=qualified_bus, name=name, fields=FIELDS[name])
        # Preserve the first failure without a second destructive diagnostic scan.
        return await trial.run(MarkerTrial.measure, lambda baseline: trial.qualify(baseline, fixture),
                               inspect_remaining=False)
    trial = Trial(session, persist_baseline, verify_scope, qualified_id=qualified_id,
                  qualified_bus=qualified_bus, name=name, fields=FIELDS[name])
    trial.last_read_at = None
    if trace_cells is not None:
        if name != "avg" or [(c["samples"], c["cycle"]) for c in trace_cells] != [(n, 0) for n in SAMPLES]:
            raise ValueError("the guarded trace avg campaign requires the four CONV 000 cells in AVG order")
        caps = await trial.observe("caps")
        if (caps.get("trace") != "1" or not all(c["bus_hz"] == trial.bus[0]
                and 0 < integer(caps, "clock_us", 0, U32_MAX) <= min(c["interval_us"], c["limits"]["max_clock_us"])
                for c in trace_cells)):
            trial.result["primary_error"] = "trace capability, clock or rate differs from the averaging plan"
            return trial.result
    precheck = {"limits": _limits_precheck, "jobs": _require_continuous, "offset": _offset_precheck(session.expected.model),
                "reset": _reset_precheck(session.expected.model, fixture.get("reset_image"))}.get(name)

    async def primary(t):
        if name == "reset":
            await reset_campaign(t, reset_image=fixture["reset_image"])
        elif name == "limits":
            await limits_campaign(t, alert_wired=fixture.get("alert_wired", False))
        elif name == "recover":
            await recover_campaign(t, power_cycle=fixture.get("power_cycle", False))
        elif trace_cells is not None:
            await avg_campaign(t, trace_cells=trace_cells)
        else:
            await PRIMARIES[name](t)

    return await trial.run(primary, precheck)


# Finite soaks ---------------------------------------------------------------

def _window(samples):
    temps = [int(s["counts"]) / 128 for s in samples if s["status"] == "OK" and s.get("counts") not in (None, "null")]
    steps = [abs(b - a) for a, b in zip(temps, temps[1:])]
    return {"samples": len(samples), "ok": sum(s["status"] == "OK" for s in samples),
            "temp_c_min": min(temps, default=None), "temp_c_max": max(temps, default=None),
            "temp_c_mean": round(statistics.fmean(temps), 4) if temps else None,
            "max_step_c": max(steps, default=0.0)}


async def watch_window(session, count, interval_ms, shot_timeout=None, *, identity=None):
    """One firmware-paced watch with a deadline per request and per sample."""
    from hil_tmp11x_runner import WatchReply
    options = () if shot_timeout is None else ("--oneshot", str(shot_timeout))
    admission = (await session._bounded(session._request, "watch", str(count), str(interval_ms), *options)).terminal
    if identity is not None and admission["id"] != identity:
        raise ContinuityLost("watch admission target changed")
    reply = WatchReply(admission, [], oneshot=shot_timeout is not None)
    if admission["status"] != "OK" or admission.get("remaining") != str(count):
        raise TrialFailure(f"watch admission returned {admission['status']}")
    reply.counters = (await session._bounded(lambda: session._request("xfer", watch=reply))).terminal
    if reply.counters["status"] != "OK" or session._counter_error is not None:
        raise ProtocolError("watch counter query failed")
    while not reply.done:
        reply.accept_sample(await session._bounded(session._receive))
    return reply


async def run_watch_soak(session, count, interval_ms, result, *, window_samples=600, criteria=None, sink=None,
                         trial=None):
    """Finite TEMP watch, or managed one-shots when ``trial`` owns the shots, in counter windows.

    Each window starts at least one interval after the previous sample, so the firmware
    interval holds across windows; device timestamps verify it. A one-shot window is
    guarded like any mutation, may schedule at most 60 shots and must add exactly two
    writes per shot.
    """
    from hil_tmp11x_soak import CRITERIA
    criteria = criteria or CRITERIA
    shots = trial is not None
    timeout = _shot_timeout(trial.baseline["hardware"]) if shots else None
    if shots:
        window_samples = min(window_samples, ONESHOT_WINDOW_MAX)
    result.update(ok=False, samples=0, windows=[], checkpoints=[], interval_ms=interval_ms, oneshot=shots,
                  window_samples=window_samples, criteria=criteria)
    counts = None
    if not shots:
        previous = dict(session._last_counts) if session._last_counts is not None else None
        start = (await session._bounded(session._request, "xfer")).terminal
        if start["status"] != "OK" or session._counter_error is not None or session._last_counts["mux_writes"]:
            raise ProtocolError("soak start counter snapshot failed")
        if previous is not None and session._last_counts["data_writes"] != previous["data_writes"]:
            raise ProtocolError("unattributed write before the TEMP watch")
        counts = dict(session._last_counts)
    last_temp = last_at = None
    gaps = []
    while result["samples"] < count:
        n = min(window_samples, count - result["samples"])
        if result["samples"]:
            # The firmware spaces samples only within one watch; keep the interval across windows.
            await session._poll_sleep(interval_ms / 1000)
        if shots:
            await trial.guard()
            counts = dict(session._last_counts)
        reply = await watch_window(session, n, interval_ms, timeout, identity=trial.identity if shots else None)
        end = (await session._bounded(session._request, "xfer")).terminal
        now = session._last_counts
        if end["status"] != "OK" or session._counter_error is not None or now["mux_writes"] != counts["mux_writes"]:
            raise ContinuityLost("window counter snapshot failed or changed route")
        reads = now["reads"] - counts["reads"]
        writes = now["data_writes"] - counts["data_writes"]
        window = _window(reply.samples)
        window.update(reads=reads, data_writes=writes)
        result["windows"].append(window)
        result["checkpoints"].append({k: end[k] for k in ("pointer_writes", "data_writes", "reads", "mux_writes")})
        if sink is not None:
            for sample in reply.samples:
                sink({k: sample.get(k) for k in ("index", "status", "raw", "counts", "at", "fresh", "token")})
        # The watch ends at the first failure. Unissued shots cannot
        # account for writes, even when the window was much larger.
        last = reply.samples[-1]
        minimum = maximum = SHOT_WRITES * window["ok"] if shots else 0
        if shots and last["status"] != "OK":
            _check_job_continuity(last, "one-shot watch")
            if last.get("write_possible") == "1":
                minimum += 1
                maximum += SHOT_WRITES
        if not minimum <= writes <= maximum:
            raise ContinuityLost(f"window wrote {writes} words, expected {minimum} to {maximum}")
        if shots:
            # Token exhaustion can end the watch before admitting a final job.
            callbacks = sum(int(s["callbacks"]) for s in reply.samples if "token" in s)
            _check_transfer_count("one-shot watch", callbacks, reads, writes)
            trial.expected_writes = now["data_writes"]
        for sample in reply.samples:
            if sample["status"] in TRANSPORT_ERRORS or sample["status"] == "IDENTITY_MISMATCH":
                raise ContinuityLost(f"sample {result['samples']} returned {sample['status']}")
            if sample["status"] != "OK":
                result["failure"] = f"sample {result['samples']} returned {sample['status']}"
                return result
            at = _at(sample)
            if last_at is not None:
                gap = _ticks(last_at, at)
                gaps.append(gap)
                if gap < interval_ms - 1:
                    result["failure"] = f"sample {result['samples']} followed the previous one by {gap} ms"
                    return result
            last_at = at
            temp = int(sample["counts"]) / 128
            if not criteria["min_c"] <= temp <= criteria["max_c"]:
                result["failure"] = f"sample {result['samples']}: {temp} C outside the plausibility range"
                return result
            if last_temp is not None and abs(temp - last_temp) > criteria["max_step_c"]:
                result["failure"] = f"sample {result['samples']}: step {abs(temp - last_temp):.4f} C"
                return result
            last_temp = temp
            result["samples"] += 1
        if not shots and reads != n:
            result["failure"] = f"window read {reads} words for {n} TEMP samples"
            return result
        counts = dict(now)
    result["interval_gap_ms"] = [min(gaps, default=None), max(gaps, default=None)]
    result["ok"] = True
    return result


async def run_oneshot_soak(session, count, interval_ms, persist_baseline, verify_scope, *, qualified_id,
                           qualified_bus, window_samples=ONESHOT_WINDOW_MAX, criteria=None, sink=None):
    """Managed one-shots at a fixed interval in desired shutdown, then restore the baseline mode."""
    trial = Trial(session, persist_baseline, verify_scope, qualified_id=qualified_id,
                  qualified_bus=qualified_bus, name="soak-oneshot", fields=FIELDS["soak-oneshot"])

    async def primary(t):
        if not t.baseline["hardware"]["mode"]:
            await t.change("mode", "shutdown", mode=1)
        t.mutation_attempted = True
        soak = t.result["soak"] = {}
        await run_watch_soak(session, count, interval_ms, soak, window_samples=window_samples,
                             criteria=criteria, sink=sink, trial=t)
        if soak["samples"]:
            t.shot = True  # Completed owned shots; MOD readback after them is accepted as shutdown.
        if not soak["ok"]:
            raise TrialFailure(soak["failure"])

    return await trial.run(primary)


# MCU reboot recovery ---------------------------------------------------------

async def run_reboot_recovery(session, reconnect, persist_baseline, verify_scope, *, qualified_id, qualified_bus,
                              require_new_boot=True):
    """Change the cycle, reboot the MCU with the sensor powered, then reconnect and recover.

    ``reconnect`` reboots the MCU and returns a connected session of the new boot. The
    baseline must be bound-only, so the new boot's default desired profile restores it. The
    new boot must report the original bus, no write since boot, the same ID and EEPROM
    words, unknown trust and the volatile change still in hardware (the primary result);
    ``begin`` then restores the owned profile (the restoration result).
    """
    trial = Trial(session, persist_baseline, verify_scope, qualified_id=qualified_id,
                  qualified_bus=qualified_bus, name="reboot", fields={"cycle"})
    result = trial.result
    evidence = result["reboot"] = {}

    def bound_only(baseline):
        if baseline["initialized"]:
            raise NotRun("the baseline must be bound-only so the new boot's defaults can restore it")

    try:
        baseline = await trial.capture(bound_only)
        code = 5 if baseline["hardware"]["cycle"] != 5 else 3
        await trial.mutate("begin")
        trial.initialized = 1
        trial.compare(await trial.snapshot(), 1, {})
        await trial.change("cycle", str(code), cycle=code)
        evidence["changed_cycle"] = code
    except NotRun as error:
        result.update(primary="NOT RUN", primary_error=str(error))
        return result
    except (ContinuityLost, ProtocolError, TrialFailure, ValueError, OSError, asyncio.TimeoutError) as error:
        if not trial.mutation_attempted:
            result.update(primary="BLOCKED", primary_error=str(error) or type(error).__name__)
            return result
        return await _restore_in_boot(trial, error)
    shadows = {row["reg"]: row["raw"] for row in baseline["dump"] if row["reg"].startswith("EEPROM")}
    trial.restoring = True
    retention = None
    try:
        fresh = await reconnect()
        if require_new_boot and fresh.session == session.session:
            # The reset did not happen: the changed cycle is restored within the same boot.
            evidence["new_boot"] = False
            result.update(primary="FAIL", primary_error="the MCU did not start a new boot")
            trial.session = fresh
            await trial.restore()
            return result
        start = (await fresh._bounded(fresh._request, "xfer")).terminal
        if require_new_boot and fresh._direct_observation_counts(start)["data_writes"]:
            raise ContinuityLost("the new boot wrote before the runner asked it to")
        bus = (await fresh._bounded(fresh._request, "bus")).terminal
        if (bus.get("bus_hz"), bus.get("authorized_mask")) != (qualified_bus["bus_hz"], qualified_bus["authorized_mask"]):
            raise ContinuityLost("the new boot declares a different bus")
        identity = successful(await fresh._bounded(fresh._request, "identity"))
        if identity["raw"] != trial.identity:
            raise ContinuityLost("a different device answered after the reboot")
        after = Trial(fresh, lambda _: None, verify_scope, qualified_id=identity, qualified_bus=bus,
                      name="reboot-recover", fields={"cycle"})
        after.baseline, after.initialized, after.restoring = baseline, 1, True
        seen = await after.snapshot()
        evidence.update(new_boot=fresh.session != session.session, hardware_after_reboot=seen["hardware"],
                        initialized_after_reboot=seen["initialized"], trust_after_reboot=seen["trust"])
        if {row["reg"]: row["raw"] for row in seen["dump"] if row["reg"].startswith("EEPROM")} != shadows:
            raise ContinuityLost("EEPROM words changed: not the same unit")
        if seen["initialized"] or seen["trust"] != "UNKNOWN" or seen["desired"] != baseline["desired"]:
            raise TrialFailure("the new boot did not start bound-only with the default desired profile")
        retention = seen["hardware"] == dict(baseline["hardware"], cycle=code)
        result["primary"] = "PASS" if retention else "FAIL"
        if not retention:
            result["primary_error"] = "the sensor did not keep its volatile setting across the MCU reboot"
        response = await after.mutate("begin", needs_write=seen["hardware"] != baseline["hardware"])
        evidence["begin_write_attempts"] = int(response["write_attempts"])
        after.compare(await after.snapshot(), 1, {})
        await after.mutate("end")
        result["restoration_readback"] = readback = await after.snapshot()
        after.compare(readback, 0, {})
        result["restoration"] = "PASS"
    except (ContinuityLost, ProtocolError, asyncio.TimeoutError, OSError) as error:
        result.update(restoration="BLOCKED", restoration_error=str(error) or type(error).__name__,
                      continuity_lost=True)
        if retention is None:
            result["primary"] = "FAIL"
    except (TrialFailure, ValueError) as error:
        result.update(restoration="FAIL", restoration_error=str(error))
        if retention is None:
            result["primary"] = "FAIL"
    return result


async def _restore_in_boot(trial, error):
    """A failure before the reboot is restored in the same boot like any campaign."""
    result = trial.result
    result.update(primary="FAIL", primary_error=str(error) or type(error).__name__)
    if isinstance(error, (ContinuityLost, ProtocolError, OSError)):
        result.update(restoration="BLOCKED", continuity_lost=True)
        return result
    try:
        await trial.restore()
    except (ContinuityLost, ProtocolError, asyncio.TimeoutError, OSError, TrialFailure, ValueError) as failure:
        result.update(restoration="FAIL", restoration_error=str(failure))
    return result
