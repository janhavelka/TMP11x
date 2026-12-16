"""Verify one volatile trigger and one independent CONFIG observation."""

from hil_tmp11x_adoption import candidate_settings, packed_config
from hil_tmp11x_observations import TRANSPORT_ERRORS, check_config, check_identity, expect
from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer, require_scope


def _tick(record, key, previous):
    tick = integer(record, key, 0, U32_MAX)
    if (tick - previous) & 0x80000000:
        raise ProtocolError("trigger clock went backwards")
    return tick


def _check_issue(issue, reads, writes, generation, prior_tick):
    if {"valid", "fresh", "counts", "raw", "trigger_ready", "ready"} & issue.keys():
        raise ProtocolError("trigger cannot publish a sample or READY")
    status = issue["status"]
    expect(issue, route_may_clear=0, write_attempts=writes, write_possible=writes)
    if not writes:
        expect(issue, acknowledged=0, completed_at="null", generation="null")
        if issue.get("profile_trust") not in {"VERIFIED", "DIRTY", "UNKNOWN"}:
            raise ProtocolError("missing trigger refusal trust")
        if status in TRANSPORT_ERRORS | {"MEASUREMENT_NOT_READY"}:
            allowed = (1,)
        elif status in {"OPERATION_TIMEOUT", "EEPROM_UNSAFE", "I2C_NOT_STARTED"}:
            allowed = (0, 1)
        elif status in {"CONFIG_DIRTY", "INVALID_CONFIG", "NOT_INITIALIZED", "CLOCK_REQUIRED", "NOT_BOUND"}:
            allowed = (0,)
        else:
            raise ProtocolError("unexpected trigger refusal")
        if reads not in allowed:
            raise ProtocolError("unexpected trigger guard traffic")
        return None
    if writes != 1 or reads != 1:
        raise ProtocolError("expected one guard and one trigger")
    acknowledged = integer(issue, "acknowledged", 0, 1)
    if acknowledged and status not in ("OK", "OPERATION_TIMEOUT"):
        raise ProtocolError("inconsistent trigger acknowledgement")
    if not acknowledged and status not in TRANSPORT_ERRORS | {"OPERATION_TIMEOUT"}:
        raise ProtocolError("unaccounted trigger write")
    expect(issue, generation=generation, profile_trust="VERIFIED" if acknowledged else "DIRTY")
    return _tick(issue, "completed_at", prior_tick)


async def run_trigger_only(session, adoption, profile, *, quiescent, verify_scope, bus_hz, address_mask):
    """Require the owner to exclude an outstanding shot at adoption. Never retry a trigger."""
    candidate = candidate_settings(session.expected.model, profile)
    if session.expected.protocol != 2 or not session.session or quiescent != "quiescent" or candidate["mode"] != 1:
        raise ValueError("trigger-only requires protocol 2 and quiescent shutdown adoption")
    end = adoption.terminal
    # The checked adoption ends with xfer and settings. No intervening request is allowed.
    expect(end, cmd="adopt", session=session.session, req=session.last_request - 2,
           status="OK", live_match=1, id=session._last_reported_id)
    return await session._bounded(_issue, session, end, candidate, verify_scope, bus_hz, address_mask)


async def _issue(session, adoption, candidate, verify_scope, bus_hz, address_mask):
    target = adoption["id"]

    async def query(command):
        record = (await session._request(command)).terminal
        expect(record, id=target)
        return record

    async def counters():
        record = await query("xfer")
        expect(record, status="OK", mux_writes=0, saturated=0)
        if session._counter_error:
            raise ProtocolError(session._counter_error)
        return record

    expect(await query("version"), status="OK")
    expect(await query("bus"), status="OK", bus_hz=bus_hz, authorized_mask=address_mask)
    expect(await query("health"), status="OK", initialized=1)
    settings = await query("settings")
    expect(settings, status="OK", trust="VERIFIED", verified_at=adoption["config_at"],
           dirty_reason=0, affected=0, **candidate)
    generation = integer(settings, "generation", 0, U32_MAX)
    adopted_counts = session._last_counts
    initial = await counters()
    before = session._direct_observation_counts(initial)
    if before != adopted_counts:
        raise ProtocolError("unexpected traffic after adoption")
    require_scope(verify_scope)
    identity = await query("identity")
    check_identity(identity, target, session.expected.model)
    expect(identity, status="OK", compatible=1, trust="VERIFIED", generation=generation, startup_proven=1)
    at = _tick(identity, "at", int(adoption["config_at"]))
    preflight = await counters()
    expect(preflight, reads=before["reads"] + 1, data_writes=0)
    session.require_mutation_capacity(reads=2)
    require_scope(verify_scope)
    issue = await query("trigger-only")
    after = await counters()
    completed = _check_issue(issue, int(after["reads"]) - int(preflight["reads"]),
                             int(after["data_writes"]), generation, at)
    evidence = dict(initial=initial, identity=identity, before=preflight, issue=issue, after=after, ok=False)
    if issue["status"] != "OK":
        return evidence

    # One explicit destructive read. No polling, TEMP transfer or completion inference.
    require_scope(verify_scope)
    config = evidence["config"] = await query("config")
    final = evidence["final"] = await counters()
    expect(final, reads=int(after["reads"]) + 1, data_writes=1)
    check_config(config, protocol=2)
    if config["status"] in TRANSPORT_ERRORS:
        return evidence
    expect(config, status="OK", generation=generation, trust="VERIFIED", startup_proven=1, busy=0)
    _tick(config, "at", completed)
    if int(config["raw"]) & 0x07fc != packed_config(candidate):
        raise ProtocolError("CONFIG differs from the adopted shutdown profile")
    evidence["ok"] = True
    return evidence
