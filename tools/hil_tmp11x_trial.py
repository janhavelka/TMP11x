"""One explicitly authorized conversion-cycle trial on one continuous direct route."""

import asyncio

from hil_tmp11x_observations import check_identity, check_scan
from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer


class TrialFailure(ValueError):
    """A correlated device failure or failed readback on the same connection."""


class ContinuityLost(ValueError):
    """The original device can no longer be qualified for restoration."""


def _successful(reply):
    from hil_tmp11x_runner import TERMINAL_STATUSES, TRANSPORT_ERRORS

    record = reply.terminal
    status = record["status"]
    if status not in TERMINAL_STATUSES:
        raise ProtocolError(f"unknown status {status}")
    if status in TRANSPORT_ERRORS or status == "IDENTITY_MISMATCH":
        raise ContinuityLost(f"{record['cmd']} returned {status}")
    if status != "OK":
        raise TrialFailure(f"{record['cmd']} returned {status}")
    return record


def _profile(dump, model, identity):
    if dump.terminal["id"] != identity or (dump.rows and dump.rows[0].get("raw") != identity):
        raise ContinuityLost("snapshot device word changed")
    try:
        check_scan(dump, identity, model)
    except ProtocolError as error:
        raise TrialFailure(f"incomplete or inconsistent register snapshot: {error}") from error
    raw = {row["reg"]: int(row["counts"] if row["counts"] != "null" else row["raw"]) for row in dump.rows}
    config = raw["CONFIG"]
    mode = (config >> 10) & 3
    if mode == 3 or config & 0x1000 or raw["EEPROM_UL"] & 0xc000:
        raise TrialFailure("one-shot mode, busy or unlocked EEPROM prevents trial")
    return {"mode": mode & 1, "cycle": (config >> 7) & 7, "avg_code": (config >> 5) & 3,
            "alert_mode": (config >> 4) & 1, "polarity": (config >> 3) & 1,
            "pin": (config >> 2) & 1, "low_counts": raw["TLOW"], "high_counts": raw["THIGH"],
            "offset_counts": raw.get("OFFSET")}


async def run_cycle_trial(session, code, persist_baseline, verify_scope, *, qualified_id, qualified_bus):
    """Change one cycle code and verify restoration without reopening the transport.

    The caller supplies the directly verified exclusive fixture scope and a
    durable, creation-only baseline writer. Both callbacks raise on failure.
    """
    result = {"primary": "BLOCKED", "restoration": "NOT RUN", "requested_cycle": code,
              "primary_error": None, "restoration_error": None, "baseline": None,
              "trial_readback": None, "restoration_readback": None,
              "continuity_lost": False}
    if type(code) is not int or not 0 <= code <= 7 or not session.session:
        result["primary_error"] = "an open session and cycle code 0 through 7 are required"
        return result
    boot = session.session
    bus = (integer(qualified_bus, "bus_hz", 1, U32_MAX), integer(qualified_bus, "authorized_mask", 0, 15))
    identity = qualified_id["raw"]
    if any(record["session"] != str(boot) for record in (qualified_bus, qualified_id)):
        result.update(primary_error="observation belongs to another boot", continuity_lost=True)
        return result
    mutation_attempted = False
    restoring = False
    expected_writes = session._last_counts["data_writes"] if session._last_counts is not None else None

    def scope():
        try:
            if verify_scope() is False:
                raise ValueError("fixture scope denied")
        except Exception as error:
            raise ContinuityLost(f"fixture scope unavailable: {error}") from error

    async def direct_counters(*, after_write=False):
        nonlocal expected_writes
        counters = _successful(await session._request("xfer"))
        if session._counter_error or integer(counters, "mux_writes", 0, U32_MAX):
            raise ContinuityLost("lost direct-route counter evidence")
        writes = integer(counters, "data_writes", 0, U32_MAX)
        if not after_write and expected_writes is not None and writes != expected_writes:
            raise ContinuityLost("unattributed sensor data write during exclusive trial")
        expected_writes = writes
        return counters

    async def guard():
        scope()
        version = _successful(await session._request("version"))
        route = _successful(await session._request("bus"))
        counters = await direct_counters()
        actual_bus = (integer(route, "bus_hz", 1, U32_MAX), integer(route, "authorized_mask", 0, 15))
        if actual_bus != bus:
            raise ContinuityLost("bus declaration changed")
        if version["session"] != str(boot) or any(row["id"] != version["id"] for row in (route, counters)):
            raise ContinuityLost("boot or cached identity changed")
        if version["id"] != identity:
            raise ContinuityLost("cached target ID changed")
        observed = _successful(await session._request("identity"))
        check_identity(observed, version["id"], session.expected.model)
        if observed["raw"] != identity:
            raise ContinuityLost("target ID changed")
        after = await direct_counters()
        if after["id"] != identity or int(after["reads"]) != int(counters["reads"]) + 1:
            raise ContinuityLost("counter evidence does not confirm the identity read")
        scope()
        return int(counters["data_writes"])

    async def snapshot():
        scope()
        dump = await session._request("dump")
        _successful(dump)
        profile = _profile(dump, session.expected.model, identity)
        settings = _successful(await session._request("settings"))
        health = _successful(await session._request("health"))
        counters = await direct_counters()
        if any(record["id"] != identity for record in (settings, health, counters)):
            raise ContinuityLost("snapshot target changed")
        initialized = integer(health, "initialized", 0, 1)
        desired = {}
        for key, high in (("mode", 1), ("cycle", 7), ("avg_code", 3), ("alert_mode", 1),
                          ("polarity", 1), ("pin", 1), ("low_counts", 32767), ("high_counts", 32767)):
            desired[key] = integer(settings, key, -32768 if high == 32767 else 0, high)
        offset = settings.get("managed_offset")
        desired["managed_offset"] = None if offset == "null" else integer(settings, "managed_offset", -32768, 32767)
        return {"hardware": profile, "desired": desired, "initialized": initialized,
                "trust": settings.get("trust"), "dump": dump.rows}

    async def mutate(command, *args, needs_write=False):
        nonlocal mutation_attempted
        before = await guard()
        session._check_deadline()
        mutation_attempted = True
        reply = await session._request(command, *args)
        response = reply.terminal
        cleared_id = command == "end" and response["status"] == "OK" and response["id"] == "null"
        if response["id"] != identity and not cleared_id:
            raise ContinuityLost("mutation reply target changed")
        refusal = None
        try:
            _successful(reply)
        except TrialFailure as error:
            # A correlated failure can follow a dispatched write.
            refusal = error
        after = await direct_counters(after_write=command != "end")
        if after["id"] != response["id"]:
            raise ContinuityLost("mutation counter snapshot target changed")
        delta = int(after["data_writes"]) - before
        if command != "end" and integer(response, "write_attempts", 0, U32_MAX) != delta:
            raise ContinuityLost("unattributed sensor data write across mutation")
        if refusal is not None:
            raise refusal
        wrote = delta > 0
        if command == "end":
            return
        if response.get("profile_trust") != "VERIFIED":
            raise TrialFailure(f"{command} lacks verified completion")
        if response.get("write_possible") != str(int(wrote)) or (needs_write and not wrote):
            raise TrialFailure(f"{command} lacks consistent data-write evidence")

    def compare(observed, expected, cycle, initialized):
        if (observed["hardware"] != dict(expected["hardware"], cycle=cycle)
                or observed["desired"] != dict(expected["desired"], cycle=cycle)
                or observed["initialized"] != initialized
                or observed["trust"] != ("VERIFIED" if initialized else "UNKNOWN")):
            raise TrialFailure("hardware or owned profile does not match expected readback")

    async def execute():
        nonlocal restoring
        await guard()
        # src/OperationBudget.h allows 3 ms after a complete compatible ID
        # under stable power. Capture a post-startup baseline even before begin.
        await asyncio.sleep(0.003)
        baseline = await snapshot()
        result["baseline"] = {"boot": boot, "model": session.expected.model, "address": session.expected.address,
                              "id": identity, "bus_hz": bus[0], **baseline}
        hardware, desired = baseline["hardware"], baseline["desired"]
        if any(desired[k] != v for k, v in hardware.items() if k != "offset_counts"):
            raise TrialFailure("initialization would change another stable field or owned desired setting")
        if desired["managed_offset"] is not None and desired["managed_offset"] != hardware["offset_counts"]:
            raise TrialFailure("managed calibration differs from hardware")
        if code == hardware["cycle"]:
            raise TrialFailure("select a different cycle code")
        if baseline["trust"] != ("VERIFIED" if baseline["initialized"] else "UNKNOWN"):
            raise TrialFailure("baseline lacks a restorable configuration trust state")
        try:
            persist_baseline(result["baseline"])
        except OSError as error:
            raise TrialFailure(f"baseline persistence failed: {error}") from error
        try:
            if not baseline["initialized"]:
                await mutate("begin")
                compare(await snapshot(), baseline, hardware["cycle"], 1)
            await mutate("cycle", str(code), needs_write=True)
            result["trial_readback"] = await snapshot()
            compare(result["trial_readback"], baseline, code, 1)
            result["primary"] = "PASS"
        except TrialFailure as error:
            result["primary"] = "FAIL"
            result["primary_error"] = str(error)
        if not mutation_attempted:
            return
        restoring = True
        await guard()
        current = await snapshot()
        for part in ("desired", "hardware"):
            if any(current[part][k] != v for k, v in baseline[part].items() if k != "cycle"):
                raise TrialFailure("unrelated field changed; cannot restore with cycle-only scope")
        if (current["hardware"]["cycle"], current["desired"]["cycle"]) != (hardware["cycle"], desired["cycle"]):
            await mutate("cycle", str(hardware["cycle"]), needs_write=current["hardware"]["cycle"] != hardware["cycle"])
        if not baseline["initialized"] and current["initialized"]:
            await mutate("end")
        # end may clear the software ID cache. Re-establish the compatible ID
        # on this same exclusive connection through the identity-first dump.
        result["restoration_readback"] = await snapshot()
        compare(result["restoration_readback"], baseline, hardware["cycle"], baseline["initialized"])
        result["restoration"] = "PASS"

    try:
        await session._bounded(execute)
    except (ContinuityLost, ProtocolError, asyncio.TimeoutError, OSError, TrialFailure, ValueError) as error:
        lost = isinstance(error, (ContinuityLost, ProtocolError, asyncio.TimeoutError, OSError))
        result["continuity_lost"] = lost
        message = str(error) or type(error).__name__
        if restoring:
            result["restoration"] = "BLOCKED" if lost else "FAIL"
            result["restoration_error"] = message
        else:
            result["primary"] = "FAIL" if mutation_attempted else "BLOCKED"
            result["primary_error"] = message
            if mutation_attempted:
                result["restoration"] = "BLOCKED"
                result["restoration_error"] = "discontinued before verified restoration"
    return result
