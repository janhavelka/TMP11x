"""Durable per-unit endurance accounting for paired PROGRAM and restoration sessions."""

from contextlib import contextmanager
import json
import os
import re
from uuid import uuid4

from hil_tmp11x_observations import TMP116_MODELS, decode_id, shadow_pointers
from hil_tmp11x_power_on import POINTERS, check_reload_config
from hil_tmp11x_protocol import MODELS, U32_MAX, U64_MAX
from hil_tmp11x_restoration import digest, encoded, replace_json


LOCATIONS = ("1", "2", "3", "5", "6", "7", "8")
PROGRAM_FIELDS = ("program_words", "restore_words", "cycle_budget", "reload")


def check_unit(unit):
    if not isinstance(unit, str) or not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9_.-]{0,63}", unit):
        raise ValueError("expected an owner-assigned physical_unit label")


def _pairs(text, maximum):
    """Canonical decimal register pointer:value pairs, in increasing pointer order."""
    if not isinstance(text, str) or not text:
        raise ValueError("missing programming locations")
    result = {}
    for pair in text.split(","):
        if not re.fullmatch(r"[1235678]:(0|[1-9][0-9]{0,9})", pair):
            raise ValueError("invalid programming location or value")
        ptr, value = pair.split(":")
        if (result and ptr <= next(reversed(result))) or int(value) > maximum:
            raise ValueError("duplicate, unordered or out-of-range programming selection")
        result[ptr] = int(value)
    return result


def signed_counts(raw):
    return raw if raw < 32768 else raw - 65536


def _check_limits(words):
    if {"1", "2", "3"} <= words.keys() and words["1"] & 0x10:
        if signed_counts(words["3"]) > signed_counts(words["2"]):
            raise ValueError("THERM low limit exceeds high limit")


def check_plan(scope, *, allow_reset=False):
    """Validate both sessions. Only previews and protected owners may select reset."""
    check_unit(scope.get("physical_unit"))
    model = scope.get("model")
    reload = scope.get("reload")
    if model not in MODELS:
        raise ValueError("programming budget requires a supported model")
    if allow_reset and reload == "general-call-reset":
        if (scope.get("address") != 75 or scope.get("route") != "direct" or scope.get("peers") != "none"
                or scope.get("participants") != "75" or "capacity" in scope):
            raise ValueError("PROGRAM reset requires sole direct participant 75")
    elif reload != "power-cycle" or "participants" in scope or "capacity" in scope:
        raise ValueError("programming requires power-cycle reload without segment scope")
    if scope.get("exclusive") is not True and scope.get("exclusive") != "yes":
        raise ValueError("programming requires exclusive ownership")
    campaigns = scope.get("campaigns")
    if not isinstance(campaigns, list) or not {"observe", "nonvolatile", reload}.issubset(campaigns):
        raise ValueError("missing observation, nonvolatile or reload authority")
    if reload == "general-call-reset" and set(campaigns) - {"observe", "nonvolatile", reload, "traceability-loss"}:
        raise ValueError("PROGRAM reset cannot combine reload methods or unrelated campaigns")
    program = _pairs(scope.get("program_words"), 65535)
    restore = _pairs(scope.get("restore_words"), 65535)
    limits = _pairs(scope.get("cycle_budget"), U32_MAX)
    if program.keys() != restore.keys() or program.keys() != limits.keys():
        raise ValueError("program, restoration and budget must name the same locations")
    for words in (program, restore):
        _check_limits(words)
        if "1" in words and words["1"] & ~0x03fc != 0x0400:
            raise ValueError("CONFIG requires stored bits only and shutdown start in both sessions")
    if any(str(ptr) in program for ptr in shadow_pointers(model)) and "traceability-loss" not in campaigns:
        raise ValueError("programming a data word requires traceability-loss permission")
    return program, restore, limits


@contextmanager
def _locked(path):
    # A crash while publishing leaves an explicit hold. Never break a lock automatically.
    lock = path.with_name(path.name + ".lock")
    with lock.open("xb"):
        pass
    try:
        yield
    finally:
        lock.unlink()


def _publish(path, units):
    _publish_file(path, {"version": 1, "units": units, "sha256": digest(encoded(units))})


def _publish_file(path, document):
    # Reuse the runner's same-directory temporary file, flush, fsync and atomic replacement.
    replace_json(path, document)
    if os.name == "posix":
        fd = os.open(path.parent, os.O_RDONLY)
        try:
            os.fsync(fd)
        finally:
            os.close(fd)


def _load(path):
    if path.is_symlink() or path.stat().st_nlink != 1 or not path.is_file():
        raise ValueError("use a single regular ledger file")
    raw = path.read_bytes()
    try:
        data = json.loads(raw)
    except RecursionError as exc:
        raise ValueError("damaged programming ledger") from exc
    # Compare canonical bytes too, so duplicate keys cannot override a charge.
    if (not isinstance(data, dict) or set(data) != {"version", "units", "sha256"}
            or type(data["version"]) is not int or data["version"] != 1 or not isinstance(data["units"], dict)
            or data["sha256"] != digest(encoded(data["units"])) or raw != encoded(data)):
        raise ValueError("damaged programming ledger")
    return data["units"]


def _check_prior(model, prior):
    if (model not in MODELS or not isinstance(prior, dict) or set(prior) != set(LOCATIONS)
            or any(type(n) is not int or not 0 <= n <= U32_MAX for n in prior.values())):
        raise ValueError("invalid prior unit history")


def enroll(path, unit, model, prior):
    """Owner provisioning only. Require explicit previous counts for all seven locations."""
    check_unit(unit)
    _check_prior(model, prior)
    with _locked(path):
        units = _load(path) if path.exists() or path.is_symlink() else {}
        if unit in units:
            raise ValueError("physical unit already enrolled")
        units[unit] = dict(model=model, prior=prior, visits=[])
        _publish(path, units)


def _unit(units, scope):
    record = units.get(scope["physical_unit"])
    if not isinstance(record, dict) or record.get("model") != scope["model"]:
        raise ValueError("physical unit absent or model changed")
    _check_prior(record["model"], record.get("prior"))
    if not isinstance(record.get("visits"), list):
        raise ValueError("missing programming visits")
    return record


def _visit_plan(visit, record):
    protected = (record.get("protected") is True and "controller" in record
                 and {"flash_sha256", "session", "log", "journal"} <= visit.keys())
    return check_plan(visit["grant"]["scope"], allow_reset=protected)


def _completed_charges(visit, scope, record):
    """Reconstruct both debits before trusting the cost of a completed visit."""
    history = visit["grant"]["scope"]
    if history["physical_unit"] != scope["physical_unit"] or history["model"] != scope["model"]:
        raise ValueError("programming history belongs to another unit")
    program, restore, _ = _visit_plan(visit, record)
    _check_images(scope["model"], restore, visit)
    counts = dict.fromkeys(program, 0)
    for phase, preimage, targets in (("program", "before", program), ("restore", "before_restore", restore)):
        result = visit[phase]
        if result["verified"] is not True or not _verified(scope["model"], visit[preimage], targets, result):
            raise ValueError("inconsistent completed programming visit")
        _check_journal(visit, phase, targets, result)
        for ptr in counts:
            counts[ptr] += bool(result["issued"] & (1 << int(ptr)))
    if encoded(counts) != encoded(visit["charged"]):
        raise ValueError("cycle charges differ from issued writes")
    return counts


def _budget(units, scope, limits, *, pending=False):
    record = _unit(units, scope)
    if not pending and "controller" in record:
        head = record["controller"]
        if head["intent"] is not None or head["state"] != "CLEAN":
            raise ValueError("outstanding controller history")
    spent = record["prior"].copy()
    history = record["visits"]
    for visit in (history[:-1] if pending else history):
        if not isinstance(visit, dict) or visit.get("closed") is not True:
            raise ValueError("outstanding programming reservation for this unit")
        try:
            counts = _completed_charges(visit, scope, record)
        except (KeyError, TypeError, AttributeError) as exc:
            raise ValueError("incomplete programming history") from exc
        for ptr, count in counts.items():
            spent[ptr] += count
    for ptr, limit in limits.items():
        if spent[ptr] + 2 > limit:
            raise ValueError(f"insufficient program and restoration budget at pointer {ptr}")
    return dict(physical_unit=scope["physical_unit"], spent=spent, device_total=sum(spent.values()),
                reserve={ptr: 2 for ptr in limits}, ceilings=limits)


def preview(path, scope):
    """Read-only estimate. A concurrent reservation can invalidate it immediately."""
    if path.with_name(path.name + ".lock").exists():
        raise ValueError("programming ledger is locked")
    _, _, limits = check_plan(scope, allow_reset=True)
    return _budget(_load(path), scope, limits)


def _capture(model, words):
    """Require a complete qualified power-on capture supplied by the campaign."""
    if (not isinstance(words, dict) or set(words) != {str(p) for p in POINTERS}
            or any(type(w) is not int or not 0 <= w <= 65535 for w in words.values())):
        raise ValueError("incomplete raw power-on capture")
    group = "TMP116" if model in TMP116_MODELS else "TMP117_LIKE"
    if decode_id(words["15"])[0] != group or words["4"] & 0xc000:
        raise ValueError("incompatible ID, unlocked or busy capture")
    check_reload_config(words["1"])
    return {p: words[p] if p != "1" else words[p] & 0x07fc for p in LOCATIONS}


def _check_images(model, restore, visit):
    """Selected targets must not hide a changed preimage under the result overlay."""
    original = _capture(model, visit["before"])
    if any(original[p] != word for p, word in restore.items()):
        raise ValueError("restoration differs from captured stored words")
    fresh = visit["before_restore"]
    if fresh is not None:
        if not visit["program"]:
            raise ValueError("missing first session")
        previous = visit["program"]["after"]
        if _capture(model, fresh) != _capture(model, previous) or previous["15"] != fresh["15"]:
            raise ValueError("changed preimage before restoration")


@contextmanager
def _transaction(path, grant, owner):
    """Keep the live owner's unit and its independent checkpoint under both locks."""
    scope = grant["scope"]
    if owner is None:
        with _locked(path):
            units = _load(path)
            if "protected" in _unit(units, scope):
                raise ValueError("protected reservation requires its live owner")
            yield units, lambda closing=False: _publish(path, units)
        return
    with owner._locked():
        if (owner.checkpoint is None or owner.path != path or not owner.ready
                or encoded(grant) != owner.grant_bytes):
            raise ValueError("wrong or unconfirmed protected owner")
        units, record = owner._load()
        yield units, lambda closing=False: owner._save(units, record["controller"], closing=closing)


def reserve(path, grant, before, *, journaled=False, owner=None):
    """Publish both possible debits before unlocking. Never reopen an unfinished visit."""
    scope = grant["scope"]
    with _transaction(path, grant, owner) as (units, save):
        program, restore, limits = check_plan(scope, allow_reset=owner is not None and owner.reset)
        cost = _budget(units, scope, limits)
        visit = dict(id=uuid4().hex, grant=grant, cost=cost, charged=cost["reserve"].copy(),
                     before=before, program=None, before_restore=None, restore=None, closed=False)
        _check_images(scope["model"], restore, visit)
        if {"1", "2", "3"} & program.keys():
            # Validate both effective profiles before reserving either debit.
            _check_limits({**before, **program})
            _check_limits(before)  # Restoration matches the captured words.
        if journaled:
            visit["journal"] = {}
        if "controller" in units[scope["physical_unit"]]:
            if not journaled:
                raise ValueError("direct controller requires a programming journal")
            visit["log"] = {}
        if owner is not None:
            if not owner.can_reserve():
                raise ValueError("paired dispatch unavailable on this boot")
            visit.update(session=str(owner.session), flash_sha256=owner.flash_sha256)
        _unit(units, scope)["visits"].append(visit)
        save()
        return visit["id"]


def _pending(units, grant, visit_id, journal):
    record = _unit(units, grant["scope"])
    visits = record["visits"]
    if not visits or visits[-1]["id"] != visit_id or encoded(visits[-1]["grant"]) != encoded(grant):
        raise ValueError("programming reservation or grant changed")
    visit = visits[-1]
    if encoded(visit.get("journal")) != encoded(journal):
        raise ValueError("programming journal changed")
    if visit["closed"] or visit["restore"] is not None:
        raise ValueError("programming visit already ended")
    # Rebuild the reserved cost from all earlier charges while holding the
    # same lock as the pending record. A valid file digest cannot prove it.
    targets, restore, limits = _visit_plan(visit, record)
    cost = _budget(units, grant["scope"], limits, pending=True)
    if encoded(cost) != encoded(visit.get("cost")):
        raise ValueError("programming reservation cost changed")
    model = grant["scope"]["model"]
    _check_images(model, restore, visit)
    charges = cost["reserve"].copy()
    program = visit["program"]
    if program is not None:
        if program["verified"] is not True or not _verified(model, visit["before"], targets, program):
            raise ValueError("restoration requires a verified program")
        _check_journal(visit, "program", targets, program)
        if "protected" not in record:
            for ptr in charges:
                charges[ptr] -= bool(program["skipped"] & (1 << int(ptr)))
    if encoded(visit["charged"]) != encoded(charges):
        raise ValueError("programming reservation charges changed")
    return visit


def check_reservation(path, grant, visit_id, before, *, program=None, before_restore=None,
                      journal=None, update=None, controller=None, owner=None):
    """Compare live evidence under lock before optionally publishing the next checkpoint."""
    with _transaction(path, grant, owner) as (units, save):
        visit = _pending(units, grant, visit_id, journal)
        if owner is not None:
            controller = owner.snapshot
        if "log" in visit or controller is not None:
            if controller is None or encoded(_unit(units, grant["scope"])["controller"]) != controller:
                raise ValueError("controller authority changed")
        if (encoded(visit["program"]) != encoded(program) or encoded(visit["before_restore"]) != encoded(before_restore)
                or encoded(visit["before"]) != encoded(before)):
            raise ValueError("programming reservation no longer covers this dispatch")
        if update is not None:
            if journal is None:
                raise ValueError("reservation lacks a programming journal")
            if owner is not None:
                owner.check_update(visit, update, units[owner.unit]["controller"]["intent"])
            visit["journal"] = update
            save()


def begin_restore(path, grant, visit_id, before, *, journal=None, owner=None):
    """Consume the reserved restoration once, under the same checked grant and a new capture."""
    with _transaction(path, grant, owner) as (units, save):
        visit = _pending(units, grant, visit_id, journal)
        if owner is not None and (owner.finish_only or visit["session"] != str(owner.session)):
            raise ValueError("cannot resume restoration across boots")
        result = visit["program"]
        if not result or before is None or visit["before_restore"] is not None:
            raise ValueError("restoration unavailable or already started")
        visit["before_restore"] = before
        _, restore, _ = check_plan(grant["scope"], allow_reset=owner is not None and owner.reset)
        _check_images(grant["scope"]["model"], restore, visit)
        save()


def _check_masks(original, targets, result):
    selected = sum(1 << int(p) for p in targets)
    issued, skipped = result["issued"], result["skipped"]
    failed, ambiguous = result["failed"], result["ambiguous"]
    if (any(type(m) is not int or m < 0 or m & ~selected for m in (issued, skipped, ambiguous, failed))
            or skipped & (issued | failed) or ambiguous & ~(issued & failed)
            or any(skipped & (1 << int(p)) and original[p] != w for p, w in targets.items())):
        raise ValueError("inconsistent programming masks")
    return (issued | skipped) == selected


def _verified(model, before, targets, result):
    """Check stored values independently of callback success or failure."""
    after = result["after"]
    original = _capture(model, before)
    observed = _capture(model, after)
    return (_check_masks(original, targets, result) and after["15"] == before["15"]
            and observed == {**original, **targets})


def trace_words(model, image):
    """ID and all model-specific data words from one qualified session boundary."""
    return {str(p): image[str(p)] for p in (15, *shadow_pointers(model))}


def _check_writes(visit, phase, entry, *, allow_reset=False):
    """Check each intent before publication and again when rebuilding history."""
    scope = visit["grant"]["scope"]
    targets = check_plan(scope, allow_reset=allow_reset)[0 if phase == "program" else 1]
    before = visit["before" if phase == "program" else "before_restore"]
    model = scope["model"]
    history = entry["terminal"]
    original = _capture(model, before)
    pending = [int(p) for p in targets if targets[p] != original[p]]
    order = [("shutdown", 1), ("unlock", 4), *(("location", p) for p in pending)] if pending else []
    locations = []
    previous = entry["admission_request"]
    for index, write in enumerate(entry["writes"]):
        request = write["request"]
        if (type(request) is not int or not previous < request <= U32_MAX
                or index >= len(order) or type(write["pointer"]) is not int
                or (write["kind"], write["pointer"]) != order[index]):
            raise ValueError("invalid programming write order")
        previous = request
        observed = write["observed"]
        if observed is None:
            if history is not None or index != len(entry["writes"]) - 1:
                raise ValueError("outstanding programming intent")
        elif type(observed["transfer"]) is not bool or not observed["transfer"] and index < len(entry["writes"]) - 1:
            raise ValueError("invalid programming observation")
        else:
            # Serial intents can span repeated guard reads. A fixed-clock
            # fixture records the observation on the intent request itself.
            previous = observed.get("request", request)
            if type(previous) is not int or not request <= previous <= U32_MAX:
                raise ValueError("invalid programming observation request")
        if write["kind"] == "location":
            ptr = str(write["pointer"])
            if (encoded(write["target"]) != encoded(targets[ptr])
                    or "release" not in entry and write["after"] is not None
                    or encoded(write["before"]) != encoded(trace_words(model, before))):
                raise ValueError("unreserved programming intent")
            if observed and observed["transfer"]:
                locations.append(write["pointer"])
    if history is None:
        return
    # Even a failed job with no issued locations can leave the part
    # unlocked. Require the shutdown and unlock transfers in that case.
    unlock = history["unlock"]
    attempted = unlock is not None and unlock["status"] != "I2C_NOT_STARTED"
    transferred = len(entry["writes"]) >= 2 and entry["writes"][1]["observed"]["transfer"]
    if attempted != transferred:
        raise ValueError("protected unlock disagrees with write history")
    complete = _check_masks(original, targets, history)
    issued = history["issued"]
    if (not previous < history["result_request"] or encoded(history["words"]) != encoded(targets)
            or history["selected"] != sum(1 << int(p) for p in targets)
            or type(history["completed"]) is not int or history["completed"] & ~issued
            or history["status"] == "OK" and (not complete or history["completed"] != issued)
            or issued and (not history["unlock"] or history["unlock"]["status"] != "OK")):
        raise ValueError("controller retrieval outside protected plan")
    if locations != [int(p) for p in targets if issued & (1 << int(p))]:
        raise ValueError("missing or extra protected location writes")


def _check_journal(visit, phase, targets, result):
    """Require the verified image and charges to agree with every recorded location."""
    if "journal" not in visit and "journal_sha256" not in result:
        return
    model = visit["grant"]["scope"]["model"]
    before = visit["before" if phase == "program" else "before_restore"]
    entry = visit.get("journal", {}).get(phase)
    if not entry or digest(encoded(entry)) != result.get("journal_sha256"):
        raise ValueError("missing or changed programming journal")
    history = entry.get("terminal")
    if (not history or history["status"] != "OK" or history["completed"] != result["issued"]
            or encoded(history["words"]) != encoded(targets)
            or any(encoded(history[k]) != encoded(result[k]) for k in ("issued", "failed", "ambiguous", "skipped"))):
        raise ValueError("programming history disagrees with reconciliation")
    if visit["grant"]["scope"]["reload"] == "general-call-reset":
        steps = visit["log"][phase]
        if (len(steps) != (3 if result["issued"] else 2) or steps[-1]["state"] != "CLEAN"
                or any(step["session"] != visit["session"] for step in steps)
                or result["issued"] and (encoded(steps[-1]) != encoded(entry["release"])
                                         or not {"reset", "witness"} <= steps[-1].keys())):
            raise ValueError("missing protected PROGRAM reset history")
    if result["issued"]:
        session, token = entry["session"], str(entry["token"])
        if "log" in visit:
            release = entry["release"]
            if release["reload_sha256"] != digest(encoded(entry["reload"])):
                raise ValueError("changed direct controller verification")
            if release["session"] != session:
                boot = entry["direct_boot"]
                token, session = str(history["result_request"]), release["session"]
                if (boot["session"] != session or boot["result_req"] != token or boot["restore_status"] != "OK"
                        or boot["physical_unit"] != visit["grant"]["scope"]["physical_unit"]
                        or boot["model"] != model or boot["program_blocked"] != "0" or boot["eeprom_unsafe"] != "1"
                        or boot["log_state"] != "PENDING" or boot["log_generation"] != str(release["generation"] - 1)):
                    raise ValueError("unverified direct controller restart")
        elif "restart_request" in entry:
            boot = entry.get("restart")
            token = str(entry["restart_request"])
            session = str(int(session) % U64_MAX + 1)
            if (phase != "program" or type(entry["restart_request"]) is not int
                    or not history["result_request"] < entry["restart_request"] <= U32_MAX
                    or not boot or boot["session"] != session or boot["restart_req"] != token
                    or boot["result_req"] != str(history["result_request"]) or boot["restore_status"] != "OK"
                    or boot["id"] != "null" or boot["eeprom_unsafe"] != "1"):
                raise ValueError("unverified controller restart")
        reload = entry.get("reload")
        if (not reload or reload["status"] != "OK" or reload["checked"] != str(result["issued"])
                or reload["token"] != token or reload["session"] != session):
            raise ValueError("missing matching reload evidence")
        if (phase == "restore" and "log" not in visit
                and entry["session"] != visit["journal"]["program"]["reload"]["session"]):
            raise ValueError("restoration changed controller session")
    locations = [w for w in entry["writes"] if w["kind"] == "location"]
    issued = [int(p) for p in targets if result["issued"] & (1 << int(p))]
    if encoded([w["pointer"] for w in locations]) != encoded(issued):
        raise ValueError("programming journal differs from issued locations")
    for w in locations:
        if (w["observed"]["transfer"] is not True or w["target"] != targets[str(w["pointer"])]
                or encoded(w["before"]) != encoded(trace_words(model, before))
                or encoded(w["after"]) != encoded(trace_words(model, result["after"]))):
            raise ValueError("inconsistent programming write evidence")


def reconcile(path, grant, visit_id, phase, *, issued, skipped, ambiguous, failed, after, journal=None,
              owner=None):
    """Record a terminal ProgramPlan and witnessed reload. No write can be resumed here.

    With no trustworthy terminal result or readback, leave the original hold intact.
    An issued bit always counts, including failed writes and matching ambiguous readback.
    """
    scope = grant["scope"]
    program, restore, _ = check_plan(scope, allow_reset=owner is not None and owner.reset)
    with _transaction(path, grant, owner) as (units, save):
        visit = _pending(units, grant, visit_id, journal)
        if phase != ("program" if visit["program"] is None else "restore"):
            raise ValueError("unexpected programming result")
        record = _unit(units, scope)
        if "controller" in record or "log" in visit:
            head = record["controller"]
            steps = visit["log"].get(phase, [])
            if (head["intent"] is not None or head["state"] != "CLEAN" or not steps
                    or steps[-1]["generation"] != head["generation"] or steps[-1]["state"] != "CLEAN"
                    or (issued and steps[-1] != journal[phase].get("release"))):
                raise ValueError("missing direct controller release")
        before = visit["before"] if phase == "program" else visit["before_restore"]
        targets = program if phase == "program" else restore
        result = dict(issued=issued, skipped=skipped, ambiguous=ambiguous, failed=failed, after=after)
        result["verified"] = _verified(scope["model"], before, targets, result)
        if journal is not None:
            result["journal_sha256"] = digest(encoded(journal.get(phase)))
        _check_journal(visit, phase, targets, result)
        visit[phase] = result
        # A matching reload can establish the image even after a lost ACK. Only a
        # proven skip can remove a debit. The dispatch failure remains in the record.
        if result["verified"]:
            visit["closed"] = phase == "restore"
            if owner is None:
                for ptr in targets:
                    if skipped & (1 << int(ptr)):
                        visit["charged"][ptr] -= 1
            elif visit["closed"]:
                # Keep both holds through restoration, including proven skips.
                for ptr in targets:
                    visit["charged"][ptr] = sum(bool(visit[p]["issued"] & (1 << int(ptr)))
                                                for p in ("program", "restore"))
                _completed_charges(visit, scope, record)
        save(closing=visit["closed"])
        return result
