"""Rehearse PROGRAM and optional verified restoration over native fixture pipes."""

from dataclasses import asdict

import hil_tmp11x_budget as budget
from hil_tmp11x_owner import Owner
from hil_tmp11x_adoption import candidate_settings
from hil_tmp11x_observations import (
    TRANSPORT_ERRORS, check_alert_history, check_idle_guard, expect, identity_fields, nullable_integer, shadow_pointers,
)
from hil_tmp11x_power_on import WITNESS, check_power_on
from hil_tmp11x_protocol import ProtocolError, U32_MAX, U64_MAX, integer
from hil_tmp11x_restoration import encoded, replace_json
from hil_tmp11x_runner import FixtureSession, TERMINAL_STATUSES, _check_operation_evidence, compiled_fixture
from hil_tmp11x_trial import AVERAGING, COMPARATORS, PINS, POLARITIES


def _mask(pointers):
    return sum(1 << int(p) for p in pointers)


def _check_consent(model, targets, consent):
    if consent != any(str(p) in targets for p in shadow_pointers(model)):
        raise ValueError("traceability acknowledgement must match the selected data words")


def _selection(model, targets, before):
    """Translate a validated raw grant into the CLI's settings and model-index domains."""
    pointers = shadow_pointers(model)
    data = [str(targets.get(str(p), "keep")) for p in pointers]
    consent = any(word != "keep" for word in data)
    if len(data) == 3:
        data.append("keep")

    fields = sum(bit for p, bit in (("1", 1), ("3", 2), ("2", 4)) if p in targets)
    effective = {**before, **targets} if fields else targets

    def counts(p):
        return str(budget.signed_counts(effective.get(p, 0)))

    offset = "unmanaged"
    if "7" in targets and 7 not in pointers:
        fields |= 8
        offset = counts("7")
    config = effective.get("1", 0x0400)
    profile = ("shutdown", str(config >> 7 & 7), AVERAGING[config >> 5 & 3],
               counts("3"), counts("2"), COMPARATORS[config >> 4 & 1], POLARITIES[config >> 3 & 1],
               PINS[config >> 2 & 1], offset)
    candidate_settings(model, profile)
    return (str(fields), *profile, *data, "confirm-nonvolatile",
            "acknowledge-traceability-loss" if consent else "preserve")


def _order(model, targets, before):
    """Original scan and increasing pointer order after a qualified capture."""
    shadows = shadow_pointers(model)
    has_data = any(str(p) in targets for p in shadows)
    originals = [15, *shadows, 4] if has_data else [15, 4]
    pending = [p for p, raw in targets.items() if before[p] & (0x07fc if p == "1" else 0xffff) != raw]
    return originals, pending


def _fixture_pattern(originals, pending):
    # This fixed-clock fake has no additional BUSY polls. Waiting steps
    # produce no transfer. Never infer a physical bus trace from this model.
    return "R" * len(originals) + ("WRRWR" + "WR" * len(pending) if pending else "")


def _originals(rows, end, model, order, before, reads, outcome):
    if len(rows) > len(order) or len(rows) > reads:
        raise ProtocolError("excess PROGRAM originals")
    tick = None
    for index, (ptr, row) in enumerate(zip(order, rows)):
        expect(row, type="row", ptr=ptr)
        if ptr == 4:
            check_idle_guard(row, "raw")
        else:
            expect(row, raw=before[str(ptr)])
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


def _check_result(reply, control, model, targets, before, events, *, variable=False):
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
    order, pending = _order(model, targets, before)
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
    if variable:
        # The serial owner already checked every poll against the earliest
        # possible next write. Extra guard reads and parked polls are legal.
        complete = scanned and (writes == len(pending) + 2 if pending else not writes)
    else:
        pattern = _fixture_pattern(order, pending)
        if not pattern.startswith(events) or (outcome == "OK" and (events != pattern or refused)):
            raise ProtocolError("PROGRAM transfers disagree with selection")
        if refused and not pattern.startswith(events + "W"):
            raise ProtocolError("refusal outside a write step")
        _read_effects(op, events, order, refused)
        complete = events == pattern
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
                    or outcome not in {unlock, "OPERATION_TIMEOUT"}
                    or (writes == 2 and not events.endswith("W"))):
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
        expect(op, last_ptr=4, last_startup_proven=1)
        check_idle_guard(op, "last_raw", unlocked=True)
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
    # BUSY after unlock can expire before even the first location. A late
    # failed read can also hide the previous BUSY sample in the operation row.
    busy_unlock = (variable and writes == 2 and events.endswith("R") and not refused
                   and outcome == "OPERATION_TIMEOUT")
    if busy_unlock:
        repeated = events.endswith("RR")
        if op["last_physical_status"] != "OK":
            expect(end, power_cycle_required=int(repeated))
        elif int(op["last_raw"]) & 0x4000:
            expect(end, power_cycle_required=1)
        elif not repeated:
            expect(end, power_cycle_required=0)
        # A late idle after BUSY can expire either side of the driver
        # clearing awaitingIdle. Preserve the controller's original veto.
    elif power != int(bool(ambiguous) or (outcome == "OPERATION_TIMEOUT" and issued != completed)):
        raise ProtocolError("inconsistent power-cycle requirement")
    if outcome == "OK" or idle:
        if outcome not in ("OK", "OPERATION_TIMEOUT") or not complete or refused:
            raise ProtocolError("terminal PROGRAM history lacks the final poll")
        if not idle:
            expect(op, last_raw=rows[-1]["raw"])
        expect(op, last_ptr=4, last_startup_proven=1,
               cleared=0xe000 if idle else 0, possible_cleared=0)
        if issued != completed or failed or (idle and unlock != "OK"):
            raise ProtocolError("successful PROGRAM lacks timely idle proof")
    return dict(selected=selected, skipped=skipped, issued=issued, completed=completed, failed=failed,
                ambiguous=ambiguous, awaiting_reload=idle, power_cycle_required=bool(power))


async def _counters(session, target):
    end = (await session._request("xfer")).terminal
    expect(end, status="OK", id=target, mux_writes=0, retained_reads=0)
    if session._counter_error:
        raise ProtocolError(session._counter_error)
    return int(end["reads"]), int(end["data_writes"])


def _terminal_history(taken, targets, plan):
    """Keep checked values from the original epoch, including partial scans and failures."""
    op, *rows = taken.rows
    end = taken.terminal
    originals = []
    for row in rows:
        word = dict(pointer=int(row["ptr"]), raw=int(row["raw"]), at_ms=int(row["at"]))
        if word["pointer"] == 15:
            revision = nullable_integer(row, "revision", 0, 15)
            word.update(group=row["group"], revision_valid=revision is not None, revision=revision or 0,
                        compatible=True, model=row["model"], address=int(row["addr"]))
        originals.append(word)
    unlock = None
    if end["unlock_status"] != "null":
        unlock = dict(status=end["unlock_status"], detail=int(end["unlock_detail"]))
    return dict(plan, words=targets, originals=originals, failed_pointer=nullable_integer(end, "failed_ptr", 4, 15),
                unlock=unlock, last_possible_write_ms=nullable_integer(end, "last_possible_write_ms", 0, U32_MAX),
                status=op["op_status"], detail=int(op["op_detail"]), result_request=int(end["req"]))


def _write_intent(session, index, pending, targets, before, step, reads, writes):
    intent = dict(request=session.last_request + 1, step=step, reads=reads, writes=writes, observed=None)
    if index == 0:
        return dict(intent, kind="shutdown", pointer=1)
    if index == 1:
        return dict(intent, kind="unlock", pointer=4)
    ptr = pending[index - 2]
    return dict(intent, kind="location", pointer=int(ptr), target=targets[ptr],
                before=budget.trace_words(session.expected.model, before), after=None)


async def _dispatch(session, args, targets, selection, before, initial, check, expected_token, owner=None,
                    visit=None, journal=None, phase="program"):
    model = session.expected.model
    order, pending = _order(model, targets, before)
    pattern = _fixture_pattern(order, pending)
    target = before["15"]

    check()
    admission = (await session._request("job", "start", "program", str(args.job_timeout_ms), *selection)).terminal
    expect(admission, status="OK", kind="PROGRAM", read_kind="null", id=target)
    token = str(integer(admission, "token", 1, U32_MAX))
    # This fresh fixture has no other jobs. Reject a reused or foreign token
    # before the first confirmed poll, including when every word was skipped.
    expect(admission, token=expected_token)
    reads, writes = await _counters(session, target)
    if (reads, writes) != initial:
        raise ProtocolError("PROGRAM admission caused traffic")
    events = ""
    steps = []
    entry = dict(session=admission["session"], token=int(token), admission_request=int(admission["req"]),
                 timeout_ms=args.job_timeout_ms, writes=[], terminal=None)
    stopped = None
    while True:
        cancel = stopped is not None or len(steps) == args.cancel_after_steps
        intent = None
        if not cancel:
            try:
                if owner and not steps:
                    check(entry)
                    owner.prepare(visit, phase, journal, "poll", session.last_request + 1)
                # Only this manually stepped fake has a known transfer order.
                # Publish before sending, even if the poll later expires without I/O.
                if pattern.startswith("W", len(events)):
                    intent = _write_intent(session, writes - initial[1], pending, targets, before,
                                           len(steps) + 1, reads, writes)
                    entry = dict(entry, writes=[*entry["writes"], intent])
                    check(entry)
                else:
                    check()
            except (OSError, ValueError) as error:
                if owner:
                    raise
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
        if owner and not cancel:
            if not steps:
                owner.acknowledge(control, journal)
            else:
                expect(control, log_generation=owner.generation, log_state="DISPATCH")
        new_reads, new_writes = await _counters(session, target)
        delta = new_reads - reads, new_writes - writes
        if delta not in ((0, 0), (1, 0), (0, 1)) or (cancel and delta != (0, 0)):
            raise ProtocolError("unexpected PROGRAM step traffic")
        if control["status"] == "IN_PROGRESS":
            # Only a location write can park this fake. A stale counter at
            # an idle read would otherwise hide the next write from the journal.
            due = control["next_poll_at"]
            if delta == (0, 0):
                if due == "null" or not steps or due != steps[-1]["reply"]["next_poll_at"]:
                    raise ProtocolError("unexplained zero-transfer PROGRAM poll")
            elif (due != "null") != (delta[1] == 1 and intent is not None and intent["kind"] == "location"):
                raise ProtocolError("unexpected PROGRAM wait")
        reads, writes = new_reads, new_writes
        expect(control, write_possible=int(writes > initial[1]))
        events += "R" * delta[0] + "W" * delta[1]
        if not pattern.startswith(events):
            raise ProtocolError("unexpected PROGRAM transfer order")
        steps.append(dict(reply=control, reads=reads, writes=writes))
        if intent and not cancel:
            observed = dict(transfer=bool(delta[1]), status=control["status"], detail=int(control["detail"]),
                            next_poll_at=nullable_integer(control, "next_poll_at", 0, U32_MAX))
            entry = dict(entry, writes=[*entry["writes"][:-1], dict(intent, observed=observed)])
            try:
                check(entry)
            except (OSError, ValueError) as error:
                stopped = str(error)
        if control["status"] != "IN_PROGRESS":
            break
    if owner:
        if stopped is not None:
            raise ValueError(stopped)
        check()
        if owner.state == "DISPATCH":
            owner.prepare(visit, phase, journal, "result", session.last_request + 1)
            check()
    taken = await session._request("job", "result", token, program_result=True)
    if await _counters(session, target) != (reads, writes):
        raise ProtocolError("PROGRAM result caused traffic")
    plan = _check_result(taken, control, model, targets, before, events)
    if stopped is None:
        if owner and owner.state == "CLEAN":
            entry = dict(entry, no_poll=True)
        check(dict(entry, terminal=_terminal_history(taken, targets, plan)))
    if owner:
        if owner.state == "DISPATCH":
            owner.acknowledge(taken.terminal, journal)
        else:
            expect(taken.terminal, log_generation=owner.generation, log_state="CLEAN", unlock_status="null")
    return dict(ok=control["status"] == "OK", stopped=stopped, admission=admission,
                steps=steps, result=asdict(taken), plan=plan)


def _check_reload(reply, job, model, cycle, reads, *, restart=None, direct=False):
    """Cross-check the retained plan and the settled fake's issued-word scan."""
    end = reply.terminal
    dispatch = job["result"]["terminal"]
    token = restart["result_req" if direct else "restart_req"] if restart else job["admission"]["token"]
    target = dispatch["id"]
    expect(end, token=token, **{"idle_req" if direct else "cycle_req": cycle["req"]})
    if len(reply.rows) != 2:
        raise ProtocolError("missing reload history")
    history, alerts = reply.rows
    expect(history, original_id=target, provenance="UNKNOWN", awaiting_reload=1)
    for key in ("selected", "issued", "failed", "completed", "skipped", "ambiguous", "power_cycle_required",
                "unlock_status", "unlock_detail", "last_possible_write_ms"):
        expect(history, **{key: dispatch[key]})
    if ({k: v for k, v in history.items() if k.startswith("target_")} !=
            {k: v for k, v in dispatch.items() if k.startswith("target_")}):
        raise ProtocolError("reload targets changed")
    check_alert_history(alerts, 2, programming=True)
    expect(alerts, alert_loss=1)

    issued = job["plan"]["issued"]
    order = [15, 4, *(p for p in range(1, 9) if issued & (1 << p))]
    complete = end["status"] in ("OK", "CONFIG_MISMATCH")
    if not complete and end["status"] not in TRANSPORT_ERRORS:
        raise ProtocolError("unexpected fixture reload outcome")
    if not 1 <= reads <= len(order) or (complete and reads != len(order)):
        raise ProtocolError("reload read count disagrees with issued words")
    prefix = order[:reads - int(not complete)]
    expect(end, id="null" if restart and not prefix else target)
    if 15 in prefix:
        expect(end, raw=target, compatible=1)
        identity_fields(end, model)
    else:
        expect(end, raw="null")
    if 4 in prefix:
        check_idle_guard(end, "guard_raw")
        guard = integer(end, "guard_at", 0, U32_MAX)
        # The fixed clock advances only during driver calls. Both the
        # timed idle check and reload have 1000 ms budgets. Their waits
        # include one extra tick each for the unknown clock phase.
        # A fresh controller starts at zero. Never subtract a saved write
        # or observation tick belonging to the previous boot.
        last = 0 if restart else integer(job["result"]["rows"][0], "last_at", 0, U32_MAX)
        if not 8 + 4 <= ((guard - last) & U32_MAX) < 2000:
            raise ProtocolError("reload guard outside the idle and startup interval")
    else:
        expect(end, guard_raw="null", guard_at="null")
    checked = prefix[2:]
    config_at = nullable_integer(alerts, "last_config_at", 0, U32_MAX)
    if restart and 1 not in checked:
        expect(alerts, last_config_source="null", last_config_at="null", pending_high=0, pending_low=0, mixed=0)
    else:
        expect(alerts, last_config_source=9)
        if config_at is None:
            raise ProtocolError("missing last_config_at")
    if 1 in checked:
        if not 0 < ((config_at - guard) & U32_MAX) < 1000:
            raise ProtocolError("reload CONFIG outside the guard interval")
        config = integer(end, "readback_1", 0, 65535)
        expect(alerts, therm_high=config >> 15 if config & 0x10 else "null")
    else:
        expect(alerts, therm_high="null")
        if not restart and (integer(dispatch, "last_possible_write_ms", 0, U32_MAX) - config_at) & 0x80000000:
            raise ProtocolError("unexpected CONFIG observation after programming")
    if {k for k in end if k.startswith("readback_")} != {f"readback_{p}" for p in checked}:
        raise ProtocolError("reload readback differs from checked prefix")
    mismatched = 0
    for p in checked:
        raw = integer(end, f"readback_{p}", 0, 65535)
        if p == 1 and raw & 0x1000:
            raise ProtocolError("busy CONFIG cannot verify stored bits")
        if (raw ^ int(dispatch[f"target_{p}"])) & (0x07fc if p == 1 else 0xffff):
            mismatched |= 1 << p
    expect(end, checked=_mask(checked), mismatched=mismatched, route_may_clear=0xe000 if issued & 2 else 0,
           reloaded_locked=int(complete), eeprom_unsafe=int(not complete),
           failed_ptr="null" if complete else order[reads - 1])
    if complete:
        expect(end, status="CONFIG_MISMATCH" if mismatched else "OK", detail=mismatched)
    return complete and not mismatched


async def _capture(session, target, counts, check, evidence):
    # Unlike a read-only campaign, this session has earlier data writes.
    # Compare against the exact count at the preceding checked boundary.
    check()
    reply = await session._request("power-on-image", *WITNESS)
    after = await _counters(session, target)
    if after[1] != counts[1]:
        raise ProtocolError("unexpected write during PROGRAM capture")
    check_power_on(reply, str(target), session.expected.model, after[0] - counts[0], programming=True)
    evidence.update(capture=asdict(reply), reads=after[0], writes=after[1])
    if reply.terminal["status"] != "OK":
        return None
    expect(reply.terminal, id=target)
    return {row["ptr"]: int(row["raw"]) for row in reply.rows}


async def _restart(session, entry, check):
    """Only an explicit handoff on these same fixture pipes may start a new decoder."""
    history = entry["terminal"]
    token, result = str(entry["token"]), str(history["result_request"])
    request = session.last_request + 1
    check(dict(entry, restart_request=request))
    accepted = (await session._request("fixture-restart", token, result, "same-target",
                                       "exclusive", "sole-alias", "complete")).terminal
    expect(accepted, status="OK", detail=0, token=token, result_req=result, complete=1,
           id=history["originals"][0]["raw"], session=entry["session"], req=request)
    fresh = FixtureSession(session.reader, session.writer, session.expected, timeout=session.timeout,
                           byte_limit=session.remaining)
    boot = await fresh._receive()
    fresh.expected.check_version(boot)
    expect(boot, type="session", session=session.session % U64_MAX + 1, last_req=0, id="null",
           restore_status="OK", eeprom_unsafe=1, restart_req=request, result_req=result)
    fresh.session = int(boot["session"])
    if await _counters(fresh, "null") != (0, 0):
        raise ProtocolError("controller restart caused traffic")
    check(dict(entry, restart_request=request, restart=boot))
    return fresh, boot


async def _direct_boot(session, owner, check):
    line = await session.reader.readline()
    session._count(len(line))
    check()
    authority = owner.authorize(line)
    check()
    await session._send(authority)
    boot = await session._connect(None)
    owner.boot(boot)
    return boot


async def _bench_restart(session):
    # Test harness event outside the CLI. Keep the two pipes to the same fake.
    await session._send(b"\x01")
    return FixtureSession(session.reader, session.writer, session.expected, timeout=session.timeout,
                          byte_limit=session.remaining)


async def _finish(session, job, check, evidence, entry, owner=None, visit=None, journal=None, phase="program"):
    """Use one explicitly requested power cycle per unlocked, successful session."""
    restart = evidence.get("restart")
    token = restart["result_req" if owner else "restart_req"] if restart else job["admission"]["token"]
    target = job["result"]["terminal"]["id"]
    cached = "null" if restart else target
    last = job["steps"][-1]
    reads, writes = (0, 0) if restart else (last["reads"], last["writes"])
    if job["plan"]["issued"] or (owner and owner.state == "PENDING"):
        check()
        idle = (await session._request("program-idle", token, "same-target", "exclusive", "sole-alias")).terminal
        expect(idle, token=token, id=cached, idle_verified=int(idle["status"] == "OK"))
        if await _counters(session, cached) != (reads + 1, writes):
            raise ProtocolError("unexpected idle traffic")
        evidence["idle"] = idle
        if idle["status"] != "OK":
            return None
        check()
        if owner:
            await session._send(b"\x02")
            session._count(1)
            if await session.reader.read(1) != b"\x02":
                raise ProtocolError("missing native bench power witness")
            cycle = dict(simulated=1, req=idle["req"])
        else:
            cycle = (await session._request("fixture-power-cycle", token, "confirm-power-cycle")).terminal
            expect(cycle, status="OK", token=token, id=cached, simulated=1, cycle_req=cycle["req"])
        if await _counters(session, cached) != (reads + 1, writes):
            raise ProtocolError("simulated power cycle caused traffic")
        evidence["cycle"] = cycle
        check()
        if owner:
            owner.prepare(visit, phase, journal, "release", session.last_request + 1, idle=idle, witnessed=True)
            check()
        reply = await session._request("program-reload", token, cycle["req"], "witnessed-power-cycle", *WITNESS[1:])
        after = await _counters(session, reply.terminal["id"])
        if after[1] != writes:
            raise ProtocolError("unexpected write during reload verification")
        evidence.update(reload=asdict(reply), reads=after[0], writes=writes)
        _check_reload(reply, job, session.expected.model, cycle, after[0] - reads - 1,
                      restart=restart, direct=owner is not None)
        if not owner:
            check(dict(entry, reload=reply.terminal))
        # A complete locked mismatch still permits a read-only capture.
        if reply.terminal["reloaded_locked"] != "1":
            return None
        if owner:
            owner.acknowledge(reply.terminal, journal)
        reads = after[0]
    # A fully skipped job never unlocked. Its original boot witness still applies.
    evidence["after"] = {}
    return await _capture(session, target, (reads, writes), check, evidence["after"])


async def run_fixture(args, verify, *, short_at=None):
    """Run on a fresh synthetic unit. Keep both reservations until independent reload evidence."""
    grant = verify()
    scope = grant["scope"]
    targets, restore, _ = budget.check_plan(scope)
    if (args.mode != "program-fixture" or not args.confirm_nonvolatile
            or (args.restart_before_reload and not args.restore_after_reload)
            or not 1 <= args.job_timeout_ms <= 0x7fffffff
            or (args.cancel_after_steps is not None and args.cancel_after_steps < 0)):
        raise ValueError("invalid fixture selection, confirmation or deadline")
    _check_consent(args.model, targets, args.acknowledge_traceability_loss)

    def check_grant():
        if encoded(verify()) != encoded(grant):
            raise ValueError("programming grant changed")

    args.output.mkdir()
    ledger = args.output / "simulated-ledger.json"
    budget.enroll(ledger, args.physical_unit, args.model, dict.fromkeys(budget.LOCATIONS, 0))
    budget.preview(ledger, scope)
    owner = None
    if args.provision_log:
        if args.restore_after_reload != args.restart_before_reload:
            raise ValueError("direct bench restoration requires a fresh controller")
        check_grant()
        owner = Owner(ledger, grant, provision=True)
        check_grant()
    async with compiled_fixture(args.executable, args.model, args.library, protocol=2, short_at=short_at,
                                direct_program=owner is not None,
                                program_mask=_mask(targets), program_pair=args.restore_after_reload) as session:
        if owner:
            await session._bounded(_direct_boot, session, owner, check_grant)
        else:
            await session.connect()
        size = len(shadow_pointers(args.model))
        for cmd, expected in (("version", {}), ("bus", dict(bus_hz=100000, authorized_mask=8 if owner else 1)),
                              ("caps", dict(program=1, retained_temp=0, eeprom_words=size,
                                            offset=int(size == 3), addressed_reset=int(size == 3))),
                              ("jobs", dict(state="FREE", token="null"))):
            reply = (await session.observe(cmd)).terminal
            expect(reply, status="OK", id="null", **expected)
            if cmd == "caps" and (not owner or "scratch_write" in reply):
                expect(reply, scratch_write=0)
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
        visit = budget.reserve(ledger, grant, before, journaled=True)

        program = before_restore = None
        journal = {}

        def check(entry=None):
            check_grant()
            update = None if entry is None else {**journal, phase: entry}
            budget.check_reservation(ledger, grant, visit, before, program=program, before_restore=before_restore,
                                     journal=journal, update=update, controller=owner.snapshot if owner else None)
            if update is not None:
                journal.update(update)
                check_grant()

        evidence = dict(source="compiled-fixture", physical="NOT RUN", physical_unit=args.physical_unit,
                        visit=visit, closed=False, preimage=asdict(capture))
        initial = int(capture.after_capture["reads"]), 0
        expected_token = 1
        for phase, words in (("program", targets), ("restore", restore)):
            command = _selection(args.model, words, before_restore or before)
            job = await session._bounded(_dispatch, session, args, words, command, before_restore or before,
                                         initial, check, expected_token, owner, visit, journal, phase)
            if owner:
                evidence.update(log_generation=owner.generation, log_state=owner.state)
            expected_token += 1
            if phase == "program":
                evidence.update(job)
            else:
                evidence["restoration"] = job
            if not args.restore_after_reload:
                break
            evidence["ok"] = False
            # A cancellation just after unlock can leave PENDING even before
            # a single location was issued. It still needs idle and reload.
            pending = owner.state == "PENDING" if owner else bool(job["plan"]["issued"])
            restart = (phase == "program" and args.restart_before_reload and pending
                       and job["stopped"] is None)
            if not job["ok"] and not restart:
                break
            # Keep the original result even if the next reply is lost.
            replace_json(args.output / "result.json", evidence)
            finish = {}
            evidence[phase + "_finish"] = finish
            if restart:
                if owner:
                    check()
                    session = await session._bounded(_bench_restart, session)
                    owner = Owner(ledger, grant)
                    finish["restart"] = await session._bounded(_direct_boot, session, owner, check)
                    if await session._bounded(_counters, session, "null") != (0, 0):
                        raise ProtocolError("direct controller restart caused traffic")
                else:
                    session, finish["restart"] = await session._bounded(_restart, session, journal[phase], check)
                expected_token = 1
            after = await session._bounded(_finish, session, job, check, finish, journal[phase],
                                           owner, visit, journal, phase)
            if owner:
                evidence.update(log_generation=owner.generation, log_state=owner.state)
            if after is None:
                break
            # These are witnessed session boundaries shared by each issued word.
            # Never insert shadow reads between unlock and the timed idle proof.
            post = budget.trace_words(args.model, after)
            entry = journal[phase]
            writes = [dict(w, after=post) if w["kind"] == "location" and job["plan"]["issued"] & (1 << w["pointer"])
                      else w for w in entry["writes"]]
            if not job["ok"] or ("reload" in entry and entry["reload"]["status"] != "OK"):
                # Preserve a witnessed image after interruption or mismatch without
                # reconciling, refunding a skip or starting another job.
                check(dict(entry, writes=writes, interrupted_after=after))
                break
            check(dict(entry, writes=writes))
            masks = {k: job["plan"][k] for k in ("issued", "skipped", "ambiguous", "failed")}
            result = budget.reconcile(ledger, grant, visit, phase, after=after, journal=journal, **masks)
            if not result["verified"]:
                break
            if phase == "restore":
                evidence.update(ok=True, closed=True)
                break
            program = result
            replace_json(args.output / "result.json", evidence)
            fresh = {}
            evidence["restore_preimage"] = fresh
            counts = finish["after"]["reads"], finish["after"]["writes"]
            original = await session._bounded(_capture, session, before["15"], counts, check, fresh)
            if original is None:
                break
            check()
            budget.begin_restore(ledger, grant, visit, original, journal=journal)
            before_restore = original
            initial = fresh["reads"], fresh["writes"]
    replace_json(args.output / "result.json", evidence)
    return evidence
