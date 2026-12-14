"""Verify the explicit v2 candidate and the driver's live adoption evidence."""

from hil_tmp11x_observations import TMP116_MODELS, TRANSPORT_ERRORS, decode_id, expect, nullable_integer
from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer
from hil_tmp11x_trial import AVERAGING, COMPARATORS, MODES, PINS, POLARITIES

ADMISSION_ERRORS = {"INVALID_PARAM", "INVALID_CONFIG", "NOT_BOUND", "UNSUPPORTED", "CLOCK_REQUIRED",
                    "BUSY", "CONFIG_DIRTY", "EEPROM_UNSAFE", "WORK_LIMIT"}


def candidate_settings(model, profile):
    if len(profile) != 9 or not all(isinstance(token, str) for token in profile):
        raise ValueError("profile needs mode cycle samples low high comparator polarity pin offset")
    mode, cycle, avg, low, high, comparator, polarity, pin, offset = profile
    counts = {"low": low, "high": high, "offset": offset}
    for token, choices in ((mode, MODES), (avg, AVERAGING), (comparator, COMPARATORS),
                           (polarity, POLARITIES), (pin, PINS)):
        if token not in choices:
            raise ValueError(f"invalid profile selector, expected one of {', '.join(choices)}")
    settings = dict(mode=MODES.index(mode), cycle=integer({"cycle": cycle}, "cycle", 0, 7),
                    avg_code=AVERAGING.index(avg), alert_mode=COMPARATORS.index(comparator),
                    polarity=POLARITIES.index(polarity), pin=PINS.index(pin),
                    low_counts=integer(counts, "low", -32768, 32767),
                    high_counts=integer(counts, "high", -32768, 32767), managed_offset="null")
    if comparator == "therm" and settings["low_counts"] > settings["high_counts"]:
        raise ValueError("THERM low limit exceeds high limit")
    if offset != "unmanaged":
        if model in TMP116_MODELS:
            raise ValueError("TMP116/N has no hardware offset")
        settings["managed_offset"] = integer(counts, "offset", -32768, 32767)
    return settings


def packed_config(candidate):
    return (candidate["mode"] << 10 | candidate["cycle"] << 7 | candidate["avg_code"] << 5 |
            candidate["alert_mode"] << 4 | candidate["polarity"] << 3 | candidate["pin"] << 2)


def check_adoption(end, op, status, model, candidate, reads):
    """Check the ordered prefix even if a job was cancelled or a transfer failed."""
    offset = model not in TMP116_MODELS
    success = status == "OK"
    expect(end, live_match=int(success), defaults_match=0)
    failed = nullable_integer(end, "failed_ptr", 1, 15)
    flags = integer(end, "observed_flags", 0, 0xffff)
    loss = integer(end, "possible_loss", 0, 1)
    if flags & ~0xe000 or (loss and failed != 1):
        raise ProtocolError("inconsistent adoption flag evidence")
    words = {}
    for ptr, key in ((1, "config"), (2, "high"), (3, "low"), (7, "offset")):
        raw = nullable_integer(end, key + "_raw", 0, 65535)
        at = nullable_integer(end, key + "_at", 0, U32_MAX)
        if (raw is None) != (at is None):
            raise ProtocolError("adoption word and clock evidence disagree")
        if raw is not None:
            words[ptr] = raw
    order = [1, 2, 3, 7] if offset else [1, 2, 3]
    if list(words) != order[:len(words)] or (words and reads < 2 + len(words)):
        raise ProtocolError("invalid adoption read prefix")
    if failed is not None and failed not in (15, 4, *order):
        raise ProtocolError("invalid adoption failure pointer")
    if status in ADMISSION_ERRORS - {"EEPROM_UNSAFE", "WORK_LIMIT"} and (reads or failed is not None):
        raise ProtocolError("adoption refusal reported sensor traffic")
    config = words.get(1, 0)
    if status in TRANSPORT_ERRORS:
        if failed is None or loss != (failed == 1) or not reads:
            raise ProtocolError("missing adoption transfer failure evidence")
        # A BUSY CONFIG can be followed by a fresh guard and CONFIG attempt.
        prefix = order[:order.index(failed)] if failed in order else []
        if failed in (4, 1) and config & 0x1000:
            prefix = [1]
        if list(words) != prefix or reads < [15, 4, *order].index(failed) + 1:
            raise ProtocolError("failed register disagrees with adoption prefix")
    if failed == 15 and (reads != 1 or words):
        raise ProtocolError("adoption continued past failed identity")
    if (config & 0xe000) & ~flags or (not words and flags):
        raise ProtocolError("adoption flags disagree with CONFIG")
    if op is not None:
        expect(op, callbacks=reads, write_possible=0, observed_flags=flags,
               possible_cleared=0xe000 if loss else 0)
        # A previous BUSY word can add alert acknowledgements to the final mask.
        allowed = {0} if not words else {0xe000}
        if config & 0x10:
            allowed.add(0x2000)
        if int(op["cleared"]) not in allowed:
            raise ProtocolError("adoption CONFIG acknowledgement missing or inconsistent")
    else:
        expect(end, write_attempts=0, write_possible=0, route_may_clear=0xe000)
    stable = packed_config(candidate)
    expected = {1: stable, 2: candidate["high_counts"] & 0xffff, 3: candidate["low_counts"] & 0xffff}
    if candidate["managed_offset"] != "null":
        expected[7] = candidate["managed_offset"] & 0xffff
    last = next(reversed(words), None)
    for ptr, raw in words.items():
        if ptr == 1:
            # MOD=10 is a continuous alias. MOD=11 is never a replayable candidate.
            matches = not config & 0x1000 and config & 0xc00 != 0xc00 and config & 0x07fc == stable
        else:
            matches = raw == expected.get(ptr, raw)
        if not matches and (ptr != last or success):
            raise ProtocolError("adoption continued after a profile mismatch")
        if status == "CONFIG_MISMATCH" and ptr == failed and matches:
            raise ProtocolError("adoption mismatch on a matching word")
    if status == "CONFIG_MISMATCH":
        if failed is None or failed != last or config & 0x1000:
            raise ProtocolError("missing mismatched adoption word")
        expect(op or end, **{"op_detail" if op else "detail": failed})
    if not success:
        return
    if failed is not None or list(words) != order:
        raise ProtocolError("incomplete adoption")
    group, _ = decode_id(integer(end, "id", 0, 65535))
    if group != ("TMP117_LIKE" if offset else "TMP116"):
        raise ProtocolError("incompatible adoption identity")
    if op is None:
        expect(end, profile_trust="VERIFIED")
    else:
        expect(op, last_ptr=order[-1], last_raw=words[order[-1]], last_trust="VERIFIED",
               last_at=end["offset_at" if offset else "low_at"], last_startup_proven=1)
