"""Correlate synchronous protocol-v1 observations over an open byte stream."""

import argparse
import asyncio
import json
import math
import sys
from contextlib import asynccontextmanager
from dataclasses import dataclass

from hil_tmp11x_protocol import MODELS, ProtocolError, ReplyDecoder, encode_request

OBSERVATIONS = ("version", "model", "addr", "caps", "health", "settings", "jobs", "bus",
                "latest", "xfer", "read", "identity", "config", "status", "dump", "eeprom")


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
        return await self._bounded(self._observe, command)

    async def _observe(self, command):
        request = self.last_request + 1
        await self._send(encode_request(self.session, request, command))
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
            if record["type"] != "row" or command not in {"dump", "eeprom"}:
                raise ProtocolError("unexpected record while waiting for synchronous reply")
            rows.append(record)


@asynccontextmanager
async def compiled_fixture(executable, model, library, *, short_at=None):
    """Own stdin/stdout of a synthetic CLI fixture for the duration of a session."""
    options = ["--model", model, "--clock", "fixed"]
    if short_at is not None:
        options += ["--short-at", str(short_at)]
    process = await asyncio.create_subprocess_exec(
        executable, *options, stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE,
        limit=1023,
    )
    try:
        expected = ExpectedTarget(library, "host-fixture", "scripted", "native", model, 72)
        yield ObservationSession(process.stdout, process.stdin, expected)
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
    async with compiled_fixture(args.fixture, args.model, args.library) as session:
        await session.connect()
        reply = await session.observe(args.command)
    print(json.dumps({"source": "compiled-fixture", "physical": "NOT RUN",
                      "rows": reply.rows, "terminal": reply.terminal}))
    return 0 if reply.terminal["status"] == "OK" else 1


def main():
    parser = argparse.ArgumentParser(description="Inspect one synchronous compiled-fixture reply.")
    parser.add_argument("--fixture", required=True, help="path to the tmp11x_cli_fixture executable")
    parser.add_argument("--library", required=True, help="expected linked library version")
    parser.add_argument("--model", choices=sorted(MODELS), default="TMP117")
    parser.add_argument("command", choices=OBSERVATIONS)
    args = parser.parse_args()
    try:
        return asyncio.run(_fixture_command(args))
    except (OSError, ValueError, asyncio.TimeoutError) as exc:
        print(f"Fixture observation failed: {exc or type(exc).__name__}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
