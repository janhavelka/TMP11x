"""A single locked shadow write with a separately captured preimage and readback."""

from dataclasses import asdict

from hil_tmp11x_observations import (
    TRANSPORT_ERRORS, check_scan, expect, identity_fields, nullable_integer, shadow_pointers,
)
from hil_tmp11x_protocol import MODELS, ProtocolError, U32_MAX, integer


def validate_scratch(model, args):
    if model not in MODELS or len(args) != 3 or args[2] != "acknowledge-traceability-loss":
        raise ValueError("scratch-write requires a model and INDEX RAW acknowledge-traceability-loss")
    fields = dict(index=args[0], raw=args[1])
    return integer(fields, "index", 1, len(shadow_pointers(model))), integer(fields, "raw", 0, 65535)


def _check_times(rows, previous=None):
    for row in rows:
        at = integer(row, "at", 0, U32_MAX)
        if previous is not None and ((at - previous) & U32_MAX) > 0x7fffffff:
            raise ProtocolError("scratch observations out of time order")
        previous = at
    return previous


def _check_issue(reply, model, selected, raw, original, reads, writes):
    rows, end = reply.rows, reply.terminal
    status = end["status"]
    if status == "BUSY" and not rows and not reads and not writes:
        return
    pointers = shadow_pointers(model)
    order = [15, *pointers, 4]
    n = len(rows)
    if n > len(order) or writes not in (0, 1):
        raise ProtocolError("scratch transfer budget exceeded")
    expect(end, selected_shadow=selected, requested_raw=raw, route_may_clear=0, provenance="UNKNOWN",
           shadows=min(len(pointers), max(0, n - 1)), attempted=writes, write_attempts=writes, write_possible=writes)
    for pointer, row in zip(order, rows):
        expect(row, ptr=pointer)
        word = integer(row, "raw", 0, 65535)
        if pointer == 15:
            expect(row, reg="DEVICE_ID", compatible=1)
            identity_fields(row, model)
        elif pointer == 4:
            expect(row, reg="EEPROM_UL", unlocked=word >> 15, busy=word >> 14 & 1)
        else:
            index = pointers.index(pointer)
            expect(row, reg="SHADOW", shadow=index + 1, raw=original[index])
    failed = nullable_integer(end, "failed_ptr", 4, 15)
    transfer = end.get("transfer_status")
    if transfer == "null":
        expect(end, transfer_detail="null")
        if writes or status == "OK" or not n <= reads <= min(n + 1, len(order)):
            raise ProtocolError("scratch refusal disagrees with transfer counts")
        if status in TRANSPORT_ERRORS:
            if reads != n + 1 or failed != order[n]:
                raise ProtocolError("scratch failed read differs from prefix")
        elif status in ("EEPROM_UNSAFE", "MEASUREMENT_NOT_READY") and n:
            mask = 0x8000 if status == "EEPROM_UNSAFE" else 0x4000
            if n != len(order) or failed != 4 or not int(rows[-1]["raw"]) & mask:
                raise ProtocolError("scratch refusal lacks a failed guard")
        elif status not in {"OPERATION_TIMEOUT", "INVALID_CONFIG", "EEPROM_UNSAFE", "CLOCK_REQUIRED",
                            "WORK_LIMIT", "UNSUPPORTED"}:
            raise ProtocolError("unexpected scratch admission result")
        return
    if n != len(order) or reads != n or failed is not None or int(rows[-1]["raw"]) & 0xc000:
        raise ProtocolError("scratch dispatch without complete locked, idle guard")
    detail = integer(end, "transfer_detail", -(1 << 31), (1 << 31) - 1)
    if transfer not in TRANSPORT_ERRORS | {"OK", "I2C_NOT_STARTED"} or writes != int(transfer != "I2C_NOT_STARTED"):
        raise ProtocolError("scratch dispatch disagrees with callback")
    if status != "OPERATION_TIMEOUT":
        expect(end, status=transfer, detail=detail)


async def run_scratch(session, arguments, *, bus_hz, address_mask, verify_scope, save_preimage):
    """Keep the caller's exclusive ownership through readback. Never replay a write."""
    if not session.session or session.expected.protocol != 2:
        raise ValueError("scratch-write requires a connected protocol 2 session")
    selected, raw = validate_scratch(session.expected.model, arguments)
    return await session._bounded(_issue, session, tuple(arguments), selected, raw, bus_hz, address_mask,
                                  verify_scope, save_preimage)


async def _issue(session, arguments, selected, raw, bus_hz, address_mask, verify_scope, save_preimage):
    model = session.expected.model
    target = session._last_reported_id

    async def query(command, **fields):
        end = (await session._request(command)).terminal
        expect(end, status="OK", id=target, **fields)
        if session._counter_error:
            raise ProtocolError(session._counter_error)
        return end

    async def scan(previous, writes):
        nonlocal target
        if not verify_scope():
            raise ProtocolError("scratch observation scope denied")
        reply = await session._request("unique-id")
        low, high = check_scan(reply, target, model, protocol=2)
        if target != "null":
            expect(reply.terminal, id=target)
        target = reply.terminal["id"]
        counts = await query("xfer", data_writes=writes, mux_writes=0)
        if not low <= int(counts["reads"]) - int(previous["reads"]) <= high:
            raise ProtocolError("shadow scan disagrees with read counters")
        return reply, counts

    await query("version")
    bus = await query("bus", bus_hz=bus_hz, authorized_mask=address_mask)
    size = len(shadow_pointers(model))
    caps = await query("caps", scratch_write=1, retained_temp=0, eeprom_words=size,
                       offset=int(size == 3), addressed_reset=int(size == 3))
    if {"program", "program_reset", "general_call_reset", "alert_response"} & caps.keys():
        raise ProtocolError("unexpected scratch image capabilities")
    await query("jobs", state="FREE", token="null")
    initial = await query("xfer", mux_writes=0)
    prior = int(initial["data_writes"])
    pre, before = await scan(initial, prior)
    evidence = dict(ok=False, bus=bus, initial=initial, preimage=asdict(pre), before=before)
    tick = _check_times(pre.rows)
    if pre.terminal["status"] != "OK" or int(pre.rows[1]["raw"]) & 0xc000:
        evidence["error"] = "incomplete or unsafe scratch preimage"
        return evidence
    original = [int(row["raw"]) for row in pre.rows[2:]]
    session.require_mutation_capacity(reads=2 * len(pre.rows), rows=2 * len(pre.rows))
    # The disposable native fixture keeps its copy in the result. Physical
    # sessions must finish saving the complete prefix before checking scope.
    if save_preimage is None:
        if session.expected.target != "native":
            raise ProtocolError("scratch preimage storage required")
    elif save_preimage(evidence) is False:
        raise ProtocolError("scratch preimage was not saved")
    if not verify_scope():
        raise ProtocolError("scratch mutation scope denied")
    reply = await session._request("scratch-write", *arguments)
    evidence["issue"] = asdict(reply)
    expect(reply.terminal, id=target)
    after = await query("xfer", mux_writes=0)
    evidence["after"] = after
    writes = int(after["data_writes"]) - prior
    tick = _check_times(reply.rows, tick)
    _check_issue(reply, model, selected, raw, original, int(after["reads"]) - int(before["reads"]), writes)
    if writes:
        post, final = await scan(after, prior + 1)
        evidence.update(postimage=asdict(post), final=final)
        _check_times(post.rows, tick)
        expected = original.copy()
        expected[selected - 1] = raw
        observed = [int(row["raw"]) for row in post.rows[2:]]
        evidence["readback_match"] = (post.terminal["status"] == "OK" and not int(post.rows[1]["raw"]) & 0xc000
                                      and observed == expected)
    evidence["ok"] = reply.terminal["status"] == "OK" and evidence.get("readback_match", False)
    if not evidence["ok"]:
        evidence["error"] = ("scratch-write returned " + reply.terminal["status"] if reply.terminal["status"] != "OK"
                             else "incomplete, unsafe or mismatched scratch readback")
    return evidence
