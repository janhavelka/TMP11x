"""Direct S3 serial replay. All grants, images and ports are test doubles."""

import contextlib
from hashlib import sha256
import io
import json
from pathlib import Path
from types import SimpleNamespace
import unittest
from unittest.mock import patch

from test_hil_serial import FakePort, SerialSetup, FIELDS, grant, hil, checksum

RESET = "general-call-reset"
SCAN = "alert-response"


def encoded(fields):
    return json.dumps(fields).encode()


def counts(reads, calls=0, receives=0):
    return (f"pointer_writes={reads} data_writes=0 reads={reads} retained_reads=0 general_calls={calls} "
            f"alert_responses={receives} mux_writes=0 saturated=0")


class Direct(SerialSetup):
    def select(self, action, model="TMP117", capacity=3):
        argv = self.argv + ["--segment-action", action, "--participants", "75", "--confirm-" + action]
        for old, new in (("esp32s2", "esp32s3"), ("0x48", "75"), ("TMP117", model), ("GND", "SCL")):
            argv[argv.index(old)] = new
        scope = dict(FIELDS, address=75, model=model, exclusive="yes", campaigns="observe," + action, participants="75")
        if action == SCAN:
            argv.extend(["--capacity", str(capacity)])
            scope["capacity"] = capacity
        original = b"One exclusive direct S3 sensor at 75, observation plus " + action.encode()
        review = dict(scope=scope, note="one action", grant_sha256=sha256(original).hexdigest(),
                      bus_hz=100000, trial_cycle=None, poll_ready=False, segment_action=action, participants="75")
        if action == SCAN:
            review["capacity"] = capacity
        return argv, original, review

    def test_scopes(self):
        for action, other in ((RESET, SCAN), (SCAN, RESET)):
            argv, original, review = self.select(action)
            args = hil.parser().parse_args(argv)
            scope = review["scope"]
            for change in ({}, dict(peers="73"), dict(address=72), dict(participants="72,72,73"),
                           dict(campaigns=action), dict(campaigns="observe"),
                           dict(campaigns="observe," + other), dict(campaigns="observe," + action + "," + other),
                           dict(exclusive="no"), dict(capacity=1), dict(capacity=True), dict(physical_unit="unit"),
                           dict(reload="general-call-reset")):
                fields = dict(scope, **change)
                for raw, manual in ((encoded(fields), None), (grant(fields), None),
                                    (original, encoded(dict(review, scope=fields)))):
                    with self.subTest(action=action, change=change, raw=raw):
                        if change:
                            with self.assertRaises(hil.Blocked):
                                hil.check_grant(raw, args, manual)
                        else:
                            self.assertIn(action, hil.check_grant(raw, args, manual)["scope"]["campaigns"])
            for change in (dict(participants=75), dict(capacity="3")):
                with self.assertRaises(hil.Blocked):
                    hil.check_grant(encoded(dict(scope, **change)), args)
            for change in (dict(participants="72"), dict(capacity=2), dict(segment_action=other)):
                with self.assertRaises(hil.Blocked):
                    hil.check_grant(original, args, encoded(dict(review, **change)))
            with self.assertRaises(hil.Blocked):
                hil.check_grant(original + b" ", args, encoded(review))

    def test_selection_and_image(self):
        with patch.object(hil, "open_port") as opened, contextlib.redirect_stdout(io.StringIO()):
            for action, other in ((RESET, SCAN), (SCAN, RESET)):
                argv, _, review = self.select(action)
                self.original.write_bytes(encoded(review["scope"]))
                self.install_v2(other)
                self.assertEqual(hil.main(argv), 2)
                self.install_v2(action)
                self.original.write_bytes(grant(dict(FIELDS, address=75)))
                self.assertEqual(hil.main(argv[:argv.index("--segment-action")]), 2)
                self.original.write_bytes(grant(review["scope"]))
                hold = [(self.root, {"baseline_sha256": "a" * 64})]
                with patch.object(hil.restoration, "outstanding", return_value=hold), \
                        contextlib.redirect_stdout(io.StringIO()) as blocked:
                    self.assertEqual(hil.main(argv), 2)
                    self.assertIn("outstanding restoration", blocked.getvalue())
                selection = argv.copy()
                selection.remove("--confirm-" + action)
                for extra in ([], ["--confirm-" + other]):
                    self.assertEqual(hil.main(selection + extra), 2)
                for flag, value in (("--peers", "73"), ("--address", "72"),
                                    ("--bus-hz", "400000"), ("--target", "esp32s2")):
                    self.assertEqual(hil.main(["dry-run", *argv[1:], flag, value]), 2)
                    changed = argv.copy()
                    changed[changed.index(flag) + 1] = value
                    with self.subTest(action=action, flag=flag), contextlib.redirect_stdout(io.StringIO()) as out:
                        self.assertEqual(hil.main(changed), 2)
                        self.assertIn("direct segment requires", json.loads(out.getvalue())["reason"])
                for extra in (["--trial-cycle", "0"], ["--repeat", "2"], ["--retained-temp"], ["--poll-ready"],
                              ["--reset-unverified"], ["--expect-absent"], ["--physical-unit", "unit"],
                              ["--scratch-write", "3", "0", "acknowledge-traceability-loss"]):
                    self.assertEqual(hil.main(["dry-run", *argv[1:], *extra]), 2, extra)
                wrong = argv[:-2] if action == SCAN else argv + ["--capacity", "3"]
                self.assertEqual(hil.main(wrong), 2)
                self.assertEqual(hil.main(["dry-run", *argv[1:]]), 0)
                with contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                    hil.main(selection + ["--confirm-" + action[:-1]])
            opened.assert_not_called()

    def replay(self, action, *, model="TMP117", raw=(), capacity=3, stop=None, transfer="OK",
               status="OK", received=0, attempts=None, change=None, withdrawal=None, expected=0, sent=True,
               boot_model="TMP117", watermark=0, cached=None):
        self.install_v2(action)
        argv, original, review = self.select(action, model, capacity)
        self.original.write_bytes(original)
        path = self.root / "review.json"
        path.write_bytes(encoded(review))
        records = []
        reset = action == RESET
        support = int(model not in hil.TMP116_MODELS)
        identity = 279 if support else 4374

        def emit(req, cmd, fields="", *, row=None, terminal="OK"):
            seq = len(records) + 2
            index = row if row is not None else len(raw) if req == 8 else 0
            kind = "row" if row is not None else "end"
            bom = boot_model if req < 3 else model
            observed = identity if req >= 6 else "null"
            if req < 3 and watermark:
                observed = identity if cached is None else cached
            body = (f"R2 session=37 seq={seq+watermark} req={req+watermark if req else 55} cmd={cmd} type={kind} index={index} "
                    f"model={bom} addr=75 id={observed}")
            if row is None:
                body += f" status={terminal} detail=0 rows={index}"
            if fields:
                body += " " + fields
            if change and req == change[0] and change[1] in body:
                body = body.replace(change[1], change[2])
            data = body.encode()
            records.append(data + b" *" + checksum(data) + b"\n")

        emit(0, "version", f"protocol=2 library=1.1.0 firmware={self.firmware} build={self.elf} target=esp32s3 last_req={watermark}")
        emit(1, "bus", "bus_hz=100000 authorized_mask=8")
        emit(2, "jobs", "state=FREE token=null kind=null read_kind=null op_status=null")
        emit(3, "bind")
        emit(4, "caps", f"offset={support} addressed_reset={support} eeprom_words={4-support} trace=1 clock_us=1 "
             f"retained_temp=0 general_call_reset={int(reset)} alert_response={int(not reset)}")
        emit(5, "xfer", counts(0))
        emit(6, "identity", f"ptr=15 reg=DEVICE_ID raw={identity} counts=null at=101 cleared=0 trust=UNKNOWN "
             "generation=0 startup_proven=0 compatible=1 " +
             ("group=TMP117_LIKE revision=0" if support else "group=TMP116 revision=null"))
        emit(7, "xfer", counts(1))
        detail = "null" if transfer == "null" else "0"
        fields = f"participants=75 transfer_status={transfer} transfer_detail={detail}"
        if reset:
            issued = int(transfer not in ("null", "I2C_NOT_STARTED"))
            fields += f" attempted={issued} aggregate_ack={int(transfer == 'OK')}"
            emit(8, action, fields, terminal=status)
            emit(9, "xfer", counts(1, calls=issued))
        else:
            callbacks = len(raw) + int(not received and transfer != "null")
            for i, byte in enumerate(raw):
                ok = int(i < callbacks - 1 or transfer == "OK")
                emit(8, action, f"raw={byte} responder={byte >> 1} high={byte & 1} listed={int(byte >> 1 == 75)} "
                     f"transfer_ok={ok} pin_effect=UNSPECIFIED", row=i)
            fields += f" capacity={capacity} callbacks={callbacks} last_received={received} stop={stop}"
            emit(8, action, fields, terminal=status)
            emit(9, "xfer", counts(1, receives=callbacks if attempts is None else attempts))

        changed = {"grant": self.original, "review": path, "image": self.args.image, "inventory": hil.INVENTORY}
        class Port(FakePort):
            def read(self, size):
                chunk = super().read(size)
                if withdrawal in changed and b" req=7 cmd=xfer " in chunk:
                    changed[withdrawal].write_bytes(b"withdrawn")
                return chunk

        port = Port(records)
        def open_fake(args):
            if withdrawal == "bootstrap":
                self.original.write_bytes(b"withdrawn")
            return port

        with patch.object(hil.subprocess, "run", return_value=SimpleNamespace(stdout=self.firmware)), \
                patch.object(hil.secrets, "randbelow", return_value=54), patch.object(hil, "open_port", open_fake), \
                contextlib.redirect_stdout(io.StringIO()) as out:
            rc = hil.main(argv + ["--grant-interpretation", str(path)])
        result = json.loads(out.getvalue())
        self.assertEqual(rc, expected, result)
        summary = json.loads(Path(result["summary"]).read_text())
        self.assertEqual(summary["suites"], {action: summary["physical"]})
        frames = [line.split(b" *")[0].decode().split()[3:] for line in port.frames.splitlines()]
        self.assertEqual(sum(f[0] == action for f in frames), int(sent))
        if sent:
            command = [action, "75", *([] if reset else [str(capacity)]), "exclusive", "confirm-" + action]
            self.assertEqual(frames[3], ["bind", model, "75"])
            self.assertEqual(frames[6:], [["identity"], ["xfer"], command, ["xfer"]])
        if withdrawal == "bootstrap":
            self.assertFalse(frames)
        return summary.get("segment")

    def test_broadcast(self):
        for model in hil.MODELS:
            self.assertEqual(self.replay(RESET, model=model)["attempts"], 1)
        for status, transfer, attempts in (("OPERATION_TIMEOUT", "OK", 1), ("I2C_ERROR", "I2C_ERROR", 1),
                                           ("I2C_NOT_STARTED", "I2C_NOT_STARTED", 0), ("EEPROM_UNSAFE", "null", 0)):
            evidence = self.replay(RESET, transfer=transfer, status=status, expected=1)
            self.assertEqual(evidence["verdict"], "FAIL")
            self.assertEqual(evidence["attempts"], attempts)

    def test_existing_binding(self):
        self.replay(RESET, model="TMP116N", boot_model="TMP116N", watermark=9)
        self.replay(RESET, model="TMP119", boot_model="TMP117N", watermark=9, expected=1, sent=False)
        self.replay(RESET, model="TMP119", boot_model="TMP119", watermark=9,
                    change=(2, "model=TMP119", "model=TMP117"), expected=1, sent=False)
        self.replay(RESET, watermark=9, cached=4375, expected=1, sent=False)

    def test_request_headroom(self):
        self.replay(RESET, watermark=4294967286)
        self.replay(RESET, watermark=4294967287, expected=1, sent=False)
        self.replay(SCAN, change=(0, "seq=2 ", "seq=18446744073709551604 "), expected=1, sent=False)

    def test_scan(self):
        for model in hil.MODELS:
            result = self.replay(SCAN, model=model, raw=[151], stop="INDETERMINATE", transfer="I2C_ERROR",
                                 status="I2C_ERROR", expected=3)
            self.assertEqual(result["reply"]["rows"][0]["raw"], "151")
            self.assertEqual(result["attempts"], 2)
        for capacity in range(1, 6):
            self.replay(SCAN, stop="ADDRESS_NACK", transfer="I2C_NACK_ADDR", capacity=capacity)
        self.replay(SCAN, raw=[150], received=1, capacity=1, stop="WORK_LIMIT", status="WORK_LIMIT", expected=3)
        self.replay(SCAN, raw=[150, 151], received=1, stop="REPEATED_ADDRESS", status="WORK_LIMIT", expected=3)
        self.replay(SCAN, raw=[151], received=1, stop="DEADLINE", status="OPERATION_TIMEOUT", expected=3)
        failed = self.replay(SCAN, raw=[151], received=1, stop="INDETERMINATE", transfer="I2C_ERROR",
                             status="I2C_ERROR", expected=3)
        self.assertEqual(failed["reply"]["rows"][0]["transfer_ok"], "0")
        self.assertEqual(failed["attempts"], 1)
        self.replay(SCAN, raw=[151], stop="INDETERMINATE", status="I2C_TIMEOUT", transfer="I2C_TIMEOUT",
                    attempts=1, expected=3)
        self.replay(SCAN, stop="REFUSED", status="EEPROM_UNSAFE", transfer="null", expected=1)
        foreign = self.replay(SCAN, raw=[145], stop="ADDRESS_NACK", transfer="I2C_NACK_ADDR", expected=1)
        self.assertEqual(foreign["reply"]["rows"][0]["listed"], "0")

    def test_withdrawal(self):
        for action in (SCAN, RESET):
            for source in ("bootstrap", "grant", "review", "image"):
                self.replay(action, withdrawal=source, expected=2, sent=False)
        self.replay(SCAN, withdrawal="inventory", expected=2, sent=False)

    def test_explicit_denial_before_dispatch(self):
        direct = hil.run_direct

        async def deny(session, args, result, verify):
            grants = iter((True, True, False))
            return await direct(session, args, result, lambda: next(grants))

        with patch.object(hil, "run_direct", deny):
            self.replay(RESET, expected=1, sent=False)

    def test_bad_evidence(self):
        for change in ((2, " kind=null", " kind=PROGRAM"), (2, "read_kind=null", "read_kind=LATEST"),
                       (2, "op_status=null", "op_status=OK"),
                       (4, "retained_temp=0", "retained_temp=0 program_reset=1"),
                       (6, "detail=0", "detail=4375"), (6, "trust=UNKNOWN", "trust=VERIFIED"),
                       (6, "raw=279", "raw=4375"),
                       (6, "revision=0", "revision=1"), (6, "compatible=1", "compatible=0"),
                       (6, "generation=0", "generation=1"), (6, "startup_proven=0", "startup_proven=1")):
            for action in (SCAN, RESET):
                with self.subTest(change=change, action=action):
                    reply = dict(stop="ADDRESS_NACK", transfer="I2C_NACK_ADDR") if action == SCAN else {}
                    self.replay(action, change=change, expected=1, sent=False, **reply)
        for change in ((0, "esp32s3", "esp32s2"), (1, "authorized_mask=8", "authorized_mask=9"),
                       (2, "FREE", "ACTIVE"), (3, "id=null", "id=279"), (4, "alert_response=1", "alert_response=0"),
                       (4, "general_call_reset=0", "general_call_reset=1"), (5, "saturated=0", "saturated=1"),
                       (5, "alert_responses=0", "alert_responses=4294967291"),
                       (7, "reads=1", "reads=2"), (7, "alert_responses=0", "alert_responses=1"),
                       (8, "participants=75", "participants=72"), (8, "high=1", "high=0"),
                       (8, "ADDRESS_NACK", "INDETERMINATE"), (8, "callbacks=2", "callbacks=1"),
                       (9, "mux_writes=0", "mux_writes=1"), (9, "alert_responses=2", "alert_responses=1"),
                       (9, "data_writes=0", "data_writes=1"), (9, "retained_reads=0", "retained_reads=1")):
            with self.subTest(change=change):
                self.replay(SCAN, raw=[151], stop="ADDRESS_NACK", transfer="I2C_NACK_ADDR",
                            change=change, expected=1, sent=change[0] >= 8)
        for change in ((5, "general_calls=0", "general_calls=4294967294"), (8, "attempted=1", "attempted=0"),
                       (8, "aggregate_ack=1", "aggregate_ack=0"), (9, "general_calls=1", "general_calls=0")):
            self.replay(RESET, change=change, expected=1, sent=change[0] >= 8)


if __name__ == "__main__":
    unittest.main()
