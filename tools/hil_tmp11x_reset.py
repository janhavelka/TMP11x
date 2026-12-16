"""One addressed reset from a bound, unverified device. Stop at issuance."""

from hil_tmp11x_observations import (
    TMP116_MODELS, TRANSPORT_ERRORS, check_alert_history, check_identity, expect, nullable_integer,
)
from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer


def _elapsed(start, end):
    elapsed = (end - start) & U32_MAX
    if elapsed > 0x7fffffff:
        raise ProtocolError("reset clock went backwards")
    return elapsed


def _check_preflight(row, reads, previous):
    check_alert_history(row, 2)
    identity = nullable_integer(row, "id_at", 0, U32_MAX)
    guards = integer(row, "guard_reads", 0, 255)
    configs = integer(row, "config_reads", 0, guards)
    failed = nullable_integer(row, "failed_read", 1, 15)
    complete = int(identity is not None) + guards + configs
    if failed not in (None, 15, 4, 1) or reads != complete + int(failed is not None):
        raise ProtocolError("reset read attempts disagree with preflight")
    if reads > 256 or (identity is None and (guards or failed not in (None, 15))) or (identity is not None and failed == 15):
        raise ProtocolError("invalid reset identity sequence")
    if identity is not None:
        _elapsed(previous, identity)
    if guards:
        guard = integer(row, "guard_raw", 0, 65535)
        guarded = integer(row, "guard_at", 0, U32_MAX)
        # Startup and every paced renewal include a tick for the unknown clock phase.
        if _elapsed(identity, guarded) < 4 + 2 * (guards - 1):
            raise ProtocolError("reset guard precedes startup or renewal wait")
    else:
        expect(row, guard_raw="null", guard_at="null")
        guard = None
    flags = integer(row, "observed_flags", 0, 0xe000)
    if configs:
        config = integer(row, "config_raw", 0, 65535)
        tick = integer(row, "config_at", 0, U32_MAX)
        expect(row, last_config_at=tick, last_config_source=7)
        last_flags = config & 0xe000
        if flags & 0x1fff or last_flags & ~flags or (configs == 1 and flags != last_flags):
            raise ProtocolError("reset flags disagree with CONFIG")
        if not config & 0x10 and config & 0xc000:
            expect(row, mixed=1)
            if config & 0x8000:
                expect(row, pending_high=1)
            if config & 0x4000:
                expect(row, pending_low=1)
        # A BUSY CONFIG can be followed by a newer guard, even an unsafe one.
        if _elapsed(identity, tick) < 4 or (not config & 0x1000 and (guard & 0xc000 or failed is not None)):
            raise ProtocolError("invalid reset guard or CONFIG order")
        if not config & 0x1000 or guards == configs:
            _elapsed(guarded, tick)
    else:
        expect(row, config_raw="null", config_at="null", observed_flags=0)
        config = None
    if failed == 1:
        if guards <= configs or guard & 0xc000:
            raise ProtocolError("failed CONFIG without passing guard")
        expect(row, alert_loss=1)
    if failed == 4 and guard is not None and guard & 0x8000:
        raise ProtocolError("continued after EUN")
    return guard, config, failed


def _check_reset(row, end, reads, writes, previous):
    status = end["status"]
    expect(end, initialized=0, profile_trust="UNKNOWN", route_may_clear=0xe000,
           write_possible=writes, write_attempts=writes)
    integer(end, "startup_proven", 0, 1)
    if {"valid", "fresh", "trigger_ready", "live_match", "defaults_match", "qualified"} & end.keys():
        raise ProtocolError("reset cannot publish a sample or establish profile evidence")
    guard, config, failed = _check_preflight(row, reads, previous)
    if not writes:
        expect(end, acknowledged=0, command_word="null", completed_at="null")
        if status in ("OPERATION_TIMEOUT", "WORK_LIMIT"):
            return
        if status in TRANSPORT_ERRORS and failed is not None:
            return
        if status == "EEPROM_UNSAFE" and (not reads or guard is not None and guard & 0x8000):
            return
        if status == "I2C_NOT_STARTED" and config is not None and not config & 0x1000:
            expect(end, startup_proven=0)
            return
        if not reads and status in {"CONFIG_DIRTY", "INVALID_CONFIG", "CLOCK_REQUIRED"}:
            return
        raise ProtocolError("unexpected reset refusal or missing write")
    if writes != 1 or reads >= 256 or failed is not None or config is None or config & 0x1000:
        raise ProtocolError("reset write without complete idle preflight")
    expect(end, startup_proven=0, command_word=(config & 0x07fc) | 2)
    expect(row, alert_loss=1, therm_high="null")
    completed = integer(end, "completed_at", 0, U32_MAX)
    _elapsed(int(row["config_at"]), completed)
    _elapsed(int(row["id_at"]), completed)
    ack = integer(end, "acknowledged", 0, 1)
    allowed = {"OK"} if ack else TRANSPORT_ERRORS
    if status != "OPERATION_TIMEOUT" and status not in allowed:
        raise ProtocolError("reset acknowledgement contradicts status")


async def run_reset_unverified(session, *, verify_scope, bus_hz, address_mask):
    """Require exclusive authority immediately before the single mutating request."""
    if not session.session or session.expected.protocol != 2 or session.expected.model in TMP116_MODELS:
        raise ValueError("reset-unverified requires a connected v2 TMP117 family or TMP119")
    return await session._bounded(_issue, session, verify_scope, bus_hz, address_mask)


async def _issue(session, verify_scope, bus_hz, address_mask):
    target = session._last_reported_id

    async def query(command, **fields):
        record = (await session._request(command)).terminal
        expect(record, status="OK", id=target, **fields)
        if session._counter_error:
            raise ProtocolError(session._counter_error)
        return record

    await query("version")
    bus = await query("bus", bus_hz=bus_hz, authorized_mask=address_mask)
    await query("caps", addressed_reset=1)
    await query("health", initialized=0)
    settings = await query("settings", trust="UNKNOWN", dirty_reason=0, affected=0)
    generation = integer(settings, "generation", 0, U32_MAX)
    desired = ("mode", "cycle", "avg_code", "low_counts", "high_counts", "alert_mode", "polarity",
               "pin", "managed_offset", "verified_at")
    if any(key not in settings for key in desired):
        raise ProtocolError("missing desired settings")
    await query("jobs", state="FREE", token="null")
    initial = await query("xfer")
    counts = session._direct_observation_counts(initial)
    if verify_scope() is False:
        raise ProtocolError("reset observation scope denied")
    identity = (await session._request("identity")).terminal
    check_identity(identity, target, session.expected.model)
    if target != "null":
        expect(identity, id=target)
    target = identity["id"]
    before = await query("xfer", reads=counts["reads"] + 1, data_writes=0, mux_writes=0)
    evidence = dict(bus=bus, initial=initial, identity=identity, before=before, ok=False)
    if identity["status"] in TRANSPORT_ERRORS | {"IDENTITY_MISMATCH"}:
        return evidence
    expect(identity, status="OK", compatible=1, trust="UNKNOWN", generation=generation)
    previous = integer(identity, "at", 0, U32_MAX)
    session.require_mutation_capacity(reads=256, rows=1)
    if verify_scope() is False:
        raise ProtocolError("reset mutation scope denied")
    reply = await session._request("reset-unverified")
    end = evidence["issue"] = reply.terminal
    after = evidence["after"] = await query("xfer", mux_writes=0)
    expect(end, id=target)
    if end["status"] == "BUSY" and not reply.rows:
        expect(after, reads=before["reads"], data_writes=0)
        return evidence
    if len(reply.rows) != 1:
        raise ProtocolError("expected one reset preflight row")
    row = evidence["preflight"] = reply.rows[0]
    _check_reset(row, end, int(after["reads"]) - int(before["reads"]), int(after["data_writes"]), previous)
    # Only passive state is safe here. No reset retry, recovery or assumption about reload.
    evidence["health"] = await query("health", initialized=0)
    evidence["settings"] = await query("settings", trust="UNKNOWN", generation=generation, dirty_reason=0,
                                       affected=0, **{key: settings[key] for key in desired})
    evidence["ok"] = end["status"] == "OK"
    return evidence
