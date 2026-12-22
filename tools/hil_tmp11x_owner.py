"""Independent direct PROGRAM generation authority in the owner's endurance ledger.

The owner protects this file against loss and rollback. A device ACK is useful
only to the live issuer of a previously published intent. No restart adopts it.
"""

from contextlib import contextmanager, nullcontext
import re
import secrets

import hil_tmp11x_budget as budget
from hil_tmp11x_observations import check_idle_guard, expect
from hil_tmp11x_power_on import check_reload_config
from hil_tmp11x_protocol import U32_MAX, U64_MAX, checksum, integer
from hil_tmp11x_restoration import digest, encoded


SLOTS = 4096  # S3ProgramStorage, one 256-byte record per generation.


def _pending(terminal):
    unlock = terminal["unlock"]
    return unlock is not None and unlock["status"] != "I2C_NOT_STARTED"


def cycle_request(unit, idle):
    """Correlation only. The external owner must supply the actual observations."""
    return dict(physical_unit=unit, model=idle["model"], address=int(idle["addr"]),
                session=idle["session"], token=idle["token"], idle_req=idle["req"])


def check_cycle(unit, idle, witness):
    expected = dict(cycle_request(unit, idle), witnessed_power_cycle=True, same_target=True,
                    stable_power=True, exclusive=True, no_writes=True)
    if encoded(witness) != encoded(expected):
        raise ValueError("missing or unrelated external PROGRAM power-cycle witness")


def reset_request(unit, reset):
    """Bind the independent observation to this unit and this confirmed attempt."""
    return dict(cycle_request(unit, reset["idle"]), reset_req=reset["reply"]["req"], participants="75")


def _retrieval_counts(visit, phase):
    """Check cumulative counters against durable intents and required reads."""
    entry = visit["journal"][phase]
    history = entry["terminal"]
    transfers = 0
    minimum = len(visit["before"])
    if phase == "restore":
        # The first release was checked before admitting restoration. Include
        # idle, ID, locked guard, issued words, postimage and fresh preimage.
        first = visit["journal"]["program"]["terminal"]
        transfers = first["result_writes"]
        minimum = (first["result_reads"] + 3 + first["issued"].bit_count()
                   + len(visit["program"]["after"]) + len(visit["before_restore"]))
    minimum += len(history["originals"])
    for i, intent in enumerate(entry["writes"]):
        if (type(intent["writes"]) is not int or intent["writes"] != transfers
                or type(intent["reads"]) is not int or intent["reads"] < minimum):
            raise ValueError("inconsistent PROGRAM intent counters")
        transfers += int(intent["observed"]["transfer"])
        minimum = intent["reads"]
        # CONFIG and guard precede unlock. Each subsequent write needs
        # an idle read, as does a final location reported complete.
        if i + 1 < len(entry["writes"]):
            minimum += 2 if intent["kind"] == "shutdown" else 1
        elif (intent["kind"] == "location" and intent["observed"]["transfer"]
              and history["completed"] & (1 << intent["pointer"])):
            minimum += 1
    reads, writes = history["result_reads"], history["result_writes"]
    if type(reads) is not int or reads < minimum or type(writes) is not int or writes != transfers:
        raise ValueError("inconsistent PROGRAM retrieval counters")
    return reads, writes


def _check_reset(visit, phase, reset, generation, *, pending=False):
    """Verify the same-boot idle proof and the two snapshots surrounding one broadcast."""
    scope = visit["grant"]["scope"]
    entry = visit["journal"][phase]
    history = entry["terminal"]
    result = visit["log"][phase][1]
    request = reset["request"]
    if (scope["reload"] != "general-call-reset" or scope["participants"] != "75"
            or entry["session"] != visit["session"] or result["state"] != "PENDING"
            or result["generation"] != generation or history["power_cycle_required"] is not False
            or history["ambiguous"] or type(request) is not int or request != history["result_request"] + 4
            or request > U32_MAX - 5):
        raise ValueError("ineligible PROGRAM reset")
    binding = dict(session=entry["session"], model=scope["model"], addr=75, id=visit["before"]["15"],
                   type="end", status="OK", detail=0, rows=0, index=0)
    idle = reset["idle"]
    expect(idle, **binding, cmd="program-idle", req=request - 2, token=entry["token"], idle_verified=1)
    reads, writes = _retrieval_counts(visit, phase)
    reads += 1
    calls = int(phase == "restore" and "release" in visit["journal"]["program"])
    if not 0 < reads < U32_MAX - 256 or not 0 < writes < U32_MAX - calls - 1:
        raise ValueError("insufficient PROGRAM counter capacity")
    counts = dict(binding, cmd="xfer", reads=reads, pointer_writes=reads, data_writes=writes,
                  retained_reads=0, mux_writes=0, alert_responses=0, saturated=0)
    expect(reset["before"], **counts, req=request - 1, general_calls=calls)
    if pending:
        return
    expect(reset["reply"], **binding, cmd="program-reset", req=request, token=entry["token"],
           participants=75, idle_req=request - 2, attempted=1, aggregate_ack=1,
           transfer_status="OK", transfer_detail=0, log_generation=generation, log_state="PENDING")
    expect(reset["after"], **counts, req=request + 1, general_calls=calls + 1)


def _check_reset_witness(unit, reset, witness):
    expected = dict(reset_request(unit, reset), witnessed_general_call=True, same_target=True,
                    stable_power=True, exclusive=True, no_writes=True)
    if encoded(witness) != encoded(expected):
        raise ValueError("missing or unrelated PROGRAM reset witness")


def _check_release(reply, step, phase, visit, *, protected):
    entry = visit["journal"][phase]
    history = entry["terminal"]
    issued = history["issued"]
    target = visit["before"]["15"]
    token = entry["token"] if step["session"] == entry["session"] else history["result_request"]
    scope = visit["grant"]["scope"]
    if scope["reload"] == "general-call-reset":
        reset = step["reset"]
        if (not protected or step["session"] != entry["session"] or step["request"] != reset["request"] + 2
                or "cycle" in step or "idle" in step or "idle_req" in reply):
            raise ValueError("wrong PROGRAM reset release")
        _check_reset(visit, phase, reset, step["generation"] - 1)
        _check_reset_witness(scope["physical_unit"], reset, step["witness"])
        idle = reset["idle"]
        expect(reply, reset_req=reset["request"])
    else:
        if "reset" in step or "witness" in step or "reset_req" in reply:
            raise ValueError("unexpected PROGRAM reset")
        idle = step["idle"]
        expect(reply, idle_req=idle["req"])
        if protected:
            check_cycle(scope["physical_unit"], idle, step.get("cycle"))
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
        if p == 1:
            check_reload_config(raw)
        if (raw ^ history["words"][str(p)]) & (0x07fc if p == 1 else 0xffff):
            mismatch |= 1 << p
    integer(reply, "guard_at", 0, U32_MAX)
    check_idle_guard(reply, "guard_raw")
    expect(reply, cmd="program-reload", type="end", req=step["request"], session=step["session"],
           model=scope["model"], addr=75, token=token, checked=issued, id=target,
           raw=target, compatible=1, failed_ptr="null", mismatched=mismatch, detail=mismatch,
           reloaded_locked=1, eeprom_unsafe=0, status="CONFIG_MISMATCH" if mismatch else "OK",
           log_generation=step["generation"], log_state="CLEAN")


def _check_restore_admission(visit, entry):
    """Protected restoration is the next job on the original boot, even for two skips."""
    first = visit["journal"]["program"]
    steps = visit["log"]["program"]
    if (visit["before_restore"] is None or not visit["program"] or visit["program"]["verified"] is not True
            or first["token"] != 1 or entry["token"] != 2 or not steps or steps[-1]["state"] != "CLEAN"
            or steps[-1]["session"] != visit["session"] or "direct_boot" in first
            or entry["admission_request"] <= steps[-1]["request"]):
        raise ValueError("restoration requires a distinct job after verification on the original boot")


def _check_history(record):
    """Reconstruct the committed generation from the program and restore journals."""
    head = record["controller"]
    boots = head["boots"]
    if (not isinstance(boots, list) or not boots or type(head["session"]) is not int
            or any(not isinstance(pair, list) or len(pair) != 2 for pair in boots)
            or any(type(n) is not int or not 1 <= n <= U64_MAX for pair in boots for n in pair)
            or boots[-1][1] != head["session"]
            or any(len({pair[i] for pair in boots}) != len(boots) for i in (0, 1))):
        raise ValueError("invalid controller boot history")
    sessions = {str(session) for _, session in boots}
    generation, state = 1, "CLEAN"
    for visit in record["visits"]:
        log = visit["log"]
        if "protected" in record:
            if (not re.fullmatch("[0-9a-f]{64}", visit["flash_sha256"])
                    or visit["session"] not in sessions or set(visit["journal"]) - {"program", "restore"}
                    or any(entry["session"] != visit["session"] for entry in visit["journal"].values())):
                raise ValueError("foreign protected visit")
        for phase in ("program", "restore"):
            entry = visit["journal"].get(phase)
            steps = log.get(phase, [])
            if "protected" in record and phase == "restore" and entry:
                _check_restore_admission(visit, entry)
            if entry and len(steps) < 3 and {"release", "reload", "direct_boot"} & entry.keys():
                raise ValueError("premature controller release evidence")
            if phase not in log:
                if entry:
                    terminal = entry["terminal"]
                    if entry["writes"] or (terminal and (not entry.get("no_poll") or _pending(terminal)
                                                        or terminal["issued"] or terminal["status"] != "CANCELLED")):
                        raise ValueError("missing controller dispatch")
                if visit[phase] is not None:
                    raise ValueError("missing controller outcome")
                continue
            if not entry or state != "CLEAN" or not 1 <= len(steps) <= 3:
                raise ValueError("invalid controller history")
            # Pending correlations become literal A2 fields. Agreement across
            # journals alone cannot establish their wire types or ranges.
            if any(type(n) is not int or not 1 <= n <= U32_MAX for n in (entry["admission_request"], entry["token"])):
                raise ValueError("invalid controller admission")
            for index, step in enumerate(steps):
                if (step["session"] not in sessions or type(step["generation"]) is not int
                        or any(type(n) is not int or not 1 <= n <= U32_MAX for n in (step["token"], step["request"]))):
                    raise ValueError("invalid controller correlation")
                generation += 1
                if index == 0:
                    state = "DISPATCH"
                    if step["request"] <= entry["admission_request"]:
                        raise ValueError("invalid first poll")
                elif index == 1:
                    terminal = entry["terminal"]
                    if "protected" in record:
                        budget._check_writes(visit, phase, entry, allow_reset=record["protected"] is True)
                    state = "PENDING" if _pending(terminal) else "CLEAN"
                    if (type(terminal["result_request"]) is not int
                            or step["request"] != terminal["result_request"] or step["request"] <= steps[0]["request"]
                            or step["terminal_sha256"] != digest(encoded(terminal))):
                        raise ValueError("invalid retrieval")
                else:
                    if (state != "PENDING" or encoded(step) != encoded(entry["release"])
                            or step["reload_sha256"] != digest(encoded(entry["reload"]))):
                        raise ValueError("invalid release")
                    _check_release(entry["reload"], step, phase, visit, protected="protected" in record)
                    state = "CLEAN"
                if (step["generation"] != generation or step["state"] != state
                        or (index < 2 and (step["session"] != entry["session"] or step["token"] != entry["token"]))):
                    raise ValueError("controller history disagrees with programming journal")
            if visit[phase] is not None and state != "CLEAN":
                raise ValueError("unreleased programming result")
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

    def __init__(self, path, grant, *, provision=False, checkpoint=None, verify=None, reset=False):
        self.path, self.grant = path, grant
        self.grant_bytes = encoded(grant)
        self.checkpoint, self.verify = checkpoint, verify
        self.pin = None
        if checkpoint is not None and (provision or checkpoint.resolve().parent == path.resolve().parent):
            raise ValueError("use an independently protected checkpoint for an enrolled unit")
        if checkpoint is not None:
            if not callable(verify):
                raise ValueError("missing protected authority check")
            self.flash_sha256 = verify()
        scope = grant["scope"]
        if reset and (checkpoint is None or scope["reload"] != "general-call-reset"):
            raise ValueError("PROGRAM reset requires a protected unit and a matching grant")
        self.reset = reset
        self.general_calls = 0 if reset else None
        _, _, limits = budget.check_plan(scope, allow_reset=reset)
        if scope["address"] != 75 or scope["route"] != "direct" or scope["peers"] != "none":
            raise ValueError("direct controller requires a single isolated target")
        self.unit, self.model = scope["physical_unit"], scope["model"]
        self.session = secrets.randbelow(U64_MAX) + 1
        self.ready = self.boot_seen = self.authorized = False
        with self._locked():
            units = budget._load(path)
            record = budget._unit(units, scope)
            self._check_checkpoint(record)
            if provision:
                if "provision-log" not in scope["campaigns"] or "controller" in record or record["visits"]:
                    raise ValueError("first enrollment requires separate authority and unused history")
                record["controller"] = dict(unit=self.unit, model=self.model, authority=digest(encoded(grant)),
                                            generation=0, state="UNKNOWN", session=self.session, boots=[],
                                            intent=dict(action="provision", generation=1))
                budget._publish(path, units)
            else:
                if "controller" not in record:
                    raise ValueError("missing controller history")
                _history(record)
                if record["visits"] and not record["visits"][-1]["closed"]:
                    if reset:
                        raise ValueError("cannot resume PROGRAM reset across boots")
                    visit = record["visits"][-1]
                    budget._pending(units, grant, visit["id"], visit["journal"])
                    if checkpoint is not None and (record["controller"]["state"] != "PENDING"
                                                   or visit.get("flash_sha256") != self.flash_sha256):
                        raise ValueError("unfinished visit needs owner reconciliation")
                elif checkpoint is not None:
                    budget._budget(units, scope, limits)
            head = record["controller"]
            if (head["unit"] != self.unit or head["model"] != self.model
                    or any(s == self.session for _, s in head["boots"])):
                raise ValueError("controller unit, model or boot session conflict")
            self.provision = provision
            self.generation = 1 if provision else head["generation"]
            self.state = "CLEAN" if provision else head["state"]
            self.finish_only = checkpoint is not None and self.state == "PENDING"
            self.snapshot = encoded(head)

    def can_reserve(self):
        return not self.finish_only and self.generation + 6 <= SLOTS

    def finish_visit(self):
        """Return the sole retrieved result covered by this protected boot."""
        with self._locked():
            units, record = self._load()
            _history(record)
            if self.checkpoint is None or not record["visits"]:
                raise ValueError("missing protected PROGRAM visit")
            visit = record["visits"][-1]
            phase = "program" if visit["program"] is None else "restore"
            self._visit(units, visit["id"], phase, visit["journal"])
            if (len(visit["log"].get(phase, [])) != 2 or visit["flash_sha256"] != self.flash_sha256
                    or (visit["session"] != str(self.session)) != self.finish_only):
                raise ValueError("expected one unreleased PROGRAM result")
            return visit, phase

    @contextmanager
    def _locked(self):
        pin = budget._locked(self.checkpoint) if self.checkpoint is not None else nullcontext()
        with budget._locked(self.path), pin:
            yield

    def _checkpoint(self, record):
        return {"physical_unit": self.unit, "sha256": digest(encoded(record))}

    def _check_checkpoint(self, record):
        path = self.checkpoint
        if path is None:
            if "protected" in record:
                raise ValueError("protected unit needs its independent checkpoint")
            return
        current = encoded(self._checkpoint(record))
        if (record.get("protected") is not True or path.is_symlink() or not path.is_file()
                or path.stat().st_nlink != 1 or path.read_bytes() != current
                or self.pin is not None and self.pin != current):
            raise ValueError("missing or stale protected unit checkpoint")
        self.pin = current

    def _load(self):
        if encoded(self.grant) != self.grant_bytes:
            raise ValueError("owner grant changed")
        units = budget._load(self.path)
        record = budget._unit(units, self.grant["scope"])
        self._check_checkpoint(record)
        if encoded(record["controller"]) != self.snapshot:
            raise ValueError("controller authority changed")
        return units, record

    def _save(self, units, head, *, closing=False):
        if self.checkpoint is None:
            budget._publish(self.path, units)
        else:
            # Place new holds in the ledger first. Publish a reduction last.
            # A split replacement blocks both this issuer and the next boot.
            try:
                record = units[self.unit]
                if closing:
                    _history(record)
                pin = self._checkpoint(record)
                if self.verify() != self.flash_sha256:
                    raise ValueError("protected flash archive changed")
                if closing:
                    budget._publish_file(self.checkpoint, pin)
                budget._publish(self.path, units)
                if not closing:
                    budget._publish_file(self.checkpoint, pin)
                self.pin = encoded(pin)
            except BaseException:
                self.ready = False
                raise
        self.snapshot = encoded(head)

    def check_live(self):
        """Check the same committed record before each fragment after boot."""
        with self._locked():
            if not self.ready:
                raise ValueError("no live controller")
            self._load()
            if self.verify() != self.flash_sha256:
                raise ValueError("protected flash archive changed")

    def check_boot_claim(self):
        """Check the live issuer's durable intent before transmitting any A2 bytes."""
        with self._locked():
            if not self.authorized or self.boot_seen:
                raise ValueError("no live boot claim")
            self._load()
            self.verify()

    def _ack(self, reply, generation, state, **fields):
        expect(reply, session=self.session, model=self.model, addr=75, log_generation=generation,
               log_state=state, **fields)
        if reply.get("program_blocked", "0") != "0":
            raise ValueError("controller storage fault")

    def authorize(self, line):
        """Check the independent boot challenge and claim this ledger head before replying."""
        if self.authorized or self.boot_seen or len(line) > 128:
            raise ValueError("unexpected controller challenge")
        try:
            nonce = integer({"nonce": line.decode("ascii").split(" ")[1]}, "nonce", 1, U64_MAX)
        except (IndexError, UnicodeError) as error:
            raise ValueError("invalid controller challenge") from error
        identity = f"{nonce} {self.unit} {self.model} 75 100000"
        challenge = f"B2 {identity}".encode("ascii")
        if line != challenge + b" *" + checksum(challenge) + b"\n":
            raise ValueError("controller challenge differs from the direct binding")
        action = "provision" if self.provision else "open"
        body = f"A2 {identity} {self.session} {action} {self.generation} {self.state}"
        with self._locked():
            units, record = self._load()
            head = record["controller"]
            if any(n == nonce for n, _ in head["boots"]):
                raise ValueError("repeated boot challenge")
            if not self.provision:
                _history(record)
            if self.state == "PENDING":
                visit = record["visits"][-1]
                budget._pending(units, self.grant, visit["id"], visit["journal"])
                phase = "program" if visit["program"] is None else "restore"
                first, result = visit["log"][phase]
                if first["session"] == str(self.session):
                    raise ValueError("restored session must be fresh")
                body += f" {first['session']} {first['token']} {first['request']} {result['request']}"
            # Claim even a read-only open until the matching session arrives.
            # A competing issuer cannot adopt a pending boot or its ACK.
            if not self.provision:
                head["intent"] = dict(action="open", generation=self.generation)
            head["boots"].append([nonce, self.session])
            head["session"] = self.session
            self._save(units, head)
            self.authorized = True
        data = body.encode("ascii")
        return data + b" *" + checksum(data) + b"\n"

    def boot(self, reply):
        if self.boot_seen or not self.authorized:
            raise ValueError("no live boot authority")
        self.boot_seen = True
        self._ack(reply, self.generation, self.state, cmd="null", type="session", req=0, protocol=2,
                  last_req=0, id="null", physical_unit=self.unit, program_blocked=0)
        if self.state == "CLEAN" and {"restore_status", "result_req", "eeprom_unsafe"} & reply.keys():
            raise ValueError("unexpected restoration on a clean boot")
        with self._locked():
            units, record = self._load()
            head = record["controller"]
            head.update(generation=self.generation, state=self.state, intent=None)
            _history(record)
            if self.state == "PENDING":
                visit = record["visits"][-1]
                phase = "program" if visit["program"] is None else "restore"
                terminal = visit["journal"][phase]["terminal"]
                expect(reply, restore_status="OK", result_req=terminal["result_request"], eeprom_unsafe=1)
                self.restored = reply.copy()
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

    def check_update(self, visit, update, intent):
        """A protected journal advances one phase on the original boot only."""
        phase = "program" if visit["program"] is None else "restore"
        previous = visit["journal"]
        if (phase == "restore" and visit["before_restore"] is None
                or not isinstance(update, dict) or phase not in update
                or encoded(update) != encoded({**previous, phase: update[phase]})):
            raise ValueError("wrong protected journal phase or boot")
        entry = update[phase]
        if (not isinstance(entry, dict) or entry.get("session") != visit["session"]
                or not isinstance(entry.get("writes"), list) or "terminal" not in entry
                or any(type(entry.get(k)) is not int or not 1 <= entry[k] <= U32_MAX
                       for k in ("admission_request", "token"))):
            raise ValueError("invalid protected journal admission")
        old = previous.get(phase)
        if old and old["terminal"] is not None:
            # A complete locked release permits trace evidence even on mismatch.
            # Reconciliation separately requires matching readback.
            if (self.state != "CLEAN" or intent or "release" not in old
                    or old["release"]["session"] != str(self.session)
                    or old["reload"]["status"] not in ("OK", "CONFIG_MISMATCH")
                    or len(old["writes"]) != len(entry["writes"])):
                raise ValueError("unverified protected reload")
            writes = []
            for saved, new in zip(old["writes"], entry["writes"]):
                if saved["kind"] == "location" and saved["after"] is None and saved["observed"]["transfer"]:
                    saved = dict(saved, after=new["after"])
                writes.append(saved)
            if encoded(dict(old, writes=writes)) != encoded(entry):
                raise ValueError("protected result changed")
            return
        if self.finish_only or visit["session"] != str(self.session):
            raise ValueError("cannot resume protected dispatch")
        if old is None:
            if (intent or entry["writes"] or entry["terminal"] is not None or self.state != "CLEAN"
                    or set(entry) - {"session", "token", "admission_request", "timeout_ms", "writes", "terminal"}):
                raise ValueError("expected admission before dispatch")
            if phase == "restore":
                _check_restore_admission(visit, entry)
            return
        if (self.state != "DISPATCH"
                or encoded(dict(old, writes=entry["writes"], terminal=entry["terminal"])) != encoded(entry)
                or not 0 <= len(entry["writes"]) - len(old["writes"]) <= 1):
            raise ValueError("protected journal history changed")
        budget._check_writes(visit, phase, entry, allow_reset=self.reset)
        if intent or entry["terminal"] is not None:
            if (not intent or intent["action"] != "result" or not entry["terminal"]
                    or entry["terminal"]["result_request"] != intent["request"]
                    or encoded(old["writes"]) != encoded(entry["writes"])):
                raise ValueError("result requires matching retrieval intent")
            return
        if len(entry["writes"]) > len(old["writes"]) and entry["writes"][-1]["observed"] is not None:
            raise ValueError("missing prior write intent")
        for saved, new in zip(old["writes"], entry["writes"]):
            if saved["observed"] is None:
                saved = dict(saved, observed=new["observed"])
            if encoded(saved) != encoded(new):
                raise ValueError("protected write history changed")

    def prepare_reset(self, visit_id, phase, journal, request, idle, before):
        """Publish the one possible reset before sending it. No flash append occurs."""
        with self._locked():
            units, record = self._load()
            visit = self._visit(units, visit_id, phase, journal)
            _history(record)
            if (not self.reset or self.state != "PENDING" or visit["session"] != str(self.session)
                    or len(visit["log"][phase]) != 2):
                raise ValueError("reset requires the original protected retrieval")
            reset = dict(request=request, idle=idle, before=before)
            _check_reset(visit, phase, reset, self.generation, pending=True)
            head = record["controller"]
            head["intent"] = dict(action="reset", visit=visit_id, phase=phase, token=journal[phase]["token"],
                                  generation=self.generation, reset=reset)
            self._save(units, head)

    def confirm_reset(self, reply, after, journal):
        """Keep the unresolved intent and the aggregate ACK through the witness wait."""
        with self._locked():
            units, record = self._load()
            head = record["controller"]
            intent = head["intent"]
            if not self.reset or not intent or intent["action"] != "reset" or "reply" in intent["reset"]:
                raise ValueError("no live PROGRAM reset intent")
            phase = intent["phase"]
            visit = self._visit(units, intent["visit"], phase, journal)
            self.ready = False
            reset = intent["reset"]
            reset.update(reply=reply, after=after)
            _check_reset(visit, phase, reset, self.generation)
            self._save(units, head)
            self.general_calls += 1
            self.ready = True
            return reset

    def prepare_reset_release(self, journal, request, witness):
        """Replace the live reset intent with a witnessed, single-use readback intent."""
        with self._locked():
            units, record = self._load()
            head = record["controller"]
            intent = head["intent"]
            if not self.reset or not intent or intent["action"] != "reset" or "reply" not in intent["reset"]:
                raise ValueError("no confirmed PROGRAM reset")
            phase, reset = intent["phase"], intent["reset"]
            visit = self._visit(units, intent["visit"], phase, journal)
            if type(request) is not int or request != reset["request"] + 2:
                raise ValueError("stale PROGRAM reset")
            _check_reset(visit, phase, reset, self.generation)
            _check_reset_witness(self.unit, reset, witness)
            intent.update(action="release", generation=self.generation + 1, request=request, witness=witness)
            self._save(units, head)

    def prepare(self, visit_id, phase, journal, action, request, *, idle=None, witnessed=False):
        """Publish before sending the first poll, result request or witnessed reload."""
        with self._locked():
            units, record = self._load()
            visit = self._visit(units, visit_id, phase, journal)
            if self.finish_only and action != "release":
                raise ValueError("restored boot permits only witnessed release")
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
            elif action == "release" and not self.reset and self.state == "PENDING" and len(steps) == 2:
                _history(record)
                if entry["session"] != str(self.session):
                    token = entry["terminal"]["result_request"]
                expect(idle, cmd="program-idle", type="end", status="OK", token=token,
                       session=self.session, model=self.model, addr=75, idle_verified=1)
                previous = integer(idle, "req", 1, U32_MAX)
                if self.checkpoint is not None:
                    check_cycle(self.unit, idle, witnessed)
                elif witnessed is not True:
                    raise ValueError("missing fixture power witness")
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
                if self.checkpoint is not None:
                    head["intent"]["cycle"] = witnessed
            self._save(units, head)

    def acknowledge(self, reply, journal):
        """Consume only this issuer's matching ACK. Keep an uncertain append blocked."""
        with self._locked():
            units, record = self._load()
            head = record["controller"]
            intent = head["intent"]
            if not intent or not self.ready or intent["action"] == "reset":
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
                if self.reset:
                    step.update(reset=intent["reset"], witness=intent["witness"])
                else:
                    step["idle"] = intent["idle"]
                    if self.checkpoint is not None:
                        step["cycle"] = intent["cycle"]
                _check_release(reply, step, phase, visit, protected=self.checkpoint is not None)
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
