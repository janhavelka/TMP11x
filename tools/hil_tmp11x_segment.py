"""One confirmed bus-wide command on a direct S3 image or an isolated native fixture."""

from dataclasses import asdict, replace

from hil_tmp11x_images import SEGMENT_PROFILES, profile_mutation
from hil_tmp11x_observations import TMP116_MODELS, TRANSPORT_ERRORS, check_identity, expect
from hil_tmp11x_protocol import MODELS, ProtocolError, U32_MAX, U64_MAX, integer, require_scope


def validate_direct(args):
    action = args.segment_action
    if (args.mode not in ("serial", "dry-run") or args.address != 75 or args.participants != "75"
            or args.route != "direct" or args.peers != "none" or args.bus_hz != 100000
            or args.target != "esp32s3" or args.model not in MODELS):
        raise ValueError("direct segment requires the sole participant 75, BOM model and S3 at 100000 Hz")
    if action not in SEGMENT_PROFILES.values() or args.confirmed != action:
        raise ValueError("select and confirm one matching segment action")
    if action == "alert-response":
        if type(args.capacity) is not int or not 1 <= args.capacity <= 5:
            raise ValueError("select an alert-response capacity of 1 through 5")
    elif args.capacity is not None:
        raise ValueError("general-call-reset takes no capacity")
    if (profile_mutation(args) or args.scratch_write or args.physical_unit is not None or args.trigger_only
            or args.adopt or args.expect_absent or args.trace_sweep or args.poll_ready or args.retained_temp
            or args.power_on_image or args.compare_defaults or args.reset_unverified or args.soak_ready is not None
            or args.soak_watch is not None or args.repeat != 1 or args.restore_witness or args.reboot_command):
        raise ValueError("a direct segment action runs alone")


def _command(args):
    limit = [] if args.capacity is None else [str(args.capacity)]
    return [args.segment_action, args.participants, *limit, "exclusive", "confirm-" + args.segment_action]


def direct_plan(args):
    validate_direct(args)
    reset = args.segment_action == "general-call-reset"
    return dict(required_protocol=2, profile="broadcast" if reset else "ara",
                segment_scope=["observe", args.segment_action, "exclusive", args.participants],
                commands=["version (bootstrap)", "bus", "jobs", f"bind {args.model} 75", "caps",
                          "xfer", "identity", "xfer", " ".join(_command(args)), "xfer"],
                read_effects="Reset can erase live state." if reset else "An alert response can deassert ALERT.",
                restoration_scope="none, one dispatch without retry, replay or reload verification")


def _snapshot(session, record, identity, *, reads_left=0, calls_left=0, receives_left=0):
    counts = session._direct_observation_counts(record)
    expect(record, id=identity, retained_reads=0, saturated=0)
    calls = integer(record, "general_calls", 0, U32_MAX - 1)
    receives = integer(record, "alert_responses", 0, U32_MAX - 1)
    # The board counts all writes and all reads before projecting disjoint fields.
    if (counts["reads"] + receives + reads_left + receives_left >= U32_MAX
            or counts["data_writes"] + calls + calls_left >= U32_MAX):
        raise ProtocolError("insufficient aggregate adapter counter headroom")
    return counts["reads"], calls, receives


def _transfer(end, *, reset):
    status = end.get("transfer_status")
    if status == "null":
        expect(end, transfer_detail="null")
    else:
        if status not in TRANSPORT_ERRORS | {"OK"} and not (reset and status == "I2C_NOT_STARTED"):
            raise ProtocolError("invalid segment transfer status")
        integer(end, "transfer_detail", -(1 << 31), (1 << 31) - 1)
        if status == "OK":
            expect(end, transfer_detail=0)
    return status


def _broadcast(end, attempts):
    status = _transfer(end, reset=True)
    issued = int(status not in ("null", "I2C_NOT_STARTED"))
    expect(end, rows=0, attempted=issued, aggregate_ack=int(status == "OK"))
    if attempts != issued:
        raise ProtocolError("broadcast attempt count differs from adapter")
    if status == "null":
        if end["status"] == "OK":
            raise ProtocolError("broadcast succeeded without dispatch")
    elif end["status"] == "OPERATION_TIMEOUT":
        expect(end, detail=0)
    else:
        expect(end, status=status, detail=end["transfer_detail"])
    return "PASS" if end["status"] == "OK" else "FAIL"


def _scan(reply, capacity, attempts):
    end = reply.terminal
    expect(end, capacity=capacity)
    callbacks = integer(end, "callbacks", 0, capacity)
    received = integer(end, "last_received", 0, 1)
    status = _transfer(end, reset=False)
    if not callbacks:
        expect(end, rows=0, transfer_status="null", last_received=0,
               stop="DEADLINE" if end["status"] == "OPERATION_TIMEOUT" else "REFUSED")
        if attempts or end["status"] == "OK":
            raise ProtocolError("scan without callbacks reported a transfer or success")
        return "FAIL"
    if status == "null" or (status == "OK" and not received) or len(reply.rows) != callbacks - 1 + received:
        raise ProtocolError("alert response prefix differs from callbacks")
    # An adapter budget or bus refusal can precede the final SDK receive.
    refused = not received and status in ("I2C_TIMEOUT", "I2C_BUS")
    if attempts != callbacks and not (refused and attempts == callbacks - 1):
        raise ProtocolError("alert response attempts disagree with callbacks")
    seen = set()
    repeated = False
    for index, row in enumerate(reply.rows):
        raw = integer(row, "raw", 0, 255)
        address = raw >> 1
        last = index == callbacks - 1
        expect(row, responder=address, high=raw & 1, listed=int(address == 75),
               transfer_ok=int(not last or status == "OK"), pin_effect="UNSPECIFIED")
        repeated = address in seen
        if repeated and not last:
            raise ProtocolError("scan continued after repeated responder")
        seen.add(address)
    if end["status"] == "OPERATION_TIMEOUT":
        expect(end, stop="DEADLINE", detail=0)
    elif status == "I2C_NACK_ADDR" and not received:
        expect(end, status="OK", stop="ADDRESS_NACK", detail=0)
    elif status != "OK":
        expect(end, status=status, stop="INDETERMINATE", detail=end["transfer_detail"])
    elif repeated:
        expect(end, status="WORK_LIMIT", stop="REPEATED_ADDRESS", detail=0)
    else:
        expect(end, status="WORK_LIMIT", stop="WORK_LIMIT", callbacks=capacity, detail=0)
    if seen - {75}:
        return "FAIL"
    return "PASS" if end["status"] == "OK" else "INCONCLUSIVE"


async def run_direct(session, args, result, verify):
    """Keep the received evidence even if the terminal or final counts disagree."""
    validate_direct(args)
    reset = args.segment_action == "general-call-reset"
    # Nine correlated commands through the final xfer, plus at most one
    # response row per ARA callback. Never issue with no room for evidence.
    if session.last_request + 9 > U32_MAX or session.decoder.previous_seq + 9 + (args.capacity or 0) > U64_MAX:
        raise ProtocolError("insufficient request or reply IDs for segment command and final counters")
    prior = session._last_reported_id
    result["bus"] = (await session.observe("bus")).terminal
    expect(result["bus"], status="OK", id=prior, bus_hz=args.bus_hz, authorized_mask=8)
    expect((await session.observe("jobs")).terminal, status="OK", id=prior, state="FREE", token="null")
    require_scope(verify)
    session.expected = replace(session.expected, model=args.model)
    result["bind"] = (await session._bounded(session._request, "bind", args.model, "75")).terminal
    expect(result["bind"], status="OK", id="null")
    support = int(args.model not in TMP116_MODELS)
    caps = result["caps"] = (await session.observe("caps")).terminal
    expect(caps, status="OK", id="null", general_call_reset=int(reset), alert_response=int(not reset),
           retained_temp=0, offset=support, addressed_reset=support, eeprom_words=4 - support)
    if {"scratch_write", "program", "program_reset"} & caps.keys():
        raise ProtocolError("unexpected segment image capabilities")
    initial = result["initial"] = (await session.observe("xfer")).terminal
    reads, calls, receives = _snapshot(session, initial, "null", reads_left=1,
                                       calls_left=int(reset), receives_left=args.capacity or 0)
    if (receives if reset else calls):
        raise ProtocolError("unselected segment counter is nonzero")
    require_scope(verify)
    identity = result["identity"] = (await session.observe("identity")).terminal
    before = result["before"] = (await session.observe("xfer")).terminal
    check_identity(identity, "null", args.model)
    # A fresh bind followed only by ID cannot have verified a profile or startup.
    expect(identity, status="OK", detail=0, compatible=1, trust="UNKNOWN", generation=0, startup_proven=0)
    integer(identity, "at", 0, U32_MAX)
    target = identity["id"]
    if prior != "null" and prior != target:
        raise ProtocolError("reported device ID changed across segment bind")
    if _snapshot(session, before, target) != (reads + 1, calls, receives):
        raise ProtocolError("expected exactly one identity read before dispatch")

    async def dispatch():
        require_scope(verify)
        return await session._request(*_command(args))

    reply = await session._bounded(dispatch)
    result["reply"] = asdict(reply)
    after = result["after"] = (await session.observe("xfer")).terminal
    expect(reply.terminal, id=target, participants=args.participants)
    final_reads, final_calls, final_receives = _snapshot(session, after, target)
    writes, scans = final_calls - calls, final_receives - receives
    if final_reads != reads + 1 or (scans if reset else writes):
        raise ProtocolError("unexpected transfer during segment command")
    attempts = result["attempts"] = writes if reset else scans
    verdict = (_broadcast(reply.terminal, attempts) if reset else _scan(reply, args.capacity, attempts))
    result.update(ok=verdict == "PASS", verdict=verdict)
    if not result["ok"]:
        result["error"] = "unlisted responder" if any(r["listed"] == "0" for r in reply.rows) else (
            args.segment_action + " stopped at " + reply.terminal.get("stop", reply.terminal["status"]))


def _counts(record, *, resets=0, receives=0):
    expect(record, status="OK", id="null", pointer_writes=0, data_writes=0, reads=0, retained_reads=0,
           mux_writes=0, saturated=0, general_calls=resets, alert_responses=receives)


def _check_fixture(reply, after, capacity):
    """Match only the fixed scenario. A complete scan needs the third receive."""
    end = reply.terminal
    expect(end, id="null", participants="72,72,73", transfer_detail=0, detail=0)
    if len(reply.rows) != (0 if capacity is None else min(capacity, 2)):
        raise ProtocolError("unexpected segment response count")
    if capacity is None:
        expect(end, status="OK", attempted=1, aggregate_ack=1, transfer_status="OK", rows=0)
        _counts(after, resets=1)
        return True
    complete = capacity >= 3
    count = min(capacity, 2)
    expect(end, capacity=capacity, callbacks=min(capacity, 3), rows=count, last_received=int(not complete),
           status="OK" if complete else "WORK_LIMIT", stop="ADDRESS_NACK" if complete else "WORK_LIMIT",
           transfer_status="I2C_NACK_ADDR" if complete else "OK")
    for row, raw in zip(reply.rows, (145, 146)):
        expect(row, id="null", raw=raw, responder=raw >> 1, high=raw & 1, listed=1,
               transfer_ok=1, pin_effect="UNSPECIFIED")
    _counts(after, receives=min(capacity, 3))
    return complete


async def run_fixture(args, verify):
    """Verify the original grant at admission and again immediately before dispatch."""
    from hil_tmp11x_runner import compiled_fixture
    action = args.segment_action
    if (args.mode != "segment-fixture" or action != args.confirmed
            or action not in ("general-call-reset", "alert-response")):
        raise ValueError("the selected segment action needs its own confirmation")
    grant = verify()
    scan = action == "alert-response"
    async with compiled_fixture(args.executable, args.model, args.library, protocol=2, segment_action=action) as session:
        await session.connect()
        if session._last_reported_id != "null":
            raise ProtocolError("unexpected identity at segment fixture boot")
        for cmd, expected in (("version", {}), ("bus", dict(bus_hz=100000, authorized_mask=1)),
                              ("caps", dict(general_call_reset=int(not scan), alert_response=int(scan), retained_temp=0)),
                              ("jobs", dict(state="FREE", token="null"))):
            expect((await session.observe(cmd)).terminal, status="OK", id="null", **expected)
        before = (await session.observe("xfer")).terminal
        _counts(before)

        async def dispatch():
            if verify() != grant:
                raise ValueError("segment grant changed")
            return await session._request(*_command(args))

        reply = await session._bounded(dispatch)
        after = (await session.observe("xfer")).terminal
        if session._counter_error:
            raise ProtocolError("inconsistent segment counters")
        ok = _check_fixture(reply, after, args.capacity)
    return dict(ok=ok, physical="NOT RUN", source="compiled-fixture", action=action,
                grant_sha256=grant["grant_sha256"], interpretation_sha256=grant["interpretation_sha256"],
                before=before, reply=asdict(reply), after=after)
