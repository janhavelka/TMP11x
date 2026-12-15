"""Exclusive S3 PROGRAM admission, reservation and manual dispatch. No CLI or enrollment path."""

from contextlib import asynccontextmanager, closing
from copy import deepcopy
from dataclasses import asdict
import math

from check_fixture_flash import check_program_files
import hil_tmp11x_budget as budget
from hil_tmp11x_images import _verified_application
from hil_tmp11x_observations import TRANSPORT_ERRORS, expect, nullable_integer, shadow_pointers
from hil_tmp11x_owner import Owner
from hil_tmp11x_power_on import validate_power_on
from hil_tmp11x_program import _check_result, _order, _selection, _terminal_history, _write_intent
from hil_tmp11x_protocol import ENVELOPE, ProtocolError, U32_MAX, integer
from hil_tmp11x_restoration import encoded
from hil_tmp11x_runner import ExpectedTarget, ObservationSession
import hil_tmp11x_serial as serial


def _image(args):
    row, image, inventory_sha = _verified_application(args, serial.INVENTORY)
    if row["profile"] != "program" or row["protocol"] != 2:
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
async def _admitted(args, transcript, *, mode="program-boot"):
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
    targets, restore, _ = budget.check_plan(grant["scope"])
    for words in (targets, restore):
        _selection(args.model, words, args.acknowledge_traceability_loss)
    image = _image(args)
    expected = ExpectedTarget(args.library, image["source"], image["elf_sha256"],
                              image["target"], args.model, args.address, protocol=2)

    wire = None
    authority = encoded(grant)

    def verify():
        if encoded(_grant(args)) != authority or _image(args) != image:
            raise serial.Blocked("PROGRAM authority or archive changed")
        if wire is not None:
            _quiet(wire)
        return image["flash_sha256"]

    owner = Owner(args.ledger, grant, checkpoint=args.checkpoint, verify=verify)
    if mode != "program-boot" and not owner.can_reserve():
        raise serial.Blocked("need a clean boot with space for both sessions")
    with closing(serial.open_port(args, exclusive=True)) as port:
        limit = {"program-boot": 128 + 257 + 1024, "program-reserve": 32768, "program-dispatch": serial.LIMIT}
        wire = serial.SerialWire(port, transcript, limit=limit[mode])
        session = ObservationSession(wire, wire, expected, timeout=args.timeout, byte_limit=wire.limit)
        boot = await session._bounded(_exchange, session, owner, verify)
        # Clear the durable claim only after an on-time, correlated R2.
        if not port.is_open:
            raise ProtocolError("lost PROGRAM port before acknowledgement")
        owner.boot(boot)
        wire.before_write = owner.check_live
        try:
            yield session, owner, dict(image=image, grant=grant, boot=boot)
        finally:
            owner.ready = False


async def verify_boot(args, transcript):
    """Verify one previously enrolled controller and close without sending any Q2."""
    async with _admitted(args, transcript) as (_, _, evidence):
        return evidence


@asynccontextmanager
async def _reservation(args, transcript, *, witness, dispatch=False):
    """Hold both charges on the admitted boot. An exit never cancels the hold."""
    witness = list(witness)
    validate_power_on(args.model, witness, None)
    args = deepcopy(args)
    if getattr(args, "power_on_image", None) not in (None, witness):
        raise serial.Blocked("conflicting power-on witness")
    args.power_on_image = witness
    mode = "program-dispatch" if dispatch else "program-reserve"
    async with _admitted(args, transcript, mode=mode) as (session, owner, evidence):
        caps = (await session.observe("caps")).terminal
        size = len(shadow_pointers(owner.model))
        _fields(caps, "offset addressed_reset eeprom_words trace clock_us retained_temp program")
        expect(caps, status="OK", detail=0, id="null", program=1, retained_temp=0, trace=1, clock_us=1, eeprom_words=size,
               offset=int(size == 3), addressed_reset=int(size == 3))
        manual = await session._bounded(session._request, "job", "auto", "0")
        _fields(manual.terminal, "auto")
        expect(manual.terminal, status="OK", detail=0, id="null", auto=0)

        capture = await session.run_power_on_image(*witness, fresh=True)
        if not capture.ok:
            raise ProtocolError("incomplete PROGRAM preimage")
        before = {row["ptr"]: int(row["raw"]) for row in capture.capture.rows}
        visit = budget.reserve(owner.path, owner.grant, before, journaled=True, owner=owner)
        yield session, owner, visit, capture, evidence


def _fields(end, names):
    fields = {*ENVELOPE, "status", "detail", "rows", *names.split()}
    if end["status"] not in ("OK", "IN_PROGRESS"):
        fields.add("reason")
    if set(end) != fields:
        raise ProtocolError("unexpected PROGRAM terminal fields")


async def _counts(session, target):
    reply = await session._bounded(session._request, "xfer")
    end = reply.terminal
    _fields(end, "pointer_writes data_writes reads retained_reads mux_writes saturated")
    expect(end, status="OK", detail=0, id=target, mux_writes=0, retained_reads=0)
    if session._counter_error:
        raise ProtocolError(session._counter_error)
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
        return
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
    expect(op, last_cleared=cleared, last_startup_proven=1)
    if pointer == 1 and (raw & 0xe000 & ~int(op["observed_flags"]) or cleared & ~int(op["cleared"])):
        raise ProtocolError("missing PROGRAM flags")


async def _take(session, token):
    return await session._request("job", "result", token, program_result=True)


async def _dispatch(session, owner, visit, capture, timeout_ms):
    """Take one result. Never restart, release a charge or infer a reload here."""
    scope = owner.grant["scope"]
    targets = budget.check_plan(scope)[0]
    before = {row["ptr"]: int(row["raw"]) for row in capture.capture.rows}
    target = before["15"]
    order, pending = _order(owner.model, targets, before)
    selection = _selection(owner.model, targets, len(order) > 2)
    journal = {}

    def check(entry=None):
        update = None if entry is None else dict(program=entry)
        budget.check_reservation(owner.path, owner.grant, visit, before, journal=journal, update=update, owner=owner)
        if update is not None:
            journal.update(update)

    check()
    start = await session._bounded(session._request, "job", "start", "program", str(timeout_ms), *selection)
    admission = start.terminal
    _fields(admission, "token kind read_kind")
    # First job on a fresh direct boot, following only the five capture requests.
    expect(admission, req=6, status="OK", detail=0, id=target, kind="PROGRAM", read_kind="null", token=1)
    token = admission["token"]
    reads, writes = await _counts(session, target)
    expect(capture.after_capture, reads=reads, data_writes=writes)
    entry = dict(session=admission["session"], token=int(token), admission_request=int(admission["req"]),
                 timeout_ms=timeout_ms, writes=[], terminal=None)
    check(entry)
    owner.prepare(visit, "program", journal, "poll", session.last_request + 1)

    events, steps = "", []
    due = intent = None
    while True:
        # ProgramSteps::dispatch permits one transfer. After shutdown it
        # requires CONFIG and a guard, then at least one read after unlock
        # and each location. A wait can elapse before the step is reported.
        # Cover the next write from its earliest possible poll through any
        # further BUSY reads. Never count those reads as a new location.
        since = len(events.rsplit("W", 1)[-1])
        minimum = len(order) if not writes else (2 if writes == 1 else 1)
        # A stale wait hint must never suppress a durable intent.
        possible = bool(pending) and writes < 2 + len(pending) and since >= minimum
        eligible = possible and due is None
        if possible and intent is None:
            intent = _write_intent(session, writes, pending, targets, before, len(steps) + 1, reads, writes)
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
        counts = await _counts(session, target)
        delta = counts[0] - reads, counts[1] - writes
        if delta == (0, 1):
            if not eligible or (writes < 2 and next_due is not None):
                raise ProtocolError("unexpected PROGRAM write")
            events += "W"
        elif delta == (1, 0):
            if not writes and (since >= minimum or next_due is not None):
                raise ProtocolError("unexpected PROGRAM original scan")
            events += "R"
        elif delta != (0, 0) or (active and (due is None or next_due != due)) or status == "OK":
            raise ProtocolError("unexpected PROGRAM poll counters")
        if status == "I2C_NOT_STARTED" and (not eligible or delta != (0, 0)):
            raise ProtocolError("unexpected PROGRAM refusal")
        reads, writes = counts
        expect(control, write_possible=int(writes > 0))
        if active and (len(events) >= 256 or (not pending and len(events) == len(order))):
            raise ProtocolError("PROGRAM continued beyond its dispatch limit or a complete skip")
        if not steps:
            owner.acknowledge(control, journal)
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

    owner.prepare(visit, "program", journal, "result", session.last_request + 1)
    taken = await session._bounded(_take, session, token)
    if await _counts(session, target) != (reads, writes):
        raise ProtocolError("PROGRAM retrieval caused traffic")
    end = taken.terminal
    _result_fields(taken, targets)
    op = taken.rows[0]
    if "write_refused_detail" in op and (not eligible or delta != (0, 0)):
        raise ProtocolError("refusal outside a possible PROGRAM write")
    plan = _check_result(taken, control, owner.model, targets, before, events, variable=True)
    _read_effects(taken.rows, events)
    if status == "OK":
        ticks = [int(row["at"]) for row in taken.rows[1:]]
        if plan["issued"]:
            ticks.append(int(end["last_possible_write_ms"]))
        ticks.append(int(op["last_at"]))
        if sum((b - a) & U32_MAX for a, b in zip(ticks, ticks[1:])) >= timeout_ms:
            raise ProtocolError("successful PROGRAM observations exceed job deadline")
    check(dict(entry, terminal=_terminal_history(taken, targets, plan)))
    owner.acknowledge(end, journal)
    return dict(admission=admission, steps=steps, result=asdict(taken), plan=plan, journal=journal,
                visit=visit, preimage=asdict(capture), log_generation=owner.generation, log_state=owner.state)


@asynccontextmanager
async def _program(args, transcript, *, witness):
    """Keep the original stream available for a separate witnessed verification."""
    args = deepcopy(args)
    if type(args.job_timeout_ms) is not int or not 1 <= args.job_timeout_ms <= 0x7fffffff:
        raise serial.Blocked("invalid PROGRAM job deadline")
    async with _reservation(args, transcript, witness=witness, dispatch=True) as admitted:
        session, owner, visit, capture, evidence = admitted
        job = await _dispatch(session, owner, visit, capture, args.job_timeout_ms)
        yield session, owner, dict(evidence, **job)
