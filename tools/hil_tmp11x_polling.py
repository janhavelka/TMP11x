"""Bound-only CONFIG/TEMP experiments on the selected direct route."""

import math

from hil_tmp11x_observations import check_config, check_identity, expect
from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer


def nominal_cycle_ms(raw):
    # SBOS740A Table 7, SNOSD82D Table 7-7 and SNIS236 Table 8-6.
    period = (15.5, 125, 250, 500, 1000, 4000, 8000, 16000)[(raw >> 7) & 7]
    averaging = (15.5, 125, 500, 1000)[(raw >> 5) & 3]
    return max(period, averaging)


def elapsed_ms(first, second):
    a = integer(first, "at", 0, U32_MAX)
    b = integer(second, "at", 0, U32_MAX)
    delta = (b - a) & U32_MAX
    if delta >= 1 << 31:
        raise ProtocolError("firmware observation clock moved backwards")
    return delta


def wait_margin_ms(cycle):
    """Device ticks each clear experiment must wait: 25% beyond the nominal cycle for oscillator spread."""
    return math.ceil(1.25 * cycle)


def clear_experiments(initial, first, second, temp, after_temp, cycle):
    """Separate verdicts for the CONFIG and TEMP read-to-clear experiments."""
    margin = wait_margin_ms(cycle)
    config = (elapsed_ms(initial, first) >= margin and elapsed_ms(first, second) < cycle
              and (first["ready"], second["ready"]) == ("1", "0"))
    temp_clear = (elapsed_ms(second, temp) >= margin and elapsed_ms(temp, after_temp) < cycle
                  and after_temp["ready"] == "0")
    return {"config_clear": "PASS" if config else "INCONCLUSIVE",
            "temp_clear": "PASS" if temp_clear else "INCONCLUSIVE"}


def check_clear_sequence(initial, first, second, temp, after_temp, cycle):
    margin = wait_margin_ms(cycle)
    if elapsed_ms(initial, first) < margin or elapsed_ms(second, temp) < margin:
        raise ProtocolError("firmware timestamps did not span the required wait margin before each experiment")
    if elapsed_ms(first, second) >= cycle or elapsed_ms(temp, after_temp) >= cycle:
        raise ProtocolError("read-to-clear follow-up took a nominal cycle or longer")
    if (first["ready"], second["ready"], after_temp["ready"]) != ("1", "0", "0"):
        raise ProtocolError("CONFIG/TEMP sequence did not resolve the expected READY transitions")


def check_ready_spacing(polls, cycle):
    indices = [i for i, record in enumerate(polls) if record["ready"] == "1"]
    intervals = [elapsed_ms(polls[a], polls[b]) for a, b in zip(indices, indices[1:])]
    sampled = polls[indices[0]:indices[-1] + 1] if indices else []
    max_gap = max((elapsed_ms(a, b) for a, b in zip(sampled, sampled[1:])), default=None)
    # A fixture acceptance window around nominal, including polling latency.
    # These are observed READY indications. The sensor has no sequence counter.
    resolved = (len(intervals) >= 2 and max_gap < cycle
                and all(b - a > 1 for a, b in zip(indices, indices[1:])))
    within_window = all(abs(interval - cycle) <= 0.35 * cycle + 1 for interval in intervals)
    return {"intervals_ms": intervals, "max_poll_gap_ms": max_gap,
            "within_observation_window": resolved and within_window}


async def run_polling(session, observation, check_read, sleep):
    result = {"ok": False, "checkpoints": {}, "polls": [], "series": []}
    checks = result["checkpoints"]
    start = (await session._request("xfer")).terminal
    checks["initial"] = start
    counts = session._direct_observation_counts(start)
    ident = observation.identity["raw"]
    expect(start, id=ident, **{key: observation.final[key] for key in counts})
    previous_reads = counts["reads"]
    reads = 0
    stable = None
    last_word = None

    async def command(name, status="OK"):
        end = (await session._request(name)).terminal
        expect(end, id=ident, status=status)
        return end

    async def checkpoint(label):
        nonlocal previous_reads, reads
        end = await command("xfer")
        checks[label] = end
        current = session._direct_observation_counts(end)["reads"]
        if current - previous_reads != reads:
            raise ProtocolError(f"{label}: read attempts differ from requested register words")
        previous_reads, reads = current, 0

    async def word(name):
        nonlocal reads, last_word
        end = await command(name)
        reads += 1
        integer(end, "at", 0, U32_MAX)
        if last_word is not None:
            elapsed_ms(last_word, end)
        last_word = end
        if name == "config":
            check_config(end, protocol=session.expected.protocol)
            if stable is not None and int(end["raw"]) & 0x0ffc != stable:
                raise ProtocolError("CONFIG settings changed during polling")
        else:
            expect(end, source="REGISTER")
            check_read(end)
        return end

    result["health"] = await command("health")
    expect(result["health"], initialized=0)
    identity = result["identity"] = await command("identity")
    reads += 1
    check_identity(identity, ident, session.expected.model)
    initial = result["config"] = await word("config")
    stable = int(initial["raw"]) & 0x0ffc
    cycle = result["nominal_cycle_ms"] = nominal_cycle_ms(stable)
    await checkpoint("profile")
    if stable & 0x0400:
        result["failure"] = "NOT RUN: continuous conversions unavailable in observed shutdown/one-shot mode"
        result["verdict"] = "NOT RUN"
        return result

    # The waits are host-paced. Use the actual device observation ticks for comparison.
    wait = 1.3 * cycle / 1000 + 0.010
    await sleep(wait)
    clear = result["read_to_clear"] = {}
    first = clear["config_after_wait"] = await word("config")
    second = clear["config_immediate"] = await word("config")
    await sleep(wait)
    temp = clear["temp_after_wait"] = await word("read")
    after_temp = clear["config_after_temp"] = await word("config")
    await checkpoint("read_to_clear")
    result["experiments"] = clear_experiments(initial, first, second, temp, after_temp, cycle)
    try:
        check_clear_sequence(initial, first, second, temp, after_temp, cycle)
    except ProtocolError as error:
        result["failure"] = "INCONCLUSIVE: " + str(error)

    for _ in range(40):
        await sleep(cycle / 8000)
        config = await word("config")
        result["polls"].append(config)
        if config["ready"] == "1":
            temp = await word("read")
            result["series"].append({"config": config, "temp": temp})
            if elapsed_ms(config, temp) >= cycle:
                result.setdefault("failure", "INCONCLUSIVE: TEMP followed READY by a nominal cycle or longer")
            if len(result["series"]) == 3:
                break
    await checkpoint("polls")
    latest = result["latest"] = await command("latest", "MEASUREMENT_NOT_READY")
    expect(latest, valid=0, raw="null", at="null")
    await checkpoint("final")
    spacing = result["ready_spacing"] = check_ready_spacing(result["polls"], cycle)
    result["experiments"]["ready_spacing"] = "PASS" if spacing["within_observation_window"] else "INCONCLUSIVE"
    if not spacing["within_observation_window"]:
        result.setdefault("failure", "INCONCLUSIVE: could not resolve successive READY indications at the nominal cycle")
    result["ok"] = "failure" not in result
    result["verdict"] = verdict(result)
    return result


def verdict(result):
    """PASS, or INCONCLUSIVE/NOT RUN for unresolved timing or shutdown; protocol violations raise instead."""
    if result.get("ok"):
        return "PASS"
    failure = result.get("failure") or ""
    return "NOT RUN" if failure.startswith("NOT RUN") else "INCONCLUSIVE"
