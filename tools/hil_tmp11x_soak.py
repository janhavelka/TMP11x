"""Finite read-only soak: read TEMP after each DATA_READY in the observed continuous profile."""

from hil_tmp11x_observations import check_config, expect
from hil_tmp11x_polling import elapsed_ms, nominal_cycle_ms
from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer

# Stage 41 soak acceptance. DATA_READY is one bit and every CONFIG or TEMP read clears it;
# TI does not specify a read that coincides with the end of a conversion. A READY interval
# near a whole number of cycles therefore counts unobserved indications; any other interval
# fails. Contiguous polls place an unobserved indication on the sensor side; READY on the
# first poll after the planned wait, or a poll gap of most of a cycle, on the host side.
CRITERIA = {"min_c": 0.0, "max_c": 60.0, "max_step_c": 1.0, "window_fraction": 0.35,
            "max_missed_run": 2, "max_missed_fraction": 0.01}
MAX_EVENTS = 1000
MAX_SAMPLES = 1_000_000


def _window(index):
    return {"index": index, "samples": 0, "polls": 0, "reads": 0, "temp_c_min": None, "temp_c_max": None,
            "temp_c_sum": 0.0, "interval_ms_min": None, "interval_ms_max": None, "max_step_c": 0.0,
            "max_poll_gap_ms": None, "ready_on_first_poll": 0, "missed_sensor": 0, "missed_host": 0}


def _close(window):
    total = window.pop("temp_c_sum")
    window["temp_c_mean"] = round(total / window["samples"], 4) if window["samples"] else None
    return window


def _fold(window, key, value, pick):
    window[key] = value if window[key] is None else pick(window[key], value)


async def run_ready_soak(session, observation, samples, result, *, check_read, sleep,
                         snapshot_ms=600_000, sink=None, criteria=CRITERIA, poll_ms=None):
    """Poll CONFIG near each expected DATA_READY and read TEMP on every indication.

    Every request has its own session deadline. ``result`` is filled in place, so a host link
    or protocol error that propagates to the caller still leaves the completed windows. A
    sensor status or an acceptance failure ends the soak with ``result["failure"]``. ``sink``
    receives one dict per sample.
    """
    if type(samples) is not int or not 1 <= samples <= MAX_SAMPLES:
        raise ValueError(f"soak sample count must be 1 through {MAX_SAMPLES}")
    if type(snapshot_ms) is not int or snapshot_ms <= 0:
        raise ValueError("soak snapshot interval must be a positive integer")
    if poll_ms is not None and not 0 <= poll_ms <= 1000:
        raise ValueError("soak poll interval must be 0 through 1000 ms")
    ident = observation.identity["raw"]
    result.update({"ok": False, "requested_samples": samples, "samples": 0, "polls": 0, "windows": [],
                   "criteria": dict(criteria), "snapshot_ms": snapshot_ms, "checkpoints": [],
                   "missed_sensor": 0, "missed_host": 0, "missed_events": []})
    reads = 0
    previous_reads = None

    async def request(name, status="OK"):
        end = (await session._bounded(session._request, name)).terminal
        expect(end, id=ident)
        if end["status"] != status:
            result["failure"] = f"sensor transfer: {name} returned {end['status']}"
            result["failed_reply"] = end
            return None
        return end

    async def checkpoint():
        nonlocal reads, previous_reads
        end = await request("xfer")
        if end is None:
            return False
        counts = session._direct_observation_counts(end)
        if previous_reads is not None and counts["reads"] - previous_reads != reads:
            raise ProtocolError("soak read attempts differ from requested register words")
        previous_reads, reads = counts["reads"], 0
        result["checkpoints"].append({key: end[key] for key in (
            "reads", "pointer_writes", "data_writes", "mux_writes", "saturated") if key in end})
        return True

    async def config():
        nonlocal reads
        end = await request("config")
        reads += 1
        if end is not None:
            check_config(end, protocol=session.expected.protocol)
            integer(end, "at", 0, U32_MAX)
        return end

    if not await checkpoint():
        return result
    first = await config()
    if first is None:
        return result
    stable = int(first["raw"]) & 0x0ffc
    if stable & 0x0400:
        result["failure"] = "NOT RUN: continuous conversions unavailable in observed shutdown/one-shot mode"
        return result
    cycle = result["nominal_cycle_ms"] = nominal_cycle_ms(stable)
    # The requested spacing is a host sleep between polls; the request round trip adds to it.
    poll_ms = max(5.0, cycle / 64) if poll_ms is None else float(poll_ms)
    guard_ms = 4 * poll_ms + 0.02 * cycle
    result["poll_ms"] = poll_ms
    estimate = cycle
    window = result["open_window"] = _window(0)
    window_start = first
    # Reading CONFIG acknowledged any READY pending at the start; its age is unknown,
    # so the first counted sample is the next indication resolved by polling.
    reference = last_poll = first
    last_ready = None
    last_counts = None
    polls_since = 0
    wait_gap = poll_gap = 0
    max_step = criteria["max_step_c"] * 128
    tolerance = criteria["window_fraction"] * cycle + 1
    give_up = (criteria["max_missed_run"] + 1.5) * cycle

    while result["samples"] < samples:
        ready = None
        while ready is None:
            await sleep(poll_ms / 1000)
            poll = await config()
            if poll is None:
                return result
            gap = elapsed_ms(last_poll, poll)
            if polls_since:
                poll_gap = max(poll_gap, gap)
                _fold(window, "max_poll_gap_ms", gap, max)
            else:
                wait_gap = gap
            last_poll = poll
            polls_since += 1
            window["polls"] += 1
            result["polls"] += 1
            if int(poll["raw"]) & 0x0ffc != stable:
                raise ProtocolError("CONFIG settings changed during soak")
            if elapsed_ms(reference, poll) > give_up:
                result["failure"] = f"READY not observed within {give_up / cycle:g} nominal cycles"
                return result
            if poll["ready"] == "1":
                ready = poll
        temp = await request("read")
        reads += 1
        if temp is None:
            return result
        expect(temp, source="REGISTER")
        check_read(temp)
        read_delay = elapsed_ms(ready, temp)
        if read_delay >= cycle:
            result["failure"] = "TEMP followed READY by a nominal cycle or longer"
            return result
        counts = int(temp["counts"])
        celsius = counts / 128
        interval = elapsed_ms(last_ready, ready) if last_ready is not None else None
        row = {"i": result["samples"], "ready_at": int(ready["at"]), "temp_at": int(temp["at"]),
               "raw": int(temp["raw"]), "counts": counts, "interval_ms": interval, "polls": polls_since}
        if sink is not None:
            sink(row)
        result["samples"] += 1
        window["samples"] += 1
        # READY already set on the first poll after the planned wait: the interval is an upper bound.
        window["ready_on_first_poll"] += polls_since == 1 and last_ready is not None
        _fold(window, "temp_c_min", celsius, min)
        _fold(window, "temp_c_max", celsius, max)
        window["temp_c_sum"] += celsius
        if interval is not None:
            _fold(window, "interval_ms_min", interval, min)
            _fold(window, "interval_ms_max", interval, max)
            whole = round(interval / cycle)
            if not 1 <= whole <= 1 + criteria["max_missed_run"] or abs(interval - whole * cycle) > tolerance:
                result["failure"] = f"READY interval {interval} ms outside the nominal {cycle} ms window"
                return result
            if whole == 1:
                estimate = min(max(interval, 0.8 * cycle), 1.2 * cycle)
            else:
                # READY on the first poll after the planned wait cannot exclude a late host wake-up.
                side = "host" if polls_since == 1 or poll_gap >= 0.65 * cycle else "sensor"
                result["missed_" + side] += whole - 1
                window["missed_" + side] += whole - 1
                if len(result["missed_events"]) < MAX_EVENTS:
                    result["missed_events"].append({
                        "i": row["i"], "interval_ms": interval, "missed": whole - 1, "side": side,
                        "ready_at": row["ready_at"], "polls": polls_since, "wait_gap_ms": wait_gap,
                        "max_poll_gap_ms": poll_gap})
        if last_counts is not None:
            step = abs(counts - last_counts)
            window["max_step_c"] = max(window["max_step_c"], step / 128)
            if step > max_step:
                result["failure"] = f"temperature step {step / 128:.4f} C exceeds {criteria['max_step_c']} C"
                return result
        if not criteria["min_c"] <= celsius <= criteria["max_c"]:
            result["failure"] = f"temperature {celsius:.4f} C outside {criteria['min_c']}..{criteria['max_c']} C"
            return result
        reference = last_ready = ready
        last_counts, last_poll, polls_since = counts, temp, 0
        wait_gap = poll_gap = 0
        if elapsed_ms(window_start, temp) >= snapshot_ms or result["samples"] == samples:
            window["reads"] = reads
            window["end_at"] = int(temp["at"])
            if not await checkpoint():
                return result
            result["windows"].append(_close(window))
            window = result["open_window"] = _window(len(result["windows"]))
            window_start = temp
        # Sleep until shortly before the next expected READY, measured on the device clock.
        wait = estimate - guard_ms - read_delay
        if result["samples"] < samples and wait > 0:
            await sleep(wait / 1000)
    del result["open_window"]
    missed = result["missed_sensor"] + result["missed_host"]
    if missed > criteria["max_missed_fraction"] * (samples + missed):
        result["failure"] = f"{missed} unobserved READY indications exceed {criteria['max_missed_fraction']:.0%}"
        return result
    result["ok"] = True
    return result
