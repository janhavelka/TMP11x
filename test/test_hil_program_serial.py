"""PROGRAM boot, paired reservations and manual polls on a serial double. No physical access."""

import asyncio
from copy import deepcopy
from hashlib import sha256
import io
import json
import os
from pathlib import Path
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import test_hil_owner as native
from test_hil_owner import ROOT, UNIT, budget, frame, hil
from test_hil_program import SCOPE
from test_hil_serial import grant
from test_check_firmware_image import fixture_program, PROGRAM_ROUTES
from check_fixture_flash import describe
from hil_tmp11x_power_on import WITNESS
from hil_tmp11x_program_serial import _admitted, _program, _reservation, verify_boot
from hil_tmp11x_restoration import encoded


IDENTITY = f"31 {UNIT} TMP117 75 100000"
CHALLENGE = frame("B2 " + IDENTITY)
INITIAL = ("R2 session=37 seq=4 req=3 cmd=xfer type=end index=0 model=TMP117 addr=75 id=null status=OK "
           "detail=0 rows=0 pointer_writes=0 data_writes=0 reads=0 retained_reads=0 mux_writes=0 saturated=0")


class Port:
    def __init__(self, source=CHALLENGE):
        self.input = bytearray(source)
        self.sent = bytearray()
        self.is_open = False
        self.chunk = 256
        self.after_write = self.before_read = lambda: None

    def open(self):
        self.is_open = True

    def read(self, size):
        self.before_read()
        n = min(size, self.chunk)
        data = bytes(self.input[:n])
        del self.input[:n]
        return data

    def write(self, data):
        part = data[:self.chunk]
        self.sent.extend(part)
        self.after_write()
        if self.sent.endswith(b"\n"):
            self.input.extend(self.reply)
        return len(part)

    def close(self):
        self.is_open = False


class SerialBoot(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory(dir=ROOT / "build")
        self.addCleanup(work.cleanup)
        self.root = out = Path(work.name)
        image = out / "firmware.bin"
        fixture_program(image, "Arduino")
        self.row = dict(source="a" * 40, protocol=2, backend="Arduino", profile="program",
                        bus_hz=100000, address_mask=8, route_classes=PROGRAM_ROUTES, target="esp32s3",
                        elf_sha256=hil.digest(image.with_suffix(".elf")), bin_sha256=hil.digest(image))
        self.inventory = out / "inventory.json"
        self.inventory.write_bytes(encoded([self.row]))
        (out / "image-receipt.json").write_bytes(self.inventory.read_bytes())
        self.manifest = out / "flash-set.json"
        self.manifest.write_bytes(encoded(describe(out, "Arduino", "program", self.row["source"])))
        self.scope = dict(SCOPE, physical_unit=UNIT, fixture="isolated", port="double", address=75)
        self.source = out / "scope"
        self.source.write_bytes(encoded(self.scope))
        self.path = out / "ledger"
        self.pin = out / "protected" / "unit.json"
        self.pin.parent.mkdir()
        self.args = SimpleNamespace(**self.scope, mode="program-boot", baud=115200, timeout=5,
                                    grant=self.source, grant_interpretation=None, confirm_nonvolatile=True,
                                    acknowledge_traceability_loss=True, bus_hz=100000, trial_cycle=None,
                                    poll_ready=False, ledger=self.path, checkpoint=self.pin, library="1.0.0",
                                    firmware=self.row["source"], build=self.row["elf_sha256"], target="esp32s3",
                                    image=image, flash_sha256=hil.digest(self.manifest))
        self.clean = dict(protected=True, model="TMP117", prior=dict.fromkeys(budget.LOCATIONS, 0), visits=[],
                          controller=dict(unit=UNIT, model="TMP117", generation=1, state="CLEAN", intent=None,
                                          session=12, boots=[[11, 12]], authority="b" * 64))
        self.seed(self.clean)
        self.reset_port()
        self.driver = SimpleNamespace(Serial=lambda **kw: self.open(**kw))
        for item in (patch.dict(sys.modules, serial=self.driver), patch.object(hil, "INVENTORY", self.inventory),
                     patch("secrets.randbelow", return_value=36)):
            item.start()
            self.addCleanup(item.stop)

    def seed(self, record):
        budget._publish(self.path, {UNIT: record})
        self.pin.write_bytes(self.checkpoint(record))

    def checkpoint(self, record):
        return encoded(dict(physical_unit=UNIT, sha256=sha256(encoded(record)).hexdigest()))

    def record(self):
        return budget._load(self.path)[UNIT]

    def open(self, **kw):
        self.assertEqual(kw.get("exclusive"), True if os.name == "posix" else None)
        self.assertIsNone(kw["port"])
        self.assertEqual(kw["timeout"], 0)
        self.opens += 1
        return self.port

    def reset_port(self, challenge=CHALLENGE, **changes):
        self.opens = 0
        self.port = Port(challenge)
        fields = dict(session=37, seq=1, req=0, cmd="null", type="session", index=0, model="TMP117", addr=75,
                      id="null", protocol=2, library="1.0.0", firmware=self.row["source"], build=self.row["elf_sha256"],
                      target="esp32s3", last_req=0, program_blocked=0, physical_unit=UNIT, log_generation=1, log_state="CLEAN")
        fields.update(changes)
        self.port.reply = frame("R2 " + " ".join(f"{key}={value}" for key, value in fields.items()))
        self.log = io.StringIO()

    def boot(self):
        try:
            return asyncio.run(verify_boot(self.args, self.log))
        finally:
            self.assertFalse(self.port.is_open)
            self.assertLessEqual(self.opens, 1)

    def blocked(self):
        with self.assertRaises((ValueError, OSError, asyncio.TimeoutError)):
            self.boot()

    def script(self):
        self.seed(self.clean)
        self.reset_port()
        self.args.mode = "program-reserve"
        lines = (ROOT / "test/cli/program-direct.golden").read_bytes().splitlines()
        rows = [line + b"\n" for line in lines]
        self.responses = [self.port.reply, rows[1], rows[2], frame(INITIAL), b"".join(rows[4:14]), rows[14]]

        self.port.after_write = self.respond

    def respond(self):
        if self.port.sent.endswith(b"\n"):
            self.port.reply = self.responses.pop(0)

    def reserve(self, action=None, witness=WITNESS):
        async def run():
            async with _reservation(self.args, self.log, witness=witness) as (_, owner, visit, capture, _):
                self.assertTrue(self.port.is_open)
                self.assertEqual(self.opens, 1)
                self.assertTrue(capture.ok)
                if action:
                    action(owner, visit)
                return owner
        try:
            return asyncio.run(run())
        finally:
            self.assertFalse(self.port.is_open)
            self.assertLessEqual(self.opens, 1)

    def held(self):
        record = self.record()
        self.assertEqual(self.checkpoint(record), self.pin.read_bytes())
        visit, = record["visits"]
        self.assertFalse(visit["closed"])
        self.assertEqual(visit["charged"], {"2": 2, "8": 2})
        return visit

    def job_script(self, events="RRRRRWRRWRWRWR", *, due=None, status="OK", operation=None, end=None):
        """Insert passive counters into the compiled transcript. Dots are parked polls."""
        self.script()
        self.args.mode = "program-dispatch"
        self.args.job_timeout_ms = 30000
        rows = (ROOT / "test/cli/program-direct.golden").read_text(encoding="ascii").splitlines()
        sequence = 15
        reads, writes = 9, 0

        def line(number, **changes):
            nonlocal sequence
            sequence += 1
            fields = dict(item.split("=") for item in rows[number - 1].split()[1:-1])
            fields.update(seq=sequence, req=len(self.responses), **changes)
            return frame("R2 " + " ".join(f"{k}={v}" for k, v in fields.items() if v is not None))

        def counters():
            self.responses.append(line(15, pointer_writes=reads, reads=reads, data_writes=writes))

        self.responses.append(line(16))
        counters()
        for i, event in enumerate(events, 1):
            reads += event == "R"
            writes += event == "W"
            outcome = status if i == len(events) else "IN_PROGRESS"
            self.responses.append(line(18, status=outcome, write_possible=int(bool(writes)),
                                       next_poll_at=(due or {}).get(i, "null"),
                                       reason=None if outcome in ("IN_PROGRESS", "OK") else "fault"))
            counters()
        op = dict(callbacks=reads - 9 + writes, op_status=status, write_possible=int(bool(writes)))
        op.update(operation or {})
        self.responses.append(line(44, **op) + b"".join(line(i) for i in range(45, 50)) + line(50, **(end or {})))
        counters()

    def dispatch(self):
        async def run():
            async with _program(self.args, self.log, witness=WITNESS) as (session, owner, job):
                self.assertIs(session.reader.port, self.port)
                self.assertTrue(owner.ready and self.port.is_open)
                self.assertEqual(self.opens, 1)
                return job
        try:
            return asyncio.run(run())
        finally:
            self.assertFalse(self.port.is_open)
            self.assertLessEqual(self.opens, 1)

    def test_manual_program(self):
        # Repeated CONFIG/guard reads, then repeated BUSY after unlock
        # and both locations. A wait can elapse before the first reply.
        self.job_script("RRRRRWR.RRRWRRRW.RRRWRR", due={7: 0, 8: 0, 13: 160, 16: 174, 17: 174, 22: 188},
                        operation=dict(observed_flags=8192))
        self.port.chunk = 43
        job = self.dispatch()
        self.assertFalse(self.responses)
        self.assertEqual((job["log_state"], job["log_generation"]), ("PENDING", 3))
        self.assertEqual(job["plan"]["completed"], 260)
        visit = self.held()
        self.assertEqual(visit["journal"], job["journal"])
        entry = job["journal"]["program"]
        self.assertEqual([w["pointer"] for w in entry["writes"]], [1, 4, 2, 8])
        self.assertEqual([w["observed"]["request"] for w in entry["writes"]], [18, 30, 38, 48])
        self.assertEqual(entry["writes"][2]["before"], {"15": 279, "5": 4369, "6": 8738, "8": 17476})
        self.assertIsNone(entry["writes"][3]["after"])
        self.assertEqual(entry["terminal"]["words"], {"2": 1200, "8": 42330})
        self.assertEqual(self.port.sent.splitlines(keepends=True)[6], frame(
            "Q2 37 6 job start program 30000 4 shutdown 0 1 0 1200 alert low threshold unmanaged "
            "keep keep 42330 keep confirm-nonvolatile acknowledge-traceability-loss"))
        for req in range(8, 54, 2):
            self.assertIn(frame(f"Q2 37 {req} job program-step 1 confirm-nonvolatile"), self.port.sent)
            self.assertIn(frame(f"Q2 37 {req+1} xfer"), self.port.sent)
        self.assertTrue(self.port.sent.endswith(frame("Q2 37 54 job result 1") + frame("Q2 37 55 xfer")))
        self.assertNotIn(b"fixture-", self.port.sent)
        self.assertNotIn(b"provision", self.port.sent)
        self.reset_port()
        with patch("secrets.randbelow", return_value=56), self.assertRaises(ValueError):
            self.dispatch()
        self.assertEqual(self.opens, 0)

    def test_program_skip(self):
        self.args.program_words = self.args.restore_words
        self.source.write_bytes(encoded(dict(self.scope, program_words=self.args.program_words)))
        for tick in (143, 142):
            self.job_script("RRRRR", operation=dict(cleared=0, last_raw=0, last_at=tick, last_trust="UNKNOWN"),
                            end=dict(log_state="CLEAN", skipped=260, issued=0, completed=0, awaiting_reload=0,
                                     unlock_status="null", unlock_detail="null", last_possible_write_ms="null",
                                     target_2=0, target_8=17476))
            if tick == 143:
                with self.assertRaises(ValueError):
                    self.dispatch()
            else:
                job = self.dispatch()
        self.assertEqual((job["log_state"], job["plan"]["skipped"]), ("CLEAN", 260))
        self.assertFalse(self.held()["journal"]["program"]["writes"])

    def test_program_interruption(self):
        # A failed callback, an expired wait and an expired BUSY check
        # after unlock all preserve both debits and the original outcome.
        lost = dict(last_raw="null", last_ptr=None, last_at=None, last_cleared=None,
                    last_trust=None, last_generation=None, last_startup_proven=None)
        for suffix, code, op, issued, ambiguous in (
                ("W", "I2C_NACK", dict(lost, last_physical_status="I2C_NACK"), 4, 4),
                ("W.", "OPERATION_TIMEOUT", lost, 4, 0),
                ("", "OPERATION_TIMEOUT", dict(last_raw=49152), 0, 0)):
            self.job_script("RRRRRWRRWR" + suffix, status=code, due={11: 174} if suffix == "W." else {},
                            operation=op, end=dict(completed=0, issued=issued, ambiguous=ambiguous, failed=issued,
                                                   awaiting_reload=0, power_cycle_required=1, last_possible_write_ms=166))
            self.assertEqual(self.dispatch()["log_state"], "PENDING")
            terminal = self.held()["journal"]["program"]["terminal"]
            self.assertEqual((terminal["status"], terminal["ambiguous"]), (code, ambiguous))

    def test_program_requires_separate_selection(self):
        for change in (dict(mode="program-reserve"), dict(job_timeout_ms=True), dict(job_timeout_ms=0),
                       dict(job_timeout_ms=2**31), dict(confirm_nonvolatile=False),
                       dict(acknowledge_traceability_loss=False), dict(program_words="2:1210,8:42330")):
            self.job_script()
            with self.subTest(change=change), patch.multiple(self.args, **change), self.assertRaises(ValueError):
                self.dispatch()
            self.assertEqual(self.opens, 0)
            self.assertFalse(self.record()["visits"])

    def test_program_bad_reply_stops_stream(self):
        for req, old, new in (
                (6, "token=1", "token=2"), (7, "data_writes=0", "data_writes=1"),
                (8, "log_generation=2", "log_generation=1"), (9, "reads=10", "reads=11"),
                (18, "write_possible=1", "write_possible=0"), (23, "saturated=0", "saturated=0 general_calls=1"),
                (24, "session=37", "session=38"), (25, "req=25", "req=23"),
                (28, "log_state=DISPATCH", "log_state=PENDING"), (29, "data_writes=3", "data_writes=2"),
                (36, "token=1", "token=2"), (36, "raw=4369", "raw=4368"),
                (36, "valid=0", "valid=0 simulated=1"), (36, "at=126", "at=126 token=2"),
                (36, "last_at=190", "last_at=30126"),
                (36, "target_8=42330", "target_8=0"), (36, "cleared=57344", "cleared=0"),
                (36, "log_generation=3", "log_generation=2"), (36, "log_state=PENDING", "log_state=CLEAN"),
                (36, "completed=260", "completed=4"), (36, "last_at=190", "last_at=187"),
                (37, "data_writes=4", "data_writes=5")):
            self.job_script()
            lines = [line.rsplit(b" *", 1)[0].decode("ascii") for line in self.responses[req].splitlines()]
            self.assertIn(old, " ".join(lines))
            self.responses[req] = b"".join(frame(body.replace(old, new)) for body in lines)
            with self.subTest(req=req, new=new), self.assertRaises(ValueError):
                self.dispatch()
            self.held()
            self.assertLessEqual(self.port.sent.count(b"Q2 "), req + 1)
            if req >= 36:
                self.assertEqual(self.record()["controller"]["intent"]["action"], "result")

    def test_lost_program_replies(self):
        for req in (8, 24, 28, 36, 37):
            self.job_script(due={10: 159} if req == 28 else {})
            self.args.timeout = .5
            self.responses[req] = b""
            with self.assertRaises(asyncio.TimeoutError):
                self.dispatch()
            visit = self.held()
            self.assertEqual(self.port.sent.count(b"Q2 "), req)
            head = self.record()["controller"]
            if req == 8 or req >= 36:
                self.assertEqual(head["intent"]["action"], "poll" if req == 8 else "result")
            else:
                last = visit["journal"]["program"]["writes"][-1]
                self.assertEqual(last["request"], req)
                self.assertIsNone(last["observed"])
                self.assertEqual(head["state"], "DISPATCH")
            self.reset_port()
            with patch("secrets.randbelow", return_value=56), self.assertRaises(ValueError):
                self.dispatch()
            self.assertEqual(self.opens, 0)

    def test_location_fragment_loses_authority(self):
        for path in (self.source, self.manifest, self.pin, self.path):
            self.job_script()
            self.port.chunk = 22
            respond = self.port.after_write
            saved = []

            def revoke():
                respond()
                if self.port.sent.endswith(b"Q2 37 28 job program-s"):
                    last = self.held()["journal"]["program"]["writes"][-1]
                    self.assertEqual((last["request"], last["target"], last["observed"]), (28, 1200, None))
                    saved.append(path.read_bytes())
                    path.write_bytes(saved[0] + b" ")

            self.port.after_write = revoke
            with self.assertRaises(ValueError):
                self.dispatch()
            self.assertTrue(self.port.sent.endswith(b"Q2 37 28 job program-s"))
            path.write_bytes(saved[0])
            self.held()

    def test_extra_guard_and_wait_refusals(self):
        for events, due in (("RRRRRWRW", {}), ("RRRRRWRRWW", {}), ("RRRRRWRRWRW", {10: 159}),
                            ("RRRRRWRRWRW.", {11: 174, 12: 175}), ("RRRRRWRRWRW.", {})):
            self.job_script(events + "R", due=due)
            with self.assertRaises(ValueError):
                self.dispatch()
            self.assertNotIn(b"job result", self.port.sent)
            self.assertEqual(self.record()["controller"]["state"], "DISPATCH")
            self.held()

    def test_expired_location_refusal(self):
        # The callback refused before START and the deadline won. The
        # previous physical status is still OK but the last read is gone.
        self.job_script("RRRRRWRRWR.", status="OPERATION_TIMEOUT",
                        operation=dict(callbacks=11, write_refused_detail=8, target_attempts=10, last_raw="null",
                                       last_ptr=None, last_at=None, last_cleared=None, last_trust=None,
                                       last_generation=None, last_startup_proven=None),
                        end=dict(completed=0, issued=0, failed=4, awaiting_reload=0, last_possible_write_ms=166))
        self.assertEqual(self.dispatch()["log_state"], "PENDING")
        last = self.held()["journal"]["program"]["writes"][-1]
        self.assertFalse(last["observed"]["transfer"])

    def test_inconsistent_guard_failure(self):
        for events, power, possible in (("RRRRRWRRWRR", 0, 0), ("RRRRRWRR", 0, 57344)):
            unlocked = events.count("W") == 2
            self.job_script(events, status="OPERATION_TIMEOUT",
                            operation=dict(last_physical_status="I2C_TIMEOUT", possible_cleared=possible,
                                           last_raw="null", last_ptr=None, last_at=None, last_cleared=None,
                                           last_trust=None, last_generation=None, last_startup_proven=None),
                            end=dict(completed=0, issued=0, failed=0, awaiting_reload=0, power_cycle_required=power,
                                     last_possible_write_ms=166 if unlocked else "null",
                                     unlock_status="OK" if unlocked else "null", unlock_detail=0 if unlocked else "null",
                                     log_state="PENDING" if unlocked else "CLEAN"))
            with self.subTest(events=events), self.assertRaises(ValueError):
                self.dispatch()
            self.held()

    def test_observation_request_order(self):
        self.job_script()
        self.dispatch()
        visit = self.held()
        for request in (True, 27, 32, 36):
            entry = deepcopy(visit["journal"]["program"])
            entry["writes"][2 if request != 36 else 3]["observed"]["request"] = request
            with self.subTest(request=request), self.assertRaises(ValueError):
                budget._check_writes(visit, "program", entry)

    def test_compiled_pointer_seven(self):
        # Record actual Q2/R2 bytes on private fixture pipes. Keep the
        # fixture's first-use exchange completely outside the serial double.
        async def record(model, start):
            async with native.runner.compiled_fixture(native.EXE, model, self.args.library, protocol=2,
                                                      direct_program=True, program_mask=128) as session:
                challenge = (await session.reader.readline()).decode("ascii").split(" *")[0]
                await session._send(frame("A2 " + challenge[3:] + " 37 provision 1 CLEAN"))
                await session.connect()

                async def request(cmd):
                    wire = frame(f"Q2 37 {len(self.responses)} {cmd}")
                    requests.append(wire)
                    await session._send(wire)
                    lines = []
                    while True:
                        line = await session.reader.readline()
                        row = session.decoder.decode_line(line)
                        lines.append(line)
                        if row["type"] == "end":
                            self.responses.append(b"".join(lines))
                            return row["status"]

                for cmd in ("caps", "job auto 0", "xfer", "power-on-image " + " ".join(WITNESS), "xfer",
                            start, "xfer"):
                    self.assertEqual(await request(cmd), "OK")
                while True:
                    status = await request("job program-step 1 confirm-nonvolatile")
                    self.assertEqual(await request("xfer"), "OK")
                    if status != "IN_PROGRESS":
                        self.assertEqual(status, "OK")
                        break
                self.assertEqual(await request("job result 1"), "OK")
                self.assertEqual(await request("xfer"), "OK")

        for model in sorted(budget.MODELS):
            data = model in ("TMP116", "TMP116N")
            scope = dict(self.scope, model=model, program_words="7:65535", restore_words="7:13107", cycle_budget="7:2")
            if not data:
                scope["campaigns"] = "observe,nonvolatile,power-cycle"
            self.source.write_bytes(encoded(scope))
            vars(self.args).update(scope, mode="program-dispatch", acknowledge_traceability_loss=data, job_timeout_ms=30000)
            self.seed(dict(self.clean, model=model, controller=dict(self.clean["controller"], model=model)))
            self.reset_port(frame(f"B2 31 {UNIT} {model} 75 100000"), model=model)
            self.responses = [self.port.reply]
            self.port.after_write = self.respond
            requests = []
            profile = ("0 shutdown 0 1 0 0 alert low threshold unmanaged keep keep 65535 keep "
                       "confirm-nonvolatile acknowledge-traceability-loss" if data else
                       "8 shutdown 0 1 0 0 alert low threshold -1 keep keep keep keep confirm-nonvolatile preserve")
            async def capture():
                await asyncio.wait_for(record(model, "job start program 30000 " + profile), 15)
            with self.subTest(model=model):
                asyncio.run(capture())
                job = self.dispatch()
                self.assertFalse(self.responses)
                self.assertEqual(self.port.sent.splitlines(keepends=True)[1:], requests)
                self.assertEqual(job["plan"]["completed"], 128)
                self.assertEqual(self.record()["visits"][0]["charged"], {"7": 2})
                self.assertEqual(len(job["journal"]["program"]["terminal"]["originals"]), 6 if data else 2)

    def test_one_stream_and_no_rejoin(self):
        self.script()
        self.port.chunk = 19
        owner = self.reserve()
        visit = self.held()
        self.assertEqual(visit["session"], "37")
        self.assertEqual(visit["flash_sha256"], self.args.flash_sha256)
        self.assertEqual(visit["before"], dict(zip("12345678", (58368, 0, 0, 0, 4369, 8738, 13107, 17476)),
                                               **{"15": 279}))
        requests = ["caps", "job auto 0", "xfer", "power-on-image " + " ".join(WITNESS), "xfer"]
        self.assertEqual(self.port.sent, frame(f"A2 {IDENTITY} 37 open 1 CLEAN") +
                         b"".join(frame(f"Q2 37 {i} {cmd}") for i, cmd in enumerate(requests, 1)))
        with self.assertRaises(ValueError):
            owner.check_live()
        self.reset_port()
        self.args.mode = "program-boot"
        with patch("secrets.randbelow", return_value=56):
            self.blocked()
        self.assertEqual(self.opens, 0)

    def test_no_capture_without_fresh_witness(self):
        self.script()
        with self.assertRaises(ValueError):
            self.reserve(witness=WITNESS[:-1])
        self.assertEqual(self.opens, 0)
        for bad in (INITIAL.replace("reads=0", "reads=1", 1).replace("pointer_writes=0", "pointer_writes=1"),
                    INITIAL.replace("retained_reads=0", "retained_reads=1"),
                    INITIAL.replace("session=37", "session=38"), INITIAL.replace("id=null", "id=279")):
            self.script()
            self.responses[3] = frame(bad)
            with self.assertRaises(ValueError):
                self.reserve()
            self.assertNotIn(b"power-on-image", self.port.sent)
            self.assertFalse(self.record()["visits"])

    def test_capture_loss_or_suffix(self):
        for index, suffix in ((4, b""), (5, b""), (5, CHALLENGE)):
            self.script()
            self.args.timeout = .5
            self.responses[index] = self.responses[index] + suffix if suffix else b""
            with self.assertRaises((ValueError, asyncio.TimeoutError)):
                self.reserve()
            self.assertEqual(len(self.responses), 5 - index)
            self.assertFalse(self.record()["visits"])

    def test_strict_program_snapshots(self):
        for index, old, new in ((3, "saturated=0", "saturated=0 general_calls=1"),
                                (5, "saturated=0", "saturated=0 alert_responses=1"),
                                (4, "startup_proven=0", "startup_proven=1")):
            self.script()
            self.responses[index] = b"".join(frame(line.decode().split(" *")[0].replace(old, new))
                                            for line in self.responses[index].splitlines())
            with self.subTest(index=index), self.assertRaises(ValueError):
                self.reserve()
            if index == 3:
                self.assertNotIn(b"power-on-image", self.port.sent)

    def test_prose_binds_witness(self):
        self.source.write_bytes(b"Test-only isolated port and selected programming scope.")
        review = dict(scope=self.scope, note="one isolated test unit", grant_sha256=hil.digest(self.source),
                      physical_unit=UNIT, bus_hz=100000, trial_cycle=None, poll_ready=False,
                      **{k: self.scope[k] for k in budget.PROGRAM_FIELDS})
        self.args.grant_interpretation = self.root / "review"
        for selection in ({}, dict(power_on_image=list(WITNESS[:-1]))):
            self.script()
            self.args.grant_interpretation.write_bytes(encoded({**review, **selection}))
            with self.assertRaises(ValueError):
                self.reserve()
            self.assertEqual(self.opens, 0)
        self.script()
        self.args.grant_interpretation.write_bytes(encoded(dict(review, power_on_image=list(WITNESS))))
        self.reserve()
        self.held()

    def test_partial_q2_loses_authority(self):
        for path in (self.source, self.manifest, self.pin):
            self.script()
            self.port.chunk = 15
            respond = self.port.after_write
            saved = path.read_bytes()

            def revoke():
                respond()
                if b"Q2 37 4" in self.port.sent:
                    path.write_bytes(saved + b" ")

            self.port.after_write = revoke
            with self.assertRaises(ValueError):
                self.reserve()
            self.assertTrue(self.port.sent.endswith(b"Q2 37 4 power-o"))
            self.assertFalse(self.record()["visits"])
            path.write_bytes(saved)

    def test_reservation_split(self):
        self.script()
        publish = budget._publish_file

        def fail(path, data):
            if path == self.pin and self.record()["visits"]:
                raise OSError("checkpoint unavailable during reservation")
            publish(path, data)

        with patch.object(budget, "_publish_file", fail), self.assertRaises(OSError):
            self.reserve()
        self.assertEqual(self.record()["visits"][0]["charged"], {"2": 2, "8": 2})
        self.assertNotEqual(self.checkpoint(self.record()), self.pin.read_bytes())
        self.reset_port()
        with self.assertRaises(ValueError):
            self.reserve()
        self.assertEqual(self.opens, 0)

    def test_protected_updates_and_interrupted_dispatch(self):
        def run(owner, visit):
            grant = owner.grant
            before = self.held()["before"]
            original = self.record()
            entry = dict(session="37", token=1, admission_request=6, timeout_ms=1000, writes=[], terminal=None)
            journal = dict(program=entry)

            def update(**kw):
                budget.check_reservation(self.path, grant, visit, before, journal={}, **kw)

            with self.assertRaises(ValueError):
                native.Owner(self.path, grant)
            with self.assertRaises(ValueError):
                update(controller=owner.snapshot, update=journal)
            for path in (self.pin, self.path):
                with budget._locked(path), self.assertRaises(FileExistsError):
                    update(owner=owner, update=journal)
            for change in (dict(session="12"), dict(token=True), dict(writes=[{}]), dict(terminal={})):
                with self.assertRaises(ValueError):
                    update(owner=owner, update=dict(program=dict(entry, **change)))
            update(owner=owner, update=journal)
            current = self.record()
            self.assertEqual(self.held()["journal"], journal)
            # Even a matching older pair is stale to the live issuer.
            self.seed(original)
            with self.assertRaises(ValueError):
                owner.check_live()
            self.seed(current)
            owner.prepare(visit, "program", journal, "poll", 7)
            owner.check_live()
            self.assertEqual(self.record()["controller"]["intent"]["request"], 7)
            if lose_ack:
                # The command may have arrived. No retry or second ACK.
                with self.assertRaises(ValueError):
                    owner.acknowledge(dict(cmd="job", token="2"), journal)
                self.assertFalse(owner.ready)

        for lose_ack in (False, True):
            self.script()
            self.reserve(run)
            self.held()
            self.reset_port()
            with self.assertRaises(ValueError):
                self.reserve()
            self.assertEqual(self.opens, 0)

    def test_recheck_before_update(self):
        def change(owner, visit):
            path.write_bytes(saved + b" ")
            entry = dict(session="37", token=1, admission_request=6, writes=[], terminal=None)
            budget.check_reservation(self.path, owner.grant, visit, self.held()["before"], owner=owner,
                                     journal={}, update=dict(program=entry))

        for path in (self.manifest, self.source):
            self.script()
            saved = path.read_bytes()
            with self.assertRaises(ValueError):
                self.reserve(change)
            self.assertEqual(self.held()["journal"], {})
            path.write_bytes(saved)

    def test_loss_at_location_intent(self):
        fixture = native.DirectOwner()
        self.addCleanup(fixture.doCleanups)
        fixture.setUp()
        job = fixture.execute()
        template = fixture.record()["visits"][0]["journal"]["program"]

        def replay(owner, visit):
            before = self.held()["before"]
            journal = {}
            writes = []

            def save(rows):
                update = dict(program=dict(template, terminal=None, writes=rows))
                budget.check_reservation(self.path, owner.grant, visit, before, journal=journal,
                                         update=update, owner=owner)
                journal.update(update)

            save([])
            first = job["steps"][0]["reply"]
            owner.prepare(visit, "program", journal, "poll", int(first["req"]))
            owner.acknowledge(first, journal)
            for write in template["writes"]:
                intent = dict(write, observed=None)
                if write["kind"] == "location":
                    for change in (dict(pointer=7), dict(target=999), dict(after={}), dict(before={})):
                        with self.assertRaises(ValueError):
                            save([*writes, dict(intent, **change)])
                    with self.assertRaises(ValueError):
                        save([*writes, write])
                save([*writes, intent])
                if write["kind"] == "location":
                    return
                writes.append(write)
                save(writes.copy())

        self.script()
        self.reserve(replay)
        last = self.held()["journal"]["program"]["writes"][-1]
        self.assertEqual(last["kind"], "location")
        self.assertIsNone(last["observed"])
        self.reset_port()
        with self.assertRaises(ValueError):
            self.reserve()
        self.assertEqual(self.opens, 0)

    def test_skips_held_until_paired_commit(self):
        # Replay checked results from two all-skipped native jobs into the
        # accounting layer. No dispatch or restart on the serial double.
        fixture = native.DirectOwner()
        self.addCleanup(fixture.doCleanups)
        fixture.setUp()
        self.args.program_words = self.args.restore_words
        self.source.write_bytes(encoded(dict(self.scope, program_words=self.args.program_words)))
        fixture.prepare(program_words=self.args.program_words)
        fixture.args.restore_after_reload = fixture.args.restart_before_reload = True
        jobs = asyncio.run(native.program.run_fixture(fixture.args, fixture.grant))
        self.assertTrue(jobs["closed"])
        template, = fixture.record()["visits"]
        publish = budget._publish_file

        def replay(owner, visit):
            args = self.path, owner.grant, visit
            before = self.held()["before"]
            self.assertEqual(before, template["before"])
            journal = {}
            program = fresh = None

            def save(entry):
                update = {**journal, phase: entry}
                budget.check_reservation(*args, before, owner=owner, journal=journal, update=update,
                                         program=program, before_restore=fresh)
                journal.update(update)

            def write(path, data):
                self.assertTrue(self.pin.with_name(self.pin.name + ".lock").exists())
                self.assertTrue(self.path.with_name(self.path.name + ".lock").exists())
                if path == failure:
                    raise OSError("interrupted closure")
                publish(path, data)

            for phase, job in (("program", jobs), ("restore", jobs["restoration"])):
                entry = template["journal"][phase]
                save(dict(entry, terminal=None))
                for action, reply in (("poll", job["steps"][0]["reply"]), ("result", job["result"]["terminal"])):
                    owner.prepare(visit, phase, journal, action, int(reply["req"]))
                    if action == "result":
                        save(entry)
                    owner.acknowledge(reply, journal)
                    self.held()
                proof = {key: template[phase][key] for key in ("issued", "skipped", "failed", "ambiguous", "after")}
                if phase == "program":
                    with self.assertRaises(ValueError):
                        save(dict(entry, writes=[dict(kind="location", pointer=2)]))
                    program = budget.reconcile(*args, phase, owner=owner, journal=journal, **proof)
                    fresh = template["before_restore"]
                    self.held()
                    with self.assertRaises(ValueError):
                        budget.begin_restore(*args, dict(fresh, **{"8": 1}), owner=owner, journal=journal)
                    budget.begin_restore(*args, fresh, owner=owner, journal=journal)
                else:
                    with patch.object(budget, "_publish_file", write):
                        budget.reconcile(*args, phase, owner=owner, journal=journal, **proof)

        for failure in (self.pin, self.path, None):
            self.script()
            if failure:
                with self.assertRaises(OSError):
                    self.reserve(replay)
            else:
                self.reserve(replay)
            record = self.record()
            visit, = record["visits"]
            self.assertEqual(visit["closed"], failure is None)
            self.assertEqual(visit["charged"], {"2": 2, "8": 2} if failure else {"2": 0, "8": 0})
            self.assertEqual(self.pin.read_bytes() == self.checkpoint(record), failure != self.path)

    def test_fragmented_exclusive_exchange(self):
        def claim():
            record = self.record()
            self.assertEqual(record["controller"]["intent"], dict(action="open", generation=1))
            self.assertEqual(self.checkpoint(record), self.pin.read_bytes())

        self.port.after_write = claim
        self.port.chunk = 7
        result = self.boot()
        self.assertEqual((self.opens, self.port.port, self.port.dtr, self.port.rts), (1, "double", False, False))
        self.assertEqual(result["boot"]["session"], "37")
        self.assertEqual(result["image"]["flash_sha256"], self.args.flash_sha256)
        self.assertEqual(self.port.sent, frame(f"A2 {IDENTITY} 37 open 1 CLEAN"))
        raw = [json.loads(line) for line in self.log.getvalue().splitlines()]
        for direction, data in (("rx", CHALLENGE + self.port.reply), ("tx", self.port.sent)):
            self.assertEqual(b"".join(bytes.fromhex(r["hex"]) for r in raw if r["dir"] == direction), data)
        record = self.record()
        self.assertEqual(self.checkpoint(record), self.pin.read_bytes())
        self.assertIsNone(record["controller"]["intent"])
        self.assertEqual(record["controller"]["boots"], [[11, 12], [31, 37]])
        self.reset_port()
        self.blocked()  # Repeated session.
        self.assertEqual(self.opens, 0)
        with patch("secrets.randbelow", return_value=50):
            self.blocked()  # Repeated challenge.
        self.assertFalse(self.port.sent)

    def test_wrong_selection_or_archive_before_open(self):
        for change in (dict(ledger=self.root / "missing"), dict(checkpoint=None), dict(mode="serial"),
                       dict(confirm_nonvolatile=False), dict(acknowledge_traceability_loss=False),
                       dict(provision_log=True), dict(physical_unit="another"), dict(model="TMP117N"),
                       dict(address=72), dict(bus_hz=400000), dict(peers="73"), dict(route="mux"),
                       dict(firmware="f" * 40), dict(build="b" * 64), dict(flash_sha256="a" * 64)):
            with self.subTest(change=change), patch.multiple(self.args, create=True, **change):
                self.blocked()
        for path in (self.inventory, self.manifest, self.pin, self.source, self.args.image,
                     self.root / "firmware.map", self.root / "firmware.elf", self.root / "partitions.bin",
                     self.root / "firmware.factory.bin", self.root / "image-receipt.json"):
            saved = path.read_bytes()
            path.write_bytes(saved + b"x")
            with self.subTest(path=path.name):
                self.blocked()
            path.write_bytes(saved)
        self.assertEqual(self.opens, 0)
        self.assertEqual(self.record(), self.clean)

    def test_untrusted_or_interrupted_history(self):
        for change in (dict(intent={"action": "open"}), dict(state="DISPATCH"), dict(generation=2),
                       dict(unit="changed"), dict(model="TMP117N"), dict(boots=[])):
            record = deepcopy(self.clean)
            record["controller"].update(change)
            self.seed(record)
            self.blocked()
        self.seed(dict(self.clean, prior=dict(self.clean["prior"], **{"8": 1})))
        self.blocked()
        self.assertEqual(self.opens, 0)

    def test_no_repair_or_join(self):
        for line in (b"noise\n", CHALLENGE + b"x", CHALLENGE + CHALLENGE, b"x" * 128,
                     frame("Q2 0 1 version"), frame("B2 " + IDENTITY.replace("TMP117", "TMP117N")),
                     frame("B2 " + IDENTITY.replace(UNIT, "other")), CHALLENGE[:-3] + b"xx\n"):
            self.reset_port(line)
            self.blocked()
            self.assertFalse(self.port.sent)
            self.assertEqual(self.record(), self.clean)

    def test_invalid_or_mixed_ack_keeps_claim(self):
        for change in (dict(session=38), dict(log_generation=2), dict(log_state="PENDING"), dict(physical_unit="other"),
                       dict(seq=2), dict(id=279), dict(last_req=1), dict(addr=72), dict(model="TMP117M"),
                       dict(target="esp32s2"), dict(build="b" * 64), dict(firmware="f" * 40), dict(protocol=1),
                       dict(library="stale"), dict(program_blocked=1), dict(restart_req=22), {}):
            self.seed(self.clean)
            self.reset_port(**change)
            if not change:
                self.port.reply += CHALLENGE
            with self.subTest(change=change):
                self.blocked()
                self.assertEqual(self.record()["controller"]["intent"]["action"], "open")
                self.assertEqual(self.port.sent, frame(f"A2 {IDENTITY} 37 open 1 CLEAN"))

    def test_recheck_on_short_write_and_before_ack(self):
        for path in (self.source, self.inventory, self.manifest, self.pin, self.path):
            for size in (7, 256):
                self.seed(self.clean)
                self.reset_port()
                self.port.chunk = size
                saved = path.read_bytes()
                self.port.after_write = lambda: path.write_bytes(saved + b" ")
                with self.subTest(path=path, size=size):
                    self.blocked()
                    self.assertEqual(self.port.sent, frame(f"A2 {IDENTITY} 37 open 1 CLEAN")[:size])
                path.write_bytes(saved)

    def test_disconnect_on_final_read_keeps_claim(self):
        def drop():
            if self.port.sent and not self.port.input:
                self.port.close()
        self.port.before_read = drop
        self.blocked()
        self.assertEqual(self.record()["controller"]["intent"]["action"], "open")

    def test_lost_ack_and_ledger_rollback(self):
        self.port.reply = b""
        self.args.timeout = .5
        self.blocked()
        self.assertTrue(self.port.sent)
        self.assertEqual(self.record()["controller"]["intent"]["action"], "open")
        self.reset_port()
        self.blocked()
        budget._publish(self.path, {UNIT: self.clean})
        self.blocked()
        self.assertEqual(self.opens, 0)

    def test_failed_checkpoint_write_never_sends(self):
        publish = budget._publish_file

        def fail(path, data):
            if path == self.pin:
                raise OSError("checkpoint unavailable")
            publish(path, data)

        with patch.object(budget, "_publish_file", fail):
            self.blocked()
        self.assertFalse(self.port.sent)
        self.reset_port()
        self.blocked()
        self.assertEqual(self.opens, 0)

    def test_reviewed_prose_and_key_value(self):
        self.source.write_bytes(grant(self.scope))
        self.boot()
        self.seed(self.clean)
        self.reset_port()
        self.source.write_bytes(b"Test-only isolated port and selected programming scope.")
        review = dict(scope=self.scope, note="one isolated test unit", grant_sha256=hil.digest(self.source),
                      physical_unit=UNIT, bus_hz=100000, trial_cycle=None, poll_ready=False,
                      **{k: self.scope[k] for k in budget.PROGRAM_FIELDS})
        self.args.grant_interpretation = self.root / "review"
        self.args.grant_interpretation.write_bytes(encoded(review))
        self.port.after_write = lambda: self.args.grant_interpretation.write_bytes(encoded(dict(review, note="changed")))
        self.blocked()
        self.assertTrue(self.port.sent)
        self.assertEqual(self.record()["controller"]["intent"]["action"], "open")

    def test_pending_boot_uses_original_correlations(self):
        # Produce a genuine simulated retrieval, then assign its test record
        # to this double's grant. No fixture controls exist on the new port.
        fixture = native.DirectOwner()
        self.addCleanup(fixture.doCleanups)
        fixture.setUp()
        with patch("secrets.randbelow", return_value=18):
            fixture.execute()
        record = fixture.record()
        record["protected"] = True
        visit, = record["visits"]
        visit.update(session="19", flash_sha256=self.args.flash_sha256)
        visit["grant"] = hil.check_grant(self.source.read_bytes(), self.args)
        first, result = visit["log"]["program"]
        for case in ("mask", "target", "missing", "trace", "archive"):
            corrupt = deepcopy(record)
            saved, = corrupt["visits"]
            entry = saved["journal"]["program"]
            terminal = entry["terminal"]
            if case == "mask":
                terminal["issued"] |= 1 << 7
            elif case == "target":
                terminal["words"]["8"] += 1
            elif case == "missing":
                entry["writes"].pop()
            elif case == "trace":
                entry["writes"][-1]["before"]["8"] += 1
            else:
                saved["flash_sha256"] = "b" * 64
            saved["log"]["program"][1]["terminal_sha256"] = sha256(encoded(terminal)).hexdigest()
            self.seed(corrupt)
            self.reset_port()
            with self.subTest(case=case):
                self.blocked()
                self.assertEqual(self.opens, 0)
        for key, value in (("token", "4\nEXTRA"), ("token", True), ("token", 2**32),
                           ("session", "019"), ("session", "20"), ("request", 2**32)):
            corrupt = deepcopy(record)
            saved, = corrupt["visits"]
            steps = saved["log"]["program"]
            if key == "request":
                terminal = saved["journal"]["program"]["terminal"]
                terminal["result_request"] = steps[1]["request"] = value
                steps[1]["terminal_sha256"] = sha256(encoded(terminal)).hexdigest()
            else:
                saved["journal"]["program"][key] = steps[0][key] = steps[1][key] = value
            self.seed(corrupt)
            self.reset_port()
            with self.subTest(key=key, value=value):
                self.blocked()
                self.assertEqual(self.opens, 0)
        for req in (1, result["request"]):
            self.seed(record)
            self.reset_port(log_state="PENDING", log_generation=3, restore_status="OK", result_req=req, eeprom_unsafe=1)
            if req == 1:
                self.blocked()
            else:
                self.assertEqual(self.boot()["boot"]["log_state"], "PENDING")
            self.assertEqual(self.port.sent, frame(f"A2 {IDENTITY} 37 open 3 PENDING {first['session']} "
                                                   f"{first['token']} {first['request']} {result['request']}"))
            self.assertEqual(self.record()["visits"], [visit])

    def test_finish_only_after_restart(self):
        fixture = native.DirectOwner()
        self.addCleanup(fixture.doCleanups)
        fixture.setUp()
        fixture.args.restart_before_reload = fixture.args.restore_after_reload = True
        with patch("secrets.randbelow", side_effect=[18, 36]):
            evidence = asyncio.run(native.program.run_fixture(fixture.args, fixture.grant))
        record = fixture.record()
        template, = record["visits"]
        entry = template["journal"]["program"]
        result = entry["terminal"]["result_request"]
        fixture.prepare()
        with patch("secrets.randbelow", return_value=18):
            fixture.execute()
        pending = fixture.record()
        visit, = pending["visits"]
        visit.update(session="19", flash_sha256=self.args.flash_sha256,
                     grant=hil.check_grant(self.source.read_bytes(), self.args))
        self.seed(dict(pending, protected=True))
        self.reset_port(log_state="PENDING", log_generation=3, restore_status="OK", result_req=result, eeprom_unsafe=1)

        async def finish():
            async with _admitted(self.args, self.log) as (_, owner, _):
                args = self.path, owner.grant, visit["id"]
                journal = visit["journal"]
                idle = evidence["program_finish"]["idle"]
                with self.assertRaises(ValueError):
                    owner.prepare(visit["id"], "program", journal, "poll", 9)
                owner.prepare(visit["id"], "program", journal, "release", entry["release"]["request"],
                              idle=idle, witnessed=True)
                owner.acknowledge(entry["reload"], journal)
                filled = dict(program=dict(journal["program"], writes=entry["writes"]))
                budget.check_reservation(*args, visit["before"], journal=journal, update=filled, owner=owner)
                proof = {k: template["program"][k] for k in ("issued", "skipped", "failed", "ambiguous", "after")}
                budget.reconcile(*args, "program", journal=filled, owner=owner, **proof)
                with self.assertRaises(ValueError):
                    budget.begin_restore(*args, template["before_restore"], journal=filled, owner=owner)
        asyncio.run(finish())
        self.assertTrue(self.held()["program"]["verified"])


if __name__ == "__main__":
    native.EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
