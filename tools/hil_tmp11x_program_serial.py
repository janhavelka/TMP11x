"""Exclusive S3 PROGRAM, witnessed readback and paired restoration for enrolled units."""

from contextlib import asynccontextmanager, closing
from copy import deepcopy
from dataclasses import asdict
import math

from check_fixture_flash import check_program_files
import hil_tmp11x_budget as budget
from hil_tmp11x_images import PROGRAM_PROFILES, _verified_application
from hil_tmp11x_observations import (
    TRANSPORT_ERRORS, check_alert_history, check_captured_flags, expect, identity_fields,
    nullable_integer, shadow_pointers,
)
from hil_tmp11x_owner import Owner, check_cycle, cycle_request, reset_request
from hil_tmp11x_power_on import WITNESS, check_power_on, validate_power_on
from hil_tmp11x_program import _check_consent, _check_result, _order, _selection, _terminal_history, _write_intent
from hil_tmp11x_protocol import ENVELOPE, ProtocolError, U32_MAX, integer
from hil_tmp11x_restoration import encoded
from hil_tmp11x_runner import ExpectedTarget, ObservationSession
import hil_tmp11x_serial as serial


def _image(args):
    row, image, inventory_sha = _verified_application(args, serial.INVENTORY)
    reset = args.reload == "general-call-reset"
    profile = "program-reset" if reset else "program"
    classes = PROGRAM_PROFILES[profile]
    if row["profile"] != profile or row["protocol"] != 2 or sorted(row["route_classes"]) != sorted(classes):
        raise serial.Blocked("expected a direct S3 PROGRAM receipt")
    flash_sha = check_program_files(args.image, image, row, importing=True)
    if flash_sha != args.flash_sha256:
        raise serial.Blocked("PROGRAM flash manifest differs from the selected archive")
    return {**row, "inventory_sha256": inventory_sha, "flash_sha256": flash_sha}


def _grant(args):
    review = serial.grant_bytes(args.grant_interpretation) if args.grant_interpretation else None
    return serial.check_grant(serial.grant_bytes(args.grant), args, review)


def _quiet(wire):
    if not wire.port.is_open or wire.input:
        raise ProtocolError("lost PROGRAM port or buffered suffix")
    extra = wire.port.read(1)
    if extra:
        wire.record("rx", extra)
        raise ProtocolError("unexpected input on PROGRAM stream")
    if not wire.port.is_open:
        raise ProtocolError("lost PROGRAM port during read")


async def _exchange(session, owner, verify):
    wire = session.reader
    challenge = await wire.readline(128)
    session._count(len(challenge))
    _quiet(wire)
    verify()
    session._check_deadline()
    authority = owner.authorize(challenge)

    wire.before_write = owner.check_boot_claim
    session._count(len(authority))
    wire.write(authority)
    await wire.drain_until(session._deadline)
    boot = await session._connect(None)
    fields = {*ENVELOPE, "protocol", "library", "firmware", "build", "target", "last_req",
              "program_blocked", "physical_unit", "log_generation", "log_state"}
    if owner.state == "PENDING":
        fields.update(("restore_status", "result_req", "eeprom_unsafe"))
    if set(boot) != fields:
        raise ProtocolError("unexpected PROGRAM session fields")
    verify()
    _quiet(wire)
    return boot


@asynccontextmanager
async def _admitted(args, transcript, *, mode="program-boot", record=None):
    """Keep the original exclusive stream. Never join a boot or replay A2."""
    args = deepcopy(args)
    if (args.mode != mode or args.confirm_nonvolatile is not True
            or type(args.acknowledge_traceability_loss) is not bool
            or getattr(args, "provision_log", False) or args.grant == "-" or args.checkpoint is None
            or not all(isinstance(s, str) and s.strip() for s in (args.fixture, args.port, args.library))
            or args.address != 75 or args.bus_hz != 100000 or args.peers != "none"
            or not math.isfinite(args.timeout) or not 0 < args.timeout <= 5):
        raise serial.Blocked("expected a bounded exclusive open on the enrolled S3 PROGRAM route")
    grant = _grant(args)
    reset = grant["scope"]["reload"] == "general-call-reset"
    if reset != (getattr(args, "confirm_general_call_reset", False) is True) or (reset and mode != "program-dispatch"):
        raise serial.Blocked("PROGRAM reset requires separate same-boot confirmation")
    targets, _, _ = budget.check_plan(grant["scope"], allow_reset=reset)
    _check_consent(args.model, targets, args.acknowledge_traceability_loss)
    image = _image(args)
    expected = ExpectedTarget(args.library, image["source"], image["elf_sha256"],
                              image["target"], args.model, args.address, protocol=2, program_reset=reset)

    wire = None
    authority = encoded(grant)

    def verify():
        if encoded(_grant(args)) != authority or _image(args) != image:
            raise serial.Blocked("PROGRAM authority or archive changed")
        if wire is not None:
            _quiet(wire)
        return image["flash_sha256"]

    owner = Owner(args.ledger, grant, checkpoint=args.checkpoint, verify=verify, reset=reset)
    if mode == "program-finish":
        if not owner.finish_only:
            raise serial.Blocked("expected a pending result for verification")
    elif mode != "program-boot" and not owner.can_reserve():
        raise serial.Blocked("need a clean boot with space for both sessions")

    def check_hold():
        if getattr(args, "output", None) is None:
            return
        unit = {name: getattr(args, name) for name in serial.restoration.UNIT_FIELDS}
        if serial.restoration.outstanding(serial.ROOT / "docs/hil", args.output.resolve(), unit,
                                          serial.fixture_slug(args.fixture)):
            raise serial.Blocked("outstanding volatile restoration for PROGRAM fixture")

    check_hold()
    with closing(serial.open_port(args, exclusive=True)) as port:
        if record:
            record(image=image, grant=grant)
        # A previous owner could publish a baseline while we waited to open.
        check_hold()
        limit = {"program-boot": 128 + 257 + 1024, "program-reserve": 32768,
                 "program-dispatch": serial.LIMIT, "program-finish": 32768}
        wire = serial.SerialWire(port, transcript, limit=limit[mode])
        session = ObservationSession(wire, wire, expected, timeout=args.timeout, byte_limit=wire.limit)
        boot = await session._bounded(_exchange, session, owner, verify)
        # Clear the durable claim only after an on-time, correlated R2.
        if not port.is_open:
            raise ProtocolError("lost PROGRAM port before acknowledgement")
        owner.boot(boot)
        wire.before_write = owner.check_live
        try:
            if record:
                record(boot=boot, log_generation=owner.generation, log_state=owner.state)
            yield session, owner, dict(image=image, grant=grant, boot=boot)
        finally:
            owner.ready = False


async def verify_boot(args, transcript):
    """Verify one previously enrolled controller and close without sending any Q2."""
    async with _admitted(args, transcript) as (_, _, evidence):
        return evidence


def _with_capture(args, witness):
    witness = list(witness)
    validate_power_on(args.model, witness, None)
    args = deepcopy(args)
    if getattr(args, "power_on_image", None) not in (None, witness):
        raise serial.Blocked("conflicting power-on witness")
    args.power_on_image = witness
    return args


@asynccontextmanager
async def _reservation(args, transcript, *, witness, dispatch=False, record=None):
    """Hold both charges on the admitted boot. An exit never cancels the hold."""
    args = _with_capture(args, witness)
    mode = "program-dispatch" if dispatch else "program-reserve"
    async with _admitted(args, transcript, mode=mode, record=record) as (session, owner, evidence):
        caps = (await session.observe("caps")).terminal
        size = len(shadow_pointers(owner.model))
        _fields(caps, "offset addressed_reset eeprom_words trace clock_us retained_temp program" +
                (" program_reset" if owner.reset else ""))
        if owner.reset:
            expect(caps, program_reset=1)
        expect(caps, status="OK", detail=0, id="null", program=1, retained_temp=0, trace=1, clock_us=1, eeprom_words=size,
               offset=int(size == 3), addressed_reset=int(size == 3))
        manual = await session._bounded(session._request, "job", "auto", "0")
        _fields(manual.terminal, "auto")
        expect(manual.terminal, status="OK", detail=0, id="null", auto=0)

        capture = await session.run_power_on_image(*args.power_on_image, fresh=True)
        if not capture.ok:
            raise ProtocolError("incomplete PROGRAM preimage")
        before = _scan_words(capture.capture, {})
        visit = budget.reserve(owner.path, owner.grant, before, journaled=True, owner=owner)
        if record:
            record(visit=visit, before=before, preimage=asdict(capture))
        yield session, owner, visit, capture, dict(evidence, before=before)


def _fields(end, names):
    fields = {*ENVELOPE, "status", "detail", "rows", *names.split()}
    if end["status"] not in ("OK", "IN_PROGRESS"):
        fields.add("reason")
    if set(end) != fields:
        raise ProtocolError("unexpected PROGRAM terminal fields")


async def _snapshot(session, target, calls):
    reply = await session._bounded(session._request, "xfer")
    end = reply.terminal
    _fields(end, "pointer_writes data_writes reads retained_reads mux_writes saturated" +
            (" general_calls alert_responses" if session.expected.program_reset else ""))
    expect(end, status="OK", detail=0, id=target, mux_writes=0, retained_reads=0)
    if session._counter_error:
        raise ProtocolError(session._counter_error)
    if session.expected.program_reset:
        expect(end, general_calls=calls, alert_responses=0)
        if int(end["data_writes"]) + calls >= U32_MAX:
            raise ProtocolError("aggregate PROGRAM write counter saturated")
    return end


async def _counts(session, target, calls=None):
    end = await _snapshot(session, target, calls)
    return int(end["reads"]), int(end["data_writes"])


def _result_fields(reply, targets):
    _fields(reply.terminal, "shadows failed_ptr provenance selected skipped issued ambiguous completed failed "
            "awaiting_reload power_cycle_required unlock_status unlock_detail last_possible_write_ms "
            "log_generation log_state " + " ".join("target_" + p for p in targets))
    if not reply.rows:
        raise ProtocolError("missing PROGRAM operation")
    op, *rows = reply.rows
    fields = {*ENVELOPE, "token", "kind", "read_kind", "op_status", "op_detail", "write_possible", "callbacks",
              "last_physical_status", "cleared", "possible_cleared", "observed_flags", "last_raw", "valid"}
    if op.get("last_physical_status") != "null":
        fields.add("last_detail")
    if "write_refused_detail" in op:
        fields.update(("write_refused_detail", "target_attempts"))
    if op.get("last_raw") != "null":
        fields.update(("last_ptr", "last_at", "last_cleared", "last_trust", "last_generation", "last_startup_proven"))
    if set(op) != fields:
        raise ProtocolError("unexpected PROGRAM operation fields")
    extras = {"DEVICE_ID": ("group", "compatible", "revision"), "SHADOW": ("shadow",), "EEPROM_UL": ("unlocked", "busy")}
    for row in rows:
        if set(row) != {*ENVELOPE, "reg", "ptr", "raw", "at", *extras.get(row.get("reg"), ())}:
            raise ProtocolError("unexpected PROGRAM original fields")


def _read_effects(rows, events):
    """CONFIG can report new flags and require more than one verification."""
    op = rows[0]
    writes = events.count("W")
    physical = op["last_physical_status"]
    failed = physical in TRANSPORT_ERRORS
    # Between shutdown and unlock the first read is CONFIG. Later reads
    # can be guard renewals or CONFIG retries. Only CONFIG clears flags.
    checks = len(events.split("W")[1]) if writes else 0
    lost = integer(op, "possible_cleared", 0, 0xe000)
    if lost and (lost != 0xe000 or not failed or writes != 1 or checks in (0, 2)):
        raise ProtocolError("unexpected possible PROGRAM read effects")
    if checks == 1 and failed and writes == 1:
        expect(op, possible_cleared=0xe000, cleared=0, observed_flags=0)
    elif not checks:
        expect(op, cleared=0, observed_flags=0)
    elif writes >= 2:
        expect(op, cleared=0xe000)
    elif integer(op, "cleared", 0, 0xe000) not in (0x2000, 0xe000):
        raise ProtocolError("missing CONFIG read effects")

    if not events.endswith("R") or physical != "OK" or "write_refused_detail" in op:
        expect(op, last_raw="null")
        return checks
    raw = integer(op, "last_raw", 0, 65535)
    integer(op, "last_at", 0, U32_MAX)
    pointer = integer(op, "last_ptr", 1, 15)
    if not writes:
        if len(rows) != len(events) + 1:
            raise ProtocolError("missing final PROGRAM original")
        expect(rows[-1], ptr=pointer, raw=raw, at=op["last_at"])
    elif writes >= 2 or checks == 2:
        expect(op, last_ptr=4)
    elif pointer not in (1, 4) or (checks == 1 and pointer != 1):
        raise ProtocolError("unexpected PROGRAM shutdown read")
    cleared = (0x2000 if raw & 0x10 else 0xe000) if pointer == 1 else 0
    expect(op, last_cleared=cleared, last_startup_proven=1, last_generation=0,
           last_trust="DIRTY" if writes else "UNKNOWN")
    if pointer == 1 and (raw & 0xe000 & ~int(op["observed_flags"]) or cleared & ~int(op["cleared"])):
        raise ProtocolError("missing PROGRAM flags")
    return checks


async def _take(session, token):
    return await session._request("job", "result", token, program_result=True)


async def _dispatch(session, owner, visit, capture, timeout_ms, *, original, finish=None, record=None):
    """Take one result. Never restart, release a charge or infer a reload here."""
    restoring = finish is not None
    phase = "restore" if restoring else "program"
    targets = budget.check_plan(owner.grant["scope"], allow_reset=owner.reset)[1 if restoring else 0]
    before = {row["ptr"]: int(row["raw"]) for row in capture.rows} if restoring else original
    target = before["15"]
    order, pending = _order(owner.model, targets, before)
    selection = _selection(owner.model, targets, before)
    journal = finish["journal"].copy() if restoring else {}
    initial = session._last_counts["reads"], session._last_counts["data_writes"]

    def check(entry=None):
        update = None if entry is None else {**journal, phase: entry}
        budget.check_reservation(owner.path, owner.grant, visit, original, journal=journal, update=update, owner=owner,
                                 program=finish["result"] if restoring else None,
                                 before_restore=before if restoring else None)
        if update is not None:
            journal.update(update)

    if owner.finish_only or owner.session != session.session or owner.state != "CLEAN":
        raise ProtocolError("PROGRAM dispatch requires the original clean session")
    check()
    start = await session._bounded(session._request, "job", "start", "program", str(timeout_ms), *selection)
    admission = start.terminal
    _fields(admission, "token kind read_kind")
    # Each admission immediately follows the fresh image and its counters.
    expect(admission, req=int(capture.terminal["req"]) + 2, status="OK", detail=0, id=target,
           kind="PROGRAM", read_kind="null", token=2 if restoring else 1)
    token = admission["token"]
    reads, writes = await _counts(session, target, owner.general_calls)
    if (reads, writes) != initial:
        raise ProtocolError("PROGRAM admission caused traffic")
    entry = dict(session=admission["session"], token=int(token), admission_request=int(admission["req"]),
                 timeout_ms=timeout_ms, writes=[], terminal=None)
    check(entry)
    owner.prepare(visit, phase, journal, "poll", session.last_request + 1)

    events, steps = "", []
    due = intent = None
    unlock_after = 2
    while True:
        # ProgramSteps::dispatch permits one transfer. After shutdown it
        # requires CONFIG and a guard, then at least one read after unlock
        # and each location. A wait can elapse before the step is reported.
        # Cover the next write from its earliest possible poll through any
        # further BUSY reads. Never count those reads as a new location.
        since = len(events.rsplit("W", 1)[-1])
        # Adapter counters span both jobs. The write order starts over.
        index = writes - initial[1]
        minimum = len(order) if not index else (2 if index == 1 else 1)
        # A stale wait hint must never suppress a durable intent.
        possible = bool(pending) and index < 2 + len(pending) and since >= minimum
        eligible = possible and due is None
        if index == 1:
            # A straight shutdown takes two reads. Even an unreported BUSY
            # wait requires at least one read plus guard, CONFIG and guard.
            eligible = eligible and since != 3 and since >= unlock_after
        if possible and intent is None:
            intent = _write_intent(session, index, pending, targets, before, len(steps) + 1, reads, writes)
            entry = dict(entry, writes=[*entry["writes"], intent])
            check(entry)
        else:
            check()
        reply = await session._bounded(session._request, "job", "program-step", token, "confirm-nonvolatile")
        control = reply.terminal
        _fields(control, "log_generation log_state token write_possible next_poll_at")
        expect(control, token=token, id=target, log_generation=owner.generation + int(not steps), log_state="DISPATCH")
        status = control["status"]
        if status not in TRANSPORT_ERRORS | {"OK", "IN_PROGRESS", "OPERATION_TIMEOUT", "WORK_LIMIT",
                                              "I2C_NOT_STARTED", "CONFIG_MISMATCH", "EEPROM_UNSAFE",
                                              "MEASUREMENT_NOT_READY", "INVALID_CONFIG"}:
            raise ProtocolError("invalid PROGRAM poll outcome")
        if status in ("OK", "IN_PROGRESS"):
            expect(control, detail=0)
        next_due = nullable_integer(control, "next_poll_at", 0, U32_MAX)
        active = status == "IN_PROGRESS"
        if not active and next_due is not None:
            raise ProtocolError("terminal PROGRAM poll still parked")
        counts = await _counts(session, target, owner.general_calls)
        delta = counts[0] - reads, counts[1] - writes
        if delta == (0, 1):
            if not eligible or (index < 2 and next_due is not None):
                raise ProtocolError("unexpected PROGRAM write")
            events += "W"
        elif delta == (1, 0):
            if not index and (since >= minimum or next_due is not None):
                raise ProtocolError("unexpected PROGRAM original scan")
            if index == 1 and next_due is not None:
                # This BUSY read invalidates any earlier shutdown proof.
                unlock_after = since + 1 + 3
            events += "R"
        elif delta != (0, 0) or (active and (due is None or next_due != due)) or status == "OK":
            raise ProtocolError("unexpected PROGRAM poll counters")
        if status == "I2C_NOT_STARTED" and (not eligible or delta != (0, 0)):
            raise ProtocolError("unexpected PROGRAM refusal")
        reads, writes = counts
        expect(control, write_possible=int(writes > initial[1]))
        if active and (len(events) >= 256 or (not pending and len(events) == len(order))):
            raise ProtocolError("PROGRAM continued beyond its dispatch limit or a complete skip")
        if not steps:
            owner.acknowledge(control, journal)
            if record:
                record(log_generation=owner.generation, log_state=owner.state)
        steps.append(dict(reply=control, reads=reads, writes=writes))
        if intent and (delta[1] or not active):
            observed = dict(request=int(control["req"]), transfer=bool(delta[1]), status=status,
                            detail=int(control["detail"]), next_poll_at=next_due)
            entry = dict(entry, writes=[*entry["writes"][:-1], dict(intent, observed=observed)])
            check(entry)
            intent = None
        if not active:
            break
        due = next_due

    owner.prepare(visit, phase, journal, "result", session.last_request + 1)
    taken = await session._bounded(_take, session, token)
    if await _counts(session, target, owner.general_calls) != (reads, writes):
        raise ProtocolError("PROGRAM retrieval caused traffic")
    end = taken.terminal
    _result_fields(taken, targets)
    op = taken.rows[0]
    if "write_refused_detail" in op and (not eligible or delta != (0, 0)):
        raise ProtocolError("refusal outside a possible PROGRAM write")
    plan = _check_result(taken, control, owner.model, targets, before, events, variable=True)
    shutdown_reads = _read_effects(taken.rows, events)
    if len(taken.rows) > 1 and (int(taken.rows[1]["at"]) - int(capture.rows[-1]["at"])) & 0x80000000:
        raise ProtocolError("PROGRAM job predates its preimage")
    if status == "OK":
        ticks = [int(row["at"]) for row in taken.rows[1:]]
        if plan["issued"]:
            ticks.append(int(end["last_possible_write_ms"]))
        ticks.append(int(op["last_at"]))
        if sum((b - a) & U32_MAX for a, b in zip(ticks, ticks[1:])) >= timeout_ms:
            raise ProtocolError("successful PROGRAM observations exceed job deadline")
    history = _terminal_history(taken, targets, plan)
    if owner.reset:
        history.update(result_reads=reads, result_writes=writes)
    if history["issued"]:
        _check_write_wait(history, history["originals"][-1]["at_ms"])
    history["last_read_ms"] = int(op["last_at"]) if "last_at" in op else None
    history["observed_flags"] = int(op["observed_flags"])
    history["shutdown_reads"] = shutdown_reads
    history["preimage_alerts"] = {k: capture.terminal[k] for k in _ALERT_FIELDS.split()}
    check(dict(entry, terminal=history))
    owner.acknowledge(end, journal)
    return dict(admission=admission, steps=steps, result=asdict(taken), plan=plan, journal=journal,
                visit=visit, log_generation=owner.generation, log_state=owner.state)


@asynccontextmanager
async def _program(args, transcript, *, witness, record=None):
    """Keep the original stream available for a separate witnessed verification."""
    args = deepcopy(args)
    if type(args.job_timeout_ms) is not int or not 1 <= args.job_timeout_ms <= 0x7fffffff:
        raise serial.Blocked("invalid PROGRAM job deadline")
    async with _reservation(args, transcript, witness=witness, dispatch=True, record=record) as admitted:
        session, owner, visit, capture, evidence = admitted
        job = await _dispatch(session, owner, visit, capture.capture, args.job_timeout_ms,
                              original=evidence["before"], record=record)
        yield session, owner, dict(evidence, preimage=asdict(capture), **job)


_ALERT_FIELDS = ("pending_high pending_low alert_loss mixed therm_high last_config_at last_config_source "
                 "first_source first_mode first_generation first_at")


def _check_write_wait(history, before):
    # The unlock and first word may share a tick. Each subsequent
    # location requires a full programming wait after the previous one.
    minimum = 8 * max(0, history["issued"].bit_count() - 1)
    if not minimum <= ((history["last_possible_write_ms"] - before) & U32_MAX) <= 0x7fffffff:
        raise ProtocolError("PROGRAM write precedes required waits")


def _preserved_alerts(previous, current):
    """Neither verification nor power-on capture consumes the driver's retained events."""
    for key in ("pending_high", "pending_low", "mixed", "alert_loss"):
        if previous[key] == "1":
            expect(current, **{key: 1})
    if "1" in (previous["pending_high"], previous["pending_low"]):
        expect(current, **{k: previous[k] for k in ("first_source", "first_mode", "first_generation", "first_at")})


def _check_reload(reply, model, target, history, reads, restarted, *, reset=False):
    """Check the wire evidence before Owner checks the release, masks and stored words."""
    end = reply.terminal
    if len(reply.rows) != 2 or end["status"] not in ("OK", "CONFIG_MISMATCH"):
        # A partial prefix stays in the raw transcript. The controller may
        # already have advanced, so never retry or clear the outstanding intent.
        raise ProtocolError("incomplete PROGRAM reload")
    plan, alerts = reply.rows
    unlock = history["unlock"]
    expected = dict(original_id=target, provenance="UNKNOWN", awaiting_reload=1,
                    power_cycle_required=int(history["power_cycle_required"]),
                    unlock_status=unlock["status"], unlock_detail=unlock["detail"],
                    last_possible_write_ms=history["last_possible_write_ms"])
    expected.update({k: history[k] for k in ("selected", "issued", "failed", "completed", "skipped", "ambiguous")})
    expected.update({"target_" + p: word for p, word in history["words"].items()})
    if set(plan) != {*ENVELOPE, *expected} or set(alerts) != {*ENVELOPE, *_ALERT_FIELDS.split()}:
        raise ProtocolError("unexpected PROGRAM reload rows")
    expect(plan, **expected)
    issued = history["issued"]
    pointers = [p for p in range(1, 9) if issued & (1 << p)]
    correlation = "reset_req" if reset else "idle_req"
    _fields(end, f"token {correlation} raw group compatible revision guard_raw guard_at failed_ptr checked mismatched "
            "reloaded_locked eeprom_unsafe route_may_clear log_generation log_state " +
            " ".join(f"readback_{p}" for p in pointers))
    expect(end, id=target, raw=target, route_may_clear=0xe000 if issued & 2 else 0)
    identity_fields(end, model)
    # One ID, a locked guard (possibly preceded by BUSY), then one read
    # per issued location. OperationBudget caps the whole call at 256.
    extra = reads - 2 - len(pointers)
    if extra < 0 or reads > 256:
        raise ProtocolError("unexpected PROGRAM reload traffic")
    guard = integer(end, "guard_at", 0, U32_MAX)
    # A fresh S3 reports milliseconds since this boot. Never subtract
    # a write or observation from the saved controller's clock epoch.
    last = 0
    previous = {}
    if not restarted:
        last = history["last_read_ms"]
        if last is None:
            last = history["last_possible_write_ms"]
        previous = history["preimage_alerts"]
        _preserved_alerts(previous, alerts)
    # Timed idle, startup and each additional guard wait include
    # one tick for phase. Host delay is outside the driver budgets.
    if not 8 + 4 + 2 * extra <= ((guard - last) & U32_MAX) <= 0x7fffffff:
        raise ProtocolError("PROGRAM reload guard precedes timed waits")
    check_alert_history(alerts, 2, programming=True)
    expect(alerts, alert_loss=1)
    raw = None
    if issued & 2:
        tick = integer(alerts, "last_config_at", 0, U32_MAX)
        # Both I2C transfers may complete in one millisecond.
        if ((tick - guard) & U32_MAX) + 4 + 2 * extra >= 1000:
            raise ProtocolError("PROGRAM CONFIG outside reload interval")
        raw = integer(end, "readback_1", 0, 65535)
        check_captured_flags(alerts, dict(at=tick, trust="UNKNOWN"), raw, source=9)
    elif restarted:
        expect(alerts, therm_high="null", last_config_at="null", last_config_source="null")
    else:
        expect(alerts, therm_high="null", last_config_source=9)
        tick = integer(alerts, "last_config_at", 0, U32_MAX)
        original = history["originals"][-1]["at_ms"]
        if (tick - original) & 0x80000000:
            raise ProtocolError("CONFIG read outside PROGRAM shutdown")
        _check_write_wait(history, tick)
    _check_new_flags(previous, alerts, raw, shutdown=None if restarted else history)
    return tick if issued & 2 else guard


def _check_new_flags(previous, current, raw, *, shutdown=None):
    """Bound each new event by shutdown observations and the optional CONFIG read."""
    # A BUSY retry can include THERM flags. The job union limits what
    # shutdown could add, without proving that either event was latched.
    possible = shutdown["observed_flags"] if shutdown else 0
    # Exactly CONFIG and the final guard before unlock prove a single
    # matching shutdown ALERT sample. Its HIGH/LOW bits must be retained.
    definite = possible & 0xc000 if shutdown and shutdown["shutdown_reads"] == 2 else 0
    captured = raw & 0xc000 if raw is not None and not raw & 0x10 else 0
    pending = 0
    for key, mask in (("pending_high", 0x8000), ("pending_low", 0x4000)):
        if current[key] == "1":
            pending |= mask
        if definite & mask:
            expect(current, **{key: 1})
        elif not possible & mask:
            expect(current, **{key: int(previous.get(key) == "1" or bool(captured & mask))})
    # This stream never adopts or initializes a profile. Every retained
    # event therefore has unknown trust and generation zero.
    expect(current, mixed=int(bool(pending)))
    if not pending or previous.get("first_source", "null") != "null":
        return
    expect(current, first_generation=0, first_source=current["last_config_source"])
    first = integer(current, "first_at", 0, U32_MAX)
    if definite:
        expect(current, first_mode=1)
        if raw is None:
            expect(current, first_at=current["last_config_at"])
    elif captured and current["first_at"] == current["last_config_at"]:
        expect(current, first_mode=(0, 1, 0, 2)[(raw >> 10) & 3])
        return
    if not pending & possible or (first - shutdown["originals"][-1]["at_ms"]) & 0x80000000:
        raise ProtocolError("missing PROGRAM alert origin")
    if raw is None and (int(current["last_config_at"]) - first) & 0x80000000:
        raise ProtocolError("first PROGRAM alert follows shutdown")
    _check_write_wait(shutdown, first)


async def _broadcast_reload(session, owner, visit, phase, idle, before, observe, proof):
    """Keep the original boot and one unresolved intent until witnessed readback."""
    journal = visit["journal"]
    token = idle["token"]
    owner.prepare_reset(visit["id"], phase, journal, session.last_request + 1, idle, before)
    reply = (await session._bounded(session._request, "program-reset", token, idle["req"], "75",
                                    "same-target", "exclusive", "sole-alias", "confirm-general-call-reset")).terminal
    _fields(reply, "token participants idle_req attempted aggregate_ack transfer_status transfer_detail "
            "log_generation log_state")
    after = await _snapshot(session, idle["id"], owner.general_calls + 1)
    reset = owner.confirm_reset(reply, after, journal)
    proof["reset"] = reset
    with owner._locked():
        owner._load()
        owner.verify()
        witness = await session._bounded(observe, reset_request(owner.unit, reset))
    owner.prepare_reset_release(journal, session.last_request + 1, witness)
    proof["witness"] = witness
    return reply["req"], "witnessed-general-call"


async def _reload(session, owner, visit, phase, counts, observe, proof):
    journal = visit["journal"]
    entry = journal[phase]
    history = entry["terminal"]
    target = visit["before"]["15"]
    token = str(history["result_request"] if owner.finish_only else entry["token"])
    cached = "null" if owner.finish_only else target
    if owner.reset and (owner.finish_only or history["power_cycle_required"]):
        raise serial.Blocked("PROGRAM result cannot use general-call reload")
    idle = (await session._bounded(session._request, "program-idle", token,
                                   "same-target", "exclusive", "sole-alias")).terminal
    _fields(idle, "token idle_verified")
    expect(idle, token=token, id=cached, status="OK", detail=0, idle_verified=1)
    baseline = counts[0] + 1, counts[1]
    before = await _snapshot(session, cached, owner.general_calls)
    if (int(before["reads"]), int(before["data_writes"])) != baseline:
        raise ProtocolError("unexpected PROGRAM idle traffic")

    if owner.reset:
        request, assertion = await _broadcast_reload(session, owner, visit, phase, idle, before, observe, proof)
    else:
        # Exclude another boot claim during the external power-cycle observation.
        with owner._locked():
            owner._load()
            owner.verify()
            cycle = await session._bounded(observe, cycle_request(owner.unit, idle))
            check_cycle(owner.unit, idle, cycle)
        owner.check_live()
        if await _counts(session, cached) != baseline:
            raise ProtocolError("traffic during external PROGRAM power cycle")
        owner.prepare(visit["id"], phase, journal, "release", session.last_request + 1, idle=idle, witnessed=cycle)
        proof["cycle"] = cycle
        request, assertion = idle["req"], "witnessed-power-cycle"
    reply = await session._bounded(session._request, "program-reload", token, request, assertion, *WITNESS[1:])
    after = await _counts(session, target, owner.general_calls)
    if after[1] != baseline[1]:
        raise ProtocolError("write during PROGRAM reload")
    tick = _check_reload(reply, owner.model, target, history, after[0] - baseline[0], owner.finish_only, reset=owner.reset)
    owner.acknowledge(reply.terminal, journal)
    proof.update(idle=idle, reload=asdict(reply), reads=after[0], writes=after[1])
    return after, tick


def _scan_words(capture, previous):
    """Apply the direct boot's stricter evidence checks after check_power_on."""
    _fields(capture.terminal, "qualified failed_ptr possible_cleared " + _ALERT_FIELDS)
    # S3ProgramConsole invalidates live state immediately after binding.
    # No operation on this stream consumes the resulting possible loss.
    expect(capture.terminal, status="OK", detail=0, alert_loss=1)
    if ((int(capture.rows[-1]["at"]) - int(capture.rows[0]["at"])) & U32_MAX) >= 1000:
        raise ProtocolError("PROGRAM image exceeds the operation budget")
    if previous:
        _preserved_alerts(previous, capture.terminal)
    for index, row in enumerate(capture.rows):
        if set(row) != {*ENVELOPE, "ptr", "reg", "raw", "counts", "at", "cleared", "trust",
                        "generation", "startup_proven"}:
            raise ProtocolError("unexpected PROGRAM capture row")
        # No initialization or adoption on this boot. Only the very first
        # identity read can precede startup proof.
        expect(row, generation=0, startup_proven=int(bool(previous) or index != 0))
    words = {row["ptr"]: int(row["raw"]) for row in capture.rows}
    _check_new_flags(previous, capture.terminal, words["1"])
    return words


async def _capture_image(session, target, counts, tick, previous, calls):
    """Capture on a live boot, carrying forward counters, time and retained flags."""
    capture = await session._bounded(session._request, "power-on-image", *WITNESS)
    reads, writes = await _counts(session, target, calls)
    if writes != counts[1]:
        raise ProtocolError("write during PROGRAM image capture")
    check_power_on(capture, str(target), session.expected.model, reads - counts[0], programming=True)
    expect(capture.terminal, id=target)
    words = _scan_words(capture, previous)
    first = int(capture.rows[0]["at"])
    if (first - tick) & 0x80000000:
        raise ProtocolError("invalid PROGRAM image timestamps")
    return words, capture, (reads, writes)


async def _finish(session, owner, *, power_cycle, reset_witness=None, record=None):
    """Finish only the current retrieval. A release alone never establishes the postimage."""
    visit, phase = owner.finish_visit()
    journal = visit["journal"]
    history = journal[phase]["terminal"]
    proof = dict(visit=visit["id"], phase=phase, journal=journal, verified=False)
    if session.session != owner.session:
        raise ProtocolError("different PROGRAM boot")
    if owner.finish_only:
        if session.last_request or await _counts(session, "null") != (0, 0):
            raise ProtocolError("expected an untouched PENDING boot")
        counts = (0, 0)
    else:
        if session.last_request != history["result_request"] + 1:
            raise ProtocolError("expected the original PROGRAM retrieval counters")
        counts = session._last_counts["reads"], session._last_counts["data_writes"]
    matched = True
    if owner.state == "PENDING":
        observe = reset_witness if owner.reset else power_cycle
        if not callable(observe):
            raise serial.Blocked("external PROGRAM reload witness required")
        try:
            counts, tick = await _reload(session, owner, visit, phase, counts, observe, proof)
        finally:
            # Preserve a confirmed reset even if the observer or readback fails.
            if record and ("reset" in proof or "reload" in proof):
                key = "finish" if phase == "program" or owner.finish_only else "restore_finish"
                record(log_generation=owner.generation, log_state=owner.state, **{key: proof})
        # A complete locked mismatch still permits a read-only postimage.
        # Preserve both charges and the failed verdict even if that scan matches.
        matched = proof["reload"]["terminal"]["status"] == "OK"
    elif history["status"] == "OK" and history["skipped"] == history["selected"]:
        # No unlock or writes. The original boot witness is still valid.
        tick = history["last_read_ms"]
    else:
        return proof

    previous = proof["reload"]["rows"][1] if "reload" in proof else history["preimage_alerts"]
    after, capture, counts = await _capture_image(session, visit["before"]["15"], counts, tick, previous,
                                                 owner.general_calls)
    proof.update(capture=asdict(capture), reads=counts[0], writes=counts[1])
    args = owner.path, owner.grant, visit["id"]
    if history["issued"]:
        post = budget.trace_words(owner.model, after)
        entry = journal[phase]
        writes = [dict(w, after=post) if w["kind"] == "location" and w["observed"]["transfer"]
                  else w for w in entry["writes"]]
        update = {**journal, phase: dict(entry, writes=writes)}
        budget.check_reservation(*args, visit["before"], journal=journal, update=update, owner=owner,
                                 program=visit["program"], before_restore=visit["before_restore"])
        journal.update(update)
    if matched and history["status"] == "OK":
        masks = {k: history[k] for k in ("issued", "skipped", "ambiguous", "failed")}
        result = budget.reconcile(*args, phase, after=after, journal=journal, owner=owner, **masks)
        proof.update(result=result, verified=result["verified"])
    return proof


async def program_and_restore(args, transcript, *, witness, power_cycle, reset_witness=None, record=None):
    """Run both reserved jobs on one exclusive boot. Only verified restoration closes the visit."""
    args = deepcopy(args)
    # Equal selections can only skip, since reservation checks the original
    # stored values against every restoration target before admitting a job.
    if args.reload == "general-call-reset":
        if power_cycle is not None or (not callable(reset_witness) and args.program_words != args.restore_words):
            raise serial.Blocked("PROGRAM reset requires an independent general-call witness only")
    elif reset_witness is not None or (not callable(power_cycle) and args.program_words != args.restore_words):
        raise serial.Blocked("external PROGRAM power-cycle witness required")
    async with _program(args, transcript, witness=witness, record=record) as (session, owner, evidence):
        if record:
            record(**evidence)
        finish = await _finish(session, owner, power_cycle=power_cycle, reset_witness=reset_witness, record=record)
        evidence.update(finish=finish, closed=False, log_generation=owner.generation, log_state=owner.state)
        if record:
            record(**evidence)
        if not finish["verified"]:
            return evidence

        # Do not reuse the postimage as permission for the second job.
        # Keep both holds until a new full scan matches the verified image.
        original = evidence["before"]
        visit = evidence["visit"]
        journal = finish["journal"]
        budget.check_reservation(owner.path, owner.grant, visit, original, program=finish["result"],
                                 journal=journal, owner=owner)
        last = finish["capture"]
        fresh, capture, counts = await _capture_image(session, original["15"], (finish["reads"], finish["writes"]),
                                                       int(last["rows"][-1]["at"]), last["terminal"], owner.general_calls)
        budget.begin_restore(owner.path, owner.grant, visit, fresh, journal=journal, owner=owner)
        evidence["restore_preimage"] = dict(capture=asdict(capture), reads=counts[0], writes=counts[1])
        if record:
            record(restore_preimage=evidence["restore_preimage"])
        restore = await _dispatch(session, owner, visit, capture, args.job_timeout_ms, original=original,
                                  finish=finish, record=record)
        if record:
            record(restoration=restore, log_generation=owner.generation, log_state=owner.state)
        restored = await _finish(session, owner, power_cycle=power_cycle, reset_witness=reset_witness, record=record)
        evidence.update(restoration=restore, restore_finish=restored, closed=restored["verified"],
                        log_generation=owner.generation, log_state=owner.state)
        return evidence


async def finish_pending(args, transcript, *, power_cycle, record=None):
    """Verify a saved result on a fresh boot. Never admit a new job on this stream."""
    args = _with_capture(args, WITNESS)
    if not callable(power_cycle):
        raise serial.Blocked("external PROGRAM power-cycle witness required")
    async with _admitted(args, transcript, mode="program-finish", record=record) as (session, owner, evidence):
        if record:
            visit, phase = owner.finish_visit()
            record(visit=visit["id"], phase=phase, saved=visit["journal"])
        proof = await _finish(session, owner, power_cycle=power_cycle, record=record)
        return dict(evidence, finish=proof, log_generation=owner.generation, log_state=owner.state)
