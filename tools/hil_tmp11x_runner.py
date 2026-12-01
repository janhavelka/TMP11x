"""Correlate protocol-v1 observations and cooperative jobs on a compiled fixture."""

import argparse
import asyncio
import json
import math
import sys
from contextlib import asynccontextmanager
from dataclasses import asdict, dataclass

from hil_tmp11x_protocol import MODELS, U32_MAX, ProtocolError, ReplyDecoder, encode_request, integer

OBSERVATIONS = ("version", "model", "addr", "caps", "health", "settings", "jobs", "bus",
                "latest", "xfer", "read", "identity", "config", "status", "dump", "eeprom")
JOB_KINDS = {"init": ("INITIALIZE", "null"), "recover": ("RECOVER", "null"),
             "configure": ("CONFIGURE", "null"), "read": ("READ", "LATEST"),
             "tryfresh": ("READ", "CONTINUOUS_FRESH"), "oneshot": ("READ", "ONE_SHOT")}


@dataclass(frozen=True)
class ExpectedTarget:
    library: str
    firmware: str
    build: str
    target: str
    model: str
    address: int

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
class JobReply:
    admission: dict[str, str]
    control: dict[str, str] | None = None
    operation: dict[str, str] | None = None
    retrieval: dict[str, str] | None = None

    @property
    def ok(self):
        return (self.operation is not None and self.operation["op_status"] == "OK"
                and self.retrieval is not None and self.retrieval["status"] == "OK")


def _nullable_integer(fields, key, low, high):
    if fields.get(key) != "null":
        return integer(fields, key, low, high)
    return None


def _check_flags(op, key):
    if integer(op, key, 0, 0xffff) & ~0xe000:
        raise ProtocolError(f"invalid CONFIG flags in {key}")


def _check_operation_evidence(op, read_kind):
    callbacks = integer(op, "callbacks", 0, U32_MAX)
    physical = op.get("last_physical_status")
    if callbacks:
        if physical not in {"OK", "I2C_ERROR", "I2C_NACK", "I2C_NACK_ADDR", "I2C_NACK_DATA",
                            "I2C_SHORT_TRANSFER", "I2C_TIMEOUT", "I2C_BUS"}:
            raise ProtocolError("missing or invalid last physical status")
        integer(op, "last_detail", -(1 << 31), (1 << 31) - 1)
    elif physical != "null" or op["write_possible"] != "0" or "last_detail" in op:
        raise ProtocolError("physical evidence without a callback")
    if op["op_status"] == "OK" and physical != "OK":
        raise ProtocolError("successful job lacks a successful final transfer")
    for key in ("cleared", "possible_cleared", "observed_flags"):
        _check_flags(op, key)
    trusts = {"VERIFIED", "DIRTY", "UNKNOWN"}
    last_raw = _nullable_integer(op, "last_raw", 0, 0xffff)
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
        raw = integer(op, "raw", 0, 0xffff)
        counts = integer(op, "counts", -32768, 32767)
        if op.get("last_ptr") != "0" or raw != last_raw or counts != (raw if raw < 32768 else raw - 65536):
            raise ProtocolError("sample differs from the final TEMP word")
        if op.get("source") != read_kind or op.get("fresh") != ("0" if read_kind == "LATEST" else "1"):
            raise ProtocolError("sample provenance differs from the admitted read kind")
        _nullable_integer(op, "at", 0, U32_MAX)
        if op.get("trust") not in trusts:
            raise ProtocolError("missing or invalid sample trust")
        integer(op, "generation", 0, U32_MAX)
        integer(op, "offset_state", 0, 3)
        _nullable_integer(op, "offset_counts", -32768, 32767)


class ObservationSession:
    """One serialized connection. The transport owner opens and closes its streams."""

    def __init__(self, reader, writer, expected: ExpectedTarget, *, timeout=5.0,
                 byte_limit=1024 * 1024):
        if not math.isfinite(timeout) or timeout <= 0:
            raise ValueError("timeout must be positive and finite")
        if type(byte_limit) is not int or byte_limit <= 0:
            raise ValueError("byte limit must be a positive integer")
        self.reader = reader
        self.writer = writer
        self.expected = expected
        self.timeout = timeout
        self.remaining = byte_limit
        self.decoder = ReplyDecoder()
        self.session = 0
        self.last_request = 0
        self._busy = False
        self._failed = False

    async def _bounded(self, action, *args):
        if self._failed or self._busy:
            raise ProtocolError("connection failed or request already in progress")
        self._busy = True
        try:
            deadline = asyncio.get_running_loop().time() + self.timeout
            result = await asyncio.wait_for(action(*args), self.timeout)
            if asyncio.get_running_loop().time() >= deadline:
                raise asyncio.TimeoutError("late reply")
            return result
        except BaseException:
            # Cancellation, timeout and transport loss invalidate this connection.
            self._failed = True
            raise
        finally:
            self._busy = False

    def _count(self, size):
        if size > self.remaining:
            raise ProtocolError("session byte limit exceeded")
        self.remaining -= size

    async def _send(self, frame):
        self._count(len(frame))
        self.writer.write(frame)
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
        self.expected.check_route(record)
        return record

    async def connect(self, *, bootstrap_id=None):
        """Consume the boot header, or explicitly query version when joining mid-boot."""
        if self.session:
            raise ProtocolError("session already established")
        await self._bounded(self._connect, bootstrap_id)

    async def _connect(self, bootstrap_id):
        if bootstrap_id is not None:
            await self._send(encode_request(0, bootstrap_id, "version"))
        record = await self._receive()
        announced = record["type"] == "session"
        if announced:
            self.expected.check_version(record)
            if record["last_req"] != "0":
                raise ProtocolError("unexpected boot watermark")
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

    async def observe(self, command: str) -> Reply:
        """Return ordered rows and the matching terminal, including device failures."""
        if not self.session:
            raise ProtocolError("connect before sending a request")
        if command not in OBSERVATIONS:
            raise ValueError("unsupported synchronous observation")
        return await self._bounded(self._request, command)

    async def _request(self, command, *args):
        request = self.last_request + 1
        await self._send(encode_request(self.session, request, command, *args))
        self.last_request = request
        rows = []
        while True:
            record = await self._receive()
            if record["req"] != str(request) or record["cmd"] != command:
                raise ProtocolError("reply belongs to another request or command")
            if int(record["index"]) != len(rows):
                raise ProtocolError("row index or terminal count differs from received rows")
            if rows and record["id"] != rows[0]["id"]:
                raise ProtocolError("reported device ID changed within the reply")
            if record["type"] == "end":
                if command == "version" and record["status"] == "OK":
                    self.expected.check_version(record)
                    if record["last_req"] != str(request) or rows:
                        raise ProtocolError("unexpected version watermark or rows")
                return Reply(rows, record)
            if command == "job" and args[0] == "result":
                if record["type"] != "operation" or rows:
                    raise ProtocolError("expected one operation record for job retrieval")
            elif record["type"] != "row" or command not in {"dump", "eeprom"}:
                raise ProtocolError("unexpected record while waiting for request terminal")
            rows.append(record)


class FixtureSession(ObservationSession):
    """Explicit job trials in a disposable compiled fixture."""

    async def run_job(self, kind, timeout_ms, *profile, cancel_after_steps=None) -> JobReply:
        if not self.session:
            raise ProtocolError("connect before sending a request")
        if kind not in JOB_KINDS or len(profile) != (9 if kind == "configure" else 0):
            raise ValueError("invalid job selector or profile arity")
        if type(timeout_ms) is not int or not 1 <= timeout_ms <= 0x7fffffff:
            raise ValueError("invalid job timeout")
        if cancel_after_steps is not None and (type(cancel_after_steps) is not int or cancel_after_steps < 0):
            raise ValueError("cancel step count must be a nonnegative integer")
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


@asynccontextmanager
async def compiled_fixture(executable, model, library, *, short_at=None, live_clock=False):
    """Own stdin/stdout of a synthetic CLI fixture for the duration of a session."""
    options = ["--model", model]
    if not live_clock:
        options += ["--clock", "fixed"]
    if short_at is not None:
        options += ["--short-at", str(short_at)]
    process = await asyncio.create_subprocess_exec(
        executable, *options, stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE,
        limit=1023,
    )
    try:
        expected = ExpectedTarget(library, "host-fixture", "scripted", "native", model, 72)
        yield FixtureSession(process.stdout, process.stdin, expected)
        process.stdin.close()
        if await asyncio.wait_for(process.stdout.read(1), 5):
            raise ProtocolError("unexpected trailing fixture output")
        if await asyncio.wait_for(process.wait(), 5):
            raise ProtocolError("compiled fixture exited unsuccessfully")
    finally:
        if process.returncode is None:
            process.kill()
        await asyncio.wait_for(process.wait(), 5)


async def _fixture_command(args):
    job = args.command == "job"
    async with compiled_fixture(args.fixture, args.model, args.library, live_clock=job) as session:
        await session.connect()
        if job:
            reply = await session.run_job(args.job_args[0], args.job_timeout_ms, *args.job_args[1:],
                                          cancel_after_steps=args.cancel_after_steps)
            ok = reply.ok
        else:
            reply = await session.observe(args.command)
            ok = reply.terminal["status"] == "OK"
    print(json.dumps({"source": "compiled-fixture", "physical": "NOT RUN", **asdict(reply)}))
    return 0 if ok else 1


def main():
    parser = argparse.ArgumentParser(description="Inspect a compiled-fixture observation or job.")
    parser.add_argument("--fixture", required=True, help="path to the tmp11x_cli_fixture executable")
    parser.add_argument("--library", required=True, help="expected linked library version")
    parser.add_argument("--model", choices=sorted(MODELS), default="TMP117")
    parser.add_argument("--cancel-after-steps", type=int, help="cancel an active fixture job after N steps")
    parser.add_argument("--job-timeout-ms", type=int, help="firmware job deadline in milliseconds (default 1000)")
    parser.add_argument("command", choices=(*OBSERVATIONS, "job"))
    parser.add_argument("job_args", nargs="*", help="job selector and optional configure profile")
    args = parser.parse_args()
    if args.command == "job":
        if not args.job_args or args.job_args[0] not in JOB_KINDS:
            parser.error("job requires an explicit job selector")
        if args.job_timeout_ms is None:
            args.job_timeout_ms = 1000
    elif args.job_args or args.cancel_after_steps is not None or args.job_timeout_ms is not None:
        parser.error("job arguments require the job command")
    try:
        return asyncio.run(_fixture_command(args))
    except (OSError, ValueError, asyncio.TimeoutError) as exc:
        print(f"Fixture observation failed: {exc or type(exc).__name__}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
