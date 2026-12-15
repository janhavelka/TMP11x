"""PROGRAM boot over a serial double. No port enumeration, uploads or sensor requests."""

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
from hil_tmp11x_program_serial import verify_boot
from hil_tmp11x_restoration import encoded


IDENTITY = f"31 {UNIT} TMP117 75 100000"
CHALLENGE = frame("B2 " + IDENTITY)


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
        self.clean = dict(model="TMP117", prior=dict.fromkeys(budget.LOCATIONS, 0), visits=[],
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
        visit, = record["visits"]
        visit["grant"] = hil.check_grant(self.source.read_bytes(), self.args)
        first, result = visit["log"]["program"]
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


if __name__ == "__main__":
    native.EXE = Path(sys.argv.pop(1)).resolve()
    unittest.main()
