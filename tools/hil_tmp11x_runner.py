"""Correlate TMP11x observations, finite watches and cooperative jobs."""

import argparse
import asyncio
import json
import math
import os
import subprocess
import sys
from contextlib import asynccontextmanager
from dataclasses import asdict, dataclass, field, replace

from hil_tmp11x_protocol import (
    ENVELOPE, MODELS, U32_MAX, U64_MAX, ProtocolError, ReplyDecoder, encode_request, integer, require_scope,
)
from hil_tmp11x_polling import run_polling
from hil_tmp11x_power_on import check_comparison, check_power_on, validate_power_on
from hil_tmp11x_soak import run_ready_soak
from hil_tmp11x_trigger import run_trigger_only
from hil_tmp11x_reset import run_reset_unverified
from hil_tmp11x_scratch import run_scratch, validate_scratch
from hil_tmp11x_adoption import ADMISSION_ERRORS, candidate_settings, check_adoption
from hil_tmp11x_observations import (
    SCAN_COMMANDS, TMP116_MODELS, TRANSPORT_ERRORS, check_config, check_identity as _check_identity,
    check_scan, decode_id, expect, nullable_integer as _nullable_integer, observation_steps,
)

OBSERVATIONS = ("version", "model", "addr", "caps", "health", "settings", "jobs", "bus",
                "latest", "xfer", "read", "identity", "config", "status", "dump", "eeprom", "unique-id")
JOB_KINDS = {"init": ("INITIALIZE", "null"), "recover": ("RECOVER", "null"), "adopt": ("ADOPT", "null"),
             "configure": ("CONFIGURE", "null"), "read": ("READ", "LATEST"),
             "tryfresh": ("READ", "CONTINUOUS_FRESH"), "oneshot": ("READ", "ONE_SHOT")}
READ_STATUSES = TRANSPORT_ERRORS | {
    "OK", "INVALID_PARAM", "INVALID_CONFIG", "NOT_BOUND", "NOT_INITIALIZED", "UNSUPPORTED",
    "CLOCK_REQUIRED", "BUSY", "IDENTITY_MISMATCH", "EEPROM_UNSAFE", "CONFIG_DIRTY", "CONFIG_MISMATCH",
    "MEASUREMENT_NOT_READY", "OPERATION_TIMEOUT", "WORK_LIMIT", "CANCELLED", "RESULT_NOT_AVAILABLE", "TOKEN_MISMATCH",
}
TERMINAL_STATUSES = READ_STATUSES | {"I2C_NOT_STARTED"}


@dataclass(frozen=True)
class ExpectedTarget:
    library: str
    firmware: str
    build: str
    target: str
    model: str
    address: int
    protocol: int = 1
    program_reset: bool = False

    def check_route(self, record):
        if (record["model"], record["addr"]) != (self.model, str(self.address)):
            raise ProtocolError("model or address differs from expected target")

    def check_version(self, record):
        self.check_route(record)
        for key in ("library", "firmware", "build", "target"):
            if record.get(key) in (None, "null") or record[key] != getattr(self, key):
                raise ProtocolError(f"unknown or mismatched {key}")


@dataclass
class Reply:
    rows: list[dict[str, str]]
    terminal: dict[str, str]


@dataclass
class PowerOnReply:
    initial: dict[str, str]
    capture: Reply
    after_capture: dict[str, str]
    comparison: dict[str, str] | None = None
    after_comparison: dict[str, str] | None = None

    @property
    def ok(self):
        if self.capture.terminal["status"] != "OK":
            return False
        end = self.comparison
        return end is None or (end["status"] == "OK" and end["matching_fields"] == end["selected_fields"])


@dataclass
class RetainedReply:
    initial: dict[str, str]
    ordinary: dict[str, str]
    after_ordinary: dict[str, str]
    retained: dict[str, str] | None = None
    final: dict[str, str] | None = None
    latest: dict[str, str] | None = None

    @property
    def ok(self):
        return self.retained is not None and self.retained["status"] == "OK"


@dataclass
class ObservationCampaign:
    version: dict[str, str]
    initial: dict[str, str] | None = None
    identity: dict[str, str] | None = None
    capabilities: dict[str, str] | None = None
    configuration: dict[str, str] | None = None
    temperature: dict[str, str] | None = None
    eeprom: Reply | None = None
    registers: Reply | None = None
    checkpoints: dict[str, dict[str, str]] = field(default_factory=dict)
    final: dict[str, str] | None = None
    failure: str | None = None

    @property
    def ok(self):
        return (self.failure is None and self.final is not None and self.registers is not None
                and self.registers.terminal["status"] == "OK")


def _transfer_counts(record):
    counts = {key: integer(record, key, 0, U32_MAX)
              for key in ("pointer_writes", "data_writes", "reads", "mux_writes")}
    integer(record, "saturated", 0, 1)
    return counts


@dataclass
class JobReply:
    admission: dict[str, str]
    control: dict[str, str] | None = None
    operation: dict[str, str] | None = None
    retrieval: dict[str, str] | None = None

    @property
    def ok(self):
        return (self.operation is not None and self.operation["op_status"] == "OK"
                and self.retrieval is not None and self.retrieval["status"] == "OK")


def _check_flags(op, key):
    if integer(op, key, 0, 0xffff) & ~0xe000:
        raise ProtocolError(f"invalid CONFIG flags in {key}")


def _check_temperature(word):
    raw = integer(word, "raw", 0, 0xffff)
    if integer(word, "counts", -32768, 32767) != (raw if raw < 32768 else raw - 65536):
        raise ProtocolError("signed counts differ from the TEMP word")
    _nullable_integer(word, "at", 0, U32_MAX)
    if word.get("trust") not in {"VERIFIED", "DIRTY", "UNKNOWN"}:
        raise ProtocolError("missing or invalid sample trust")
    integer(word, "generation", 0, U32_MAX)


def _check_ordinary_read(sample):
    if sample["status"] not in READ_STATUSES:
        raise ProtocolError("invalid TEMP read status")
    register = sample.get("source") == "REGISTER"
    success = sample["status"] == "OK"
    if register:
        if sample.get("fresh") != "null" or "valid" in sample:
            raise ProtocolError("invalid register observation")
    elif integer(sample, "valid", 0, 1) != success:
        raise ProtocolError("sample validity differs from TEMP status")
    if not success:
        possible = "8192" if sample["status"] in TRANSPORT_ERRORS else "0"
        if ("cleared" in sample or
                (sample.get("raw"), sample.get("at"), sample.get("possible_cleared")) != ("null", "null", possible)):
            raise ProtocolError("invalid failed TEMP read evidence")
        return
    _check_temperature(sample)
    if sample.get("cleared") != "8192" or "possible_cleared" in sample:
        raise ProtocolError("TEMP read lacks DATA_READY clear evidence")
    if register:
        if (sample.get("ptr"), sample.get("reg")) != ("0", "TEMP"):
            raise ProtocolError("expected the TEMP register")
        integer(sample, "startup_proven", 0, 1)
    else:
        if (sample.get("source"), sample.get("fresh")) != ("LATEST", "0"):
            raise ProtocolError("expected latest sample without freshness evidence")
        integer(sample, "offset_state", 0, 3)
        _nullable_integer(sample, "offset_counts", -32768, 32767)


def _check_retained_sample(sample, model, generation, attempts):
    """Both TEMP operations publish LATEST. A failure may consume READY without a sample."""
    _check_ordinary_read(sample)
    status = sample["status"]
    if status == "OK":
        expect(sample, valid=1, source="LATEST", fresh=0, trust="VERIFIED", generation=generation,
               offset_state=int(model in TMP116_MODELS), offset_counts="null")
        integer(sample, "at", 0, U32_MAX)
    else:
        expect(sample, valid=0)
        if {"counts", "source", "fresh", "trust", "generation", "offset_state", "offset_counts"} & sample.keys():
            raise ProtocolError("failed TEMP read published sample fields")
    if "ptr" in sample or "reg" in sample:
        raise ProtocolError("expected a managed TEMP acquisition")
    # Adapter budget or routing failures can precede physical dispatch.
    if status in TRANSPORT_ERRORS:
        valid = attempts == 1 or (attempts == 0 and status != "I2C_SHORT_TRANSFER")
    else:
        valid = attempts == int(status == "OK")
    if not valid:
        raise ProtocolError("TEMP attempt count contradicts status")


@dataclass
class WatchReply:
    admission: dict[str, str]
    samples: list[dict[str, str]]
    counters: dict[str, str] | None = None
    oneshot: bool = False
    stop: Reply | None = None

    @property
    def done(self):
        return bool(self.samples) and self.samples[-1]["done"] == "1"

    @property
    def ok(self):
        return (self.done and self.samples[-1]["status"] == "OK"
                and self.counters is not None and self.counters["status"] == "OK")

    @property
    def published_write(self):
        return bool(self.samples) and self.samples[-1]["campaign_write_possible"] == "1"

    def check_shot(self, operation):
        token = integer(operation, "token", 1, U32_MAX)
        if self.samples and token != int(self.samples[-1]["token"]) + 1:
            raise ProtocolError("unexpected one-shot watch operation token")
        if (operation.get("kind"), operation.get("read_kind")) != ("READ", "ONE_SHOT"):
            raise ProtocolError("expected a one-shot read operation")
        integer(operation, "op_detail", -(1 << 31), (1 << 31) - 1)
        write = integer(operation, "write_possible", 0, 1)
        if operation.get("op_status") not in TERMINAL_STATUSES:
            raise ProtocolError("unknown or nonterminal one-shot operation status")
        _check_operation_evidence(operation, "ONE_SHOT")
        return bool(write)

    def accept_sample(self, record):
        index = len(self.samples)
        if (self.done or record["type"] != "watch" or record["cmd"] != "watch"
                or record["req"] != self.admission["req"] or record["index"] != str(index)):
            raise ProtocolError("unexpected watch record, request or sample index")
        if record["id"] != self.admission["id"]:
            raise ProtocolError("reported device ID changed during a TEMP watch")
        remaining = int(self.admission["remaining"]) - index - 1
        if record.get("remaining") != str(remaining):
            raise ProtocolError("unexpected remaining watch count")
        done = remaining == 0 or record["status"] != "OK"
        if integer(record, "done", 0, 1) != done:
            raise ProtocolError("watch completion disagrees with count or status")
        write = self.published_write
        if self.oneshot:
            # First admission already owns a token. A subsequent start can
            # exhaust the serial space before creating another operation.
            exhausted = (self.samples and self.samples[-1]["token"] == str(U32_MAX)
                         and record["status"] == "WORK_LIMIT")
            if exhausted:
                if any(key in record for key in ("token", "op_status", "write_possible", "valid")):
                    raise ProtocolError("operation evidence after token exhaustion")
            else:
                if (record.get("op_status"), record.get("op_detail")) != (record["status"], record["detail"]):
                    raise ProtocolError("watch sample differs from one-shot outcome")
                write = self.check_shot(record) or write
        else:
            _check_ordinary_read(record)
        if integer(record, "campaign_write_possible", 0, 1) != write:
            raise ProtocolError("unexpected cumulative watch write evidence")
        self.samples.append(record)

    def accept_stop(self, reply):
        end = reply.terminal
        if end["id"] != self.admission["id"] or end["status"] != "OK":
            raise ProtocolError("unconfirmed watch stop")
        active = integer(end, "active", 0, 1)
        if active == self.done:
            raise ProtocolError("stop disagrees with watch completion")
        write = False
        if active:
            if (end.get("watch_req"), end.get("completed")) != (self.admission["req"], str(len(self.samples))):
                raise ProtocolError("stop identifies a different watch or sample count")
            write = self.published_write
            if reply.rows:
                if not self.oneshot:
                    raise ProtocolError("ordinary watch stop delivered an operation")
                write = self.check_shot(reply.rows[0]) or write
            elif self.oneshot and not self.samples:
                raise ProtocolError("stop lost the first admitted one-shot operation")
        elif reply.rows or "watch_req" in end or "completed" in end:
            raise ProtocolError("inactive stop reported an active watch")
        if integer(end, "write_possible", 0, 1) != write:
            raise ProtocolError("stop disagrees with published or interrupted writes")
        self.stop = reply


def _check_operation_evidence(op, read_kind):
    callbacks = integer(op, "callbacks", 0, U32_MAX)
    physical = op.get("last_physical_status")
    if callbacks:
        if physical != "OK" and physical not in TRANSPORT_ERRORS:
            raise ProtocolError("missing or invalid last physical status")
        integer(op, "last_detail", -(1 << 31), (1 << 31) - 1)
    elif physical != "null" or op["write_possible"] != "0" or "last_detail" in op:
        raise ProtocolError("physical evidence without a callback")
    if op["op_status"] == "OK" and physical != "OK":
        raise ProtocolError("successful job lacks a successful final transfer")
    for key in ("cleared", "possible_cleared", "observed_flags"):
        _check_flags(op, key)
        if not callbacks and op[key] != "0":
            raise ProtocolError("flag evidence without a callback")
    trusts = {"VERIFIED", "DIRTY", "UNKNOWN"}
    last_raw = _nullable_integer(op, "last_raw", 0, 0xffff)
    if op["op_status"] == "I2C_NOT_STARTED" or "write_refused_detail" in op or "target_attempts" in op:
        detail = integer(op, "write_refused_detail", -(1 << 31), (1 << 31) - 1)
        # A failed read would have ended the job before the refused write.
        read_fields = {"last_ptr", "last_at", "last_cleared", "last_trust", "last_generation", "last_startup_proven"}
        if (read_kind not in {"null", "ONE_SHOT"} or physical != "OK"
                or last_raw is not None or not read_fields.isdisjoint(op) or op["possible_cleared"] != "0"
                or integer(op, "target_attempts", 1, U32_MAX) != callbacks - 1
                or op["op_status"] not in {"I2C_NOT_STARTED", "OPERATION_TIMEOUT"}
                or (op["op_status"] == "I2C_NOT_STARTED" and op.get("op_detail") != str(detail))):
            raise ProtocolError("inconsistent pre-START write refusal")
    if last_raw is not None:
        if physical != "OK" or op.get("last_trust") not in trusts:
            raise ProtocolError("invalid last read evidence")
        integer(op, "last_ptr", 0, 15)
        _nullable_integer(op, "last_at", 0, U32_MAX)
        _check_flags(op, "last_cleared")
        integer(op, "last_generation", 0, U32_MAX)
        integer(op, "last_startup_proven", 0, 1)
    valid = integer(op, "valid", 0, 1)
    if valid != (read_kind != "null" and op["op_status"] == "OK"):
        raise ProtocolError("sample validity differs from read outcome")
    if valid:
        _check_temperature(op)
        if op.get("last_ptr") != "0" or int(op["raw"]) != last_raw:
            raise ProtocolError("sample differs from the final TEMP word")
        if (op["at"] != op["last_at"] or op["trust"] != op["last_trust"]
                or op["generation"] != op["last_generation"] or op["last_cleared"] != "8192"
                or not int(op["cleared"]) & 8192 or op["possible_cleared"] != "0"):
            raise ProtocolError("sample differs from final TEMP observation or read effects")
        if read_kind == "ONE_SHOT":
            # Guard, preflight, shutdown, baseline, trigger, ready poll and TEMP.
            if (callbacks < 7 or op["write_possible"] != "1" or not int(op["observed_flags"]) & 8192
                    or op["trust"] != "VERIFIED" or op["last_startup_proven"] != "1"):
                raise ProtocolError("successful one-shot lacks guarded conversion evidence")
        elif op["write_possible"] != "0":
            raise ProtocolError("passive acquisition reported a possible write")
        elif read_kind == "CONTINUOUS_FRESH":
            retained = integer(op, "ready_at_admission", 0, 1)
            # A retained READY needs only the new EEPROM guard and TEMP read.
            # Otherwise this job must also have observed READY in CONFIG.
            if int(op["observed_flags"]) & 8192:
                ready = callbacks >= 3
            else:
                ready = retained and callbacks == 2 and op["observed_flags"] == "0" and op["cleared"] == "8192"
            if not ready or op["trust"] != "VERIFIED" or op["last_startup_proven"] != "1":
                raise ProtocolError("continuous-fresh job lacks guarded readiness evidence")
        if op.get("source") != read_kind or op.get("fresh") != ("0" if read_kind == "LATEST" else "1"):
            raise ProtocolError("sample provenance differs from the admitted read kind")
        integer(op, "offset_state", 0, 3)
        _nullable_integer(op, "offset_counts", -32768, 32767)


class ObservationSession:
    """One serialized connection. The transport owner opens and closes its streams."""

    _poll_sleep = staticmethod(asyncio.sleep)

    def __init__(self, reader, writer, expected: ExpectedTarget, *, timeout=5.0,
                 byte_limit=1024 * 1024, boot_default=None):
        if not math.isfinite(timeout) or timeout <= 0:
            raise ValueError("timeout must be positive and finite")
        if type(byte_limit) is not int or byte_limit <= 0:
            raise ValueError("byte limit must be a positive integer")
        self.reader = reader
        self.writer = writer
        self.expected = expected
        self._selected_target = expected
        self._boot_default = boot_default
        self.timeout = timeout
        self.remaining = byte_limit
        self.decoder = ReplyDecoder(protocol=expected.protocol)
        self.session = 0
        self.last_request = 0
        self._busy = False
        self._failed = False
        self._last_reported_id = None
        self._deadline = math.inf
        self._last_counts = None
        self._counter_error = None
        self._retained_reads = None

    async def _bounded(self, action, *args):
        if self._failed or self._busy:
            raise ProtocolError("connection failed or request already in progress")
        self._busy = True
        try:
            self._deadline = asyncio.get_running_loop().time() + self.timeout
            result = await asyncio.wait_for(action(*args), self.timeout)
            self._check_deadline()
            return result
        except BaseException:
            # Cancellation, timeout and transport loss invalidate this connection.
            self._failed = True
            raise
        finally:
            self._busy = False
            self._deadline = math.inf

    def _check_deadline(self):
        if asyncio.get_running_loop().time() >= self._deadline:
            raise asyncio.TimeoutError("session deadline expired")

    def _count(self, size):
        if size > self.remaining:
            raise ProtocolError("session byte limit exceeded")
        self.remaining -= size

    async def _send(self, frame):
        self._check_deadline()
        self._count(len(frame))
        self.writer.write(frame)
        # A serial frame can require several port writes after its intent is journaled.
        if hasattr(self.writer, "drain_until"):
            await self.writer.drain_until(self._deadline)
        else:
            await self.writer.drain()

    async def _receive(self):
        # The transport constructs its StreamReader with a finite line limit.
        line = await self.reader.readline()
        if not line:
            raise ProtocolError("EOF while waiting for a complete reply")
        self._count(len(line))
        record = self.decoder.decode_line(line)
        if record["type"] == "error":
            raise ProtocolError(f"firmware framing error: {record['reason']}")
        # A caller that will explicitly bind may also encounter the board's
        # default model. Pin the first report until that bind is requested.
        if self._last_reported_id is None and record["model"] == self._boot_default:
            # A mask-3 image with an explicit 0x49 selection boots at 0x48.
            address = 72 if self.expected.address == 73 else self.expected.address
            self.expected = replace(self.expected, model=self._boot_default, address=address)
        self.expected.check_route(record)
        self._last_reported_id = record["id"]
        return record

    async def connect(self, *, bootstrap_id=None):
        """Consume the boot header, or explicitly query version when joining mid-boot."""
        if self.session:
            raise ProtocolError("session already established")
        return await self._bounded(self._connect, bootstrap_id)

    async def _connect(self, bootstrap_id):
        if bootstrap_id is not None:
            await self._send(encode_request(0, bootstrap_id, "version", protocol=self.expected.protocol))
        record = await self._receive()
        announced = record["type"] == "session"
        if announced:
            self.expected.check_version(record)
            if record["last_req"] != "0":
                raise ProtocolError("unexpected boot watermark")
            if self._boot_default is not None and record["id"] != "null":
                raise ProtocolError("unexpected identity in a cold boot announcement")
        if bootstrap_id is not None:
            if announced:
                record = await self._receive()
            if (record["type"], record["cmd"], record["req"], record.get("rows"),
                record.get("status")) != ("end", "version", str(bootstrap_id), "0", "OK"):
                raise ProtocolError("missing matching bootstrap terminal")
            self.expected.check_version(record)
            if announced and record["last_req"] != "0":
                raise ProtocolError("unexpected request during bootstrap")
        elif not announced:
            raise ProtocolError("expected session announcement")
        self.session = int(record["session"])
        self.last_request = int(record["last_req"])
        return record

    async def bind_selected(self, model, *, bus_hz, address_mask, verify_scope):
        """Select the declared route once from an untouched ordinary v2 boot."""
        target = self._selected_target
        if (not self.session or self.last_request or target.protocol != 2 or self._boot_default != "TMP117"
                or self.expected.model != self._boot_default or self._last_reported_id != "null"
                or model not in MODELS or model != target.model):
            raise ProtocolError("explicit bind requires the selected BOM model and a fresh TMP117 boot")
        if (type(address_mask) is not int or address_mask not in (1, 3, 8)
                or self.expected.address != (75 if address_mask == 8 else 72)
                or not 72 <= target.address <= 75 or not address_mask & (1 << (target.address - 72))
                or type(bus_hz) is not int or not 1 <= bus_hz <= 400000):
            raise ProtocolError("explicit bind outside the authorized bus profile")
        return await self._bounded(self._bind_selected, bus_hz, address_mask, verify_scope)

    async def _bind_selected(self, bus_hz, address_mask, verify_scope):
        evidence = {}

        async def query(label, *tokens, **fields):
            end = evidence[label] = (await self._request(*tokens)).terminal
            expect(end, status="OK", id="null", rows=0, **fields)
            if tokens[0] == "xfer":
                self._direct_observation_counts(end)
                expect(end, reads=0, pointer_writes=0, retained_reads=0, saturated=0)

        require_scope(verify_scope)
        await query("bus", "bus", bus_hz=bus_hz, authorized_mask=address_mask)
        await query("jobs", "jobs", state="FREE", token="null", kind="null", read_kind="null", op_status="null")
        await query("health", "health", state=0, initialized=0, online=0, successes=0, failures=0)
        await query("before", "xfer")
        require_scope(verify_scope)
        self.expected = self._selected_target
        self._boot_default = None
        await query("bind", "bind", self.expected.model, str(self.expected.address))
        await query("after", "xfer")
        return evidence

    async def observe(self, command: str) -> Reply:
        """Return ordered rows and the matching terminal, including device failures."""
        if not self.session:
            raise ProtocolError("connect before sending a request")
        if command not in OBSERVATIONS:
            raise ValueError("unsupported synchronous observation")
        if command == "unique-id" and self.expected.protocol != 2:
            raise ValueError("unique-id requires protocol 2")
        return await self._bounded(self._observe, command)

    async def _observe(self, command):
        cached_id = self._last_reported_id
        reply = await self._request(command)
        if command == "unique-id":
            self._check_observation(command, reply, cached_id, None)
        return reply

    async def run_retained_temp(self, *, verify_scope=None) -> RetainedReply:
        """Prime TEMP with an ordinary managed read and check one receive on the same connection."""
        if not self.session:
            raise ProtocolError("connect before sending a request")
        if self.expected.protocol != 2:
            raise ValueError("read-retained requires protocol 2")
        return await self._bounded(self._retained_temp, verify_scope)

    async def _retained_temp(self, verify_scope):
        target = self._last_reported_id
        model = self.expected.model
        group = "TMP116" if model in TMP116_MODELS else "TMP117_LIKE"
        if target == "null" or decode_id(int(target))[0] != group:
            raise ProtocolError("retained TEMP requires a compatible verified target")

        async def query(command, **kwargs):
            end = (await self._request(command, **kwargs)).terminal
            expect(end, id=target)
            return end

        support = int(model not in TMP116_MODELS)
        expect(await query("caps"), status="OK", retained_temp=1, offset=support,
               addressed_reset=support, eeprom_words=4 - support)
        expect(await query("health"), status="OK", initialized=1)
        settings = await query("settings")
        expect(settings, status="OK", trust="VERIFIED", dirty_reason=0, affected=0)
        generation = integer(settings, "generation", 0, U32_MAX)
        initial = await query("xfer")
        before = self._direct_observation_counts(initial)
        if verify_scope is not None:
            require_scope(verify_scope)
        ordinary = await query("read")
        after = await query("xfer")
        counts = self._direct_observation_counts(after)
        _check_retained_sample(ordinary, model, generation, counts["reads"] - before["reads"])
        result = RetainedReply(initial, ordinary, after)
        if ordinary["status"] != "OK":
            return result
        if verify_scope is not None:
            require_scope(verify_scope)
        result.retained = await query("read-retained")
        result.final = await query("xfer", allow_retained=True)
        if self._direct_observation_counts(result.final) != counts:
            raise ProtocolError("unexpected combined transfer during retained TEMP")
        attempts = int(result.final["retained_reads"]) - int(after["retained_reads"])
        _check_retained_sample(result.retained, model, generation, attempts)
        if result.ok and (int(result.retained["at"]) - int(ordinary["at"])) & 0x80000000:
            raise ProtocolError("retained TEMP timestamp went backwards")
        result.latest = await query("latest")
        if "possible_cleared" in result.latest:
            raise ProtocolError("cache query cannot consume DATA_READY")
        expected = result.retained if result.ok else ordinary
        keys = ("raw", "counts", "at", "source", "fresh", "trust", "generation", "offset_state", "offset_counts")
        expect(result.latest, status="OK", valid=1, cleared=0, **{key: expected[key] for key in keys})
        return result

    async def run_power_on_image(self, *witness, compare=None, verify_scope=None, fresh=False) -> PowerOnReply:
        """Capture before initialization. Only compare this request's qualified image."""
        if not self.session:
            raise ProtocolError("connect before sending a request")
        if self.expected.protocol != 2:
            raise ValueError("power-on-image requires protocol 2")
        compare = tuple(compare) if compare is not None else None
        selection = validate_power_on(self.expected.model, witness, compare)
        return await self._bounded(self._power_on_image, witness, compare, selection, verify_scope, fresh)

    async def _power_on_image(self, witness, compare, selection, verify_scope, fresh):
        prior = self._last_reported_id
        initial = (await self._request("xfer")).terminal
        expect(initial, id=prior)
        before = self._direct_observation_counts(initial)
        if fresh:
            # Refuse contradictory traffic before CONFIG can consume flags.
            expect(initial, detail=0)
            fields = {*ENVELOPE, "status", "detail", "rows", "pointer_writes", "data_writes",
                      "reads", "retained_reads", "mux_writes", "saturated"}
            if self.expected.program_reset:
                fields.update(("general_calls", "alert_responses"))
                expect(initial, general_calls=0, alert_responses=0)
            if set(initial) != fields or prior != "null" or any(before.values()) or self._retained_reads:
                raise ProtocolError("expected untouched direct counters")
        if verify_scope is not None:
            require_scope(verify_scope)
        capture = await self._request("power-on-image", *witness)
        after = (await self._request("xfer")).terminal
        expect(after, id=capture.terminal["id"])
        counts = self._direct_observation_counts(after)
        if fresh:
            expect(after, detail=0)
            if self.expected.program_reset:
                expect(after, general_calls=0, alert_responses=0)
            if set(after) != fields:
                raise ProtocolError("unexpected direct counters")
            if capture.rows:
                expect(capture.rows[0], startup_proven=0)
        check_power_on(capture, prior, self.expected.model, counts["reads"] - before["reads"])
        result = PowerOnReply(initial, capture, after)
        if selection and result.ok:
            if verify_scope is not None:
                require_scope(verify_scope)
            end = (await self._request("compare-defaults", capture.terminal["req"], *compare)).terminal
            final = (await self._request("xfer")).terminal
            expect(final, id=capture.terminal["id"])
            if self._direct_observation_counts(final) != counts:
                raise ProtocolError("defaults comparison caused bus traffic")
            check_comparison(end, capture, *selection)
            result.comparison, result.after_comparison = end, final
        return result

    async def run_adopt(self, *profile, verify_scope=None) -> Reply:
        """Verify and install an explicit live target without sensor writes."""
        if not self.session:
            raise ProtocolError("connect before sending a request")
        if self.expected.protocol != 2:
            raise ValueError("adopt requires protocol 2")
        candidate = candidate_settings(self.expected.model, profile)
        return await self._bounded(self._checked_adoption, candidate, verify_scope, self._request, "adopt", *profile)

    async def _checked_adoption(self, candidate, verify_scope, perform, *args):
        prior = self._last_reported_id
        initial = (await self._request("xfer")).terminal
        expect(initial, id=prior)
        before = self._direct_observation_counts(initial)
        if verify_scope is not None:
            require_scope(verify_scope)
        reply = await perform(*args)
        final = (await self._request("xfer")).terminal
        reads = self._direct_observation_counts(final)["reads"] - before["reads"]
        op = None
        if isinstance(reply, JobReply):
            expect(reply.admission, id=prior)
            if reply.admission["status"] != "OK":
                if reply.admission["status"] not in ADMISSION_ERRORS or "token" in reply.admission:
                    raise ProtocolError("invalid adoption admission refusal")
                expect(final, id=prior, reads=before["reads"])
                return reply
            op, end = reply.operation, reply.retrieval
            if op is None:
                raise ProtocolError("lost adoption result")
            expect(reply.control, id=end["id"])
            status = op["op_status"]
        else:
            end = reply.terminal
            status = end["status"]
        expect(final, id=end["id"])
        if not reads or prior != "null" or (status in TRANSPORT_ERRORS and end.get("failed_ptr") == "15"):
            expect(end, id=prior)
        if status not in READ_STATUSES:
            raise ProtocolError("unknown adoption status")
        if status == "BUSY" and not reads and "live_match" not in end:
            return reply
        check_adoption(end, op, status, self.expected.model, candidate, reads)
        if status == "OK":
            settings = (await self._request("settings")).terminal
            expect(settings, status="OK", id=end["id"], trust="VERIFIED", verified_at=end["config_at"],
                   dirty_reason=0, affected=0, **candidate)
            integer(settings, "generation", 0, U32_MAX)
            if op is not None:
                expect(op, last_generation=settings["generation"])
        return reply

    async def run_observation_campaign(self) -> ObservationCampaign:
        """Check each observation and its transfer attempts on the selected direct route."""
        if not self.session:
            raise ProtocolError("connect before starting an observation campaign")
        return await self._bounded(self._run_observation_campaign)

    async def run_polling_campaign(self, observation: ObservationCampaign):
        """Check read-to-clear and nominal READY spacing after a bound-only observation."""
        if (not self.session or not observation.ok or observation.final["session"] != str(self.session)
                or observation.final["req"] != str(self.last_request)):
            raise ProtocolError("polling requires a successful observation on this session at the current request")
        return await self._bounded(run_polling, self, observation, _check_ordinary_read, self._poll_sleep)

    async def run_soak_campaign(self, observation: ObservationCampaign, samples, result, *,
                                snapshot_ms=600_000, sink=None, poll_ms=None):
        """Read TEMP after each DATA_READY for a finite count; each request keeps its own deadline."""
        if not self.session or not observation.ok or observation.final["session"] != str(self.session):
            raise ProtocolError("soak requires a successful observation on this session")
        return await run_ready_soak(self, observation, samples, result, check_read=_check_ordinary_read,
                                    sleep=self._poll_sleep, snapshot_ms=snapshot_ms, sink=sink,
                                    poll_ms=poll_ms)

    def _record_counts(self, record, allow_retained=False):
        # A later snapshot in this boot cannot repair earlier lost evidence.
        if self._counter_error is not None:
            return
        try:
            counts = _transfer_counts(record)
            if record["saturated"] == "1" or U32_MAX in counts.values():
                raise ProtocolError("transfer counters reached saturation")
            if self._last_counts is not None and any(value < self._last_counts[key] for key, value in counts.items()):
                raise ProtocolError("since-boot transfer counter decreased")
            if counts["pointer_writes"] != counts["reads"]:
                raise ProtocolError("combined word-read attempt counters disagree")
            if self.expected.protocol == 2:
                retained = integer(record, "retained_reads", 0, U32_MAX - 1)
                if counts["reads"] + retained >= U32_MAX:
                    raise ProtocolError("aggregate adapter read counter reached saturation")
                if self._retained_reads is not None and not 0 <= retained - self._retained_reads <= int(allow_retained):
                    raise ProtocolError("unexpected retained TEMP counter change")
                self._retained_reads = retained
            elif "retained_reads" in record:
                raise ProtocolError("v1 cannot report retained TEMP")
            self._last_counts = counts
        except ProtocolError as error:
            self._counter_error = str(error)

    def require_mutation_capacity(self, *, reads, rows=0):
        """After a checked v2 xfer, allow for the write and three follow-up commands."""
        if (self.last_request + 4 > U32_MAX or self.decoder.previous_seq + 4 + rows > U64_MAX
                or self._last_counts["reads"] + self._retained_reads + reads >= U32_MAX
                or self._last_counts["data_writes"] + 1 >= U32_MAX):
            raise ProtocolError("insufficient ID or transfer counter headroom for mutation evidence")

    def _direct_observation_counts(self, record):
        if record["status"] != "OK":
            raise ProtocolError(f"counter query returned {record['status']}")
        if self._counter_error is not None:
            raise ProtocolError(self._counter_error)
        if self._last_counts["data_writes"]:
            raise ProtocolError("sensor data-write attempts since boot")
        if self._last_counts["mux_writes"]:
            raise ProtocolError("unexpected mux attempts on direct route")
        return self._last_counts

    def _check_observation(self, command, reply, cached_id, prior_config):
        end = reply.terminal
        status = end["status"]
        model = self.expected.model
        if status not in READ_STATUSES:
            raise ProtocolError("unknown observation status")
        if command == "identity":
            _check_identity(end, cached_id, model)
            if status == "IDENTITY_MISMATCH":
                return 1, 1
        elif command == "caps":
            if status == "OK":
                supported = int(model not in TMP116_MODELS)
                expect(end, offset=supported, addressed_reset=supported, eeprom_words=4 - supported)
                if self.expected.protocol == 2:
                    integer(end, "retained_temp", 0, 1)
            return 0, 0
        elif command == "config":
            check_config(end, protocol=self.expected.protocol)
        elif command == "read":
            expect(end, source="REGISTER")
            _check_ordinary_read(end)
        else:
            return check_scan(reply, cached_id, model, prior_config, protocol=self.expected.protocol)
        return int(status == "OK"), int(status == "OK" or status in TRANSPORT_ERRORS)

    async def _run_observation_campaign(self):
        version = (await self._request("version")).terminal
        result = ObservationCampaign(version)
        if version["status"] != "OK":
            result.failure = "campaign version query failed"
            return result
        result.initial = (await self._request("xfer")).terminal
        cached_id = version["id"]
        expect(result.initial, id=cached_id)
        try:
            previous = self._direct_observation_counts(result.initial)
        except ProtocolError as error:
            result.failure = f"initial counters: {error}"
            return result

        for command, attribute in observation_steps(self.expected.protocol):
            reply = await self._request(command)
            end = reply.terminal
            scan = command in SCAN_COMMANDS
            setattr(result, attribute, reply if scan else end)
            # Keep the counter reply even when the device returned a correlated failure.
            result.final = (await self._request("xfer")).terminal
            result.checkpoints[command] = result.final
            expect(result.final, id=end["id"])
            if command != "identity" and not scan:
                expect(end, id=cached_id)
            changed_target = scan and end["id"] != cached_id
            if changed_target:
                # Identity-first scans can discover a replacement, including an incompatible ID.
                self._failed = True
            try:
                counters = self._direct_observation_counts(result.final)
                minimum, maximum = self._check_observation(command, reply, cached_id, result.configuration)
                if not minimum <= counters["reads"] - previous["reads"] <= maximum:
                    self._counter_error = f"counter change disagrees with {command} request"
                    raise ProtocolError(self._counter_error)
                if changed_target:
                    raise ProtocolError(f"{command} returned {end['status']} with a changed target ID")
                if end["status"] != "OK":
                    raise ProtocolError(f"{command} returned {end['status']}")
            except ProtocolError as error:
                result.failure = str(error)
                break
            cached_id, previous = end["id"], counters
        return result

    async def run_watch(self, count, interval_ms, *, stop_after_samples=None) -> WatchReply:
        """Observe a finite TEMP watch and a passive xfer request under one deadline."""
        return await self._watch(count, interval_ms, None, stop_after_samples)

    async def _watch(self, count, interval_ms, shot_timeout, stop_after):
        if not self.session:
            raise ProtocolError("connect before sending a request")
        if type(count) is not int or not 1 <= count <= 65535:
            raise ValueError("watch count must be 1 through 65535")
        if type(interval_ms) is not int or not 1 <= interval_ms <= 0x7fffffff:
            raise ValueError("invalid watch interval")
        if stop_after is not None and (type(stop_after) is not int or not 0 <= stop_after <= count):
            raise ValueError("stop sample count must be between zero and the watch count")
        return await self._bounded(self._run_watch, count, interval_ms, shot_timeout, stop_after)

    async def _run_watch(self, count, interval_ms, shot_timeout, stop_after):
        options = () if shot_timeout is None else ("--oneshot", str(shot_timeout))
        admission = (await self._request("watch", str(count), str(interval_ms), *options)).terminal
        result = WatchReply(admission, [], oneshot=shot_timeout is not None)
        if admission["status"] == "OK":
            if admission.get("remaining") != str(count):
                raise ProtocolError("watch admission differs from requested count")
            result.counters = (await self._request("xfer", watch=result)).terminal
            if result.counters["id"] != admission["id"]:
                raise ProtocolError("reported device ID changed during watch counter query")
            if result.counters["status"] == "OK" and self._counter_error is not None:
                raise ProtocolError(self._counter_error)
            while not result.done and (stop_after is None or len(result.samples) < stop_after):
                result.accept_sample(await self._receive())
            if stop_after is not None:
                result.accept_stop(await self._request("stop", watch=result))
        return result

    async def _request(self, command, *args, watch=None, allow_retained=False, program_result=False):
        if program_result and (self.expected.protocol != 2 or command != "job" or len(args) != 2 or args[0] != "result"):
            raise ValueError("PROGRAM evidence requires a v2 job result")
        request = self.last_request + 1
        await self._send(encode_request(self.session, request, command, *args, protocol=self.expected.protocol))
        self.last_request = request
        rows = []
        while True:
            record = await self._receive()
            if watch is not None and record["type"] == "watch":
                if rows:
                    raise ProtocolError("published watch sample after stop operation")
                watch.accept_sample(record)
                continue
            if record["req"] != str(request) or record["cmd"] != command:
                raise ProtocolError("reply belongs to another request or command")
            if int(record["index"]) != len(rows):
                raise ProtocolError("row index or terminal count differs from received rows")
            if rows and record["id"] != rows[0]["id"]:
                raise ProtocolError("reported device ID changed within the reply")
            if record["type"] == "end":
                if command == "jobs" and self.expected.protocol == 2 and record.get("state") == "FREE":
                    expect(record, token="null", kind="null", read_kind="null", op_status="null")
                if command == "xfer" and record["status"] == "OK":
                    self._record_counts(record, allow_retained)
                if command == "version" and record["status"] == "OK":
                    self.expected.check_version(record)
                    if record["last_req"] != str(request) or rows:
                        raise ProtocolError("unexpected version watermark or rows")
                return Reply(rows, record)
            if program_result and rows:
                if record["type"] != "row" or rows[0].get("kind") != "PROGRAM" or len(rows) >= 7:
                    raise ProtocolError("unexpected PROGRAM evidence row")
            elif command == "stop" or (command == "job" and args[0] == "result"):
                if record["type"] != "operation" or rows:
                    raise ProtocolError("unexpected record while waiting for operation terminal")
            elif command == "program-reload" and self.expected.protocol == 2:
                if record["type"] != "row" or len(rows) >= 2:
                    raise ProtocolError("unexpected PROGRAM reload evidence row")
            elif command == "alert-response" and self.expected.protocol == 2:
                if record["type"] != "row" or len(rows) >= 5:
                    raise ProtocolError("unexpected alert response row")
            elif command == "help" and self.expected.protocol == 2:
                if record["type"] != "row" or len(rows) >= 2 or not record.get("commands"):
                    raise ProtocolError("unexpected help row")
            elif command == "discover" and self.expected.protocol == 2:
                if record["type"] != "row" or len(rows) >= 4:
                    raise ProtocolError("unexpected discovery row")
            elif record["type"] != "row" or command not in SCAN_COMMANDS | {"trace-page", "reset-unverified", "scratch-write"}:
                raise ProtocolError("unexpected record while waiting for request terminal")
            rows.append(record)


class FixtureSession(ObservationSession):
    """Explicit trials in a disposable compiled fixture."""

    async def run_oneshot_watch(self, count, interval_ms, timeout_ms, *, stop_after_samples=None) -> WatchReply:
        """Watch on an explicitly prepared shutdown profile, retaining partial stop effects."""
        if type(timeout_ms) is not int or not 1 <= timeout_ms <= 0x7fffffff:
            raise ValueError("invalid one-shot watch timeout")
        return await self._watch(count, interval_ms, timeout_ms, stop_after_samples)

    async def run_job(self, kind, timeout_ms, *profile, cancel_after_steps=None) -> JobReply:
        if not self.session:
            raise ProtocolError("connect before sending a request")
        if kind not in JOB_KINDS or len(profile) != (9 if kind in ("configure", "adopt") else 0):
            raise ValueError("invalid job selector or profile arity")
        if type(timeout_ms) is not int or not 1 <= timeout_ms <= 0x7fffffff:
            raise ValueError("invalid job timeout")
        if cancel_after_steps is not None and (type(cancel_after_steps) is not int or cancel_after_steps < 0):
            raise ValueError("cancel step count must be a nonnegative integer")
        if kind == "adopt":
            if self.expected.protocol != 2:
                raise ValueError("adopt requires protocol 2")
            candidate = candidate_settings(self.expected.model, profile)
            return await self._bounded(self._checked_adoption, candidate, None, self._run_job,
                                       kind, timeout_ms, profile, cancel_after_steps)
        return await self._bounded(self._run_job, kind, timeout_ms, profile, cancel_after_steps)

    async def _run_job(self, kind, timeout_ms, profile, cancel_after_steps):
        manual = (await self._request("job", "auto", "0")).terminal
        if manual["status"] != "OK" or manual.get("auto") != "0":
            raise ProtocolError("fixture did not enter manual polling mode")
        admission = (await self._request("job", "start", kind, str(timeout_ms), *profile)).terminal
        result = JobReply(admission)
        if admission["status"] != "OK":
            return result
        token = integer(admission, "token", 1, U32_MAX)
        expected_kind = JOB_KINDS[kind]
        if (admission.get("kind"), admission.get("read_kind")) != expected_kind:
            raise ProtocolError("job admission kind mismatch")

        steps = 0
        while True:
            if steps == cancel_after_steps:
                result.control = (await self._request("job", "cancel")).terminal
                if result.control["status"] != "CANCELLED" or result.control.get("token") != str(token):
                    raise ProtocolError("cancel did not identify the admitted job")
                integer(result.control, "write_possible", 0, 1)
                break
            result.control = (await self._request("job", "step")).terminal
            if result.control["status"] != "IN_PROGRESS":
                break
            steps += 1
            await asyncio.sleep(0.001)

        taken = await self._request("job", "result", str(token))
        result.retrieval = taken.terminal
        if taken.terminal["status"] != "OK":
            if taken.rows:
                raise ProtocolError("failed retrieval delivered an operation record")
            return result
        if len(taken.rows) != 1:
            raise ProtocolError("successful retrieval lacks its operation record")
        op = taken.rows[0]
        if (op.get("token"), op.get("kind"), op.get("read_kind")) != (str(token), *expected_kind):
            raise ProtocolError("operation does not match the admitted token and kind")
        if (op.get("op_status"), op.get("op_detail")) != (result.control["status"], result.control["detail"]):
            raise ProtocolError("operation differs from the terminal poll or cancel")
        integer(op, "write_possible", 0, 1)
        if "write_possible" in result.control and result.control["write_possible"] != op["write_possible"]:
            raise ProtocolError("operation lost cancellation write evidence")
        _check_operation_evidence(op, expected_kind[1])
        result.operation = op
        return result


class _ClockedFixtureInput:
    """Prefix native fixture requests with a virtual tick for reproducible ADC events."""

    def __init__(self, pipe):
        self.pipe = pipe
        self.tick_ms = 0

    async def sleep(self, seconds):
        self.tick_ms += math.ceil(seconds * 1000)

    def timed_frame(self, data):
        self.tick_ms += 1
        return self.tick_ms.to_bytes(4, "little") + data

    def write(self, data):
        self.pipe.write(self.timed_frame(data))

    async def drain(self):
        await self.pipe.drain()


_FIXTURE_LINE_LIMIT = 1023


class _WindowsFixturePipes:
    """Use anonymous child pipes where Windows denies asyncio's named pipes."""

    def __init__(self, child):
        self.child = child
        self.reader = asyncio.StreamReader(limit=_FIXTURE_LINE_LIMIT)
        self.reader.set_transport(self)
        self.ready = asyncio.Event()
        self.ready.set()
        self.pending = bytearray()

    # Keep StreamReader's normal high-water mark and line-length checks.
    def pause_reading(self):
        self.ready.clear()

    def resume_reading(self):
        self.ready.set()

    async def pump(self):
        try:
            while True:
                await self.ready.wait()
                data = await asyncio.to_thread(self.child.stdout.read1, _FIXTURE_LINE_LIMIT + 1)
                if not data:
                    self.reader.feed_eof()
                    return
                self.reader.feed_data(data)
        except Exception as error:
            self.reader.set_exception(error)

    def write(self, data):
        self.pending.extend(data)

    def _send(self, data):
        self.child.stdin.write(data)
        self.child.stdin.flush()

    async def drain(self):
        data, self.pending = self.pending, bytearray()
        await asyncio.to_thread(self._send, data)

    def close(self):
        self.child.stdin.close()


@asynccontextmanager
async def _fixture_streams(command):
    if sys.platform == "win32":
        # CreateProcess can miss relative names such as build/host/fixture.exe.
        # Keep an explicit .\ prefix and leave all fixture arguments unchanged.
        command = [os.fsdecode(command[0]).replace("/", "\\"), *command[1:]]
        with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as child:
            pipes = _WindowsFixturePipes(child)
            pump = asyncio.create_task(pipes.pump())
            try:
                yield pipes.reader, pipes
                try:
                    code = await asyncio.to_thread(child.wait, 5)
                except subprocess.TimeoutExpired as error:
                    raise asyncio.TimeoutError("compiled fixture did not exit") from error
                if code:
                    raise ProtocolError("compiled fixture exited unsuccessfully")
            finally:
                if child.poll() is None:
                    child.kill()
                pump.cancel()
                await asyncio.gather(pump, return_exceptions=True)
        return

    process = await asyncio.create_subprocess_exec(
        *command, stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE, limit=_FIXTURE_LINE_LIMIT,
    )
    try:
        yield process.stdout, process.stdin
        if await asyncio.wait_for(process.wait(), 5):
            raise ProtocolError("compiled fixture exited unsuccessfully")
    finally:
        if process.returncode is None:
            process.kill()
        await asyncio.wait_for(process.wait(), 5)


@asynccontextmanager
async def compiled_fixture(executable, model, library, *, short_at=None, live_clock=False, stimulus=None,
                           stimulus_period_us=None, reset_image=None, absent=False, protocol=1, retained_temp=False,
                           scratch_word=None, program_mask=None, program_pair=False, segment_action=None,
                           direct_program=False, reset_pair=False, boot_default=False):
    """Own stdin/stdout of a synthetic CLI fixture for the duration of a session."""
    options = ["--model", model]
    if reset_pair and not (direct_program and program_pair):
        raise ValueError("reset pair requires the dedicated direct PROGRAM fixture")
    if protocol != 1:
        options += ["--protocol", str(protocol)]
    if boot_default:
        if protocol != 2 or program_mask is not None or segment_action is not None:
            raise ValueError("the TMP117 boot default needs an ordinary v2 fixture")
        options += ["--boot-default", "1"]
    if segment_action is not None:
        if (protocol != 2 or segment_action not in ("general-call-reset", "alert-response")
                or scratch_word is not None or program_mask is not None or retained_temp or stimulus
                or reset_image or absent or short_at is not None):
            raise ValueError("segment actions need an isolated protocol 2 fixture")
        options += ["--segment-action", segment_action]
    if direct_program:
        if program_mask is None or live_clock or absent:
            raise ValueError("direct fixture requires an isolated PROGRAM dispatch")
        options += ["--first-use", "1"]
        if reset_pair:
            options += ["--reset-pair", "1", "--segment-action", "general-call-reset",
                        "--participants", "75", "--exclusive", "1"]
        elif program_pair:
            options += ["--bench", "1"]
    elif program_pair:
        if program_mask is None:
            raise ValueError("restoration requires an armed PROGRAM fixture")
        options += ["--program-pair", "1"]
    if program_mask is not None:
        if (protocol != 2 or scratch_word is not None or retained_temp or stimulus or reset_image
                or type(program_mask) is not int or not program_mask or program_mask & ~0x1ee):
            raise ValueError("PROGRAM needs an isolated v2 fixture and mapped locations")
        options += ["--program-mask", str(program_mask)]
    if scratch_word is not None:
        if protocol != 2 or retained_temp:
            raise ValueError("scratch requires the dedicated protocol 2 fixture")
        options += ["--scratch-word", str(scratch_word)]
    if retained_temp:
        if protocol != 2:
            raise ValueError("retained TEMP requires protocol 2")
        options += ["--retained-temp", "1"]
    if not live_clock:
        options += ["--clock", "fixed"]
    if stimulus is not None:
        options += ["--stimulus", stimulus]
    if short_at is not None:
        options += ["--short-at", str(short_at)]
    if stimulus_period_us is not None:
        options += ["--stimulus-period-us", str(stimulus_period_us)]
    if reset_image is not None:
        options += ["--reset-image", reset_image]
    if absent:
        options += ["--absent", "1"]
    async with _fixture_streams([executable, *options]) as (reader, writer):
        expected = ExpectedTarget(library, "host-fixture", "scripted", "native", model,
                                  75 if direct_program else 72, protocol=protocol)
        clock = _ClockedFixtureInput(writer) if stimulus == "continuous" else None
        session = FixtureSession(reader, clock or writer, expected, boot_default="TMP117" if boot_default else None)
        if clock:
            session._poll_sleep = clock.sleep
        yield session
        writer.close()
        if await asyncio.wait_for(reader.read(1), 5):
            raise ProtocolError("unexpected trailing fixture output")


async def _fixture_command(args):
    if args.command == "exercise":
        from hil_tmp11x_exercise import run_exercise
        evidence = await run_exercise(args.fixture, args.model, args.library, args.arguments[0])
        print(json.dumps({"source": "compiled-fixture", "physical": "NOT RUN", **evidence}))
        return 0 if evidence["ok"] else 1
    job = args.command == "job"
    polling = args.command == "poll-ready"
    async with compiled_fixture(args.fixture, args.model, args.library, protocol=args.protocol,
                                live_clock=job or polling or args.command in ("watch", "adopt", "power-on-image", "reset-unverified"),
                                stimulus="continuous" if polling else "shutdown" if args.trigger_only else None,
                                retained_temp=args.retained_temp,
                                scratch_word=args.arguments[0] if args.command == "scratch-write" else None) as session:
        await session.connect()
        if args.command == "scratch-write":
            evidence = await run_scratch(session, args.arguments, bus_hz=100000, address_mask=1,
                                         verify_scope=lambda: session.expected.target == "native",
                                         save_preimage=None)
            ok = evidence["ok"]
        elif args.command == "reset-unverified":
            evidence = await run_reset_unverified(session, verify_scope=lambda: None, bus_hz=100000, address_mask=1)
            ok = evidence["ok"]
        elif polling:
            baseline = await session.run_observation_campaign()
            evidence = await session.run_polling_campaign(baseline) if baseline.ok else {"ok": False, "failure": baseline.failure}
            ok = evidence["ok"]
        elif args.command == "observe":
            reply = await session.run_observation_campaign()
            ok = reply.ok
        elif args.command == "power-on-image":
            reply = await session.run_power_on_image(*args.arguments, compare=args.compare_defaults)
            ok = reply.ok
        elif args.command == "adopt":
            reply = await session.run_adopt(*args.arguments)
            ok = reply.terminal["status"] == "OK"
        elif job:
            reply = await session.run_job(args.arguments[0], args.job_timeout_ms, *args.arguments[1:],
                                          cancel_after_steps=args.cancel_after_steps)
            ok = reply.ok
        elif args.command == "watch":
            count, interval = map(int, args.arguments)
            if args.oneshot is None:
                reply = await session.run_watch(count, interval, stop_after_samples=args.stop_after_samples)
            else:
                reply = await session.run_oneshot_watch(count, interval, args.oneshot,
                                                        stop_after_samples=args.stop_after_samples)
            ok = reply.ok
        else:
            reply = await session.observe(args.command)
            ok = reply.terminal["status"] == "OK"
        if not polling and args.command not in ("reset-unverified", "scratch-write"):
            evidence = asdict(reply)
        if args.retained_temp and ok:
            result = await session.run_retained_temp()
            evidence["retained_temp"] = asdict(result)
            ok = result.ok
        if args.trigger_only and ok:
            result = await run_trigger_only(session, reply, args.arguments, quiescent=args.trigger_only,
                                            verify_scope=lambda: None, bus_hz=100000, address_mask=1)
            evidence["trigger_only"] = result
            ok = result["ok"]
    print(json.dumps({"source": "compiled-fixture", "physical": "NOT RUN", **evidence}))
    return 0 if ok else 1


def main():
    if sys.argv[1:2] in (["program-dispatch"], ["program-finish"]):
        from hil_tmp11x_program_cli import main as program_main
        return program_main(sys.argv[1:])
    if sys.argv[1:2] in (["dry-run"], ["serial"], ["program-budget"], ["program-fixture"], ["segment-fixture"]):
        from hil_tmp11x_serial import main as serial_main
        return serial_main(sys.argv[1:])
    from hil_tmp11x_exercise import EXERCISES, validate_exercise
    parser = argparse.ArgumentParser(description="Inspect a compiled-fixture observation, watch, job or v2 exercise.",
                                     epilog="See dry-run, serial, program-budget, program-fixture, program-dispatch, "
                                            "program-finish or segment-fixture with --help.")
    parser.add_argument("--fixture", required=True, help="path to the tmp11x_cli_fixture executable")
    parser.add_argument("--library", required=True, help="expected linked library version")
    parser.add_argument("--model", choices=sorted(MODELS), default="TMP117")
    parser.add_argument("--protocol", type=int, choices=(1, 2), default=1, help="compiled fixture wire version")
    parser.add_argument("--cancel-after-steps", type=int, help="cancel an active fixture job after N steps")
    parser.add_argument("--oneshot", type=int, metavar="MS", help="explicit per-sample one-shot watch deadline")
    parser.add_argument("--stop-after-samples", type=int, metavar="N", help="send stop after observing N watch samples")
    parser.add_argument("--job-timeout-ms", type=int, help="firmware job deadline in milliseconds (default 1000)")
    parser.add_argument("--retained-temp", action="store_true", help="after adoption, compare ordinary and retained TEMP routes")
    parser.add_argument("--trigger-only", choices=("quiescent",), help="issue once after shutdown adoption")
    parser.add_argument("--compare-defaults", nargs=10, metavar="FIELD", help="mask and profile for power-on-image")
    parser.add_argument("command", nargs="?", default="observe",
                        choices=(*OBSERVATIONS, "observe", "adopt", "power-on-image", "reset-unverified",
                                 "scratch-write", "job", "watch", "poll-ready", "exercise"))
    parser.add_argument("arguments", nargs="*", help="watch count and interval, profile, reload assertions, "
                        "job arguments or a v2 exercise name (" + ", ".join(EXERCISES) + ")")
    args = parser.parse_args()
    adoption = args.command == "adopt" or (args.command == "job" and args.arguments[:1] == ["adopt"])
    if args.retained_temp and not adoption:
        parser.error("--retained-temp requires adopt or job adopt")
    if args.trigger_only and (args.command != "adopt" or args.arguments[:1] != ["shutdown"] or args.retained_temp):
        parser.error("--trigger-only quiescent requires adopt shutdown alone")
    if args.command == "reset-unverified" and args.model in TMP116_MODELS:
        parser.error("TMP116/N has no addressed reset")
    if (args.command in ("unique-id", "power-on-image", "reset-unverified", "scratch-write") or adoption) and args.protocol != 2:
        parser.error(f"{'adopt' if adoption else args.command} requires --protocol 2")
    if args.command == "scratch-write":
        try:
            validate_scratch(args.model, args.arguments)
        except ValueError as error:
            parser.error(str(error))
    if args.command == "power-on-image":
        try:
            validate_power_on(args.model, args.arguments, args.compare_defaults)
        except ValueError as error:
            parser.error(str(error))
    elif args.compare_defaults:
        parser.error("--compare-defaults requires power-on-image")
    if adoption:
        try:
            candidate_settings(args.model, args.arguments[1:] if args.command == "job" else args.arguments)
        except ValueError as error:
            parser.error(str(error))
    if args.command != "watch" and (args.oneshot is not None or args.stop_after_samples is not None):
        parser.error("watch options require the watch command")
    if args.command == "exercise":
        try:
            validate_exercise(args.model, args.protocol, args.arguments)
        except ValueError as error:
            parser.error(str(error))
    if args.command == "job":
        if not args.arguments or args.arguments[0] not in JOB_KINDS:
            parser.error("job requires an explicit job selector")
        if args.job_timeout_ms is None:
            args.job_timeout_ms = 1000
    elif args.cancel_after_steps is not None or args.job_timeout_ms is not None:
        parser.error("job options require the job command")
    elif args.command == "watch" and len(args.arguments) != 2:
        parser.error("watch requires count and interval in milliseconds")
    elif args.command not in ("watch", "adopt", "power-on-image", "scratch-write", "exercise") and args.arguments:
        parser.error("unexpected observation arguments")
    try:
        return asyncio.run(_fixture_command(args))
    except (OSError, ValueError, asyncio.TimeoutError) as exc:
        print(f"Fixture observation failed: {exc or type(exc).__name__}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
