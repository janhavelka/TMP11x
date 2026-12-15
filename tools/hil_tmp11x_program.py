"""Rehearse one PROGRAM job over native fixture pipes. Never open a serial port."""

from dataclasses import asdict

import hil_tmp11x_budget as budget
from hil_tmp11x_adoption import candidate_settings
from hil_tmp11x_observations import TRANSPORT_ERRORS, expect, identity_fields, nullable_integer, shadow_pointers
from hil_tmp11x_power_on import WITNESS
from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer
from hil_tmp11x_restoration import encoded, replace_json
from hil_tmp11x_runner import TERMINAL_STATUSES, _check_operation_evidence, compiled_fixture
from hil_tmp11x_trial import AVERAGING, COMPARATORS, PINS, POLARITIES


def _mask(pointers):
    return sum(1 << int(p) for p in pointers)


def _selection(model, targets, consent):
    """Translate a validated raw grant into the CLI's settings and model-index domains."""
    pointers = shadow_pointers(model)
    data = [str(targets.get(str(p), "keep")) for p in pointers]
    if consent != any(word != "keep" for word in data):
        raise ValueError("traceability acknowledgement must match the selected data words")
    if len(data) == 3:
        data.append("keep")

    def counts(p):
        raw = targets.get(p, 0)
        return str(raw if raw < 32768 else raw - 65536)

    fields = sum(bit for p, bit in (("1", 1), ("3", 2), ("2", 4)) if p in targets)
    offset = "unmanaged"
    if "7" in targets and 7 not in pointers:
        fields |= 8
        offset = counts("7")
    config = targets.get("1", 0x0400)
    profile = ("shutdown", str(config >> 7 & 7), AVERAGING[config >> 5 & 3],
               counts("3"), counts("2"), COMPARATORS[config >> 4 & 1], POLARITIES[config >> 3 & 1],
               PINS[config >> 2 & 1], offset)
    candidate_settings(model, profile)
    return (str(fields), *profile, *data, "confirm-nonvolatile",
            "acknowledge-traceability-loss" if consent else "preserve")


def _layout(model, targets, before):
    # This fixed-clock fake has no additional BUSY polls. Waiting steps
    # produce no transfer. Never infer a physical bus trace from this model.
    shadows = shadow_pointers(model)
    has_data = any(str(p) in targets for p in shadows)
    originals = [15, *shadows, 4] if has_data else [15, 4]
    pending = [p for p, raw in targets.items() if before[p] & (0x07fc if p == "1" else 0xffff) != raw]
    # Original scan, shutdown, verify, guard, unlock, check, then write/idle pairs.
    pattern = "R" * len(originals) + ("WRRWR" + "WR" * len(pending) if pending else "")
    return originals, pending, pattern


def _originals(rows, end, model, order, before, reads, outcome):
    if len(rows) > len(order) or len(rows) > reads:
        raise ProtocolError("excess PROGRAM originals")
    tick = None
    for index, (ptr, row) in enumerate(zip(order, rows)):
        expect(row, type="row", ptr=ptr, raw=before[str(ptr)])
        now = integer(row, "at", 0, U32_MAX)
        if tick is not None and (now - tick) & 0x80000000:
            raise ProtocolError("original observations out of order")
        tick = now
        if ptr == 15:
            expect(row, reg="DEVICE_ID", compatible=1)
            identity_fields(row, model)
        elif ptr == 4:
            expect(row, reg="EEPROM_UL", unlocked=0, busy=0)
        else:
            expect(row, reg="SHADOW", shadow=index)
    n = len(rows)
    expect(end, shadows=min(len(order) - 2, max(0, n - 1)), provenance="UNKNOWN")
    failed = nullable_integer(end, "failed_ptr", 4, 15)
    if n < len(order):
        if reads > n + 1 or outcome == "OK":
            raise ProtocolError("incomplete PROGRAM originals")
        if reads > n or outcome in TRANSPORT_ERRORS:
            if reads != n + 1 or failed != order[n]:
                raise ProtocolError("failed read disagrees with original scan")
        elif failed is not None:
            # The deadline may expire before the next callback or just after
            # the last complete word. Neither case adds a failed transfer.
            if outcome != "OPERATION_TIMEOUT" or failed not in order[max(0, n - 1):n + 1]:
                raise ProtocolError("unexpected failed original pointer")
    elif failed is not None and (failed != 4 or reads != n or outcome != "OPERATION_TIMEOUT"):
        raise ProtocolError("unexpected failed guard")
    return tick


def _read_effects(op, events, order, refused):
    # Shutdown verification is the only CONFIG read in this fixed-clock job.
    # An incomplete word can still acknowledge all three flags.
    suffix = events[len(order):]
    verified = suffix.startswith("WR")
    lost = suffix == "WR" and op["last_physical_status"] in TRANSPORT_ERRORS
    expect(op, cleared=0xe000 if verified and not lost else 0,
           possible_cleared=0xe000 if lost else 0, observed_flags=0)
    if not events.endswith("R") or refused or op["last_physical_status"] != "OK":
        expect(op, last_raw="null")
    else:
        pointer = order[len(events) - 1] if not suffix else (1 if suffix == "WR" else 4)
        expect(op, last_ptr=pointer, last_cleared=0xe000 if pointer == 1 else 0)
        integer(op, "last_at", 0, U32_MAX)


def _check_result(reply, control, model, targets, before, events):
    """Validate terminal history against the independent capture and step counters."""
    end = reply.terminal
    expect(end, status="OK", detail=0, id=before["15"])
    if not reply.rows:
        raise ProtocolError("missing PROGRAM operation")
    op, *rows = reply.rows
    outcome = control["status"]
    expect(op, type="operation", kind="PROGRAM", read_kind="null", token=control["token"], id=before["15"],
           op_status=outcome, op_detail=control["detail"], write_possible=control["write_possible"])
    _check_operation_evidence(op, "null")
    order, pending, pattern = _layout(model, targets, before)
    reads, writes = events.count("R"), events.count("W")
    refused = "write_refused_detail" in op
    expect(op, callbacks=len(events) + int(refused), write_possible=int(writes > 0))
    guard_at = _originals(rows, end, model, order, before, reads, outcome)
    selected = _mask(targets)
    if {key for key in end if key.startswith("target_")} != {"target_" + p for p in targets}:
        raise ProtocolError("unexpected PROGRAM target set")
    for ptr, raw in targets.items():
        expect(end, **{"target_" + ptr: raw})
    scanned = len(rows) == len(order) and end["failed_ptr"] == "null"
    skipped = selected ^ _mask(pending) if scanned else 0
    if writes and not scanned:
        raise ProtocolError("write without original words and locked idle guard")
    issued = _mask(pending[:max(0, writes - 2)])
    completed = integer(end, "completed", 0, selected)
    failed = integer(end, "failed", 0, selected)
    ambiguous = integer(end, "ambiguous", 0, selected)
    expect(end, selected=selected, skipped=skipped, issued=issued)
    if not pattern.startswith(events) or (outcome == "OK" and (events != pattern or refused)):
        raise ProtocolError("PROGRAM transfers disagree with selection")
    if refused and not pattern.startswith(events + "W"):
        raise ProtocolError("refusal outside a write step")
    _read_effects(op, events, order, refused)
    # Every earlier write must have reached idle before another dispatch.
    # Only the last issued location can lack its idle observation.
    prior = _mask(pending[:max(0, writes - 3)])
    refused_bit = 1 << int(pending[writes - 2]) if refused and writes >= 2 else 0
    if (completed not in (prior, issued) or (refused and completed != issued)
            or failed != ((issued ^ completed) | refused_bit)
            or ambiguous & ~(issued & failed)):
        raise ProtocolError("inconsistent PROGRAM location masks")
    unlock = end.get("unlock_status")
    if writes >= 2 or (refused and writes == 1):
        if unlock not in TRANSPORT_ERRORS | {"OK", "I2C_NOT_STARTED"}:
            raise ProtocolError("missing unlock outcome")
        integer(end, "unlock_detail", -(1 << 31), (1 << 31) - 1)
        if unlock != "OK":
            if (issued or (unlock == "I2C_NOT_STARTED") != (writes == 1)
                    or outcome not in {unlock, "OPERATION_TIMEOUT"} or reads != len(order) + 2):
                raise ProtocolError("inconsistent unlock dispatch")
            if writes == 1:
                expect(op, write_refused_detail=end["unlock_detail"])
            else:
                expect(op, last_physical_status=unlock, last_detail=end["unlock_detail"])
        elif writes < 2:
            raise ProtocolError("unlock ACK without a transfer")
    else:
        expect(end, unlock_status="null", unlock_detail="null")
    last = nullable_integer(end, "last_possible_write_ms", 0, U32_MAX)
    if (last is not None) != (writes >= 2) or (last is not None and (last - guard_at) & 0x80000000):
        raise ProtocolError("invalid programming write time")
    if issued and completed == issued and not refused:
        if not events.endswith("R") or op["last_physical_status"] != "OK":
            raise ProtocolError("completed location lacks an idle read")
        expect(op, last_ptr=4, last_raw=32768, last_startup_proven=1)
        if not 8 <= ((integer(op, "last_at", 0, U32_MAX) - last) & U32_MAX) <= 0x7fffffff:
            raise ProtocolError("idle observation precedes the programming wait")
    if outcome in TRANSPORT_ERRORS:
        expect(op, last_physical_status=outcome, last_detail=control["detail"])
    if writes == 2 and events.endswith("W"):
        expect(end, unlock_status=op["last_physical_status"], unlock_detail=op["last_detail"])
    lost_ack = writes > 2 and events.endswith("W") and op["last_physical_status"] in TRANSPORT_ERRORS
    if ambiguous != (issued ^ prior if lost_ack else 0):
        raise ProtocolError("lost write acknowledgement disagrees with ambiguous mask")
    # A timely final idle observation survives expiry during publication.
    idle = bool(pending) and completed == _mask(pending)
    expect(end, awaiting_reload=int(idle))
    power = integer(end, "power_cycle_required", 0, 1)
    if power != int(bool(ambiguous) or (outcome == "OPERATION_TIMEOUT" and issued != completed)):
        raise ProtocolError("inconsistent power-cycle requirement")
    if outcome == "OK" or idle:
        if outcome not in ("OK", "OPERATION_TIMEOUT") or events != pattern:
            raise ProtocolError("terminal PROGRAM history lacks the final poll")
        expect(op, last_ptr=4, last_raw=32768 if idle else before["4"], last_startup_proven=1,
               cleared=0xe000 if idle else 0, possible_cleared=0)
        if issued != completed or failed or (idle and unlock != "OK"):
            raise ProtocolError("successful PROGRAM lacks timely idle proof")
    return dict(selected=selected, skipped=skipped, issued=issued, completed=completed, failed=failed,
                ambiguous=ambiguous, awaiting_reload=idle, power_cycle_required=bool(power))


async def _dispatch(session, args, targets, selection, before, initial, check):
    model = session.expected.model
    _, _, pattern = _layout(model, targets, before)
    target = before["15"]

    async def counters():
        end = (await session._request("xfer")).terminal
        expect(end, status="OK", id=target, mux_writes=0, retained_reads=0)
        if session._counter_error:
            raise ProtocolError(session._counter_error)
        return int(end["reads"]), int(end["data_writes"])

    check()
    admission = (await session._request("job", "start", "program", str(args.job_timeout_ms), *selection)).terminal
    expect(admission, status="OK", kind="PROGRAM", read_kind="null", id=target)
    token = str(integer(admission, "token", 1, U32_MAX))
    reads, writes = await counters()
    if reads != int(initial["reads"]) or writes:
        raise ProtocolError("PROGRAM admission caused traffic")
    events = ""
    steps = []
    stopped = None
    while True:
        cancel = len(steps) == args.cancel_after_steps
        if not cancel:
            try:
                check()
            except (OSError, ValueError) as error:
                # Cancellation and retrieval cannot issue another transfer.
                stopped = str(error)
                cancel = True
        if cancel:
            control = (await session._request("job", "cancel")).terminal
            expect(control, status="CANCELLED")
        else:
            control = (await session._request("job", "program-step", token, "confirm-nonvolatile")).terminal
            nullable_integer(control, "next_poll_at", 0, U32_MAX)
            if control["status"] not in (TERMINAL_STATUSES - {"CANCELLED"}) | {"IN_PROGRESS"}:
                raise ProtocolError("invalid PROGRAM poll outcome")
        expect(control, token=token, id=target)
        new_reads, new_writes = await counters()
        delta = new_reads - reads, new_writes - writes
        if delta not in ((0, 0), (1, 0), (0, 1)) or (cancel and delta != (0, 0)):
            raise ProtocolError("unexpected PROGRAM step traffic")
        reads, writes = new_reads, new_writes
        expect(control, write_possible=int(writes > 0))
        events += "R" * delta[0] + "W" * delta[1]
        if not pattern.startswith(events):
            raise ProtocolError("unexpected PROGRAM transfer order")
        steps.append(dict(reply=control, reads=reads, writes=writes))
        if control["status"] != "IN_PROGRESS":
            break
    taken = await session._request("job", "result", token, program_result=True)
    if await counters() != (reads, writes):
        raise ProtocolError("PROGRAM result caused traffic")
    plan = _check_result(taken, control, model, targets, before, events)
    return dict(ok=control["status"] == "OK", stopped=stopped, admission=admission,
                steps=steps, result=asdict(taken), plan=plan)


async def run_fixture(args, verify, *, short_at=None):
    """Run on a fresh synthetic unit. Keep both reservations until independent reload evidence."""
    grant = verify()
    scope = grant["scope"]
    targets, restore, _ = budget.check_plan(scope)
    if (args.mode != "program-fixture" or not args.confirm_nonvolatile
            or not 1 <= args.job_timeout_ms <= 0x7fffffff
            or (args.cancel_after_steps is not None and args.cancel_after_steps < 0)):
        raise ValueError("invalid fixture selection, confirmation or deadline")
    selection = _selection(args.model, targets, args.acknowledge_traceability_loss)
    _selection(args.model, restore, args.acknowledge_traceability_loss)

    def check_grant():
        if encoded(verify()) != encoded(grant):
            raise ValueError("programming grant changed")

    args.output.mkdir()
    ledger = args.output / "simulated-ledger.json"
    budget.enroll(ledger, args.physical_unit, args.model, dict.fromkeys(budget.LOCATIONS, 0))
    budget.preview(ledger, scope)
    async with compiled_fixture(args.executable, args.model, args.library, protocol=2, short_at=short_at,
                                program_mask=_mask(targets)) as session:
        await session.connect()
        size = len(shadow_pointers(args.model))
        for cmd, expected in (("version", {}), ("bus", dict(bus_hz=100000, authorized_mask=1)),
                              ("caps", dict(program=1, scratch_write=0, retained_temp=0, eeprom_words=size,
                                            offset=int(size == 3), addressed_reset=int(size == 3))),
                              ("jobs", dict(state="FREE", token="null"))):
            expect((await session.observe(cmd)).terminal, status="OK", id="null", **expected)
        manual = await session._bounded(session._request, "job", "auto", "0")
        expect(manual.terminal, status="OK", auto=0, id="null")
        # This process owns a newly seeded fake from boot. Only that fixture
        # supplies the reload witness here. No serial or reconnect path.
        capture = await session.run_power_on_image(*WITNESS, verify_scope=check_grant)
        expect(capture.initial, reads=0, retained_reads=0)
        if not capture.ok:
            raise ProtocolError("incomplete PROGRAM preimage")
        before = {row["ptr"]: int(row["raw"]) for row in capture.capture.rows}
        check_grant()
        visit = budget.reserve(ledger, grant, before)

        def check():
            check_grant()
            budget.check_reservation(ledger, grant, visit, before)

        result = await session._bounded(_dispatch, session, args, targets, selection, before,
                                        capture.after_capture, check)
    evidence = dict(source="compiled-fixture", physical="NOT RUN", physical_unit=args.physical_unit,
                    visit=visit, closed=False, preimage=asdict(capture), **result)
    replace_json(args.output / "result.json", evidence)
    return evidence
