"""TMP11x runner tests using literal wire vectors and damaged records."""

import asyncio
import contextlib
import io
import json
import re
import sys
import time
import unittest
from dataclasses import replace
from pathlib import Path
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "tools"))
from hil_tmp11x_protocol import ProtocolError, U32_MAX, U64_MAX, checksum, encode_request, iter_replies
from hil_tmp11x_runner import ExpectedTarget, FixtureSession, ObservationSession, _check_ordinary_read, _fixture_streams, main
from hil_tmp11x_observations import check_config
from hil_tmp11x_trigger import run_trigger_only
from hil_tmp11x_reset import run_reset_unverified
from hil_tmp11x_scratch import run_scratch
from hil_tmp11x_polling import (check_clear_sequence, check_ready_spacing, clear_experiments, elapsed_ms,
                                 nominal_cycle_ms)


def golden(name):
    # Git may check these text vectors out with CRLF. Live R1 records use LF.
    return (HERE / "cli" / name).read_text(encoding="ascii").encode("ascii")


def frame(body):
    return body + b" *" + checksum(body) + b"\n"


V2_BOOT = (b"R2 session=37 seq=1 req=0 cmd=null type=session index=0 model=TMP117 addr=72 id=null "
           b"protocol=2 library=1.1.0 firmware=host-fixture build=scripted target=native last_req=0 *83330d89\n")
V2_JOIN = (b"R2 session=37 seq=2 req=94 cmd=version type=end index=0 model=TMP117 addr=72 id=null "
           b"status=OK detail=0 rows=0 protocol=2 library=1.1.0 firmware=host-fixture build=scripted "
           b"target=native last_req=1 *36688315\n")
V2_XFER = (b"R2 session=37 seq=3 req=2 cmd=xfer type=end index=0 model=TMP117 addr=72 id=null "
           b"status=OK detail=0 rows=0 pointer_writes=0 data_writes=0 reads=0 retained_reads=0 mux_writes=0 saturated=0 *fa5177a0\n")


class FixturePipeTests(unittest.IsolatedAsyncioTestCase):
    def test_exercise_rejects_unlisted_commands_before_launch(self):
        fixed = ["runner", "--fixture", "unused", "--library", "1.1.0"]
        for request in ("exercise jobs", "--protocol 2 exercise", "--protocol 2 exercise jobs mode",
                        "--protocol 2 exercise scratch-write", "--protocol 2 exercise program",
                        "--protocol 2 --model TMP119M exercise checks", "--protocol 2 --oneshot 5 exercise watch",
                        "--protocol 2 --cancel-after-steps 1 exercise jobs"):
            with self.subTest(request=request), patch.object(sys, "argv", fixed + request.split()), \
                    patch("hil_tmp11x_runner._fixture_command") as launch, contextlib.redirect_stderr(io.StringIO()):
                with self.assertRaises(SystemExit) as error:
                    main()
                self.assertEqual(error.exception.code, 2)
                launch.assert_not_called()

    async def test_binary_and_backpressure(self):
        # Send more than the reader high-water mark, followed by a binary witness.
        echo = "import sys; sys.stdout.buffer.write(sys.stdin.buffer.read())"
        line = b"x" * 1023 + b"\n"
        async with _fixture_streams([sys.executable, "-B", "-c", echo]) as (reader, writer):
            writer.write(line * 8)
            writer.write(b"\x02")
            await writer.drain()
            writer.close()
            for _ in range(8):
                self.assertEqual(await asyncio.wait_for(reader.readline(), 5), line)
            self.assertEqual(await asyncio.wait_for(reader.read(1), 5), b"\x02")
            self.assertEqual(await asyncio.wait_for(reader.read(1), 5), b"")

    async def test_overlong_reply_stops_waiting_child(self):
        script = "import sys; print('x' * 1024, flush=True); sys.stdin.buffer.read()"
        with self.assertRaises(ValueError):
            async with _fixture_streams([sys.executable, "-B", "-c", script]) as (reader, _):
                await asyncio.wait_for(reader.readline(), 5)

    async def test_bad_exit_after_eof(self):
        with self.assertRaisesRegex(ProtocolError, "exited unsuccessfully"):
            async with _fixture_streams([sys.executable, "-B", "-c", "raise SystemExit(7)"]) as (reader, writer):
                writer.close()
                self.assertEqual(await asyncio.wait_for(reader.read(1), 5), b"")


class WireTests(unittest.TestCase):
    def test_request_vectors(self):
        self.assertEqual(encode_request(0, 1, "version"), b"Q1 0 1 version *2eb86a90\n")
        for name in ("observation.in", "operations.in"):
            for line in golden(name).splitlines(keepends=True):
                _, session, request, *command, _ = line.decode("ascii").split()
                self.assertEqual(encode_request(int(session), int(request), *command), line)

    def test_explicit_protocol_selection(self):
        self.assertEqual(encode_request(0, 1, "version", protocol=2), b"Q2 0 1 version *fb403649\n")
        for invalid in (0, 3, True, 2.0, "2", None):
            with self.subTest(protocol=invalid):
                with self.assertRaises(ProtocolError):
                    encode_request(0, 1, "version", protocol=invalid)
                with self.assertRaises(ProtocolError):
                    list(iter_replies([], protocol=invalid))
        data = V2_JOIN + V2_XFER
        replies = list(iter_replies((bytes([b]) for b in data), protocol=2))
        self.assertEqual([r["cmd"] for r in replies], ["version", "xfer"])
        self.assertEqual(next(iter_replies([V2_BOOT], protocol=2))["protocol"], "2")
        with self.assertRaises(ProtocolError):
            list(iter_replies([V2_BOOT]))

    def test_v2_requires_matching_metadata_and_prefix_on_every_record(self):
        for line in (V2_BOOT, V2_JOIN):
            body = line.split(b" *")[0]
            for change in (b"protocol=1 ", b"protocol=02 ", b""):
                with self.subTest(change=change), self.assertRaises(ProtocolError):
                    list(iter_replies([frame(body.replace(b"protocol=2 ", change))], protocol=2))
        v1_xfer = golden("observation.golden").splitlines(keepends=True)[2]
        with self.assertRaises(ProtocolError):
            list(iter_replies([V2_JOIN, v1_xfer], protocol=2))
        with self.assertRaises(ProtocolError):
            list(iter_replies([V2_JOIN, frame(V2_XFER.split(b" *")[0].replace(b"session=37", b"session=38"))],
                              protocol=2))

    def test_request_limits_and_token_injection(self):
        self.assertEqual(len(encode_request(9, 1, "a" * 239)), 257)
        encode_request(2**64 - 1, 2**32 - 1, "a", *(["x"] * 20))
        invalid = [
            (0, 1, "read"), (0, 1, "version", "extra"), (1, 0, "x"), (-1, 1, "x"),
            (2**64, 1, "x"), (1, 2**32, "x"), (True, 1, "x"), (1, 1, ""),
            (1, 1, "x", "a b"), (1, 1, "x\ny"), (1, 1, "x\t"), (1, 1, "Â°"),
            (1, 1, "a" * 240), (1, 1, "x", *(["a"] * 21)),
        ]
        for args in invalid:
            with self.subTest(args=args), self.assertRaises(ProtocolError):
                encode_request(*args)

    def test_split_golden_records_and_failure_evidence(self):
        for name in ("observation.golden", "fault.golden", "operations.golden"):
            transcript = golden(name)
            records = list(iter_replies(bytes([byte]) for byte in transcript))
            self.assertEqual(records, list(iter_replies([transcript])))
            self.assertEqual(len(records), len(transcript.splitlines()))
            self.assertEqual(records[0]["id"], "null")
            if name == "operations.golden":
                operation = next(i for i, record in enumerate(records) if record["type"] == "operation")
                self.assertEqual(records[operation]["op_status"], "CANCELLED")
                self.assertEqual(records[operation + 1]["status"], "OK")
            if name == "fault.golden":
                terminal = next(r for r in records if r.get("status") == "I2C_SHORT_TRANSFER")
                self.assertEqual((terminal["rows"], terminal["possible_cleared"]), ("2", "57344"))

    def test_record_size_and_eof(self):
        body = golden("observation.golden").splitlines()[0].rsplit(b" *", 1)[0] + b" extra="
        body += b"x" * (1024 - len(frame(body)))
        line = frame(body)
        self.assertEqual(len(line), 1024)
        self.assertIn("extra", next(iter_replies([line])))
        for data in (frame(body + b"x"), line[:-1], line[:-1] + b"\r\n", b"PASS\n", b"\n",
                     line.replace(b"extra=x", b"extra=y")):
            with self.subTest(size=len(data)), self.assertRaises(ProtocolError):
                list(iter_replies([data]))

    def test_invalid_envelope_with_valid_checksum(self):
        body = golden("operations.golden").splitlines()[1].rsplit(b" *", 1)[0]
        for old, new in [
            (b"R1 ", b"R2 "), (b"seq=2", b"seq=02"), (b"id=null", b"id=-0"),
            (b"seq=2", b"seq=18446744073709551616"), (b"cmd=job", b"cmd=job cmd=x"),
            (b"cmd=job type=end", b"type=end cmd=job"), (b"cmd=job", b"cmd="),
            (b"addr=72", b"addr=128"), (b"req=1", b"req=0"), (b"type=end", b"type=other"),
            (b"rows=0", b"rows=1"), (b"detail=0", b"detail=+0"), (b"rows=0", b"data=0"),
            (b"status=OK", b"state=OK"), (b"auto=0", b"auto=\x00"), (b"auto=0", b"x=\xff"),
        ]:
            with self.subTest(new=new), self.assertRaises(ProtocolError):
                list(iter_replies([frame(body.replace(old, new))]))

    def test_boot_and_sequence_continuity(self):
        lines = golden("operations.golden").splitlines(keepends=True)
        # A listener can join mid-boot. Its owner still has to verify bootstrap.
        self.assertEqual(next(iter_replies(lines[1:]))["seq"], "2")
        body = lines[1].rsplit(b" *", 1)[0]
        for bad in (lines[0], lines[2], frame(body.replace(b"session=37", b"session=38"))):
            stream = iter_replies([lines[0] + bad])
            self.assertEqual(next(stream)["seq"], "1")
            with self.assertRaises(ProtocolError):
                next(stream)

    def test_required_boot_metadata_and_error_reason(self):
        boot, version = [line.rsplit(b" *", 1)[0] for line in
                         golden("observation.golden").splitlines()[:2]]
        for body in (boot, version):
            for key in (b"protocol", b"library", b"firmware", b"build", b"target", b"last_req"):
                damaged = b" ".join(word for word in body.split() if not word.startswith(key + b"="))
                with self.subTest(key=key), self.assertRaises(ProtocolError):
                    list(iter_replies([frame(damaged)]))
            for old, new in ((b"protocol=1", b"protocol=2"), (b"last_req=", b"last_req=+"),
                             (b"target=native", b"target=" + b"x" * 65)):
                with self.subTest(new=new), self.assertRaises(ProtocolError):
                    list(iter_replies([frame(body.replace(old, new))]))
            unavailable = frame(body.replace(b"firmware=host-fixture", b"firmware=null"))
            self.assertEqual(next(iter_replies([unavailable]))["firmware"], "null")
        error = golden("fault.golden").splitlines()[1].split(b" reason=", 1)[0]
        for suffix in (b"", b" reason=PASS"):
            with self.assertRaises(ProtocolError):
                list(iter_replies([frame(error + suffix)]))


class PollingTests(unittest.TestCase):
    def test_cycles_and_clock_rollover(self):
        vectors = HERE.parent / "docs/registers/behavior-vectors.json"
        for profile in json.loads(vectors.read_text(encoding="utf-8"))["timing"]["profiles"].values():
            for conv, row in enumerate(profile["nominal_cc_cycle_ms"]):
                for avg, nominal in enumerate(row):
                    self.assertEqual(nominal_cycle_ms((conv << 7) | (avg << 5)), nominal)
        self.assertEqual(elapsed_ms({"at": "4294967294"}, {"at": "1"}), 3)
        with self.assertRaises(ProtocolError):
            elapsed_ms({"at": "20"}, {"at": "19"})

    def test_read_to_clear_and_polling_ambiguity(self):
        initial = {"at": "100"}
        first = {"at": "500", "ready": "1"}
        second = {"at": "510", "ready": "0"}
        temp = {"at": "900"}
        following = {"at": "910", "ready": "0"}
        check_clear_sequence(initial, first, second, temp, following, 250)
        # A conversion between consecutive reads can reassert the acknowledged bit.
        with self.assertRaisesRegex(ProtocolError, "transitions"):
            check_clear_sequence(initial, first, {**second, "ready": "1"}, temp, following, 250)
        # A fast cycle cannot be resolved when the round trip is a cycle or longer.
        with self.assertRaisesRegex(ProtocolError, "follow-up"):
            check_clear_sequence(initial, first, {**second, "at": "520"}, temp, following, 15.5)
        # Just over one nominal cycle is not the required 25% wait margin.
        with self.assertRaisesRegex(ProtocolError, "wait margin"):
            check_clear_sequence(initial, {**first, "at": "360"}, {**second, "at": "370"}, temp, following, 250)
        # Each experiment keeps its own verdict.
        self.assertEqual(clear_experiments(initial, first, {**second, "ready": "1"}, temp, following, 250),
                         {"config_clear": "INCONCLUSIVE", "temp_clear": "PASS"})
        self.assertEqual(clear_experiments(initial, first, second, {**temp, "at": "700"}, following, 250),
                         {"config_clear": "PASS", "temp_clear": "INCONCLUSIVE"})
        for ticks in ((0, 20, 40), (0, 100, 200)):
            polls = [{"at": str(t), "ready": "1"} for t in ticks]
            self.assertFalse(check_ready_spacing(polls, 15.5)["within_observation_window"])
        self.assertFalse(check_ready_spacing([], 1000)["within_observation_window"])

    def test_blind_polling_interval(self):
        for gap in (999, 1000, 1124):
            polls = [{"at": str(t), "ready": str(ready)} for t, ready in
                     ((1000, 1), (2250 - gap, 0), (2250, 1), (3500 - gap, 0), (3500, 1))]
            spacing = check_ready_spacing(polls, 1000)
            self.assertEqual(spacing["intervals_ms"], [1250, 1250])
            self.assertEqual(spacing["max_poll_gap_ms"], gap)
            self.assertEqual(spacing["within_observation_window"], gap < 1000)

    def test_v2_alert_sources(self):
        config = next(r for r in iter_replies([golden("campaign.golden")]) if r["cmd"] == "config")
        for source in ("6", "7", "8"):
            previous = {**config, "first_source": source}
            check_config({**previous, "trigger_ready": "0"}, protocol=2)
            with self.assertRaises(ProtocolError):
                check_config(previous)
        with self.assertRaises(ProtocolError):
            check_config({**config, "first_source": "9", "trigger_ready": "0"}, protocol=2)
        with self.assertRaises(ProtocolError):
            check_config({**config, "trigger_ready": "0"})
        with self.assertRaises(ProtocolError):
            check_config({**config, "trigger_ready": "1"}, protocol=2)

    def test_stage40_read_sequences(self):
        bench = HERE.parent / "docs/hil/2026-12-05-likal-coils-u2-com3"
        for run, final_snapshot in (("154556-7737f03b8f2b", False), ("154646-202106fd601b", True)):
            with self.subTest(run=run):
                chunks = (json.loads(row) for row in (bench / run / "transcript.jsonl").read_text().splitlines())
                records = list(iter_replies(bytes.fromhex(r["hex"]) for r in chunks if r["dir"] == "rx"))
                dump_config = next(r for r in records if r["cmd"] == "dump" and r.get("reg") == "CONFIG")
                start = next(i for i, r in enumerate(records) if r["cmd"] == "dump" and r["type"] == "end") + 1
                initial, first, second, temp, following, after_clear = records[start:start + 6]
                cycle = nominal_cycle_ms(int(dump_config["raw"]))
                self.assertEqual(cycle, 1000)
                for config in (first, second, following):
                    check_config(config)
                _check_ordinary_read(temp)
                check_clear_sequence(dump_config, first, second, temp, following, cycle)
                i = start + 6
                polls = []
                while records[i]["cmd"] == "config":
                    check_config(records[i])
                    polls.append(records[i])
                    i += 1
                    if polls[-1]["ready"] == "1":
                        self.assertEqual(records[i]["cmd"], "read")
                        _check_ordinary_read(records[i])
                        i += 1
                self.assertTrue(check_ready_spacing(polls, cycle)["within_observation_window"])
                after_polls = records[i]
                for end, count in ((after_clear, 4), (after_polls, 4 + i - start - 6)):
                    self.assertEqual(end["cmd"], "xfer")
                    self.assertEqual(int(end["reads"]) - int(initial["reads"]), count)
                    self.assertEqual(end["reads"], end["pointer_writes"])
                    self.assertEqual((end["data_writes"], end["mux_writes"], end["saturated"]), ("0", "0", "0"))
                latest = next(r for r in records if r["cmd"] == "latest")
                self.assertEqual((latest["status"], latest["valid"], latest["raw"]), ("MEASUREMENT_NOT_READY", "0", "null"))
                self.assertEqual(records[-1]["cmd"], "xfer" if final_snapshot else "latest")
                if final_snapshot:
                    self.assertEqual(records[-1]["reads"], after_polls["reads"])
                    self.assertEqual(records[-1]["data_writes"], "0")


class RecordingWriter:
    def __init__(self):
        self.sent = []

    def write(self, data):
        self.sent.append(data)

    async def drain(self):
        pass


class CorrelationTests(unittest.IsolatedAsyncioTestCase):
    header, version, xfer = golden("observation.golden").splitlines(keepends=True)[:3]
    target = ExpectedTarget("1.1.0", "host-fixture", "scripted", "native", "TMP117", 72)

    def stream(self, data, *, eof=True, protocol=1, **kwargs):
        reader = asyncio.StreamReader(limit=1023)
        reader.feed_data(data)
        if eof:
            reader.feed_eof()
        return ObservationSession(reader, RecordingWriter(), replace(self.target, protocol=protocol), **kwargs)

    def campaign_stream(self, edits=(), *, records=None):
        bodies = [line.split(b" *")[0] for line in golden("campaign.golden").splitlines()]
        for index, old, new in edits:
            self.assertIn(old, bodies[index])
            bodies[index] = bodies[index].replace(old, new)
        return self.stream(b"".join(frame(body) for body in bodies[:records]))

    async def campaign(self, edits=(), **kwargs):
        session = self.campaign_stream(edits, **kwargs)
        await session.connect()
        return session, await session.run_observation_campaign()

    async def reset(self, edits=(), verify_scope=lambda: None, length=15):
        data = [line.split(b" *")[0] for line in golden("reset-unverified.golden").splitlines()[:length]]
        for index, old, new in edits:
            self.assertIn(old, data[index])
            data[index] = data[index].replace(old, new)
        session = self.reset_session = self.stream(b"".join(map(frame, data)), protocol=2)
        await session.connect()
        return await run_reset_unverified(session, bus_hz=100000, address_mask=1, verify_scope=verify_scope)

    async def test_mutation_requires_capacity_through_final_evidence(self):
        for action, request, reads, extra_rows in (("scratch", 8, 10, 10), ("reset-unverified", 10, 256, 1),
                                                  ("trigger-only", 12, 2, 0)):
            lines = golden(action + ".golden").splitlines()
            prefix = [line.split(b" *")[0] for line in lines[1:] if int(line.split()[3][4:]) < request]
            prior_reads = int(re.search(rb" reads=(\d+)", prefix[-1])[1])
            # Join a running session one ID or one counter increment short.
            for limit in ("request", "sequence", "reads"):
                with self.subTest(action=action, limit=limit):
                    watermark = U32_MAX - request - 2 if limit == "request" else 0
                    seq = U64_MAX - len(prefix) - 3 - extra_rows if limit == "sequence" else 2
                    retained = U32_MAX - prior_reads - reads if limit == "reads" else 0
                    bodies = [V2_JOIN.split(b" *")[0].replace(b"last_req=1", f"last_req={watermark}".encode())]
                    for body in prefix:
                        body = re.sub(rb"req=(\d+)", lambda m: f"req={int(m[1]) + watermark}".encode(), body)
                        bodies.append(body.replace(b"retained_reads=0", f"retained_reads={retained}".encode()))
                    data = b"".join(frame(re.sub(rb" seq=\d+", f" seq={i}".encode(), body))
                                    for i, body in enumerate(bodies, seq))
                    session = self.stream(data, protocol=2)
                    await session.connect(bootstrap_id=94)
                    options = dict(bus_hz=100000, address_mask=1, verify_scope=lambda: True)
                    profile = "shutdown 0 1 0 0 alert low threshold unmanaged".split()
                    if action == "trigger-only":
                        adoption = await session.run_adopt(*profile)
                    with self.assertRaisesRegex(ProtocolError, "headroom"):
                        if action == "scratch":
                            await run_scratch(session, ("3", "42330", "acknowledge-traceability-loss"),
                                              save_preimage=None, **options)
                        elif action == "trigger-only":
                            await run_trigger_only(session, adoption, profile, quiescent="quiescent", **options)
                        else:
                            await run_reset_unverified(session, **options)
                    self.assertEqual(len(session.writer.sent), request)  # Bootstrap plus preflight only.

    async def test_unverified_reset_issuance_and_loss(self):
        reset = await self.reset()
        self.assertTrue(reset["ok"])
        self.assertEqual(self.reset_session.writer.sent, golden("reset-unverified.in").splitlines(keepends=True)[:13])
        # A second guard after CONFIG BUSY must cover both the new count and the renewed wait.
        renewed = [(10, b"guard_reads=1 config_reads=1", b"guard_reads=2 config_reads=2"),
                   (10, b"guard_at=109", b"guard_at=110"), (10, b"observed_flags=0", b"observed_flags=8192"),
                   (12, b"pointer_writes=4", b"pointer_writes=6"), (12, b"reads=4", b"reads=6")]
        self.assertTrue((await self.reset(renewed))["ok"])
        with self.assertRaises(ProtocolError):
            await self.reset(renewed + [(10, b"guard_at=110", b"guard_at=109")])
        wrapped = [(8, b"at=101", b"at=4294967290"), (10, b"id_at=104", b"id_at=4294967294"),
                   (10, b"guard_at=109", b"guard_at=2")]
        self.assertTrue((await self.reset(wrapped))["ok"])
        refused = [(11, b"status=OK", b"status=I2C_NOT_STARTED"), (11, b"completed_at=113", b"completed_at=null"),
                   (11, b"command_word=1026", b"command_word=null"), (11, b"acknowledged=1", b"acknowledged=0"),
                   (11, b"write_attempts=1", b"write_attempts=0"), (11, b"write_possible=1", b"write_possible=0"),
                   (12, b"data_writes=1", b"data_writes=0")]
        self.assertFalse((await self.reset(refused))["ok"])
        for status, ack in ((b"I2C_NACK_DATA", b"0"), (b"OPERATION_TIMEOUT", b"1"), (b"OPERATION_TIMEOUT", b"0")):
            result = await self.reset([(11, b"status=OK", b"status=" + status),
                                       (11, b"acknowledged=1", b"acknowledged=" + ack)])
            self.assertFalse(result["ok"])
            self.assertEqual(result["after"]["data_writes"], "1")
        for length in (10, 11, 12):
            with self.assertRaises(ProtocolError):
                await self.reset(length=length)
            self.assertEqual(b"".join(self.reset_session.writer.sent).count(b" reset-unverified "), 1)
            with self.assertRaises(ProtocolError):
                await self.reset_session.observe("identity")

    async def test_unverified_reset_rejects_inconsistent_evidence(self):
        for edit in (
                (2, b"bus_hz=100000", b"bus_hz=400000"), (3, b"addressed_reset=1", b"addressed_reset=0"),
                (4, b"initialized=0", b"initialized=1"), (5, b"UNKNOWN", b"VERIFIED"),
                (5, b"mode=0 ", b"missing=0 "),
                (5, b"dirty_reason=0", b"dirty_reason=1"), (6, b"state=FREE", b"state=ACTIVE"),
                (7, b"data_writes=0", b"data_writes=1"), (8, b"compatible=1", b"compatible=0"),
                (9, b"id=279", b"id=4375"), (9, b"retained_reads=0", b"retained_reads=1"),
                (10, b"id_at=104", b"id_at=null"), (10, b"guard_raw=0", b"guard_raw=32768"),
                (10, b"guard_raw=0", b"guard_raw=16384"), (10, b"guard_at=109", b"guard_at=107"),
                (10, b"config_raw=1024", b"config_raw=5120"), (10, b"config_raw=1024", b"config_raw=0"),
                (10, b"config_reads=1", b"config_reads=0"), (10, b"failed_read=null", b"failed_read=4"),
                (10, b"observed_flags=0", b"observed_flags=8192"), (10, b"alert_loss=1", b"alert_loss=0"),
                (10, b"last_config_source=7", b"last_config_source=5"), (11, b"completed_at=113", b"completed_at=110"),
                (11, b"command_word=1026", b"command_word=3074"), (11, b"acknowledged=1", b"acknowledged=0"),
                (11, b"startup_proven=0", b"startup_proven=1"), (11, b"write_attempts=1", b"write_attempts=0"),
                (12, b"data_writes=1", b"data_writes=2"), (12, b"reads=4", b"reads=5"),
                (12, b"mux_writes=0", b"mux_writes=1"), (13, b"initialized=0", b"initialized=1"),
                (11, b"initialized=0", b"initialized=0 qualified=1"), (14, b"mode=0 ", b"mode=1 "),
                (14, b"UNKNOWN", b"VERIFIED")):
            with self.subTest(edit=edit), self.assertRaises(ProtocolError):
                await self.reset([edit])
            self.assertEqual(b"".join(self.reset_session.writer.sent).count(b" reset-unverified "), int(edit[0] >= 10))

    async def trigger(self, edits=(), verify_scope=lambda: None):
        data = [line.split(b" *")[0] for line in golden("trigger-only.golden").splitlines()]
        for index, old, new in edits:
            self.assertIn(old, data[index])
            data[index] = data[index].replace(old, new)
        session = self.shot_session = self.stream(b"".join(map(frame, data)), protocol=2)
        await session.connect()
        profile = "shutdown 0 1 0 0 alert low threshold unmanaged".split()
        adoption = await session.run_adopt(*profile)
        return await run_trigger_only(session, adoption, profile, quiescent="quiescent", bus_hz=100000,
                                      address_mask=1, verify_scope=verify_scope)

    async def test_trigger_only_and_independent_ready(self):
        shot = await self.trigger()
        self.assertTrue(shot["ok"])
        self.assertEqual(self.shot_session.writer.sent, golden("trigger-only.in").splitlines(keepends=True)[:15])
        self.assertEqual(shot["config"]["trigger_ready"], "1")
        # READY alone cannot supply attribution. A clear flag is also a valid first observation.
        for edits in ([], [(14, b"raw=11264", b"raw=1024"), (14, b"ready=1 busy", b"ready=0 busy")]):
            shot = await self.trigger([(14, b"trigger_ready=1", b"trigger_ready=0"), *edits])
            self.assertTrue(shot["ok"])
            self.assertEqual(shot["config"]["trigger_ready"], "0")
        for late in (True, False):
            changes = [(12, b"status=OK", b"status=OPERATION_TIMEOUT" if late else b"status=I2C_NACK_DATA")]
            if not late:
                changes.extend([(12, b"acknowledged=1", b"acknowledged=0"), (12, b"VERIFIED", b"DIRTY")])
            shot = await self.trigger(changes)
            self.assertFalse(shot["ok"])
            self.assertEqual(shot["issue"]["acknowledged"], str(int(late)))
            self.assertEqual(len(self.shot_session.writer.sent), 13)

    async def test_trigger_rechecks_scope_and_evidence(self):
        grants = iter((True, False, True))
        with self.assertRaisesRegex(ProtocolError, "scope denied"):
            await self.trigger(verify_scope=lambda: next(grants))
        self.assertEqual(len(self.shot_session.writer.sent), 11)
        with self.assertRaisesRegex(ProtocolError, "traffic after adoption"):
            await self.trigger([(9, b"pointer_writes=6", b"pointer_writes=7"), (9, b"reads=6", b"reads=7")])
        self.assertEqual(len(self.shot_session.writer.sent), 9)
        for stop in (1, 2, 3):
            calls = 0
            def withdraw():
                nonlocal calls
                calls += 1
                if calls == stop:
                    raise PermissionError
            with self.assertRaises(PermissionError):
                await self.trigger(verify_scope=withdraw)
            self.assertEqual(len(self.shot_session.writer.sent), (9, 11, 13)[stop - 1])
        for edit in (
                (5, b"scripted", b"unverified"), (6, b"bus_hz=100000", b"bus_hz=400000"),
                (6, b"authorized_mask=1", b"authorized_mask=0"), (7, b"initialized=1", b"initialized=0"),
                (8, b"mode=1", b"mode=0"), (8, b"VERIFIED", b"DIRTY"), (9, b"data_writes=0", b"data_writes=1"),
                (10, b"id=279", b"id=4375"), (10, b"generation=1", b"generation=2"),
                (11, b"saturated=0", b"saturated=1"), (11, b"retained_reads=0", b"retained_reads=1"),
                (12, b"acknowledged=1", b"acknowledged=0"), (12, b"generation=1", b"generation=2"),
                (12, b"completed_at=126", b"completed_at=110"), (12, b"rows=0", b"rows=0 fresh=1"),
                (12, b"write_attempts=1", b"write_attempts=0"), (12, b"route_may_clear=0", b"route_may_clear=8192"),
                (13, b"data_writes=1", b"data_writes=2"), (13, b"reads=8", b"reads=7"),
                (14, b"trigger_ready=1", b"trigger_ready=2"), (14, b"trigger_ready=1", b"unrelated=1"),
                (14, b"raw=11264", b"raw=11268"), (14, b"last_config_source=5", b"last_config_source=6"),
                (15, b"data_writes=1", b"data_writes=2"), (15, b"mux_writes=0", b"mux_writes=1")):
            with self.subTest(edit=edit), self.assertRaises(ProtocolError):
                await self.trigger([edit])
            self.assertEqual(b"".join(self.shot_session.writer.sent).count(b" trigger-only "), int(edit[0] >= 12))

    async def test_trigger_requires_immediate_quiescent_shutdown_adoption(self):
        profile = "shutdown 0 1 0 0 alert low threshold unmanaged".split()
        session = self.stream(golden("trigger-only.golden"), protocol=2)
        await session.connect()
        adoption = await session.run_adopt(*profile)
        scope = dict(bus_hz=100000, address_mask=1, verify_scope=lambda: None)
        for selected, witness in ((profile, None), (["continuous", *profile[1:]], "quiescent")):
            with self.assertRaises(ValueError):
                await run_trigger_only(session, adoption, selected, quiescent=witness, **scope)
        await session.observe("version")
        with self.assertRaises(ProtocolError):
            await run_trigger_only(session, adoption, profile, quiescent="quiescent", **scope)
        self.assertEqual(len(session.writer.sent), 5)

    retained_profile = "continuous 2 1 0 0 alert low threshold unmanaged".split()

    async def test_retained_temp_aggregate_saturation(self):
        lines = golden("retained-temp.golden").splitlines()
        data = [line.split(b" *")[0].replace(b"retained_reads=0", b"retained_reads=4294967288")
                for line in lines[:11]]
        session = self.stream(b"".join(map(frame, data)), protocol=2)
        await session.connect()
        await session.run_adopt(*self.retained_profile)
        with self.assertRaisesRegex(ProtocolError, "aggregate adapter read counter"):
            await session.run_retained_temp()
        self.assertEqual(session.last_request, 10)

    async def test_retained_temp_and_short_receive(self):
        session = self.stream(golden("retained-temp.golden"), protocol=2)
        await session.connect()
        await session.run_adopt(*self.retained_profile)
        good = await session.run_retained_temp()
        self.assertTrue(good.ok)
        self.assertEqual(good.latest["at"], good.retained["at"])
        self.assertEqual(good.final["retained_reads"], "1")
        short = await session.run_retained_temp()
        self.assertFalse(short.ok)
        self.assertEqual(short.retained["status"], "I2C_SHORT_TRANSFER")
        self.assertEqual(short.latest["at"], short.ordinary["at"])
        self.assertEqual(short.final["retained_reads"], "2")
        self.assertEqual(session.writer.sent, golden("retained-temp.in").splitlines(keepends=True)[:22])

    async def test_retained_temp_admission_and_withdrawal(self):
        legacy = self.stream(self.header)
        await legacy.connect()
        with self.assertRaisesRegex(ValueError, "protocol 2"):
            await legacy.run_retained_temp()
        self.assertFalse(legacy.writer.sent)
        for allowed in (0, 1):
            session = self.stream(golden("retained-temp.golden"), protocol=2)
            await session.connect()
            await session.run_adopt(*self.retained_profile)
            calls = []
            def withdraw():
                if len(calls) == allowed:
                    raise ValueError("lost ownership")
                calls.append(True)
            with self.assertRaisesRegex(ValueError, "lost ownership"):
                await session.run_retained_temp(verify_scope=withdraw)
            self.assertEqual(session.last_request, 10 if allowed else 8)
            self.assertNotIn(b"read-retained", b"".join(session.writer.sent))

    async def test_retained_temp_rejects_bad_evidence(self):
        bodies = [line.split(b" *")[0] for line in golden("retained-temp.golden").splitlines()]
        for index, old, new in (
                (3, b"retained_reads=0", b"retained_reads=1"),
                (5, b"eeprom_words=3", b"eeprom_words=4"),
                (5, b"retained_temp=1", b"retained_temp=0"), (6, b"initialized=1", b"initialized=0"),
                (7, b"VERIFIED", b"DIRTY"), (8, b" retained_reads=0", b""),
                (9, b"source=LATEST", b"source=REGISTER"), (9, b"generation=1", b"generation=0"),
                (10, b"=7 ", b"=6 "), (10, b"retained_reads=0", b"retained_reads=1"),
                (11, b"at=34", b"at=30"), (13, b"cleared=0", b"cleared=0 possible_cleared=8192"),
                (11, b"id=279", b"id=4375"), (11, b"fresh=0", b"fresh=1"),
                (11, b"counts=-128", b"counts=128"), (11, b"offset_state=0", b"offset_state=1"),
                (11, b"trust=VERIFIED", b"trust=DIRTY"), (11, b"cleared=8192", b"cleared=0"),
                (12, b"=7 ", b"=8 "), (12, b"data_writes=0", b"data_writes=1"),
                (12, b"retained_reads=1", b"retained_reads=0"), (12, b"retained_reads=1", b"retained_reads=2"),
                (12, b"retained_reads=1", b"retained_reads=4294967295"), (13, b"at=34", b"at=31"),
                (17, b"retained_reads=1", b"retained_reads=0"),
                (20, b"raw=null", b"raw=65408"), (20, b"possible_cleared=8192", b"possible_cleared=0"),
                (20, b"valid=0", b"valid=0 source=LATEST"), (21, b"retained_reads=2", b"retained_reads=1"),
                (22, b"at=43", b"at=34")):
            with self.subTest(index=index, replacement=new):
                data = bodies.copy()
                self.assertIn(old, data[index])
                data[index] = data[index].replace(old, new)
                session = self.stream(b"".join(map(frame, data)), protocol=2)
                await session.connect()
                with self.assertRaises(ProtocolError):
                    await session.run_adopt(*self.retained_profile)
                    await session.run_retained_temp()
                    if index > 13:
                        await session.run_retained_temp()
                if index <= 10:
                    self.assertLessEqual(session.last_request, 10)
                with self.assertRaises(ProtocolError):
                    await session.observe("read")

    witness = "witnessed-reload same-target stable-power exclusive no-writes".split()
    selection = "15 continuous 2 1 -1 0 alert low threshold 0".split()

    async def test_power_on_admission(self):
        legacy = self.stream(self.header)
        await legacy.connect()
        with self.assertRaisesRegex(ValueError, "protocol 2"):
            await legacy.run_power_on_image(*self.witness)
        self.assertFalse(legacy.writer.sent)
        session = self.stream(V2_BOOT, protocol=2)
        await session.connect()
        for witness in ([], self.witness[1:], [*self.witness[:-1], "unknown"]):
            with self.assertRaises(ValueError):
                await session.run_power_on_image(*witness)
        for mask in ("0", "16", "01", "-1", 1):
            with self.assertRaises(ValueError):
                await session.run_power_on_image(*self.witness, compare=[mask, *self.selection[1:]])
        for command in ("power-on-image", "compare-defaults"):
            with self.assertRaises(ValueError):
                await session.observe(command)
        self.assertFalse(session.writer.sent)

    async def test_power_on_partial_match_and_failed_recapture(self):
        session = self.stream(golden("power-on-image.golden"), protocol=2)
        await session.connect()
        first = await session.run_power_on_image(*self.witness, compare=self.selection)
        self.assertFalse(first.ok)
        self.assertEqual(first.comparison["matching_fields"], "13")
        second = await session.run_power_on_image(*self.witness, compare=self.selection)
        self.assertFalse(second.ok)
        self.assertEqual(second.capture.terminal["alert_loss"], "1")
        self.assertIsNone(second.comparison)
        self.assertEqual(session.writer.sent, golden("power-on-image.in").splitlines(keepends=True)[:8])

    async def test_power_on_capture_only_across_tick_wrap(self):
        bodies = [line.split(b" *")[0] for line in golden("power-on-image.golden").splitlines()[:13]]
        bodies[2] = bodies[2].replace(b"at=5", b"at=4294967294")
        bodies[3] = bodies[3].replace(b"at=10", b"at=2")
        session = self.stream(b"".join(map(frame, bodies)), protocol=2)
        await session.connect()
        result = await session.run_power_on_image(*self.witness)
        self.assertTrue(result.ok)
        self.assertIsNone(result.comparison)
        self.assertEqual(session.last_request, 3)

    async def test_power_on_guard_and_timeout_prefixes(self):
        bodies = [line.split(b" *")[0] for line in golden("power-on-image.golden").splitlines()]
        for n, pointer, status, raw in (
            (1, 4, "OPERATION_TIMEOUT", 279),  # Expiry waiting for startup.
            (2, 4, "OPERATION_TIMEOUT", 0),    # Late but complete guard.
            (2, 4, "EEPROM_UNSAFE", 0xc000),
            (2, 4, "MEASUREMENT_NOT_READY", 0x4000),
            (3, 1, "MEASUREMENT_NOT_READY", 0x1100),
            (3, 1, "INVALID_CONFIG", 0x0d00),  # MOD=11 contradicts the reload witness.
            (9, 8, "OPERATION_TIMEOUT", 0x4444),
        ):
            with self.subTest(n=n, pointer=pointer, status=status):
                data = bodies[:n + 2]
                data[-1] = b" ".join(b"raw=%d" % raw if t.startswith(b"raw=") else t for t in data[-1].split())
                end = bodies[11].replace(b"seq=12", b"seq=%d" % (n + 3)).replace(b"index=9", b"index=%d" % n)
                end = end.replace(b"rows=9", b"rows=%d" % n).replace(b"status=OK", b"status=" + status.encode())
                end = end.replace(b"failed_ptr=null", b"failed_ptr=%d" % pointer).replace(b"qualified=1", b"qualified=0")
                if n < 3:
                    end = end.replace(b"last_config_at=12 last_config_source=8",
                                      b"last_config_at=null last_config_source=null")
                after = bodies[12].replace(b"seq=13", b"seq=%d" % (n + 4)).replace(b"=9 ", b"=%d " % n)
                session = self.stream(b"".join(map(frame, [*data, end, after])), protocol=2)
                await session.connect()
                result = await session.run_power_on_image(*self.witness, compare=self.selection)
                self.assertFalse(result.ok)
                self.assertIsNone(result.comparison)
                self.assertEqual(len(result.capture.rows), n)

    async def test_power_on_rejects_inconsistent_evidence(self):
        bodies = [line.split(b" *")[0] for line in golden("power-on-image.golden").splitlines()]
        for index, old, new in (
            (2, b"raw=279", b"raw=4375"), (3, b"raw=0", b"raw=16384"), (3, b"raw=0", b"raw=32768"),
            (3, b"at=10", b"at=8"), (6, b"at=16", b"at=13"),
            (3, b"startup_proven=1", b"startup_proven=0"), (4, b"raw=256", b"raw=4352"),
            (4, b"raw=256", b"raw=3328"),
            (4, b"cleared=57344", b"cleared=0"), (4, b"at=12", b"at=null"),
            (6, b"generation=0", b"generation=1"), (7, b"trust=UNKNOWN", b"trust=VERIFIED"),
            (9, b"OFFSET", b"EEPROM3"), (10, b"ptr=8", b"ptr=7"),
            (11, b"qualified=1", b"qualified=0"), (11, b"last_config_source=8", b"last_config_source=5"),
            (12, b"=9 ", b"=10 "), (12, b"data_writes=0", b"data_writes=1"),
            (13, b"matching_fields=13", b"matching_fields=15"), (13, b"image_req=2", b"image_req=1"),
            (13, b"selected_fields=15", b"selected_fields=13"), (14, b"=9 ", b"=10 "),
            (18, b"alert_loss=1", b"alert_loss=0"), (18, b"failed_ptr=1", b"failed_ptr=3"),
            (18, b"possible_cleared=57344", b"possible_cleared=0"), (19, b"=12 ", b"=11 "),
        ):
            with self.subTest(field=old, replacement=new):
                data = bodies.copy()
                self.assertIn(old, data[index])
                data[index] = data[index].replace(old, new)
                session = self.stream(b"".join(map(frame, data)), protocol=2)
                await session.connect()
                if index > 14:
                    await session.run_power_on_image(*self.witness, compare=self.selection)
                with self.assertRaises(ProtocolError):
                    await session.run_power_on_image(*self.witness, compare=self.selection)
                if index <= 12:
                    self.assertLessEqual(session.last_request, 3)

    async def test_unique_id_refuses_v1_without_sending(self):
        session = self.stream(self.header)
        await session.connect()
        with self.assertRaisesRegex(ValueError, "protocol 2"):
            await session.observe("unique-id")
        self.assertEqual(session.writer.sent, [])
        self.assertEqual(session.last_request, 0)

    async def test_unique_id_rejects_malformed_scans(self):
        bodies = [line.split(b" *")[0] for line in golden("unique-id-TMP117.golden").splitlines()]
        for index, old, new in (
            (1, b"compatible=1", b"compatible=0"), (2, b"busy=0", b"busy=1"),
            (3, b"raw=4369", b"raw=65536"), (4, b"shadow=2", b"shadow=1"),
            (5, b"ptr=8", b"ptr=7"), (5, b"at=100", b"at=-1"), (5, b"SHADOW", b"OFFSET"),
            (6, b"shadows=3", b"shadows=4"), (6, b"failed_ptr=null", b"failed_ptr=8"),
            (6, b" provenance=UNKNOWN", b""), (6, b"UNKNOWN", b"FACTORY"),
            (6, b"status=OK", b"status=OTHER"),
        ):
            with self.subTest(field=old):
                data = bodies.copy()
                self.assertIn(old, data[index])
                data[index] = data[index].replace(old, new)
                session = self.stream(b"".join(map(frame, data)), protocol=2)
                await session.connect()
                with self.assertRaises(ProtocolError):
                    await session.observe("unique-id")
                with self.assertRaises(ProtocolError):
                    await session.observe("xfer")
                self.assertEqual(session.writer.sent, golden("unique-id.in").splitlines(keepends=True)[:1])

    async def test_unique_id_keeps_partial_shadow_evidence(self):
        session = self.stream(golden("unique-id-TMP117.golden"), protocol=2)
        await session.connect()
        complete = await session.observe("unique-id")
        self.assertEqual((await session.observe("xfer")).terminal["reads"], "5")
        partial = await session.observe("unique-id")
        self.assertEqual(partial.terminal["status"], "I2C_SHORT_TRANSFER")
        self.assertEqual(partial.terminal["failed_ptr"], "8")
        self.assertEqual([r["raw"] for r in partial.rows], [r["raw"] for r in complete.rows[:-1]])
        self.assertEqual((await session.observe("xfer")).terminal["reads"], "10")
        self.assertEqual(b"".join(session.writer.sent), golden("unique-id.in"))

    async def test_unique_id_failed_first_read_preserves_cached_id(self):
        line = (b"R2 session=37 seq=2 req=1 cmd=unique-id type=end index=0 model=TMP117 addr=72 id=null "
                b"status=I2C_SHORT_TRANSFER detail=1 rows=0 shadows=0 failed_ptr=15 provenance=UNKNOWN")
        for reported in (b"null", b"279"):
            session = self.stream(V2_BOOT + frame(line.replace(b"id=null", b"id=" + reported)), protocol=2)
            await session.connect()
            if reported == b"null":
                result = await session.observe("unique-id")
                self.assertEqual(result.terminal["status"], "I2C_SHORT_TRANSFER")
                self.assertFalse(result.rows)
            else:
                with self.assertRaisesRegex(ProtocolError, "inconsistent id"):
                    await session.observe("unique-id")

    async def test_polling_requires_contiguous_baseline_id_and_counters(self):
        baseline = golden("campaign.golden")
        previous = baseline.splitlines()[-1].split(b" *")[0]
        start = previous.replace(b"seq=30 req=14", b"seq=31 req=15")
        for damaged in (start.replace(b"id=279", b"id=4375"), start.replace(b"=18", b"=19"),
                        start.replace(b"data_writes=0", b"data_writes=1")):
            session = self.stream(baseline + frame(damaged))
            await session.connect()
            observation = await session.run_observation_campaign()
            with self.assertRaises(ProtocolError):
                await session.run_polling_campaign(observation)
            self.assertEqual(session.writer.sent[-1], encode_request(37, 15, "xfer"))

    async def test_observation_counter_boundaries(self):
        session, result = await self.campaign()
        self.assertTrue(result.ok, result.failure)
        self.assertEqual((result.initial["reads"], result.final["reads"]), ("0", "18"))
        self.assertEqual(result.temperature["cleared"], "8192")
        commands = ["version", "xfer", "identity", "xfer", "caps", "xfer", "config", "xfer",
                    "read", "xfer", "eeprom", "xfer", "dump", "xfer"]
        self.assertEqual(session.writer.sent, [encode_request(37, n, cmd) for n, cmd in enumerate(commands, 1)])

        for index in (2, 29):
            reads = b"0" if index == 2 else b"18"
            for old, new in (
                (b"data_writes=0", b"data_writes=1"), (b"saturated=0", b"saturated=1"),
                (b"saturated=0", b"saturated=2"), (b" reads=" + reads, b""),
                (b"reads=" + reads, b"reads=01"), (b"mux_writes=0", b"mux_writes=1"),
                (b"reads=" + reads, b"reads=4294967295"), (b"status=OK", b"status=UNSUPPORTED"),
            ):
                with self.subTest(index=index, new=new):
                    session, result = await self.campaign([(index, old, new)])
                    self.assertFalse(result.ok)
                    self.assertTrue(result.failure)
                    self.assertEqual(result.identity is None, index == 2)
                    self.assertEqual(len(session.writer.sent), 2 if index == 2 else 14)

    async def test_attributed_transfer_counts(self):
        edits = [(index, f"{key}={value} ".encode(), f"{key}={value + 8} ".encode())
                 for index, value in ((2, 0), (4, 1), (6, 1), (8, 2), (10, 3), (17, 8), (29, 18))
                 for key in ("pointer_writes", "reads")]
        _, earlier_reads = await self.campaign(edits)
        self.assertTrue(earlier_reads.ok, earlier_reads.failure)
        self.assertEqual((earlier_reads.initial["reads"], earlier_reads.final["reads"]), ("8", "26"))
        for index, observed, invented in ((4, 1, 0), (6, 1, 2), (8, 2, 1), (10, 3, 4), (17, 8, 9), (29, 18, 19)):
            with self.subTest(index=index):
                edits = [(index, f"{key}={observed}".encode(), f"{key}={invented}".encode())
                         for key in ("pointer_writes", "reads")]
                _, result = await self.campaign(edits)
                self.assertIn("counter", result.failure)

    async def test_campaign_payload_verification(self):
        for index, old, new in (
            (3, b"reg=DEVICE_ID", b"reg=TEMP"), (3, b" raw=279", b" raw=0"),
            (3, b"group=TMP117_LIKE", b"group=TMP116"), (3, b" revision=0", b" revision=null"),
            (3, b"compatible=1", b"compatible=0"), (5, b" offset=1", b" offset=0"),
            (5, b" addressed_reset=1", b""), (5, b"eeprom_words=3", b"eeprom_words=4"),
            (7, b"ready=1", b"ready=0"), (7, b"pending_low=1", b"pending_low=0"),
            (7, b"mixed=1", b"mixed=0"),
            (7, b"cleared=57344", b"cleared=8192"), (9, b"source=REGISTER", b"source=LATEST"),
            (9, b"cleared=8192", b"cleared=8192 possible_cleared=57344"),
            (11, b"raw=279", b"raw=4375"), (12, b"unlocked=0", b"unlocked=1"),
            (15, b"ptr=8", b"ptr=7"), (16, b"shadows=3", b"shadows=2"),
            (26, b"reg=OFFSET", b"reg=EEPROM3"), (28, b"failed_ptr=null", b"failed_ptr=8"),
            (28, b"pending_high=1", b"pending_high=0"), (28, b"last_config_source=5", b"last_config_source=0"),
        ):
            with self.subTest(index=index, new=new):
                _, result = await self.campaign([(index, old, new)])
                self.assertFalse(result.ok)
                self.assertTrue(result.failure)
                self.assertIsNotNone(result.final)

    async def test_scan_rechecks_target_and_retains_mismatch(self):
        lines = [line.split(b" *")[0] for line in golden("campaign.golden").splitlines()]
        for start, finish, snap, reads in ((11, 16, 17, 4), (18, 28, 29, 9)):
            row = lines[start].replace(b"id=279", b"id=4374").replace(b"raw=279", b"raw=4374")
            row = row.replace(b"group=TMP117_LIKE compatible=1 revision=0", b"group=TMP116 compatible=0 revision=null")
            end = lines[finish].replace(b"id=279", b"id=4374").replace(b"status=OK detail=0", b"status=IDENTITY_MISMATCH detail=4374")
            end = end.replace(b"shadows=3", b"shadows=0").replace(b"failed_ptr=null", b"failed_ptr=15")
            n = finish - start
            for key in ("index", "rows"):
                end = end.replace(f"{key}={n} ".encode(), f"{key}=1 ".encode())
            end = end.replace(f"seq={finish + 1} ".encode(), f"seq={start + 2} ".encode())
            last = lines[snap].replace(f"seq={snap + 1} ".encode(), f"seq={start + 3} ".encode())
            for key in ("pointer_writes", "reads"):
                last = last.replace(f"{key}={8 if start == 11 else 18} ".encode(), f"{key}={reads} ".encode())
            last = last.replace(b"id=279", b"id=4374")
            session = self.stream(b"".join(frame(body) for body in [*lines[:start], row, end, last]))
            await session.connect()
            result = await session.run_observation_campaign()
            self.assertIn("IDENTITY_MISMATCH with a changed target ID", result.failure)
            self.assertEqual(result.final["reads"], str(reads))
            scan = result.eeprom if start == 11 else result.registers
            self.assertEqual(scan.rows[0]["raw"], result.final["id"])
            with self.assertRaises(ProtocolError):
                await session.observe("identity")

    async def test_initial_id_can_replace_cached_word(self):
        edits = [(i, b"id=null", b"id=99") for i in range(3)]
        _, result = await self.campaign(edits)
        self.assertTrue(result.ok, result.failure)
        self.assertEqual(result.initial["id"], "99")
        edits = [(i, b"id=279", b"id=61719") for i in range(3, 30)]
        for index in (3, 11, 18):
            edits.append((index, b"raw=279", b"raw=61719"))
        for index in (3, 11):
            edits.append((index, b"revision=0", b"revision=15"))
        _, result = await self.campaign(edits)
        self.assertTrue(result.ok, result.failure)

    async def test_incompatible_and_partial_identity(self):
        for raw, group in ((0x1116, "TMP116"), (0x0116, "UNKNOWN"), (0, "UNKNOWN")):
            word = str(raw).encode()
            edits = [(3, b"status=OK detail=0", b"status=IDENTITY_MISMATCH detail=" + word),
                     (3, b"raw=279", b"raw=" + word), (3, b"group=TMP117_LIKE", b"group=" + group.encode()),
                     (3, b"compatible=1 revision=0", b"compatible=0 revision=null")]
            edits += [(i, b"id=279", b"id=" + word) for i in (3, 4)]
            _, result = await self.campaign(edits, records=5)
            self.assertIn("IDENTITY_MISMATCH", result.failure)
            self.assertEqual(result.identity["raw"], result.final["id"])
            self.assertIsNone(result.capabilities)
        body = golden("campaign.golden").splitlines()[3].split(b" *")[0]
        payload = body.split(b" status=", 1)[1]
        failed = b"I2C_SHORT_TRANSFER detail=1 rows=0 raw=null at=null possible_cleared=0"
        edits = [(3, payload, failed)] + [(i, b"id=279", b"id=null") for i in (3, 4)]
        _, result = await self.campaign(edits, records=5)
        self.assertEqual(result.identity["raw"], "null")
        self.assertEqual(result.final["reads"], "1")
        self.assertIn("I2C_SHORT_TRANSFER", result.failure)
        edits.extend((i, b"id=null", b"id=279") for i in range(5))
        _, result = await self.campaign(edits, records=5)
        self.assertEqual((result.identity["raw"], result.final["id"]), ("null", "279"))

    async def test_failed_temp_before_bus_dispatch_keeps_final_snapshot(self):
        body = golden("campaign.golden").splitlines()[9].split(b" *")[0]
        payload = body.split(b" status=", 1)[1]
        refused = b"I2C_TIMEOUT detail=0 rows=0 raw=null at=null possible_cleared=8192 source=REGISTER fresh=null"
        _, result = await self.campaign([(9, payload, refused), (10, b"pointer_writes=3", b"pointer_writes=2"),
                                         (10, b"reads=3", b"reads=2")], records=11)
        self.assertEqual(result.failure, "read returned I2C_TIMEOUT")
        self.assertEqual(result.temperature["possible_cleared"], "8192")
        self.assertEqual(result.final["reads"], "2")

    async def test_campaign_requires_continuity_through_final_snapshot(self):
        for edits, count in (([], 29), ([(29, b"session=37", b"session=38")], 30),
                             ([(3, b"addr=72", b"addr=73")], 5), ([(29, b"id=279", b"id=0")], 30),
                             ([(1, b"build=scripted", b"build=foreign")], 2)):
            session = self.campaign_stream(edits, records=count)
            await session.connect()
            with self.assertRaises(ProtocolError):
                await session.run_observation_campaign()
            with self.assertRaises(ProtocolError):
                await session.observe("xfer")

    async def test_data_write_count_cannot_reset_between_campaigns(self):
        boot, version, xfer = [line.split(b" *")[0] for line in (self.header, self.version, self.xfer)]
        dirty = xfer.replace(b"data_writes=0", b"data_writes=1")
        version2 = version.replace(b"seq=2 req=1", b"seq=4 req=3").replace(b"last_req=1", b"last_req=3")
        reset = xfer.replace(b"seq=3 req=2", b"seq=5 req=4")
        session = self.stream(b"".join(frame(body) for body in (boot, version, dirty, version2, reset)))
        await session.connect()
        first = await session.run_observation_campaign()
        self.assertIn("data-write", first.failure)
        second = await session.run_observation_campaign()
        self.assertIn("decreased", second.failure)
        self.assertIsNone(second.temperature)
        self.assertEqual(len(session.writer.sent), 4)

    async def test_midboot_watermark(self):
        # Version was sent with session zero. Its echoed req and last_req differ.
        bootstrap = frame(self.version.rsplit(b" *", 1)[0].replace(b"req=1 cmd", b"req=94 cmd"))
        session = self.stream(bootstrap + self.xfer)
        await session.connect(bootstrap_id=94)
        result = await session.observe("xfer")
        self.assertEqual(result.terminal["req"], "2")
        self.assertEqual(session.writer.sent, [encode_request(0, 94, "version"),
                                              encode_request(37, 2, "xfer")])

    async def test_v2_join_and_no_fallback_after_mixed_reply(self):
        for reply in (V2_XFER, self.xfer):
            with self.subTest(reply=reply):
                session = self.stream(V2_JOIN + reply, protocol=2)
                await session.connect(bootstrap_id=94)
                if reply == V2_XFER:
                    self.assertEqual((await session.observe("xfer")).terminal["req"], "2")
                else:
                    with self.assertRaises(ProtocolError):
                        await session.observe("xfer")
                    with self.assertRaises(ProtocolError):
                        await session.observe("xfer")
                self.assertEqual(session.writer.sent, [b"Q2 0 94 version *1b4e3743\n", b"Q2 37 2 xfer *7709cd6f\n"])

    async def test_reject_foreign_boot_or_unqualified_bootstrap(self):
        for data, bootstrap_id in (
            (self.version, None), (self.version, 94),
            (frame(self.version.split(b" *")[0].replace(b"seq=2", b"seq=1")), 1),
            (frame(self.header.split(b" *")[0].replace(b"build=scripted", b"build=null")), None),
            (frame(self.header.split(b" *")[0].replace(b"addr=72", b"addr=73")), None),
            (self.header + self.version, 1),  # A passive query cannot advance the watermark.
        ):
            with self.subTest(bootstrap_id=bootstrap_id, data=data):
                session = self.stream(data)
                with self.assertRaises(ProtocolError):
                    await session.connect(bootstrap_id=bootstrap_id)
                with self.assertRaises(ProtocolError):
                    await session.observe("xfer")

    async def test_unresolved_rows_reject_reuse(self):
        row = b"R1 session=37 seq=2 req=1 cmd=dump type=row index=0 model=TMP117 addr=72 id=279"
        end = row.replace(b"seq=2", b"seq=3").replace(b"type=row index=0", b"type=end index=1")
        end += b" status=OK detail=0 rows=1"
        for suffix in (
            b"", frame(end.replace(b"cmd=dump", b"cmd=eeprom")), frame(end.replace(b"req=1", b"req=2")),
            frame(end.replace(b"rows=1", b"rows=0").replace(b"index=1", b"index=0")),
            frame(end.replace(b"model=TMP117", b"model=TMP119")), frame(row.replace(b"seq=2", b"seq=3")),
            frame(end.replace(b"session=37", b"session=38")),
            frame(end.replace(b"id=279", b"id=0")), frame(end.replace(b"id=279", b"id=null")),
        ):
            with self.subTest(suffix=suffix):
                session = self.stream(self.header + frame(row) + suffix)
                await session.connect()
                with self.assertRaises(ProtocolError):
                    await session.observe("dump")
                with self.assertRaises(ProtocolError):
                    await session.observe("dump")
                self.assertEqual(session.writer.sent, [encode_request(37, 1, "dump")])

    async def test_timeout_budget_and_observation_scope(self):
        session = self.stream(self.header, eof=False)
        await session.connect()
        with self.assertRaises(ValueError):
            await session.observe("discover")
        self.assertFalse(session.writer.sent)
        session.timeout = 0.05
        with self.assertRaises(asyncio.TimeoutError):
            await session.observe("read")
        with self.assertRaises(ProtocolError):
            await session.observe("read")
        self.assertEqual(len(session.writer.sent), 1)

        wire = encode_request(37, 1, "version")
        for limit in (len(self.header) + len(wire) - 1, len(self.header + wire + self.version) - 1):
            session = self.stream(self.header + self.version, byte_limit=limit)
            await session.connect()
            with self.assertRaisesRegex(ProtocolError, "byte limit"):
                await session.observe("version")

    async def test_synchronous_delay_cannot_dispatch_an_overdue_request(self):
        session = self.stream(self.header + self.version)
        await session.connect()
        session.timeout = .01

        async def late_request():
            # Synchronous grant or disk work can keep the event loop off CPU.
            time.sleep(.025)
            await session._request("version")

        with self.assertRaises(asyncio.TimeoutError):
            await session._bounded(late_request)
        self.assertEqual(session.writer.sent, [])

    async def test_unexpected_row_for_scalar_observation(self):
        body = self.version.split(b" *")[0].replace(b"cmd=version type=end", b"cmd=xfer type=row")
        session = self.stream(self.header + frame(body))
        await session.connect()
        with self.assertRaises(ProtocolError):
            await session.observe("xfer")


class WatchTests(unittest.IsolatedAsyncioTestCase):
    def test_write_refusal_is_not_a_temp_read_status(self):
        with self.assertRaises(ProtocolError):
            _check_ordinary_read(dict(status="I2C_NOT_STARTED", source="REGISTER", fresh="null",
                                      raw="null", at="null", possible_cleared="0"))

    def exchange(self, edits=(), *, records=4, eof=True, **limits):
        boot, _, xfer, read = golden("observation.golden").splitlines()[:4]
        payload = read.split(b" rows=0 ", 1)[1].split(b" *")[0]
        envelope = b"R1 session=37 seq=2 req=1 cmd=watch type=end index=0 model=TMP117 addr=72 id=null"
        admitted = envelope + b" status=OK detail=0 rows=0 remaining=2"
        first = envelope.replace(b"seq=2", b"seq=3").replace(b"type=end", b"type=watch")
        first += b" " + payload + b" status=OK detail=0 remaining=1 done=0 campaign_write_possible=0"
        second = first.replace(b"seq=3", b"seq=5").replace(b"index=0", b"index=1").replace(
            b"remaining=1 done=0", b"remaining=0 done=1")
        counters = xfer.split(b" *")[0].replace(b"seq=3", b"seq=4").replace(b"reads=0", b"reads=1")
        counters = counters.replace(b"pointer_writes=0", b"pointer_writes=1")
        bodies = [admitted, first, counters, second]
        for i, old, new in edits:
            self.assertIn(old, bodies[i])
            bodies[i] = bodies[i].replace(old, new)
        reader = asyncio.StreamReader(limit=1023)
        reader.feed_data(boot + b"\n" + b"".join(frame(body) for body in bodies[:records]))
        if eof:
            reader.feed_eof()
        return ObservationSession(reader, RecordingWriter(), CorrelationTests.target, **limits)

    async def test_sample_before_and_after_passive_reply(self):
        session = self.exchange()
        await session.connect()
        for count, interval in ((0, 1), (65536, 1), (1, 0), (1, 2**31)):
            with self.assertRaises(ValueError):
                await session.run_watch(count, interval)
        reply = await session.run_watch(2, 1)
        self.assertTrue(reply.ok)
        self.assertEqual([r["seq"] for r in reply.samples], ["3", "5"])
        self.assertEqual(reply.counters["seq"], "4")
        self.assertEqual(session.writer.sent, [encode_request(37, 1, "watch", "2", "1"),
                                              encode_request(37, 2, "xfer")])

    async def test_incomplete_or_contradictory_watch(self):
        for edit in [
            (0, b"remaining=2", b"remaining=3"), (1, b"req=1", b"req=2"),
            (1, b"cmd=watch", b"cmd=read"), (1, b"session=37", b"session=38"),
            (1, b"id=null", b"id=279"), (1, b"index=0", b"index=1"),
            (1, b"status=OK", b"status=ok"), (1, b" detail=0", b""),
            (1, b"remaining=1", b"remaining=0"), (1, b"done=0", b"done=1"),
            (1, b"campaign_write_possible=0", b"campaign_write_possible=1"),
            (1, b"counts=-128", b"counts=128"), (1, b"cleared=8192", b"cleared=0"),
            (1, b"fresh=null", b"fresh=1"), (1, b"ptr=0", b"ptr=7"),
            (2, b" reads=1", b""), (2, b"id=null", b"id=279"),
            (2, b"saturated=0", b"saturated=1"), (2, b"pointer_writes=1", b"pointer_writes=0"),
            (3, b"index=1", b"index=0"), (3, b"done=1", b"done=0"),
        ]:
            with self.subTest(edit=edit):
                session = self.exchange([edit])
                await session.connect()
                with self.assertRaises(ProtocolError):
                    await session.run_watch(2, 1)
                with self.assertRaises(ProtocolError):
                    await session.observe("xfer")

    async def test_watch_bounds_and_refusal(self):
        for options, error in (({"records": 3}, ProtocolError),
                               ({"records": 3, "eof": False, "timeout": 0.05}, asyncio.TimeoutError),
                               ({"byte_limit": 750}, ProtocolError)):
            session = self.exchange(**options)
            await session.connect()
            with self.assertRaises(error):
                await session.run_watch(2, 1)
        session = self.exchange([(0, b"status=OK", b"status=BUSY")], records=1)
        await session.connect()
        result = await session.run_watch(2, 1)
        self.assertFalse(result.ok)
        self.assertEqual(result.admission["status"], "BUSY")
        self.assertEqual(len(session.writer.sent), 1)


class OneShotWatchTests(unittest.IsolatedAsyncioTestCase):
    # Operation fields emitted by the compiled shutdown-profile fixture.
    shot = ("token=8 kind=READ read_kind=ONE_SHOT op_status=OK op_detail=0 write_possible=1 "
            "callbacks=7 last_physical_status=OK last_detail=0 cleared=57344 possible_cleared=0 "
            "observed_flags=8192 last_ptr=0 last_raw=65408 last_at=800 last_cleared=8192 "
            "last_trust=VERIFIED last_generation=2 last_startup_proven=1 valid=1 raw=65408 "
            "counts=-128 at=800 source=ONE_SHOT fresh=1 trust=VERIFIED generation=2 "
            "offset_state=2 offset_counts=0")
    cancelled = ("token=9 kind=READ read_kind=ONE_SHOT op_status=CANCELLED op_detail=0 write_possible=1 "
                 "callbacks=3 last_physical_status=OK last_detail=0 cleared=57344 possible_cleared=0 "
                 "observed_flags=0 last_raw=null valid=0")
    counters = ("2 xfer end 0 status=OK detail=0 rows=0 pointer_writes=10 "
                "data_writes=3 reads=10 mux_writes=0 saturated=0")
    first = "1 watch watch 0 status=OK detail=0 remaining=1 done=0 campaign_write_possible=1 " + shot
    stopped = "3 stop end 1 status=OK detail=0 rows=1 active=1 watch_req=1 completed=1 write_possible=1"

    async def session(self, records):
        boot = golden("observation.golden").splitlines(keepends=True)[0]
        reader = asyncio.StreamReader(limit=1023)
        reader.feed_data(boot)
        for seq, spec in enumerate(["1 watch end 0 status=OK detail=0 rows=0 remaining=2", *records], 2):
            req, cmd, kind, index, fields = spec.split(" ", 4)
            body = (f"R1 session=37 seq={seq} req={req} cmd={cmd} type={kind} index={index} "
                    f"model=TMP117 addr=72 id=279 {fields}")
            reader.feed_data(frame(body.encode("ascii")))
        reader.feed_eof()
        session = FixtureSession(reader, RecordingWriter(), CorrelationTests.target)
        await session.connect()
        return session

    async def test_stopped_operation_retains_partial_write(self):
        operation = "3 stop operation 0 " + self.cancelled
        records = [self.counters, self.first, operation, self.stopped]
        session = await self.session(records)
        reply = await session.run_oneshot_watch(2, 1, 200, stop_after_samples=1)
        self.assertFalse(reply.ok)
        self.assertEqual(reply.stop.rows[0]["op_status"], "CANCELLED")
        self.assertEqual(reply.stop.terminal["write_possible"], "1")
        self.assertEqual(session.writer.sent, [encode_request(37, 1, "watch", "2", "1", "--oneshot", "200"),
                                              encode_request(37, 2, "xfer"), encode_request(37, 3, "stop")])
        for index, old, new in [
            (1, "read_kind=ONE_SHOT", "read_kind=LATEST"), (1, "op_detail=0", "op_detail=1"),
            (1, "callbacks=7", "callbacks=1"), (1, "possible_cleared=0", "possible_cleared=57344"),
            (1, " at=800", " at=801"), (1, " trust=VERIFIED", " trust=UNKNOWN"),
            (1, " generation=2", " generation=3"),
            (1, "observed_flags=8192", "observed_flags=0"), (1, "write_possible=1 callbacks", "write_possible=0 callbacks"),
            (1, "campaign_write_possible=1", "campaign_write_possible=0"),
            (2, "token=9", "token=8"), (2, "kind=READ ", "kind=RECOVER "),
            (2, "op_status=CANCELLED", "op_status=made_up"),
            (2, "write_possible=1 callbacks=3 last_physical_status=OK last_detail=0",
             "write_possible=0 callbacks=0 last_physical_status=null"),
            (3, "completed=1", "completed=0"), (3, "watch_req=1", "watch_req=2"),
            (3, "write_possible=1", "write_possible=0"), (3, "rows=1", "rows=0"),
        ]:
            with self.subTest(index=index, old=old):
                damaged = records.copy()
                self.assertIn(old, damaged[index])
                damaged[index] = damaged[index].replace(old, new)
                session = await self.session(damaged)
                with self.assertRaises(ProtocolError):
                    await session.run_oneshot_watch(2, 1, 200, stop_after_samples=1)

    async def test_stop_races_natural_completion(self):
        last = self.first.replace("watch watch 0", "watch watch 1").replace("token=8", "token=9").replace(
            "remaining=1 done=0", "remaining=0 done=1")
        inactive = "3 stop end 0 status=OK detail=0 rows=0 active=0 write_possible=0"
        session = await self.session([self.counters, self.first, last, inactive])
        reply = await session.run_oneshot_watch(2, 1, 200, stop_after_samples=1)
        self.assertTrue(reply.ok)
        self.assertTrue(reply.published_write)
        self.assertEqual(len(reply.samples), 2)
        active = "3 stop end 0 status=OK detail=0 rows=0 active=1 watch_req=1 completed=0 write_possible=0"
        for records in ([self.counters, inactive], [self.counters, active],
                        [self.counters, self.first, last, active]):
            session = await self.session(records)
            with self.assertRaises(ProtocolError):
                await session.run_oneshot_watch(2, 1, 200, stop_after_samples=0)

    async def test_failed_second_acquisition_keeps_first_write(self):
        failure = ("1 watch watch 1 status=OPERATION_TIMEOUT detail=0 remaining=0 done=1 campaign_write_possible=1 "
                   "token=9 kind=READ read_kind=ONE_SHOT op_status=OPERATION_TIMEOUT op_detail=0 write_possible=0 "
                   "callbacks=0 last_physical_status=null cleared=0 possible_cleared=0 observed_flags=0 last_raw=null valid=0")
        exhausted = "1 watch watch 1 status=WORK_LIMIT detail=0 remaining=0 done=1 campaign_write_possible=1"
        for first, last in ((self.first, failure), (self.first.replace("token=8", "token=4294967295"), exhausted)):
            session = await self.session([first, self.counters, last])
            result = await session.run_oneshot_watch(2, 1, 200)
            self.assertTrue(result.done and result.published_write)
            self.assertFalse(result.ok)
            session = await self.session([first, self.counters, last.replace("campaign_write_possible=1", "campaign_write_possible=0")])
            with self.assertRaises(ProtocolError):
                await session.run_oneshot_watch(2, 1, 200)


class JobTests(unittest.IsolatedAsyncioTestCase):
    profile = "continuous 2 1 0 0 alert low threshold unmanaged".split()

    def adoption_exchange(self, edit=None, *, protocol=2, model="TMP117"):
        reader = asyncio.StreamReader(limit=1023)
        if protocol == 1:
            data = golden("operations.golden")
        else:
            bodies = [line.split(b" *")[0] for line in golden("adopt.golden").splitlines()]
            bodies[0] = bodies[0].replace(b"TMP117", model.encode())
            if edit:
                index, old, new = edit
                self.assertIn(old, bodies[index])
                bodies[index] = bodies[index].replace(old, new)
            data = b"".join(map(frame, bodies))
        reader.feed_data(data)
        reader.feed_eof()
        return FixtureSession(reader, RecordingWriter(), replace(CorrelationTests.target, protocol=protocol, model=model))

    async def test_adoption_checks_before_sending(self):
        for protocol, model, profile in (
                (1, "TMP117", self.profile), (2, "TMP116N", [*self.profile[:-1], "0"]),
                (2, "TMP117", self.profile[:-1]), (2, "TMP117", ["oneshot", *self.profile[1:]]),
                (2, "TMP117", "shutdown 8 1 0 0 alert low threshold unmanaged".split()),
                (2, "TMP119", "shutdown 1 8 1 -1 therm high ready unmanaged".split())):
            with self.subTest(protocol=protocol, model=model, profile=profile):
                session = self.adoption_exchange(protocol=protocol, model=model)
                await session.connect()
                with self.assertRaises(ValueError):
                    await session.run_adopt(*profile)
                with self.assertRaises(ValueError):
                    await session.run_job("adopt", 1000, *profile)
                self.assertEqual(session.writer.sent, [])

    async def test_adoption_retrieval_after_short_config(self):
        session = self.adoption_exchange()
        await session.connect()
        failure = await session.run_adopt(*self.profile)
        self.assertEqual(failure.terminal["status"], "I2C_SHORT_TRANSFER")
        self.assertEqual(failure.terminal["possible_loss"], "1")
        result = await session.run_job("adopt", 1000, *self.profile)
        self.assertTrue(result.ok)
        self.assertEqual(result.retrieval["live_match"], "1")
        self.assertEqual(b"".join(session.writer.sent), golden("adopt.in"))

    async def test_adoption_rejects_inconsistent_evidence(self):
        for edit in (
            (2, b"failed_ptr=1", b"failed_ptr=2"), (2, b"possible_loss=1", b"possible_loss=0"),
            (2, b"write_attempts=0", b"write_attempts=1"), (3, b"reads=3", b"reads=2"),
            (2, b"status=I2C_SHORT_TRANSFER", b"status=INVALID_CONFIG"),
            (6, b"status=OK", b"status=GARBAGE"),
            (12, b"id=279", b"id=280"),
            (13, b"callbacks=6", b"callbacks=5"), (13, b"write_possible=0", b"write_possible=1"),
            (13, b"cleared=57344", b"cleared=0"),
            (13, b"last_ptr=7", b"last_ptr=3"), (14, b"live_match=1", b"live_match=0"),
            (14, b"defaults_match=0", b"defaults_match=1"), (14, b"config_raw=256", b"config_raw=3328"),
            (14, b"high_raw=0", b"high_raw=1"), (14, b"low_at=42", b"low_at=null"),
            (14, b"offset_raw=0 offset_at=47", b"offset_raw=null offset_at=null"),
            (15, b"data_writes=0", b"data_writes=1"), (16, b"verified_at=32", b"verified_at=33"),
            (16, b"generation=1", b"generation=2"), (16, b"managed_offset=null", b"managed_offset=0"),
        ):
            with self.subTest(edit=edit):
                session = self.adoption_exchange(edit)
                await session.connect()
                with self.assertRaises(ProtocolError):
                    await session.run_adopt(*self.profile)
                    await session.run_job("adopt", 1000, *self.profile)
                with self.assertRaises(ProtocolError):
                    await session.observe("xfer")

    def cancelled_exchange(self, edits=(), drop=()):
        # Skip the golden's deliberate wrong-token take. Renumber the subsequent
        # retrieval request and both reply sequences for a single correct take.
        original = golden("operations.golden").splitlines()
        bodies = [original[i].split(b" *")[0] for i in (0, 1, 2, 3, 5, 6)]
        for i in (4, 5):
            bodies[i] = bodies[i].replace(b"req=5 ", b"req=4 ").replace(
                f"seq={i+2} ".encode(), f"seq={i+1} ".encode())
        for i, old, new in edits:
            self.assertIn(old, bodies[i])
            bodies[i] = bodies[i].replace(old, new)
        reader = asyncio.StreamReader(limit=1023)
        reader.feed_data(b"".join(frame(body) for i, body in enumerate(bodies) if i not in drop))
        reader.feed_eof()
        return FixtureSession(reader, RecordingWriter(), CorrelationTests.target)

    async def test_cancelled_operation_and_successful_take(self):
        session = self.cancelled_exchange()
        await session.connect()
        reply = await session.run_job("init", 100, cancel_after_steps=0)
        self.assertFalse(reply.ok)
        self.assertEqual(reply.operation["op_status"], "CANCELLED")
        self.assertEqual(reply.retrieval["status"], "OK")
        self.assertEqual(reply.admission["token"], reply.operation["token"])
        self.assertEqual(session.writer.sent[-1], encode_request(37, 4, "job", "result", "1"))

    async def test_incomplete_or_foreign_job_evidence(self):
        for edits, drop in [
            ([(2, b"kind=INITIALIZE", b"kind=RECOVER")], ()),
            ([(2, b"token=1", b"token=0")], ()),
            ([(3, b"token=1", b"token=7")], ()),
            ([(3, b"write_possible=0", b"write_possible=1")], ()),
            ([(4, b"token=1", b"token=7")], ()),
            ([(4, b"read_kind=null", b"read_kind=LATEST")], ()),
            ([(4, b"op_status=CANCELLED", b"op_status=OK")], ()),
            ([(4, b"callbacks=0", b"callbacks=1")], ()),
            ([(5, b"status=OK", b"status=RESULT_NOT_AVAILABLE")], ()),
            ([(5, b"seq=6", b"seq=5"), (5, b"index=1", b"index=0"), (5, b"rows=1", b"rows=0")], (4,)),
            ([], (5,)),
        ]:
            with self.subTest(edits=edits, drop=drop):
                session = self.cancelled_exchange(edits, drop)
                await session.connect()
                with self.assertRaises(ProtocolError):
                    await session.run_job("init", 100, cancel_after_steps=0)
                with self.assertRaises(ProtocolError):
                    await session.observe("xfer")

    async def test_pre_start_refusal_keeps_previous_physical_status(self):
        edits = [(3, b"status=CANCELLED", b"status=I2C_NOT_STARTED"),
                 (4, b"op_status=CANCELLED", b"op_status=I2C_NOT_STARTED"),
                 (4, b"callbacks=0 last_physical_status=null",
                  b"callbacks=6 last_physical_status=OK last_detail=0 write_refused_detail=0 target_attempts=5")]
        for late in (False, True):
            timeout = [(i, b"I2C_NOT_STARTED", b"OPERATION_TIMEOUT") for i in (3, 4)] if late else []
            session = self.cancelled_exchange(edits + timeout)
            await session.connect()
            reply = await session.run_job("init", 100)
            self.assertFalse(reply.ok)
            self.assertEqual(reply.operation["target_attempts"], "5")
        for old, new in [(b"target_attempts=5", b"target_attempts=6"),
                         (b"last_raw=null", b"last_raw=null last_at=123"),
                         (b"possible_cleared=0", b"possible_cleared=8192"),
                         (b"write_refused_detail=0 ", b""),
                         (b"write_refused_detail=0", b"write_refused_detail=-1"),
                         (b"last_physical_status=OK", b"last_physical_status=I2C_ERROR")]:
            session = self.cancelled_exchange([*edits, (4, old, new)])
            await session.connect()
            with self.assertRaises(ProtocolError):
                await session.run_job("init", 100)

    async def test_successful_read_requires_callback_and_sample_evidence(self):
        sample = (b"last_raw=65408 last_ptr=0 last_at=100 last_trust=VERIFIED last_generation=1 "
                  b"last_startup_proven=1 last_cleared=8192 valid=1 raw=65408 counts=-128 "
                  b"source=LATEST fresh=0 at=100 trust=VERIFIED generation=1 offset_state=0 offset_counts=null")
        read_kind = (b"kind=INITIALIZE read_kind=null", b"kind=READ read_kind=LATEST")
        edits = [(2, *read_kind), (4, *read_kind), (3, b"status=CANCELLED", b"status=OK"),
                 (4, b"op_status=CANCELLED", b"op_status=OK"),
                 (4, b"callbacks=0 last_physical_status=null", b"callbacks=1 last_physical_status=OK last_detail=0"),
                 (4, b" cleared=0", b" cleared=8192"),
                 (4, b"last_raw=null valid=0", sample)]
        session = self.cancelled_exchange(edits)
        await session.connect()
        self.assertTrue((await session.run_job("read", 100)).ok)
        for old, new in ((b"last_physical_status=OK", b"last_physical_status=PASS"),
                         (b" last_detail=0", b""), (b" last_raw=65408", b""),
                         (b" cleared=8192", b" cleared=1"), (b" fresh=0", b""),
                         (b" at=100", b""), (b" offset_state=0", b""),
                         (b" offset_counts=null", b""), (b"counts=-128", b"counts=128")):
            with self.subTest(old=old):
                session = self.cancelled_exchange([*edits, (4, old, new)])
                await session.connect()
                with self.assertRaises(ProtocolError):
                    await session.run_job("read", 100)

    async def test_one_shot_job_requires_the_guarded_conversion(self):
        kind = (b"kind=INITIALIZE read_kind=null", b"kind=READ read_kind=ONE_SHOT")
        original = golden("operations.golden").splitlines()[5].split(b" token=", 1)[1].split(b" *")[0]
        shot = OneShotWatchTests.shot.replace("token=8", "token=1").encode("ascii")
        edits = [(2, *kind), (3, b"status=CANCELLED", b"status=OK"),
                 (3, b" token=1 write_possible=0 reason=Operation_cancelled", b""),
                 (4, b"token=" + original, shot)]
        session = self.cancelled_exchange(edits)
        await session.connect()
        self.assertTrue((await session.run_job("oneshot", 100)).ok)
        for old, new in ((b"callbacks=7", b"callbacks=1"), (b"observed_flags=8192", b"observed_flags=0"),
                         (b"write_possible=1", b"write_possible=0")):
            with self.subTest(field=old):
                session = self.cancelled_exchange([*edits, (4, old, new)])
                await session.connect()
                with self.assertRaisesRegex(ProtocolError, "guarded conversion"):
                    await session.run_job("oneshot", 100)

    async def test_continuous_job_requires_current_or_retained_ready(self):
        kind = (b"kind=INITIALIZE read_kind=null", b"kind=READ read_kind=CONTINUOUS_FRESH")
        original = golden("operations.golden").splitlines()[5].split(b" token=", 1)[1].split(b" *")[0]
        for callbacks, flags, retained, valid in (
                (3, 8192, 0, True), (2, 0, 1, True), (1, 0, 0, False),
                (2, 0, 0, False), (2, 8192, 0, False), (3, 0, 1, False)):
            with self.subTest(callbacks=callbacks, flags=flags, retained=retained):
                op = (OneShotWatchTests.shot.replace("ONE_SHOT", "CONTINUOUS_FRESH").replace("token=8", "token=1")
                      .replace("write_possible=1", "write_possible=0").replace("callbacks=7", f"callbacks={callbacks}")
                      .replace("observed_flags=8192", f"observed_flags={flags} ready_at_admission={retained}"))
                if not flags:
                    op = op.replace("cleared=57344", "cleared=8192")
                edits = [(2, *kind), (3, b"status=CANCELLED", b"status=OK"),
                         (3, b" token=1 write_possible=0 reason=Operation_cancelled", b""),
                         (4, b"token=" + original, op.encode("ascii"))]
                session = self.cancelled_exchange(edits)
                await session.connect()
                if valid:
                    self.assertTrue((await session.run_job("tryfresh", 100)).ok)
                else:
                    with self.assertRaisesRegex(ProtocolError, "guarded readiness"):
                        await session.run_job("tryfresh", 100)


class ScriptedSoakDevice:
    """Continuous 1 s conversions on a virtual millisecond clock; selected indications never appear."""

    def __init__(self, dropped=(), period=1000, counts=2944, stall=None):
        self.expected = CorrelationTests.target
        self.clock = 0
        self.period = period
        self.dropped = set(dropped)
        self.counts = counts
        self.stall = stall
        self.flag = False
        self.reads = 0
        self.sleeps = 0
        self.observation = type("Observation", (), {"identity": {"raw": "279"}})()

    def _advance(self, ms):
        for tick in range(self.clock + 1, self.clock + ms + 1):
            if tick % self.period == 0:
                self.flag = self.flag or tick // self.period not in self.dropped
        self.clock += ms

    async def sleep(self, seconds):
        # Only the planned waits before an expected READY are longer than a poll interval.
        self.sleeps += seconds > 0.1
        extra = self.stall[1] if self.stall and seconds > 0.1 and self.sleeps == self.stall[0] else 0
        self._advance(round(seconds * 1000) + extra)

    async def _bounded(self, action, name):
        return await action(name)

    async def _request(self, name):
        self._advance(2)
        end = {"id": "279", "status": "OK", "at": str(self.clock)}
        if name == "config":
            self.reads += 1
            ready, self.flag = self.flag, False
            end.update(raw=str(0x0220 | ready << 13), ready=str(int(ready)))
        elif name == "read":
            self.reads += 1
            self.flag = False
            end.update(source="REGISTER", raw=str(self.counts), counts=str(self.counts))
        else:
            end["reads"] = str(self.reads)
        return type("Reply", (), {"terminal": end})()

    def _direct_observation_counts(self, end):
        return {"reads": int(end["reads"])}


class SoakTests(unittest.IsolatedAsyncioTestCase):
    async def soak(self, device, samples, poll_ms=None, **criteria):
        from unittest.mock import patch
        from hil_tmp11x_soak import CRITERIA, run_ready_soak
        result, rows = {}, []
        with patch("hil_tmp11x_soak.check_config", lambda word, *, protocol: None):
            await run_ready_soak(device, device.observation, samples, result, check_read=lambda word: None,
                                 sleep=device.sleep, snapshot_ms=5000, sink=rows.append,
                                 criteria={**CRITERIA, **criteria}, poll_ms=poll_ms)
        return result, rows

    async def test_poll_spacing_option(self):
        default, _ = await self.soak(ScriptedSoakDevice(), 6)
        dense, rows = await self.soak(ScriptedSoakDevice(), 6, poll_ms=0)
        self.assertTrue(dense["ok"], dense.get("failure"))
        self.assertEqual((default["poll_ms"], dense["poll_ms"]), (15.625, 0.0))
        # Back-to-back polls are spaced by the 2 ms request time of the scripted device.
        self.assertEqual(max(w["max_poll_gap_ms"] for w in dense["windows"]), 2)
        self.assertGreater(dense["polls"], default["polls"])
        with self.assertRaises(ValueError):
            await self.soak(ScriptedSoakDevice(), 6, poll_ms=-1)

    async def test_contiguous_polls_count_sensor_side_unobserved_indications(self):
        result, rows = await self.soak(ScriptedSoakDevice(dropped={4, 9, 10}), 12, max_missed_fraction=0.25)
        self.assertTrue(result["ok"], result.get("failure"))
        self.assertEqual((result["missed_sensor"], result["missed_host"]), (3, 0))
        self.assertEqual([(e["missed"], e["side"]) for e in result["missed_events"]], [(1, "sensor"), (2, "sensor")])
        # Polling resolves each READY within a few poll periods of the conversion.
        self.assertEqual([round(row["interval_ms"], -2) for row in rows if (row["interval_ms"] or 0) > 1500],
                         [2000, 3000])
        self.assertEqual(sum(w["missed_sensor"] for w in result["windows"]), 3)
        self.assertEqual(len(result["checkpoints"]), len(result["windows"]) + 1)

    async def test_unobserved_indications_are_bounded(self):
        result, _ = await self.soak(ScriptedSoakDevice(dropped={4, 5, 6}), 8)
        self.assertEqual(result["failure"], "READY not observed within 3.5 nominal cycles")
        result, _ = await self.soak(ScriptedSoakDevice(dropped={4}), 8, max_missed_fraction=0.12)
        self.assertTrue(result["ok"], result.get("failure"))
        result, _ = await self.soak(ScriptedSoakDevice(dropped={4}), 8, max_missed_fraction=0.05)
        self.assertEqual(result["failure"], "1 unobserved READY indications exceed 5%")

    async def test_late_first_ready_cannot_pass_a_one_sample_soak(self):
        device = ScriptedSoakDevice(dropped={1, 2, 3})
        result, rows = await self.soak(device, 1, poll_ms=1000)
        self.assertFalse(result["ok"])
        self.assertEqual(result["failure"], "READY not observed within 3.5 nominal cycles")
        self.assertEqual((rows, result["samples"], device.reads), ([], 0, 5))  # Initial CONFIG and four polls, no TEMP.

    async def test_soak_wait_across_ready_to_temp_tick_wrap(self):
        waits = []

        class WrappedClock(ScriptedSoakDevice):
            async def _request(self, name):
                reply = await super()._request(name)
                # READY at 1020 ms, then TEMP at 1022 ms straddle the firmware clock wrap.
                reply.terminal["at"] = str((self.clock - 1021) & U32_MAX)
                return reply

            async def sleep(self, seconds):
                if seconds > 1:
                    raise AssertionError(f"wait exceeds a conversion cycle: {seconds} s")
                if seconds != 0.125:
                    waits.append(seconds)
                await super().sleep(seconds)

        result, rows = await self.soak(WrappedClock(), 2, poll_ms=125)
        self.assertTrue(result["ok"], result.get("failure"))
        self.assertEqual((rows[0]["ready_at"], rows[0]["temp_at"]), (U32_MAX, 1))
        # One inter-sample wait. 1000 ms minus the 520 ms poll margin and 2 ms TEMP read.
        self.assertEqual(waits, [0.478])

    async def test_late_host_wait_is_not_attributed_to_the_sensor(self):
        # The wait after the second sample overruns past the next conversion: one indication unread.
        result, rows = await self.soak(ScriptedSoakDevice(stall=(2, 1100)), 6, max_missed_fraction=0.2)
        self.assertTrue(result["ok"], result.get("failure"))
        self.assertEqual((result["missed_sensor"], result["missed_host"]), (0, 1))
        self.assertEqual(result["missed_events"][0]["polls"], 1)

    async def test_intervals_off_the_cycle_grid_fail(self):
        result, _ = await self.soak(ScriptedSoakDevice(stall=(2, 500)), 6)
        self.assertIn("outside the nominal 1000 ms window", result["failure"])


if __name__ == "__main__":
    unittest.main()
