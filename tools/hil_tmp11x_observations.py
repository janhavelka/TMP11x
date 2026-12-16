"""Verify the words and read effects emitted by the CLI observation formatter."""

from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer

TMP116_MODELS = {"TMP116", "TMP116N"}
TRANSPORT_ERRORS = {"I2C_ERROR", "I2C_NACK", "I2C_NACK_ADDR", "I2C_NACK_DATA",
                    "I2C_SHORT_TRANSFER", "I2C_TIMEOUT", "I2C_BUS"}
SCAN_COMMANDS = {"eeprom", "unique-id", "dump", "power-on-image"}


def observation_steps(protocol):
    """Keep one shadow scan and the same evidence slot and transfer budget on each wire version."""
    shadows = "unique-id" if protocol == 2 else "eeprom"
    return (("identity", "identity"), ("caps", "capabilities"), ("config", "configuration"),
            ("read", "temperature"), (shadows, "eeprom"), ("dump", "registers"))


def nullable_integer(fields, key, low, high):
    if fields.get(key) != "null":
        return integer(fields, key, low, high)
    return None


def expect(fields, **expected):
    for key, value in expected.items():
        if fields.get(key) != str(value):
            raise ProtocolError(f"{fields['cmd']} returned inconsistent {key}")


def check_idle_guard(record, key, *, unlocked=False):
    """Only EUN and BUSY carry lock and readiness evidence in EEPROM_UL."""
    if integer(record, key, 0, 0xffff) & 0xc000 != (0x8000 if unlocked else 0):
        raise ProtocolError("unexpected EEPROM_UL lock or busy state")


def decode_id(raw):
    group, revision = "UNKNOWN", "null"
    if raw == 0x1116:
        group = "TMP116"
    elif raw & 0x0fff == 0x0117:
        group, revision = "TMP117_LIKE", str(raw >> 12)
    return group, revision


def identity_fields(word, model):
    raw = integer(word, "raw", 0, 0xffff)
    group, revision = decode_id(raw)
    selected = "TMP116" if model in TMP116_MODELS else "TMP117_LIKE"
    compatible = group == selected
    expect(word, id=raw, group=group, compatible=int(compatible), revision=revision)
    return compatible


def register_word(word, pointer, name):
    raw = integer(word, "raw", 0, 0xffff)
    counts = raw if raw < 32768 else raw - 65536
    if name not in ("TEMP", "THIGH", "TLOW", "OFFSET"):
        counts = "null"
    cleared = 0
    if name == "TEMP" or (name == "CONFIG" and raw & 0x10):
        cleared = 0x2000
    elif name == "CONFIG":
        cleared = 0xe000
    expect(word, ptr=pointer, reg=name, counts=counts, cleared=cleared)
    if word.get("trust") not in {"VERIFIED", "DIRTY", "UNKNOWN"} or "possible_cleared" in word:
        raise ProtocolError("invalid register evidence")
    nullable_integer(word, "at", 0, U32_MAX)
    integer(word, "generation", 0, U32_MAX)
    integer(word, "startup_proven", 0, 1)
    return raw


def failed_word(word, mask):
    possible = mask if word["status"] in TRANSPORT_ERRORS else 0
    expect(word, raw="null", at="null", possible_cleared=possible)
    if {"ptr", "reg", "counts", "cleared", "group", "compatible", "revision"}.intersection(word):
        raise ProtocolError("failed word carries complete register evidence")


def check_identity(word, previous_id, model):
    if word["status"] in ("OK", "IDENTITY_MISMATCH"):
        raw = register_word(word, 15, "DEVICE_ID")
        compatible = identity_fields(word, model)
        expect(word, status="OK" if compatible else "IDENTITY_MISMATCH")
        if not compatible:
            expect(word, detail=raw)
    else:
        expect(word, id=previous_id)
        failed_word(word, 0)


def check_alert_history(record, protocol, *, programming=False):
    max_source = (9 if programming else 8) if protocol == 2 else 5
    for key in ("pending_high", "pending_low", "mixed", "alert_loss"):
        integer(record, key, 0, 1)
    nullable_integer(record, "therm_high", 0, 1)
    nullable_integer(record, "last_config_source", 0, max_source)
    nullable_integer(record, "last_config_at", 0, U32_MAX)
    pending = "1" in (record["pending_high"], record["pending_low"])
    for key, maximum in (("first_source", max_source), ("first_mode", 2), ("first_generation", U32_MAX)):
        if pending:
            integer(record, key, 0, maximum)
        else:
            expect(record, **{key: "null"})
    nullable_integer(record, "first_at", 0, U32_MAX)
    if not pending:
        expect(record, first_at="null")


def check_captured_flags(history, word, raw, *, source=5):
    expect(history, last_config_at=word["at"], last_config_source=source,
           therm_high=raw >> 15 if raw & 0x10 else "null")
    if not raw & 0x10:
        if raw & 0x8000:
            expect(history, pending_high=1)
        if raw & 0x4000:
            expect(history, pending_low=1)
        if raw & 0xc000 and word["trust"] != "VERIFIED":
            expect(history, mixed=1)


def check_config(word, *, protocol=1):
    check_alert_history(word, protocol)
    if "trigger_ready" in word and (protocol != 2 or word["status"] != "OK"):
        raise ProtocolError("unexpected trigger attribution")
    if word["status"] != "OK":
        failed_word(word, 0xe000)
        return
    raw = register_word(word, 1, "CONFIG")
    for key, bit in (("high", 15), ("low", 14), ("ready", 13), ("busy", 12), ("therm", 4)):
        expect(word, **{key: raw >> bit & 1})
    if protocol == 2 and integer(word, "trigger_ready", 0, 1):
        expect(word, ready=1, busy=0, trust="VERIFIED", startup_proven=1)
        if not raw & 0x0400:
            raise ProtocolError("continuous READY cannot belong to a trigger")
    check_captured_flags(word, word, raw)


def shadow_pointers(model):
    return [5, 6, 7, 8] if model in TMP116_MODELS else [5, 6, 8]


def register_names(model):
    names = {15: "DEVICE_ID", 0: "TEMP", 1: "CONFIG", 2: "THIGH", 3: "TLOW", 4: "EEPROM_UL", 7: "OFFSET"}
    names.update({ptr: f"EEPROM{i}" for i, ptr in enumerate(shadow_pointers(model), 1)})
    return names


def check_scan(reply, cached_id, model, prior_config=None, *, protocol=1):
    """Return the lower and upper read-attempt bounds for this sequential scan."""
    end = reply.terminal
    eeprom = end["cmd"] in ("eeprom", "unique-id")
    if end["cmd"] == "unique-id":
        # A watch or trace can refuse the live command before a snapshot exists.
        if end["status"] == "BUSY" and not reply.rows and "shadows" not in end:
            expect(end, id=cached_id)
            return 0, 0
        expect(end, provenance="UNKNOWN")
    shadows = shadow_pointers(model)
    pointers = [15, 4, *shadows] if eeprom else [15, 0, 1, 2, 3, 4, 5, 6, 7, 8]
    names = register_names(model)
    n = len(reply.rows)
    if n > len(pointers):
        raise ProtocolError("excess scan rows")
    mismatch = end["status"] == "IDENTITY_MISMATCH"
    for ptr, row in zip(pointers, reply.rows):
        expect(row, ptr=ptr)
        raw = integer(row, "raw", 0, 0xffff)
        nullable_integer(row, "at", 0, U32_MAX)
        if not eeprom:
            register_word(row, ptr, names[ptr])
        elif ptr == 15:
            expect(row, reg="DEVICE_ID")
            identity_fields(row, model)
        elif ptr == 4:
            expect(row, reg="EEPROM_UL", unlocked=raw >> 15, busy=raw >> 14 & 1)
        else:
            expect(row, reg="SHADOW", shadow=shadows.index(ptr) + 1)
        if ptr == 15:
            expect(row, id=raw)
            group, _ = decode_id(raw)
            expected_group = "TMP116" if model in TMP116_MODELS else "TMP117_LIKE"
            if mismatch != (group != expected_group):
                raise ProtocolError("scan status contradicts observed identity")
    if eeprom:
        expect(end, shadows=max(0, n - 2))
    else:
        check_alert_history(end, protocol)
        if n >= 3:
            word = reply.rows[2]
            check_captured_flags(end, word, int(word["raw"]))
        if prior_config is not None and not mismatch:
            for key in ("pending_high", "pending_low", "mixed", "alert_loss"):
                if prior_config[key] == "1":
                    expect(end, **{key: 1})
            if "1" in (prior_config["pending_high"], prior_config["pending_low"]):
                for key in ("first_source", "first_mode", "first_generation", "first_at"):
                    expect(end, **{key: prior_config[key]})
    failed = end["status"] != "OK"
    if not n:
        expect(end, id=cached_id)
    if mismatch:
        if n != 1:
            raise ProtocolError("incompatible scan must stop with its ID row")
        expect(end, detail=reply.rows[0]["raw"])
        pointer = 15
    elif failed and not n and end.get("failed_ptr") == "null":
        # A refused scan can return before the first register was selected.
        if end["status"] in TRANSPORT_ERRORS:
            raise ProtocolError("failed transport without a scan pointer")
        pointer = None
    elif failed and n < len(pointers):
        pointer = pointers[n]
    elif n == len(pointers) and not failed:
        pointer = None
    else:
        raise ProtocolError("scan completion disagrees with returned rows")
    expect(end, failed_ptr="null" if pointer is None else pointer)
    if not eeprom:
        expect(end, possible_cleared={0: 8192, 1: 57344}.get(pointer, 0))
    return n, n + int(failed and end["status"] in TRANSPORT_ERRORS)
