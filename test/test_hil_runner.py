"""TMP11x runner tests using literal v1 vectors and damaged wire records."""

import asyncio
import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / "tools"))
from hil_tmp11x_protocol import ProtocolError, checksum, encode_request, iter_replies
from hil_tmp11x_runner import ExpectedTarget, FixtureSession, ObservationSession


def golden(name):
    # Git may check these text vectors out with CRLF. Live R1 records use LF.
    return (HERE / "cli" / name).read_text(encoding="ascii").encode("ascii")


def frame(body):
    return body + b" *" + checksum(body) + b"\n"


class WireTests(unittest.TestCase):
    def test_request_vectors(self):
        self.assertEqual(encode_request(0, 1, "version"), b"Q1 0 1 version *2eb86a90\n")
        for name in ("observation.in", "operations.in"):
            for line in golden(name).splitlines(keepends=True):
                _, session, request, *command, _ = line.decode("ascii").split()
                self.assertEqual(encode_request(int(session), int(request), *command), line)

    def test_request_limits_and_token_injection(self):
        self.assertEqual(len(encode_request(9, 1, "a" * 239)), 257)
        encode_request(2**64 - 1, 2**32 - 1, "a", *(["x"] * 20))
        invalid = [
            (0, 1, "read"), (0, 1, "version", "extra"), (1, 0, "x"), (-1, 1, "x"),
            (2**64, 1, "x"), (1, 2**32, "x"), (True, 1, "x"), (1, 1, ""),
            (1, 1, "x", "a b"), (1, 1, "x\ny"), (1, 1, "x\t"), (1, 1, "°"),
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


class RecordingWriter:
    def __init__(self):
        self.sent = []

    def write(self, data):
        self.sent.append(data)

    async def drain(self):
        pass


class CorrelationTests(unittest.IsolatedAsyncioTestCase):
    header, version, xfer = golden("observation.golden").splitlines(keepends=True)[:3]
    target = ExpectedTarget("0.1.0", "host-fixture", "scripted", "native", "TMP117", 72)

    def stream(self, data, *, eof=True, **kwargs):
        reader = asyncio.StreamReader(limit=1023)
        reader.feed_data(data)
        if eof:
            reader.feed_eof()
        return ObservationSession(reader, RecordingWriter(), self.target, **kwargs)

    def campaign_stream(self, edits=(), *, records=5):
        boot, version, initial, read = [line.split(b" *")[0] for line in
                                        golden("observation.golden").splitlines()[:4]]
        initial = initial.replace(b"pointer_writes=0", b"pointer_writes=8").replace(b"reads=0", b"reads=8")
        final = initial.replace(b"seq=3 req=2", b"seq=5 req=4")
        final = final.replace(b"pointer_writes=8", b"pointer_writes=9").replace(b"reads=8", b"reads=9")
        bodies = [boot, version, initial, read, final]
        for index, old, new in edits:
            self.assertIn(old, bodies[index])
            bodies[index] = bodies[index].replace(old, new)
        return self.stream(b"".join(frame(body) for body in bodies[:records]))

    async def test_observation_counter_boundaries(self):
        session = self.campaign_stream()
        await session.connect()
        result = await session.run_observation_campaign()
        self.assertTrue(result.ok)
        self.assertEqual((result.initial["reads"], result.final["reads"]), ("8", "9"))
        self.assertEqual(result.temperature["cleared"], "8192")
        self.assertEqual(session.writer.sent, [encode_request(37, request, command) for request, command
                                              in enumerate(("version", "xfer", "read", "xfer"), 1)])

        for index in (2, 4):
            reads = b"8" if index == 2 else b"9"
            for old, new in (
                (b"data_writes=0", b"data_writes=1"), (b"saturated=0", b"saturated=1"),
                (b"saturated=0", b"saturated=2"), (b" reads=" + reads, b""),
                (b"reads=" + reads, b"reads=01"), (b"mux_writes=0", b"mux_writes=1"),
                (b"reads=" + reads, b"reads=4294967295"), (b"status=OK", b"status=UNSUPPORTED"),
            ):
                with self.subTest(index=index, new=new):
                    session = self.campaign_stream([(index, old, new)])
                    await session.connect()
                    result = await session.run_observation_campaign()
                    self.assertFalse(result.ok)
                    self.assertTrue(result.failure)
                    self.assertEqual(result.temperature is None, index == 2)
                    self.assertEqual(len(session.writer.sent), index)

    async def test_counter_change_must_account_for_temp(self):
        for value in (b"7", b"8", b"10"):
            session = self.campaign_stream([(4, b"pointer_writes=9", b"pointer_writes=" + value),
                                            (4, b"reads=9", b"reads=" + value)])
            await session.connect()
            result = await session.run_observation_campaign()
            self.assertFalse(result.ok)
            self.assertIn("counter", result.failure)
        for index, old, new in ((4, b"reads=9", b"reads=8"), (3, b"cleared=8192", b"cleared=0"),
                                (3, b"source=REGISTER", b"source=LATEST"),
                                (3, b"cleared=8192", b"cleared=8192 possible_cleared=57344")):
            session = self.campaign_stream([(index, old, new)])
            await session.connect()
            self.assertFalse((await session.run_observation_campaign()).ok)

    async def test_failed_temp_before_bus_dispatch_keeps_final_snapshot(self):
        body = golden("observation.golden").splitlines()[3].split(b" *")[0]
        payload = body.split(b" status=", 1)[1]
        refused = b"I2C_TIMEOUT detail=0 rows=0 raw=null at=null possible_cleared=8192 source=REGISTER fresh=null"
        session = self.campaign_stream([(3, payload, refused), (4, b"pointer_writes=9", b"pointer_writes=8"),
                                        (4, b"reads=9", b"reads=8")])
        await session.connect()
        result = await session.run_observation_campaign()
        self.assertFalse(result.ok)
        self.assertEqual(result.failure, "TEMP returned I2C_TIMEOUT")
        self.assertEqual(result.temperature["possible_cleared"], "8192")
        self.assertEqual(result.initial["reads"], result.final["reads"])

    async def test_campaign_requires_continuity_through_final_snapshot(self):
        for edits, count in (([], 4), ([(4, b"session=37", b"session=38")], 5),
                             ([(3, b"addr=72", b"addr=73")], 5), ([(4, b"id=null", b"id=279")], 5),
                             ([(1, b"build=scripted", b"build=foreign")], 5)):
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

    async def test_unexpected_row_for_scalar_observation(self):
        body = self.version.split(b" *")[0].replace(b"cmd=version type=end", b"cmd=xfer type=row")
        session = self.stream(self.header + frame(body))
        await session.connect()
        with self.assertRaises(ProtocolError):
            await session.observe("xfer")


class WatchTests(unittest.IsolatedAsyncioTestCase):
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

    async def test_successful_read_requires_callback_and_sample_evidence(self):
        sample = (b"last_raw=65408 last_ptr=0 last_at=100 last_trust=VERIFIED last_generation=1 "
                  b"last_startup_proven=1 last_cleared=8192 valid=1 raw=65408 counts=-128 "
                  b"source=LATEST fresh=0 at=100 trust=VERIFIED generation=1 offset_state=0 offset_counts=null")
        read_kind = (b"kind=INITIALIZE read_kind=null", b"kind=READ read_kind=LATEST")
        edits = [(2, *read_kind), (4, *read_kind), (3, b"status=CANCELLED", b"status=OK"),
                 (4, b"op_status=CANCELLED", b"op_status=OK"),
                 (4, b"callbacks=0 last_physical_status=null", b"callbacks=1 last_physical_status=OK last_detail=0"),
                 (4, b"last_raw=null valid=0", sample)]
        session = self.cancelled_exchange(edits)
        await session.connect()
        self.assertTrue((await session.run_job("read", 100)).ok)
        for old, new in ((b"last_physical_status=OK", b"last_physical_status=PASS"),
                         (b" last_detail=0", b""), (b" last_raw=65408", b""),
                         (b" cleared=0", b" cleared=1"), (b" fresh=0", b""),
                         (b" at=100", b""), (b" offset_state=0", b""),
                         (b" offset_counts=null", b""), (b"counts=-128", b"counts=128")):
            with self.subTest(old=old):
                session = self.cancelled_exchange([*edits, (4, old, new)])
                await session.connect()
                with self.assertRaises(ProtocolError):
                    await session.run_job("read", 100)


if __name__ == "__main__":
    unittest.main()
