"""PROGRAM boot, reservations, manual polls and witnessed reload on a serial double."""

import asyncio
from copy import deepcopy
from hashlib import sha256
import io
import json
import os
from pathlib import Path
import re
import sys
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import patch

import test_hil_owner as native
from test_hil_owner import ROOT, UNIT, budget, frame, hil
from test_hil_program import LIBRARY, SCOPE
from test_hil_serial import grant
from test_check_firmware_image import fixture_program, PROGRAM_ROUTES
from check_fixture_flash import describe
from hil_tmp11x_power_on import WITNESS
from hil_tmp11x_program_serial import (
    _admitted, _finish, _program, _reservation, finish_pending, program_and_restore, verify_boot,
)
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
        self.expire_read = False
        self.clock_patch = None
        self.after_write = self.before_read = lambda: None

    def open(self):
        self.is_open = True

    def read(self, size):
        self.before_read()
        if self.expire_read and self.clock_patch is None:
            # Move the loop clock past wait_for's deadline only on the
            # missing reply. Boot and durable writes keep their full budget.
            loop = asyncio.get_running_loop()
            clock = loop.time
            self.clock_patch = patch.object(loop, "time", lambda: clock() + 6)
            self.clock_patch.start()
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
            self.expire_read = self.reply == b""
        return len(part)

    def close(self):
        if self.clock_patch is not None:
            self.clock_patch.stop()
            self.clock_patch = None
        self.is_open = False


class SerialFixture(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory(dir=ROOT / "build")
        self.addCleanup(work.cleanup)
        self.root = out = Path(work.name)
        image = self.archive("program", PROGRAM_ROUTES)
        self.scope = dict(SCOPE, physical_unit=UNIT, fixture="isolated", port="double", address=75)
        self.source = out / "scope"
        self.source.write_bytes(encoded(self.scope))
        self.path = out / "ledger"
        self.pin = out / "protected" / "unit.json"
        self.pin.parent.mkdir()
        self.args = SimpleNamespace(**self.scope, mode="program-boot", baud=115200, timeout=5,
                                    grant=self.source, grant_interpretation=None, confirm_nonvolatile=True,
                                    acknowledge_traceability_loss=True, bus_hz=100000, trial_cycle=None,
                                    poll_ready=False, ledger=self.path, checkpoint=self.pin, library=LIBRARY,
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

    def archive(self, profile, routes):
        out = self.root
        image = out / "firmware.bin"
        fixture_program(image, "Arduino", classes=routes, profile=profile)
        self.row = dict(source="a" * 40, protocol=2, backend="Arduino", profile=profile,
                        bus_hz=100000, address_mask=8, route_classes=routes, target="esp32s3",
                        elf_sha256=hil.digest(image.with_suffix(".elf")), bin_sha256=hil.digest(image))
        self.inventory = out / "inventory.json"
        self.inventory.write_bytes(encoded([self.row]))
        (out / "image-receipt.json").write_bytes(self.inventory.read_bytes())
        self.manifest = out / "flash-set.json"
        self.manifest.write_bytes(encoded(describe(out, "Arduino", profile, self.row["source"])))
        return image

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
                      id="null", protocol=2, library=LIBRARY, firmware=self.row["source"], build=self.row["elf_sha256"],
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
        # The S3 invalidates live state at bind, as does the second native boot.
        self.alter(4, "alert_loss=0", "alert_loss=1")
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

    async def cycle(self, request):
        self.assertTrue(self.port.is_open)
        self.assertTrue(self.pin.with_name(self.pin.name + ".lock").exists())
        self.assertTrue(self.path.with_name(self.path.name + ".lock").exists())
        return dict(request, witnessed_power_cycle=True, same_target=True, stable_power=True,
                    exclusive=True, no_writes=True)

    def dispatch(self, *, finish=False, cycle=None):
        async def run():
            async with _program(self.args, self.log, witness=WITNESS) as (session, owner, job):
                self.assertIs(session.reader.port, self.port)
                self.assertTrue(owner.ready and self.port.is_open)
                self.assertEqual(self.opens, 1)
                if finish:
                    job["finish"] = await _finish(session, owner, power_cycle=cycle)
                    job.update(log_generation=owner.generation, log_state=owner.state)
                return job
        try:
            return asyncio.run(run())
        finally:
            self.assertFalse(self.port.is_open)
            self.assertLessEqual(self.opens, 1)

    def finish_script(self, *, extra=0, skip=False, restart=False, lost_ack=False):
        """Continue the scripted retrieval using the direct golden's row formats."""
        rows = (ROOT / "test/cli/program-direct.golden").read_text(encoding="ascii").splitlines()
        if restart:
            self.args.mode = "program-finish"
            self.reset_port(frame(f"B2 51 {UNIT} TMP117 75 100000"), session=57, log_state="PENDING",
                            log_generation=3, restore_status="OK", result_req=36, eeprom_unsafe=1)
            self.port.after_write = self.respond
            self.responses = [self.port.reply]
        elif skip:
            self.args.program_words = self.args.restore_words
            self.source.write_bytes(encoded(dict(self.scope, program_words=self.args.program_words)))
            self.job_script("RRRRR", operation=dict(cleared=0, last_raw=0, last_at=142, last_trust="UNKNOWN"),
                            end=dict(log_state="CLEAN", skipped=260, issued=0, completed=0, awaiting_reload=0,
                                     unlock_status="null", unlock_detail="null", last_possible_write_ms="null",
                                     target_2=0, target_8=17476))
        elif lost_ack:
            self.job_script("RRRRRWRRWRWRW", status="I2C_NACK",
                            operation=dict(last_physical_status="I2C_NACK", last_raw="null", last_ptr=None,
                                           last_at=None, last_cleared=None, last_trust=None,
                                           last_generation=None, last_startup_proven=None),
                            end=dict(completed=4, failed=256, ambiguous=256, awaiting_reload=0, power_cycle_required=1))
        else:
            self.job_script()
        seq = sum(reply.count(b"\n") for reply in self.responses)
        token = 36 if restart else 1
        reads, writes = (0, 0) if restart else (14, 0) if skip else (19 - lost_ack, 4)

        def line(number, **changes):
            nonlocal seq
            seq += 1
            fields = dict(item.split("=") for item in rows[number - 1].split()[1:-1])
            fields.update(session=57 if restart else 37, seq=seq, req=len(self.responses), **changes)
            return frame("R2 " + " ".join(f"{k}={v}" for k, v in fields.items() if v is not None))

        def counters(target=279):
            self.responses.append(line(15, id=target, pointer_writes=reads, reads=reads, data_writes=writes))

        if not skip:
            cached = "null" if restart else 279
            if restart:
                counters(cached)
            idle = len(self.responses)
            self.responses.append(line(51, id=cached, token=token))
            reads += 1
            counters(cached)
            counters(cached)
            alerts = dict(last_config_at="null", last_config_source="null", pending_high=0, pending_low=0,
                          mixed=0, first_source="null", first_mode="null", first_generation="null",
                          first_at="null") if restart else {}
            failure = dict(completed=4, failed=256, ambiguous=256, power_cycle_required=1) if lost_ack else {}
            self.responses.append(line(53, **failure) + line(54, **alerts) + line(
                55, status="OK", reason=None, token=token, idle_req=idle, guard_raw=0, guard_at=16 if restart else 209,
                failed_ptr="null", checked=260, readback_2=1200, readback_8=42330, reloaded_locked=1,
                eeprom_unsafe=0, log_generation=4, log_state="CLEAN"))
            reads += 4 + extra
            counters()
        capture = []
        for i in range(5, 14):
            change = {} if skip else {8: dict(raw=1200, counts=1200), 13: dict(raw=42330)}.get(i, {})
            capture.append(line(i, at=220 + i, startup_proven=1, **change))
        self.responses.append(b"".join(capture) + line(14, last_config_at=227, alert_loss=1,
                                                       first_at=227 if restart else 110))
        reads += 9
        counters()

    def alter(self, req, old, new):
        lines = [line.rsplit(b" *", 1)[0].decode("ascii") for line in self.responses[req].splitlines()]
        self.assertIn(old, " ".join(lines))
        self.responses[req] = b"".join(frame(body.replace(old, new)) for body in lines)

    def wrap_clock(self, origin):
        ticks = re.compile(r"\b(at|last_at|first_at|last_config_at|guard_at|last_possible_write_ms|next_poll_at)=(\d+)")

        def shift(match):
            return f"{match[1]}={(int(match[2]) - origin) % 2**32}"

        for i, reply in enumerate(self.responses):
            self.responses[i] = b"".join(frame(ticks.sub(shift, line.decode().split(" *")[0]))
                                         for line in reply.splitlines())

    def paired_frames(self, mask, profiles, *, skip=False, reset=False):
        # Record actual Q2/R2 bytes on private fixture pipes. Keep the
        # fixture's first-use exchange completely outside the serial double.
        self.responses = [self.port.reply]
        self.port.after_write = self.respond
        requests = []

        async def record():
            async with native.runner.compiled_fixture(native.EXE, self.args.model, self.args.library, protocol=2,
                                                      direct_program=True, program_mask=mask, program_pair=True,
                                                      reset_pair=reset) as session:
                challenge = (await session.reader.readline()).decode("ascii").split(" *")[0]
                if reset:
                    await session._send(frame("A2 " + challenge[3:] + " 37 provision 1 CLEAN"))
                else:
                    await session._send(frame("A2 " + challenge[3:] + " 12 provision 1 CLEAN"))
                    await session.connect()
                    # The bench accepts a power event only on its second boot.
                    session = await native.program._bench_restart(session)
                    challenge = (await session.reader.readline()).decode("ascii").split(" *")[0]
                    await session._send(frame("A2 " + challenge[3:] + " 37 open 1 CLEAN"))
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

                for cmd in ("caps", "job auto 0", "xfer"):
                    self.assertEqual(await request(cmd), "OK")
                image = "power-on-image " + " ".join(WITNESS)
                for token, settings in enumerate(profiles, 1):
                    for cmd in (image, "xfer", "job start program 30000 " + settings, "xfer"):
                        self.assertEqual(await request(cmd), "OK")
                    while True:
                        status = await request(f"job program-step {token} confirm-nonvolatile")
                        self.assertEqual(await request("xfer"), "OK")
                        if status != "IN_PROGRESS":
                            self.assertEqual(status, "OK")
                            break
                    self.assertEqual(await request(f"job result {token}"), "OK")
                    self.assertEqual(await request("xfer"), "OK")
                    if skip:
                        self.assertEqual(await request(image), "OK")
                        self.assertEqual(await request("xfer"), "OK")
                        continue
                    idle = len(self.responses)
                    self.assertEqual(await request(f"program-idle {token} same-target exclusive sole-alias"), "OK")
                    self.assertEqual(await request("xfer"), "OK")
                    if reset:
                        correlation = len(self.responses)
                        cmd = f"program-reset {token} {idle} 75 same-target exclusive sole-alias confirm-general-call-reset"
                        self.assertEqual(await request(cmd), "OK")
                        assertion = "witnessed-general-call"
                    else:
                        await session._send(b"\x02")
                        self.assertEqual(await session.reader.read(1), b"\x02")
                        correlation = idle
                        assertion = "witnessed-power-cycle"
                    reload = f"program-reload {token} {correlation} {assertion} same-target stable-power exclusive no-writes"
                    for cmd in ("xfer", reload, "xfer", image, "xfer"):
                        self.assertEqual(await request(cmd), "OK")

        async def capture():
            await asyncio.wait_for(record(), 15)

        asyncio.run(capture())
        return requests

    def resume(self, cycle):
        with patch("secrets.randbelow", return_value=56):
            return asyncio.run(finish_pending(self.args, self.log, power_cycle=cycle))


class SerialReload(SerialFixture):
    def test_witnessed_reload(self):
        self.finish_script(extra=3)
        self.port.chunk = 49
        job = self.dispatch(finish=True, cycle=self.cycle)
        self.assertFalse(self.responses)
        self.assertEqual((job["log_state"], job["log_generation"]), ("CLEAN", 4))
        finish = job["finish"]
        self.assertTrue(finish["verified"])
        self.assertEqual((finish["reads"], finish["writes"]), (36, 4))
        visit = self.held()
        self.assertEqual(visit["program"], finish["result"])
        self.assertEqual(visit["journal"], finish["journal"])
        entry = visit["journal"]["program"]
        self.assertEqual(entry["release"]["cycle"], dict(physical_unit=UNIT, model="TMP117", address=75,
                         session="37", token="1", idle_req="38", witnessed_power_cycle=True, same_target=True,
                         stable_power=True, exclusive=True, no_writes=True))
        for write in entry["writes"][2:]:
            self.assertEqual(write["after"], {"15": 279, "5": 4369, "6": 8738, "8": 42330})
        commands = ["program-idle 1 same-target exclusive sole-alias", "xfer", "xfer",
                    "program-reload 1 38 witnessed-power-cycle same-target stable-power exclusive no-writes",
                    "xfer", "power-on-image " + " ".join(WITNESS), "xfer"]
        self.assertTrue(self.port.sent.endswith(b"".join(frame(f"Q2 37 {i} {cmd}") for i, cmd in enumerate(commands, 38))))
        self.assertNotIn(b"fixture-", self.port.sent)

    def test_finish_skip(self):
        self.finish_script(skip=True)
        self.assertTrue(self.dispatch(finish=True)["finish"]["verified"])
        self.assertNotIn(b"program-idle", self.port.sent)
        self.assertNotIn(b"program-reload", self.port.sent)
        self.assertEqual(self.port.sent.count(b"power-on-image"), 2)
        self.assertEqual(self.held()["program"]["skipped"], 260)

    def test_finish_ambiguous_write(self):
        self.finish_script(lost_ack=True)
        job = self.dispatch(finish=True, cycle=self.cycle)
        self.assertFalse(job["finish"]["verified"])
        self.assertEqual(job["log_state"], "CLEAN")
        visit = self.held()
        self.assertIsNone(visit["program"])
        entry = visit["journal"]["program"]
        self.assertEqual(entry["terminal"]["status"], "I2C_NACK")
        self.assertEqual(entry["terminal"]["ambiguous"], 256)
        self.assertEqual(entry["writes"][-1]["after"]["8"], 42330)

    def test_ambiguous_write_reloaded_old_word(self):
        self.finish_script(lost_ack=True)
        self.alter(39, "readback_8=42330", "readback_8=17476")
        self.alter(39, "mismatched=0", "mismatched=256")
        self.alter(39, "status=OK detail=0", "status=CONFIG_MISMATCH detail=256 reason=Reloaded_words_differ")
        self.alter(41, "raw=42330", "raw=17476")
        job = self.dispatch(finish=True, cycle=self.cycle)
        self.assertFalse(job["finish"]["verified"])
        self.assertFalse(self.responses)
        visit = self.held()
        self.assertIsNone(visit["program"])
        self.assertIsNone(visit["before_restore"])
        entry = visit["journal"]["program"]
        self.assertEqual(entry["terminal"]["ambiguous"], 256)
        self.assertEqual(entry["reload"]["mismatched"], "256")
        for write in entry["writes"][2:]:
            self.assertEqual(write["after"], {"15": 279, "5": 4369, "6": 8738, "8": 17476})

    def test_reload_waits_and_wrap(self):
        self.finish_script()
        self.alter(41, "guard_at=209", "guard_at=201")
        with self.assertRaises(ValueError):
            self.dispatch(finish=True, cycle=self.cycle)
        self.assertEqual(self.record()["controller"]["intent"]["action"], "release")
        self.held()
        self.finish_script()
        # Wrap between the terminal idle observation and the new guard.
        self.wrap_clock(200)
        self.assertTrue(self.dispatch(finish=True, cycle=self.cycle)["finish"]["verified"])

    def test_interword_wait_after_shutdown(self):
        # Two issued words require one full programming wait after the
        # initial guard (142) and the last shutdown CONFIG read (150).
        for last in (149, 151, 158):
            self.finish_script()
            for req in (36, 41):
                self.alter(req, "last_possible_write_ms=180", f"last_possible_write_ms={last}")
            with self.subTest(last=last):
                if last == 158:
                    self.assertTrue(self.dispatch(finish=True, cycle=self.cycle)["finish"]["verified"])
                else:
                    with self.assertRaises(ValueError):
                        self.dispatch(finish=True, cycle=self.cycle)
                    self.assertEqual(self.record()["controller"]["intent"]["action"],
                                     "result" if last == 149 else "release")
                    self.held()

    def test_finish_saved_result(self):
        self.job_script()
        self.dispatch()
        self.finish_script(restart=True)
        evidence = self.resume(self.cycle)
        self.assertTrue(evidence["finish"]["verified"])
        self.assertFalse(self.port.is_open)
        self.assertFalse(self.responses)
        self.assertIn(frame("Q2 57 2 program-idle 36 same-target exclusive sole-alias"), self.port.sent)
        self.assertIn(b"Q2 57 5 program-reload 36 2 ", self.port.sent)
        self.assertNotIn(b" job ", self.port.sent)
        entry = self.held()["journal"]["program"]
        self.assertEqual((entry["session"], entry["direct_boot"]["session"]), ("37", "57"))
        self.assertEqual(entry["release"]["cycle"]["session"], "57")

    def test_finish_requires_current_witness(self):
        self.job_script()
        self.dispatch()
        pending = self.record()
        for change in (None, True, dict(physical_unit="another"), dict(model="TMP119"), dict(address=72),
                       dict(session="37"), dict(token="1"), dict(idle_req="1"), dict(witnessed_power_cycle=1),
                       dict(stable_power=False), dict(same_target=False), dict(no_writes=False), dict(exclusive=False),
                       dict(simulated=True)):
            self.seed(pending)
            self.finish_script(restart=True)

            async def witness(request):
                return dict(await self.cycle(request), **change) if isinstance(change, dict) else change

            with self.subTest(change=change), self.assertRaises(ValueError):
                self.resume(witness)
            self.assertNotIn(b"program-reload", self.port.sent)
            self.assertIsNone(self.record()["controller"]["intent"])
            self.assertEqual(self.held(), pending["visits"][0])

    def test_bad_finish_evidence(self):
        self.job_script()
        self.dispatch()
        pending = self.record()
        for req, old, new in (
                (1, "data_writes=0", "data_writes=1"),
                (2, "token=36", "token=1"), (2, "idle_verified=1", "idle_verified=0"),
                (3, "reads=1", "reads=2"), (4, "data_writes=0", "data_writes=1"),
                (5, "idle_req=2", "idle_req=1"), (5, "token=36", "token=1"),
                (5, "target_8=42330", "target_8=42331"), (5, "issued=260", "issued=256"),
                (5, "last_possible_write_ms=180", "last_possible_write_ms=10"),
                (5, "alert_loss=1", "alert_loss=0"), (5, "last_config_at=null", "last_config_at=150"),
                (5, "route_may_clear=0", "route_may_clear=57344"), (5, "revision=0", "revision=1"),
                (5, "guard_raw=0", "guard_raw=16384"), (5, "readback_8=42330", "readback_8=0"),
                (5, "checked=260", "checked=4"), (5, "readback_8=42330", "readback_7=42330"),
                (5, "log_generation=4", "log_generation=3"), (5, "log_state=CLEAN", "log_state=PENDING"),
                (6, "data_writes=0", "data_writes=1"), (6, "reads=5", "reads=4"),
                (7, "cleared=57344", "cleared=0"), (7, "qualified=1", "qualified=0"),
                (7, " generation=0", " generation=1"),
                (7, "last_config_at=227", "last_config_at=226"), (7, "raw=279", "raw=4375"),
                (7, "first_at=227", "first_at=110"), (7, "raw=58368", "raw=1024"),
                (8, "reads=14", "reads=13"), (8, "data_writes=0", "data_writes=1")):
            self.seed(pending)
            self.finish_script(restart=True)
            self.alter(req, old, new)
            with self.subTest(req=req, new=new), self.assertRaises(ValueError):
                self.resume(self.cycle)
            self.assertIsNone(self.held()["program"])
            if req < 5:
                self.assertNotIn(b"program-reload", self.port.sent)
            elif req <= 6:
                self.assertNotIn(b"power-on-image", self.port.sent)
                self.assertEqual(self.record()["controller"]["intent"]["action"], "release")
            else:
                self.assertEqual(self.record()["controller"]["state"], "CLEAN")

    def test_release_history_requires_witness(self):
        from hil_tmp11x_owner import _history
        self.finish_script()
        self.dispatch(finish=True, cycle=self.cycle)
        _history(self.record())
        for field in ("archive", "cycle", "both"):
            record = self.record()
            visit, = record["visits"]
            if field != "cycle":
                del visit["flash_sha256"]
            if field != "archive":
                del visit["journal"]["program"]["release"]["cycle"]
                del visit["log"]["program"][-1]["cycle"]
            with self.subTest(field=field), self.assertRaises(ValueError):
                _history(record)
        record = self.record()
        record["visits"][0]["journal"]["program"]["release"]["cycle"]["exclusive"] = 1
        with self.assertRaises(ValueError):
            _history(record)

    def test_pending_has_no_prior_release(self):
        self.job_script()
        self.dispatch()
        pending = self.record()
        for key in ("release", "reload", "direct_boot"):
            record = deepcopy(pending)
            entry = record["visits"][0]["journal"]["program"]
            entry[key] = {}
            if key == "release":
                entry["writes"][-1]["after"] = entry["writes"][-1]["before"]
            self.seed(record)
            self.finish_script(restart=True)
            with self.subTest(key=key):
                with self.assertRaises(ValueError):
                    self.resume(self.cycle)
                self.assertEqual(self.opens, 0)
                self.assertEqual(self.record(), record)

    def test_pending_selection_and_clock(self):
        self.job_script()
        self.dispatch()
        pending = self.record()
        for conflict in (True, False):
            self.seed(pending)
            self.finish_script(restart=True)
            self.args.power_on_image = list(WITNESS[:-1]) if conflict else None
            if not conflict:
                self.alter(5, "guard_at=16", "guard_at=0")
            with self.subTest(conflict=conflict), self.assertRaises(ValueError):
                self.resume(self.cycle)
            if conflict:
                self.assertEqual(self.opens, 0)

    def test_finish_flag_history(self):
        for req, old, new in ((41, "last_config_at=150", "last_config_at=125"),
                              (41, "first_at=110", "first_at=150"),
                              (43, "first_at=110", "first_at=227"),
                              (43, "pending_low=1", "pending_low=0")):
            self.finish_script()
            self.alter(req, old, new)
            if "pending_low" in old:
                self.alter(43, "raw=58368", "raw=1024")
            with self.subTest(req=req, new=new), self.assertRaises(ValueError):
                self.dispatch(finish=True, cycle=self.cycle)
            self.held()

    def test_preimage_flag_origin(self):
        for old, new in (("first_at=110", "first_at=109"), ("first_source=8", "first_source=7"),
                         ("first_mode=1", "first_mode=0"), ("first_generation=0", "first_generation=1")):
            self.finish_script()
            for req in (4, 41, 43):
                self.alter(req, old, new)
            with self.subTest(new=new):
                with self.assertRaises(ValueError):
                    self.dispatch(finish=True, cycle=self.cycle)
                self.assertNotIn(b"job start", self.port.sent)
                self.assertFalse(self.record()["visits"])

    def test_shutdown_alert_evidence(self):
        # The initial CONFIG did not report LOW. A new retained LOW on
        # reload without a CONFIG read must come from the shutdown job.
        for observed in (0, 0x4000):
            self.finish_script()
            self.alter(4, "raw=58368", "raw=41984")
            self.alter(4, "pending_low=1", "pending_low=0")
            self.alter(36, "observed_flags=0", f"observed_flags={observed}")
            with self.subTest(observed=observed):
                if observed:
                    self.assertTrue(self.dispatch(finish=True, cycle=self.cycle)["finish"]["verified"])
                else:
                    with self.assertRaises(ValueError):
                        self.dispatch(finish=True, cycle=self.cycle)
                    self.assertEqual(self.record()["controller"]["intent"]["action"], "release")
                    self.held()

    def test_first_alert_during_shutdown(self):
        for change in (None, ("first_at=150", "first_at=null"), ("first_at=150", "first_at=141"),
                       ("first_at=150", "first_at=149"), ("first_mode=1", "first_mode=0"),
                       ("first_at=150", "first_at=151"), ("first_source=9", "first_source=8"),
                       ("first_generation=0", "first_generation=19"), ("mixed=1", "mixed=0")):
            self.finish_script()
            self.alter(4, "raw=58368", "raw=1024")
            self.alter(4, "pending_high=1 pending_low=1", "pending_high=0 pending_low=0")
            self.alter(4, "mixed=1", "mixed=0")
            self.alter(4, "first_source=8 first_mode=1 first_generation=0 first_at=110",
                       "first_source=null first_mode=null first_generation=null first_at=null")
            self.alter(36, "observed_flags=0", "observed_flags=32768")
            self.alter(41, "pending_low=1", "pending_low=0")
            for req in (41, 43):
                self.alter(req, "first_source=8", "first_source=9")
                self.alter(req, "first_at=110", "first_at=150")
                if change:
                    self.alter(req, *change)
            with self.subTest(change=change):
                if change is None:
                    self.assertTrue(self.dispatch(finish=True, cycle=self.cycle)["finish"]["verified"])
                else:
                    with self.assertRaises(ValueError):
                        self.dispatch(finish=True, cycle=self.cycle)
                    self.assertEqual(self.record()["controller"]["intent"]["action"], "release")
                    self.held()

    def test_single_shutdown_cannot_lose_low(self):
        self.finish_script()
        self.alter(4, "raw=58368", "raw=41984")
        for req in (4, 41):
            self.alter(req, "pending_low=1", "pending_low=0")
        self.alter(36, "observed_flags=0", "observed_flags=16384")
        with self.assertRaises(ValueError):
            self.dispatch(finish=True, cycle=self.cycle)
        self.assertEqual(self.record()["controller"]["intent"]["action"], "release")

    def test_program_scan_chronology_and_trust(self):
        for old, new in (("at=126", "at=121"), ("last_trust=DIRTY", "last_trust=VERIFIED")):
            self.job_script()
            self.alter(36, old, new)
            with self.subTest(field=old), self.assertRaises(ValueError):
                self.dispatch()
            self.held()

    def test_reload_mismatch_and_changed_postimage(self):
        for mismatch in (True, False):
            self.finish_script()
            if mismatch:
                self.alter(41, "readback_2=1200", "readback_2=0")
                self.alter(41, "mismatched=0", "mismatched=4")
                self.alter(41, "status=OK detail=0", "status=CONFIG_MISMATCH detail=4 reason=Reloaded_words_differ")
                self.alter(43, "raw=1200 counts=1200", "raw=0 counts=0")
            else:
                self.alter(43, "raw=4369", "raw=4370")  # Unselected data word.
            job = self.dispatch(finish=True, cycle=self.cycle)
            self.assertFalse(job["finish"]["verified"])
            self.assertEqual((job["log_state"], job["log_generation"]), ("CLEAN", 4))
            visit = self.held()
            if mismatch:
                self.assertIsNone(visit["program"])
                self.assertEqual(visit["journal"]["program"]["reload"]["mismatched"], "4")
                self.assertEqual(self.port.sent.count(b"power-on-image"), 2)
                self.assertEqual(visit["journal"]["program"]["writes"][-1]["after"]["8"], 42330)
            else:
                self.assertFalse(visit["program"]["verified"])
                self.assertEqual(visit["program"]["after"]["5"], 4370)

    def test_partial_or_lost_reload(self):
        self.job_script()
        self.dispatch()
        pending = self.record()
        for lost in (False, True):
            self.seed(pending)
            self.finish_script(restart=True)
            if lost:
                self.responses[5] = b""
            else:
                self.alter(5, "status=OK detail=0", "status=I2C_NACK detail=0 reason=Read_failed")
                self.alter(5, "failed_ptr=null checked=260", "failed_ptr=8 checked=4")
                self.alter(5, "reloaded_locked=1 eeprom_unsafe=0", "reloaded_locked=0 eeprom_unsafe=1")
                self.alter(5, " readback_8=42330 log_generation=4 log_state=CLEAN", "")
            with self.assertRaises(asyncio.TimeoutError if lost else ValueError):
                self.resume(self.cycle)
            self.assertEqual(self.port.sent.count(b"program-reload"), 1)
            self.assertNotIn(b"power-on-image", self.port.sent)
            self.assertEqual(self.record()["controller"]["intent"]["cycle"]["idle_req"], "2")
            self.held()
            self.reset_port()
            with self.assertRaises(ValueError):
                self.resume(self.cycle)
            self.assertEqual(self.opens, 0)

    def test_lost_witness_authority(self):
        self.job_script()
        self.dispatch()
        pending = self.record()
        for path in (self.source, self.manifest, self.pin, self.path, None):
            self.seed(pending)
            self.finish_script(restart=True)
            saved = []

            async def witness(request):
                if path is None:
                    raise asyncio.TimeoutError()
                saved.append(path.read_bytes())
                path.write_bytes(saved[0] + b" ")
                return await self.cycle(request)

            with self.assertRaises(asyncio.TimeoutError if path is None else ValueError):
                self.resume(witness)
            if path:
                path.write_bytes(saved[0])
            self.assertEqual(self.port.sent.count(b"Q2 "), 3)
            self.assertEqual(self.record()["controller"]["state"], "PENDING")
            self.held()

    def test_reload_fragment_authority(self):
        self.job_script()
        self.dispatch()
        pending = self.record()
        for path in (self.source, self.manifest, self.pin, self.path):
            self.seed(pending)
            self.finish_script(restart=True)
            self.port.chunk = 22
            saved = []

            def revoke():
                self.respond()
                if self.port.sent.endswith(b"Q2 57 5 program-reload"):
                    saved.append(path.read_bytes())
                    path.write_bytes(saved[0] + b" ")

            self.port.after_write = revoke
            with self.assertRaises(ValueError):
                self.resume(self.cycle)
            self.assertTrue(self.port.sent.endswith(b"Q2 57 5 program-reload"))
            path.write_bytes(saved[0])
            self.assertEqual(self.record()["controller"]["intent"]["action"], "release")
            self.held()


class SerialDispatch(SerialFixture):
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
                (36, "last_at=190", "last_at=30126"), (36, "last_generation=0", "last_generation=1"),
                (36, "target_8=42330", "target_8=0"), (36, "cleared=57344", "cleared=0"),
                (36, "log_generation=3", "log_generation=2"), (36, "log_state=PENDING", "log_state=CLEAN"),
                (36, "completed=260", "completed=4"), (36, "last_at=190", "last_at=187"),
                (37, "data_writes=4", "data_writes=5")):
            self.job_script()
            self.alter(req, old, new)
            with self.subTest(req=req, new=new), self.assertRaises(ValueError):
                self.dispatch()
            self.held()
            self.assertLessEqual(self.port.sent.count(b"Q2 "), req + 1)
            if req >= 36:
                self.assertEqual(self.record()["controller"]["intent"]["action"], "result")

    def test_lost_program_replies(self):
        for req in (8, 24, 28, 36, 37):
            self.job_script(due={10: 159} if req == 28 else {})
            self.responses[req] = b""
            with self.subTest(req=req):
                with self.assertRaises(asyncio.TimeoutError):
                    self.dispatch()
                self.assertEqual(self.port.sent.count(b"Q2 "), req)
            visit = self.held()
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

    def test_shutdown_guard_renewal(self):
        # A BUSY final guard needs a fresh guard, CONFIG and final guard.
        self.job_script("RRRRRWRRRRRWRWRWR", due={8: 159})
        self.assertEqual(self.dispatch()["plan"]["completed"], 260)
        for checks, due in ((3, {}), (4, {8: 159}), (5, {8: 159, 9: 161})):
            with self.subTest(checks=checks, due=due):
                self.job_script("RRRRRW" + "R" * checks + "WRWRWR", due=due)
                with self.assertRaisesRegex(ValueError, "unexpected PROGRAM write"):
                    self.dispatch()
                # Stop at the unexpected unlock and keep its unresolved intent.
                self.assertEqual(self.port.sent.count(b"job program-step"), 7 + checks)
                self.assertEqual(self.record()["controller"]["state"], "DISPATCH")
                self.assertIsNone(self.held()["journal"]["program"]["writes"][-1]["observed"])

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
        pending = self.record()
        for length in (0, 1, 2):
            damaged = deepcopy(pending)
            writes = damaged["visits"][0]["journal"]["program"]["writes"]
            del writes[length:]
            if length == 2:
                writes[-1]["observed"]["transfer"] = False
            self.seed(damaged)
            self.finish_script(restart=True)
            with self.subTest(length=length):
                with self.assertRaises(ValueError):
                    self.resume(self.cycle)
                self.assertEqual(self.opens, 0)
        self.seed(pending)
        # A possible unlock still requires a witnessed reload, even with no
        # issued location. This fresh boot may only verify the failed job.
        self.finish_script(restart=True)
        self.alter(0, "result_req=36", "result_req=30")
        for req in (2, 5):
            self.alter(req, "token=36", "token=30")
        self.alter(5, "issued=260", "issued=0")
        self.alter(5, "completed=260 failed=0", "completed=0 failed=4")
        self.alter(5, "last_possible_write_ms=180", "last_possible_write_ms=166")
        self.alter(5, "checked=260", "checked=0")
        self.alter(5, " readback_2=1200 readback_8=42330", "")
        self.alter(7, "raw=1200 counts=1200", "raw=0 counts=0")
        self.alter(7, "raw=42330", "raw=17476")
        for req, reads in ((6, 5), (8, 14)):
            for name in ("pointer_writes", "reads"):
                self.alter(req, f"{name}={reads}", f"{name}={reads-2}")
        proof = self.resume(self.cycle)
        self.assertEqual(proof["log_state"], "CLEAN")
        self.assertFalse(proof["finish"]["verified"])
        self.assertIsNone(self.held()["program"])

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


class SerialBoot(SerialFixture):
    def test_compiled_pointer_seven(self):
        cases = [(m, 128) for m in sorted(budget.MODELS)] + [("TMP117", 2)]
        for model, mask in cases:
            data = model in ("TMP116", "TMP116N")
            scope = dict(self.scope, model=model, program_words="7:65535", restore_words="7:13107", cycle_budget="7:2")
            if mask == 2:
                scope.update(program_words="1:1040", restore_words="1:1024", cycle_budget="1:2")
            if not data:
                scope["campaigns"] = "observe,nonvolatile,power-cycle"
            self.source.write_bytes(encoded(scope))
            vars(self.args).update(scope, mode="program-dispatch", acknowledge_traceability_loss=data, job_timeout_ms=30000)
            self.seed(dict(self.clean, model=model, controller=dict(self.clean["controller"], model=model)))
            self.reset_port(frame(f"B2 31 {UNIT} {model} 75 100000"), model=model)
            profile = ("0 shutdown 0 1 0 0 alert low threshold unmanaged keep keep 65535 keep "
                       "confirm-nonvolatile acknowledge-traceability-loss" if data else
                       "8 shutdown 0 1 0 0 alert low threshold -1 keep keep keep keep confirm-nonvolatile preserve")
            if mask == 2:
                profile = "1 shutdown 0 1 0 0 therm low threshold unmanaged keep keep keep keep confirm-nonvolatile preserve"
            original = profile.replace("65535", "13107").replace(" -1 ", " 13107 ").replace(" therm ", " alert ")
            with self.subTest(model=model, mask=mask):
                requests = self.paired_frames(mask, (profile, original))
                recorded = self.responses.copy()
                job = asyncio.run(program_and_restore(self.args, self.log, witness=WITNESS, power_cycle=self.cycle))
                self.assertTrue(job["finish"]["verified"])
                self.assertTrue(job["closed"])
                self.assertEqual((self.opens, self.port.is_open), (1, False))
                self.assertEqual((job["log_generation"], job["log_state"]), (7, "CLEAN"))
                self.assertFalse(self.responses)
                self.assertEqual(self.port.sent.splitlines(keepends=True)[1:], requests)
                self.assertEqual(job["plan"]["completed"], mask)
                record_after = self.record()
                self.assertEqual(self.pin.read_bytes(), self.checkpoint(record_after))
                visit, = record_after["visits"]
                self.assertTrue(visit["closed"])
                self.assertEqual(visit["charged"], {"1" if mask == 2 else "7": 2})
                self.assertEqual(visit["journal"], job["restore_finish"]["journal"])
                self.assertEqual(visit["restore"], job["restore_finish"]["result"])
                self.assertEqual(visit["restore"]["issued"], mask)
                self.assertEqual(visit["journal"]["restore"]["writes"][0]["writes"], 3)
                self.assertEqual(visit["journal"]["restore"]["release"]["cycle"]["token"], "2")
                self.assertEqual(budget._capture(model, visit["before"]), budget._capture(model, visit["restore"]["after"]))
                self.assertEqual(len(job["journal"]["program"]["terminal"]["originals"]), 6 if data else 2)
                if mask == 2:
                    reload = job["finish"]["reload"]
                    req = int(reload["terminal"]["req"])
                    # A THERM readback cannot add LOW. Only HIGH appeared
                    # in the shutdown observations and the initial scan.
                    self.seed(self.clean)
                    self.reset_port()
                    self.responses = recorded.copy()
                    self.port.after_write = self.respond
                    self.alter(4, "raw=58368", "raw=41984")
                    self.alter(4, "pending_low=1", "pending_low=0")
                    self.alter(int(job["result"]["terminal"]["req"]), "observed_flags=0", "observed_flags=32768")
                    with self.assertRaises(ValueError):
                        self.dispatch(finish=True, cycle=self.cycle)
                    self.assertEqual(self.record()["controller"]["intent"]["action"], "release")
                    for old, new in (("route_may_clear=57344", "route_may_clear=0"),
                                     ("therm_high=0", "therm_high=null"),
                                     ("last_config_source=9", "last_config_source=8"),
                                     ("last_config_at=" + reload["rows"][1]["last_config_at"], "last_config_at=0")):
                        self.seed(self.clean)
                        self.reset_port()
                        self.responses = recorded.copy()
                        self.port.after_write = self.respond
                        self.alter(req, old, new)
                        with self.subTest(field=old), self.assertRaises(ValueError):
                            self.dispatch(finish=True, cycle=self.cycle)
                        self.assertEqual(self.record()["controller"]["intent"]["action"], "release")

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
            self.responses[index] = self.responses[index] + suffix if suffix else b""
            with self.assertRaises(ValueError if suffix else asyncio.TimeoutError):
                self.reserve()
            self.assertEqual(len(self.responses), 5 - index)
            self.assertFalse(self.record()["visits"])

    def test_strict_program_snapshots(self):
        for index, old, new in ((3, "saturated=0", "saturated=0 general_calls=1"),
                                (5, "saturated=0", "saturated=0 alert_responses=1"),
                                (4, " generation=0", " generation=1"),
                                (4, "at=122", "at=1103"),
                                (4, "qualified=1", "qualified=1 simulated=1"),
                                (4, "alert_loss=1", "alert_loss=0"),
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
                if phase == "restore":
                    with self.assertRaises(ValueError):
                        save(dict(entry, token=1, terminal=None))
                    with self.assertRaises(ValueError):
                        save(dict(entry, admission_request=journal["program"]["terminal"]["result_request"],
                                  terminal=None))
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

    def test_volatile_hold_follows_program_unit(self):
        self.args.output = self.root
        path = self.root / "docs/hil/2026-12-22-first/session/restoration.json"
        unit = dict(fixture="first", port="previous", physical_unit=UNIT,
                    model="TMP117", address=75, route="direct", peers="none")
        baseline = dict(hardware={}, desired={}, initialized=0, trust="UNKNOWN")
        hil.restoration.Disposition(path, unit, 8).begin("volatile-reset-marker", 1, baseline, 0)
        with patch.object(hil, "ROOT", self.root):
            with self.assertRaisesRegex(hil.Blocked, "outstanding volatile restoration"):
                self.boot()
        self.assertEqual(self.opens, 0)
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
        with self.assertRaises(asyncio.TimeoutError):
            self.boot()
        self.assertEqual(self.port.sent, frame(f"A2 {IDENTITY} 37 open 1 CLEAN"))
        self.assertEqual(self.record()["controller"]["intent"]["action"], "open")
        self.reset_port()
        self.blocked()
        budget._publish(self.path, {UNIT: self.clean})
        self.blocked()
        self.assertEqual(self.opens, 0)

    def test_pending_boot_checkpoint_contention(self):
        self.job_script()
        self.dispatch()
        self.finish_script(restart=True)
        replace = os.replace
        attempts = []

        def contend(source, target):
            # The first publication claims A2. Deny the second one
            # while acknowledging the restored boot, before any Q2.
            if target == self.pin and self.port.sent and b"Q2 " not in self.port.sent:
                self.assertTrue(self.path.with_name("ledger.lock").exists())
                self.assertTrue(self.pin.with_name("unit.json.lock").exists())
                attempts.append((source, Path(source).read_bytes()))
                if len(attempts) <= 2:
                    error = PermissionError("checkpoint in use")
                    error.winerror = 5
                    raise error
            replace(source, target)

        with patch("os.replace", contend):
            proof = self.resume(self.cycle)
        self.assertEqual(len(attempts), 3)
        self.assertEqual(len(set(attempts)), 1)
        self.assertEqual(self.port.sent.count(b"A2 "), 1)
        self.assertEqual(self.port.sent.count(b"program-reload"), 1)
        self.assertTrue(proof["finish"]["verified"])
        self.held()

    def test_checkpoint_denial_stops_boot(self):
        replace = os.replace
        for code, count in ((5, 5), (32, 5), (None, 1)):
            self.seed(self.clean)
            self.reset_port()
            attempts = []

            def deny(source, target):
                if target == self.pin:
                    attempts.append(source)
                    error = PermissionError("checkpoint denied")
                    error.winerror = code
                    raise error
                replace(source, target)

            with self.subTest(code=code), patch("os.replace", deny), self.assertRaises(PermissionError):
                self.boot()
            self.assertEqual(len(attempts), count)
            self.assertEqual(len(set(attempts)), 1)
            self.assertFalse(Path(attempts[0]).exists())
            self.assertFalse(self.port.sent)
            self.assertEqual(self.pin.read_bytes(), self.checkpoint(self.clean))
            self.assertEqual(self.record()["controller"]["intent"]["action"], "open")
            self.reset_port()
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
                with self.assertRaises(ValueError):
                    owner.prepare(visit["id"], "program", journal, "release", entry["release"]["request"],
                                  idle=idle, witnessed=True)
                witness = dict(physical_unit=UNIT, model="TMP117", address=75, session="37", token=str(result),
                               idle_req=idle["req"], witnessed_power_cycle=True, same_target=True,
                               stable_power=True, exclusive=True, no_writes=True)
                owner.prepare(visit["id"], "program", journal, "release", entry["release"]["request"],
                              idle=idle, witnessed=witness)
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
