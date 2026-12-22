"""Check a witnessed power-on scan and independently compare selected stored settings."""

from hil_tmp11x_adoption import candidate_settings, packed_config
from hil_tmp11x_observations import (
    TMP116_MODELS, TRANSPORT_ERRORS, check_alert_history, check_captured_flags, decode_id,
    expect, register_names, register_word,
)
from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer

WITNESS = ("witnessed-reload", "same-target", "stable-power", "exclusive", "no-writes")
POINTERS = (15, 4, 1, 2, 3, 5, 6, 7, 8)


def validate_power_on(model, witness, compare):
    if tuple(witness) != WITNESS:
        raise ValueError("power-on-image requires " + " ".join(WITNESS))
    if compare is None:
        return None
    if len(compare) != 10 or not isinstance(compare[0], str):
        raise ValueError("compare-defaults needs a field mask and a complete profile")
    fields = integer({"fields": compare[0]}, "fields", 1, 15)
    candidate = candidate_settings(model, compare[1:])
    if fields & 8 and (model in TMP116_MODELS or candidate["managed_offset"] == "null"):
        raise ValueError("selected OFFSET needs a capable model and a managed target")
    return fields, candidate


def check_reload_config(raw):
    """Check the reload witness before masking out live CONFIG bits."""
    if raw & 0x1000:
        raise ProtocolError("busy CONFIG cannot verify stored bits")
    if raw & 0x0c00 == 0x0c00:
        raise ProtocolError("one-shot MOD contradicts witnessed reload")


def check_power_on(reply, prior_id, model, reads, *, programming=False):
    rows, end = reply.rows, reply.terminal
    n, status = len(rows), end["status"]
    if not n:
        expect(end, id=prior_id)
        if status == "BUSY" and "qualified" not in end and not reads:
            return  # CLI ownership refusal before the driver call.
    if n > len(POINTERS) or reads not in (n, n + 1):
        raise ProtocolError("power-on read count disagrees with prefix")
    expect(end, qualified=int(status == "OK"))
    check_alert_history(end, 2, programming=programming)
    names = register_names(model)
    words = {}
    ticks = []
    for ptr, row in zip(POINTERS, rows):
        words[ptr] = register_word(row, ptr, names[ptr])
        ticks.append(integer(row, "at", 0, U32_MAX))
        expect(row, trust="UNKNOWN", generation=rows[0]["generation"])
        if ptr != 15:
            expect(row, startup_proven=1)
    if 1 in words:
        check_captured_flags(end, rows[2], words[1], source=8)

    # A late completed read still has a row. A guard never permits another
    # dispatch after a mismatch, unlocked EEPROM or BUSY indication.
    stop = None
    if n:
        expect(end, id=words[15])
        group = "TMP116" if model in TMP116_MODELS else "TMP117_LIKE"
        if decode_id(words[15])[0] != group:
            stop = (15, "IDENTITY_MISMATCH")
        elif prior_id != "null" and prior_id != end["id"]:
            stop = (15, "INVALID_CONFIG")
        elif words.get(4, 0) & 0x8000:
            stop = (4, "EEPROM_UNSAFE")
        elif words.get(4, 0) & 0x4000:
            stop = (4, "MEASUREMENT_NOT_READY")
        elif words.get(1, 0) & 0x1000:
            stop = (1, "MEASUREMENT_NOT_READY")
        elif words.get(1, 0) & 0x0c00 == 0x0c00:
            stop = (1, "INVALID_CONFIG")

    failed = "null"
    if stop:
        failed, reason = stop
        if POINTERS[n - 1] != failed or reads != n or status not in (reason, "OPERATION_TIMEOUT"):
            if failed == 1:
                check_reload_config(words[1])
            raise ProtocolError("power-on guard contradicts capture")
        if status == "IDENTITY_MISMATCH":
            expect(end, detail=words[15])
    elif status == "OK":
        if n != len(POINTERS) or reads != n:
            raise ProtocolError("incomplete power-on image")
        # A successful scan fits a single bounded interval, even across wrap.
        gaps = [(later - earlier) & U32_MAX for earlier, later in zip(ticks, ticks[1:])]
        if sum(gaps) > 0x7fffffff:
            raise ProtocolError("power-on timestamps exceed a bounded operation")
        # The 3 ms startup wait includes at least one tick for unknown phase.
        if rows[0]["startup_proven"] == "0" and gaps[0] < 4:
            raise ProtocolError("power-on guard precedes startup proof")
    elif status == "OPERATION_TIMEOUT" and n and reads == n and end.get("failed_ptr") == rows[-1]["ptr"]:
        failed = POINTERS[n - 1]
    elif n < len(POINTERS) and status in TRANSPORT_ERRORS | {"OPERATION_TIMEOUT", "WORK_LIMIT"}:
        failed = POINTERS[n]
        if (status in TRANSPORT_ERRORS and reads != n + 1) or (status == "WORK_LIMIT" and reads != n):
            raise ProtocolError("missing or unexpected power-on transfer")
    elif reads or status not in {"INVALID_CONFIG", "NOT_BOUND", "CLOCK_REQUIRED", "EEPROM_UNSAFE"}:
        raise ProtocolError("unexpected power-on image refusal")
    loss = failed == 1 and reads > n
    expect(end, failed_ptr=failed, possible_cleared=0xe000 if loss else 0)
    if loss:
        expect(end, alert_loss=1)


def check_comparison(end, capture, fields, candidate):
    expect(end, id=capture.terminal["id"], image_req=capture.terminal["req"], selected_fields=fields)
    if end["status"] == "RESULT_NOT_AVAILABLE":
        expect(end, matching_fields=0)
        return
    expect(end, status="OK")
    words = {int(row["ptr"]): int(row["raw"]) for row in capture.rows}
    matching = int((words[1] & 0x07fc) == packed_config(candidate))
    for bit, ptr, key in ((2, 3, "low_counts"), (4, 2, "high_counts"), (8, 7, "managed_offset")):
        if fields & bit and words[ptr] == (candidate[key] & 0xffff):
            matching |= bit
    expect(end, matching_fields=matching & fields)
