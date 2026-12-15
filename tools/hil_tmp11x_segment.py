"""One confirmed bus-wide command on a new, isolated two-chip native fixture."""

from dataclasses import asdict

from hil_tmp11x_observations import expect
from hil_tmp11x_protocol import ProtocolError
from hil_tmp11x_runner import compiled_fixture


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
    action = args.segment_action
    if (args.mode != "segment-fixture" or action != args.confirmed
            or action not in ("general-call-reset", "alert-response")):
        raise ValueError("the selected segment action needs its own confirmation")
    grant = verify()
    scan = action == "alert-response"
    fields = [args.participants]
    if scan:
        fields.append(str(args.capacity))
    fields.extend(("exclusive", "confirm-" + action))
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
            return await session._request(action, *fields)

        reply = await session._bounded(dispatch)
        after = (await session.observe("xfer")).terminal
        if session._counter_error:
            raise ProtocolError("inconsistent segment counters")
        ok = _check_fixture(reply, after, args.capacity)
    return dict(ok=ok, physical="NOT RUN", source="compiled-fixture", action=action,
                grant_sha256=grant["grant_sha256"], interpretation_sha256=grant["interpretation_sha256"],
                before=before, reply=asdict(reply), after=after)
