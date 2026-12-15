"""Independent direct PROGRAM generation authority in the owner's endurance ledger.

The owner protects this file against loss and rollback. A device ACK is useful
only to the live issuer of a previously published intent. No restart adopts it.
"""

import secrets

import hil_tmp11x_budget as budget
from hil_tmp11x_observations import expect
from hil_tmp11x_protocol import U32_MAX, U64_MAX, integer
from hil_tmp11x_restoration import digest, encoded


SLOTS = 4096  # S3ProgramStorage, one 256-byte record per generation.


def _pending(terminal):
    unlock = terminal["unlock"]
    return unlock is not None and unlock["status"] != "I2C_NOT_STARTED"


def _check_release(reply, step, entry, visit):
    history = entry["terminal"]
    issued = history["issued"]
    target = visit["before"]["15"]
    token = entry["token"] if step["session"] == entry["session"] else history["result_request"]
    idle = step["idle"]
    scope = visit["grant"]["scope"]
    expect(idle, cmd="program-idle", type="end", status="OK", token=token, session=step["session"],
           model=scope["model"], addr=75, idle_verified=1)
    previous = integer(idle, "req", 1, U32_MAX)
    if (step["token"] != token or previous >= step["request"]
            or (step["session"] == entry["session"] and previous <= history["result_request"])):
        raise ValueError("unmatched idle proof")
    pointers = [p for p in range(1, 9) if issued & (1 << p)]
    if {k for k in reply if k.startswith("readback_")} != {f"readback_{p}" for p in pointers}:
        raise ValueError("missing or extra controller readback")
    mismatch = 0
    for p in pointers:
        raw = integer(reply, f"readback_{p}", 0, 65535)
        if p == 1 and raw & 0x1000:
            raise ValueError("busy controller readback")
        if (raw ^ history["words"][str(p)]) & (0x07fc if p == 1 else 0xffff):
            mismatch |= 1 << p
    integer(reply, "guard_at", 0, U32_MAX)
    expect(reply, cmd="program-reload", type="end", req=step["request"], session=step["session"],
           model=scope["model"], addr=75, token=token, idle_req=previous, checked=issued, id=target,
           raw=target, compatible=1, guard_raw=0, failed_ptr="null", mismatched=mismatch, detail=mismatch,
           reloaded_locked=1, eeprom_unsafe=0, status="CONFIG_MISMATCH" if mismatch else "OK",
           log_generation=step["generation"], log_state="CLEAN")


def _check_history(record):
    """Reconstruct the committed generation from the program and restore journals."""
    generation, state = 1, "CLEAN"
    for visit in record["visits"]:
        log = visit["log"]
        for phase in ("program", "restore"):
            if phase not in log:
                entry = visit["journal"].get(phase)
                if entry:
                    terminal = entry["terminal"]
                    if entry["writes"] or (terminal and (not entry.get("no_poll") or _pending(terminal)
                                                        or terminal["issued"] or terminal["status"] != "CANCELLED")):
                        raise ValueError("missing controller dispatch")
                if visit[phase] is not None:
                    raise ValueError("missing controller outcome")
                continue
            entry = visit["journal"][phase]
            steps = log[phase]
            if state != "CLEAN" or not 1 <= len(steps) <= 3:
                raise ValueError("invalid controller history")
            for index, step in enumerate(steps):
                generation += 1
                if index == 0:
                    state = "DISPATCH"
                    if step["request"] <= entry["admission_request"]:
                        raise ValueError("invalid first poll")
                elif index == 1:
                    terminal = entry["terminal"]
                    state = "PENDING" if _pending(terminal) else "CLEAN"
                    if (step["request"] != terminal["result_request"] or step["request"] <= steps[0]["request"]
                            or step["terminal_sha256"] != digest(encoded(terminal))):
                        raise ValueError("invalid retrieval")
                else:
                    if (state != "PENDING" or step != entry["release"]
                            or step["reload_sha256"] != digest(encoded(entry["reload"]))):
                        raise ValueError("invalid release")
                    _check_release(entry["reload"], step, entry, visit)
                    state = "CLEAN"
                if (step["generation"] != generation or step["state"] != state
                        or (index < 2 and (step["session"] != entry["session"] or step["token"] != entry["token"]))):
                    raise ValueError("controller history disagrees with programming journal")
            if visit[phase] is not None and state != "CLEAN":
                raise ValueError("unreleased programming result")
    head = record["controller"]
    if (type(head["generation"]) is not int or head["generation"] != generation or generation > SLOTS
            or head["state"] != state or state == "DISPATCH" or head["intent"] is not None):
        raise ValueError("unresolved or stale controller history")


def _history(record):
    try:
        _check_history(record)
    except (KeyError, TypeError, AttributeError) as error:
        raise ValueError("incomplete controller history") from error


class Owner:
    """One exclusive direct boot. Select its fresh session before opening the controller."""

    def __init__(self, path, grant, *, provision=False):
        self.path, self.grant = path, grant
        scope = grant["scope"]
        budget.check_plan(scope)
        if scope["address"] != 75 or scope["route"] != "direct" or scope["peers"] != "none":
            raise ValueError("direct controller requires a single isolated target")
        self.unit, self.model = scope["physical_unit"], scope["model"]
        self.session = secrets.randbelow(U64_MAX) + 1
        self.ready = self.boot_seen = False
        with budget._locked(path):
            units = budget._load(path)
            record = budget._unit(units, scope)
            if provision:
                if "provision-log" not in scope["campaigns"] or "controller" in record or record["visits"]:
                    raise ValueError("first enrollment requires separate authority and unused history")
                record["controller"] = dict(unit=self.unit, model=self.model, authority=digest(encoded(grant)),
                                            generation=0, state="UNKNOWN", session=self.session,
                                            intent=dict(action="provision", generation=1))
                budget._publish(path, units)
            else:
                if "controller" not in record:
                    raise ValueError("missing controller history")
                _history(record)
                if record["visits"] and not record["visits"][-1]["closed"]:
                    visit = record["visits"][-1]
                    budget._pending(units, grant, visit["id"], visit["journal"])
            head = record["controller"]
            if (head["unit"] != self.unit or head["model"] != self.model
                    or (not provision and head["session"] == self.session)):
                raise ValueError("controller unit, model or boot session conflict")
            self.provision = provision
            self.generation = 1 if provision else head["generation"]
            self.state = "CLEAN" if provision else head["state"]
            self.snapshot = encoded(head)

    def _load(self):
        units = budget._load(self.path)
        record = budget._unit(units, self.grant["scope"])
        if encoded(record["controller"]) != self.snapshot:
            raise ValueError("controller authority changed")
        return units, record

    def _save(self, units, head):
        budget._publish(self.path, units)
        self.snapshot = encoded(head)

    def _ack(self, reply, generation, state, **fields):
        expect(reply, session=self.session, model=self.model, addr=75, log_generation=generation,
               log_state=state, **fields)
        if reply.get("program_blocked", "0") != "0":
            raise ValueError("controller storage fault")

    def boot(self, reply):
        if self.boot_seen:
            raise ValueError("boot already consumed")
        self.boot_seen = True
        self._ack(reply, self.generation, self.state, cmd="null", type="session", req=0, protocol=2,
                  last_req=0, id="null", physical_unit=self.unit, program_blocked=0)
        with budget._locked(self.path):
            units, record = self._load()
            if not self.provision:
                _history(record)
            if self.state == "PENDING":
                visit = record["visits"][-1]
                phase = "program" if visit["program"] is None else "restore"
                terminal = visit["journal"][phase]["terminal"]
                expect(reply, restore_status="OK", result_req=terminal["result_request"], eeprom_unsafe=1)
                self.restored = reply.copy()
            head = record["controller"]
            head.update(generation=self.generation, state=self.state, session=self.session, intent=None)
            self._save(units, head)
            self.ready = True

    def _visit(self, units, visit_id, phase, journal):
        if not self.ready:
            raise ValueError("unconfirmed controller boot")
        visit = budget._pending(units, self.grant, visit_id, journal)
        if phase != ("program" if visit["program"] is None else "restore") or (
                phase == "restore" and visit["before_restore"] is None):
            raise ValueError("wrong controller visit phase")
        return visit

    def prepare(self, visit_id, phase, journal, action, request, *, idle=None, witnessed=False):
        """Publish before sending the first poll, result request or witnessed reload."""
        with budget._locked(self.path):
            units, record = self._load()
            visit = self._visit(units, visit_id, phase, journal)
            head = record["controller"]
            entry = journal[phase]
            token = entry["token"]
            steps = visit["log"].get(phase, [])
            if (head["intent"] is not None or type(request) is not int or not 1 <= request <= U32_MAX
                    or type(token) is not int or not 1 <= token <= U32_MAX):
                raise ValueError("invalid or outstanding controller request")
            if action == "poll":
                _history(record)
                if (steps or self.state != "CLEAN" or entry["terminal"] is not None
                        or self.generation + (6 if phase == "program" else 3) > SLOTS):
                    raise ValueError("controller cannot start another dispatch")
                previous = entry["admission_request"]
            elif action == "result" and self.state == "DISPATCH" and len(steps) == 1:
                previous = steps[0]["request"]
            elif action == "release" and self.state == "PENDING" and len(steps) == 2 and witnessed is True:
                _history(record)
                if entry["session"] != str(self.session):
                    token = entry["terminal"]["result_request"]
                expect(idle, cmd="program-idle", type="end", status="OK", token=token,
                       session=self.session, model=self.model, addr=75, idle_verified=1)
                previous = integer(idle, "req", 1, U32_MAX)
                if entry["session"] == str(self.session) and previous <= steps[1]["request"]:
                    raise ValueError("idle proof predates retrieval")
            else:
                raise ValueError("invalid controller transition")
            if request <= previous or (action != "release" and entry["session"] != str(self.session)):
                raise ValueError("wrong session or stale request")
            head["intent"] = dict(action=action, visit=visit_id, phase=phase, request=request, token=token,
                                  generation=self.generation + 1, previous=previous)
            if action == "release":
                head["intent"]["idle"] = idle
            self._save(units, head)

    def acknowledge(self, reply, journal):
        """Consume only this issuer's matching ACK. Keep an uncertain append blocked."""
        with budget._locked(self.path):
            units, record = self._load()
            head = record["controller"]
            intent = head["intent"]
            if not intent or not self.ready:
                raise ValueError("no live controller intent")
            phase, action = intent["phase"], intent["action"]
            visit = self._visit(units, intent["visit"], phase, journal)
            # A contradictory reply ends this issuer. Never wait for a later
            # reply to turn a failed transition into a successful one.
            self.ready = False
            entry = journal[phase]
            token, request = intent["token"], intent["request"]
            state = "CLEAN"
            if action == "poll":
                state = "DISPATCH"
                expect(reply, cmd="job", token=token)
            elif action == "result":
                terminal = entry["terminal"]
                unlock = terminal["unlock"]
                expect(reply, cmd="job", status="OK", issued=terminal["issued"],
                       unlock_status=unlock["status"] if unlock is not None else "null")
                if terminal["result_request"] != request:
                    raise ValueError("wrong terminal request")
                if _pending(terminal):
                    state = "PENDING"
            self._ack(reply, intent["generation"], state, type="end", req=request)
            step = dict(generation=intent["generation"], state=state, session=str(self.session),
                        request=request, token=token)
            if action == "result":
                step["terminal_sha256"] = digest(encoded(terminal))
            visit["log"].setdefault(phase, []).append(step)
            if action == "release":
                step["idle"] = intent["idle"]
                _check_release(reply, step, entry, visit)
                step["reload_sha256"] = digest(encoded(reply))
                entry = dict(entry, release=step, reload=reply)
                if step["session"] != entry["session"]:
                    entry["direct_boot"] = self.restored
                visit["journal"][phase] = entry
            head.update(generation=step["generation"], state=state, intent=None)
            self._save(units, head)
            journal[phase] = entry
            self.generation, self.state = step["generation"], state
            self.ready = True
