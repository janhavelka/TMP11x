"""Host-only tests of the serial gate, byte journal and acquisition evidence."""

import asyncio
import contextlib
from hashlib import sha256
import io
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
from types import SimpleNamespace

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import hil_tmp11x_serial as hil
from hil_tmp11x_protocol import checksum


FIELDS = {"fixture": "s2 fixture", "port": "COM17", "model": "TMP117", "address": "0x48",
          "route": "direct", "peers": "none", "campaigns": "observe"}
ADOPT = "continuous 0 1 0 0 alert low threshold unmanaged".split()
SHUTDOWN = ["shutdown", *ADOPT[1:]]
SCRATCH = ["3", "42330", "acknowledge-traceability-loss"]
SCRATCH_SCOPE = {**FIELDS, "campaigns": "observe,volatile,traceability-loss", "exclusive": "yes",
                 "physical_unit": "device-17", "scratch_write": "3 42330"}
WITNESS = "witnessed-reload same-target stable-power exclusive no-writes".split()
MARKER = ["--campaign", "reset-marker", "--power-on-image", *WITNESS]
MARKER_SCOPE = {**FIELDS, "exclusive": "yes", "physical_unit": "device-17",
                "campaigns": "observe,volatile,addressed-reset,volatile-reset-marker"}
DEFAULTS = "15 continuous 2 1 0 0 alert low threshold 0".split()


def grant(fields):
    return "\n".join(f"{key}={value}" for key, value in fields.items()).encode()


class FakePort:
    def __init__(self, chunks):
        self.chunks = list(chunks)
        self.frames = bytearray()
        self.closed = False

    def write(self, data):
        count = min(3, len(data))
        self.frames.extend(data[:count])
        return count

    def read(self, size):
        return self.chunks.pop(0) if self.chunks else b""

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.closed = True


class SerialSetup(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)
        self.original = self.root / "scope"
        self.original.write_bytes(grant(FIELDS))
        image = self.root / "app.bin"
        self.handoff = self.root / "docs" / "firmware-cli-handoff.md"
        self.handoff.parent.mkdir()
        (self.handoff.parent / "cli-protocol.md").write_text("test protocol")
        self.firmware = "a" * 40
        self.elf = "b" * 64
        payload = bytearray(256)
        payload[0], payload[12], payload[23] = 0xe9, 2, 1
        payload[32:36] = bytes.fromhex("3254cdab")
        payload[0xb0:0xd0] = bytes.fromhex(self.elf)
        payload.extend(self.firmware.encode() + b"\0route_may_clear\0ready_at_admission\0write_attempts\0")
        self.payload = payload
        image.write_bytes(payload + sha256(payload).digest())
        self.handoff.write_text("test firmware handoff")
        inventory = self.root / "docs" / "accepted-images.json"
        inventory.write_text(json.dumps([{
            "source": self.firmware, "backend": "Arduino", "target": "esp32s2", "profile": "default",
            "protocol": 1, "address_mask": 1, "bus_hz": 100000, "route_classes": ["observe", "volatile-cycle"],
            "elf_sha256": self.elf, "bin_sha256": hil.digest(image),
        }]))
        # A failed mock session can publish a transcript even before the first reply.
        fixture_paths = patch.multiple(hil, ROOT=self.root, HANDOFF=self.handoff, INVENTORY=inventory)
        fixture_paths.start()
        self.addCleanup(fixture_paths.stop)
        self.argv = ["serial", "--grant", str(self.original), "--fixture", FIELDS["fixture"], "--port", "COM17",
                     "--baud", "115200", "--model", "TMP117", "--address", "0x48", "--route", "direct",
                     "--peers", "none", "--package", "WSON", "--supply", "3.3 V", "--add0", "GND",
                     "--alert", "open", "--bus-hz", "100000", "--library", "1.1.0", "--firmware", self.firmware,
                     "--build", self.elf, "--target", "esp32s2", "--image", str(image), "--timeout", "2",
                     "--output", str(self.root / "raw")]
        self.args = hil.parser().parse_args(self.argv)

    def with_options(self, *options):
        argv = self.argv.copy()
        for flag in options:
            if flag.startswith("--") and flag in argv:
                # The default serial arguments are all flag/value pairs.
                index = argv.index(flag)
                del argv[index:index + 2]
        return [*argv, *options]

    def install_v2(self, *classes):
        routes = ["observe", *classes]
        payload = self.payload + b"unique-id\0adopt\0power-on-image\0compare-defaults\0cycle\0oneshot\0"
        payload.extend(b"trigger-only\0reset\0reset-unverified\0read-retained\0")
        payload.extend(b"trace-ready\0trace-page\0trace-release\0max_separation_us\0")
        target, profile, mask = "esp32s2", "default", 1
        if "retained-temp" in routes:
            target, profile, mask = "esp32s3", "retained", 8
            payload[12] = 9
        if "scratch-write" in routes:
            target, profile, mask = "esp32s3", "dedicated", 8
            payload[12] = 9
            payload.extend(b"scratch-write\0scratch_write\0SHADOW RAW acknowledge-traceability-loss\0")
        for variant, command in (("broadcast", "general-call-reset"), ("ara", "alert-response")):
            if command in routes:
                target, profile, mask = "esp32s3", variant, 8
                payload[12] = 9
                payload.extend(b"75\0general_calls\0alert_responses\0general_call_reset\0alert_response\0")
                limit = "CAPACITY " if variant == "ara" else ""
                payload.extend(f"PARTICIPANTS {limit}exclusive confirm-{command}\0".encode())
        tag = f"TMP11X-CLI:2:Arduino:{target}:{profile}:{mask}:100000:"
        payload.extend(tag.encode() + ",".join(sorted(routes)).encode() + b"\0")
        self.args.image.write_bytes(payload + sha256(payload).digest())
        row, = json.loads(hil.INVENTORY.read_text())
        row.update(protocol=2, target=target, profile=profile, address_mask=mask,
                   route_classes=routes, bin_sha256=hil.digest(self.args.image))
        hil.INVENTORY.write_text(json.dumps([row]))


class SerialTests(SerialSetup):
    def test_conflicting_selections_fail_before_grant_or_port(self):
        scratch = ["--scratch-write", "3", "42330", "acknowledge-traceability-loss"]
        conflicts = [
            ["--campaign", "reset-marker", "--campaign", "reset"],
            ["--campaign", "reset", "--campaign=reset-marker"],
            ["--protocol", "2", "--protocol=1"],
            [*scratch, *scratch],
            ["--campaign", "mode", "--repeat", "2", "--repeat", "1"],
        ]
        with patch.object(hil, "open_port") as opened, patch.object(hil, "grant_bytes") as grant:
            for mode in ("serial", "dry-run"):
                for options in conflicts:
                    with self.subTest(mode=mode, options=options), contextlib.redirect_stdout(io.StringIO()) as out:
                        self.assertEqual(hil.main([mode, *self.argv[1:], *options]), 2)
                        self.assertIn("duplicate", json.loads(out.getvalue())["reason"])
                for model in ("TMP116", "TMP116N"):
                    args = [mode, *self.argv[1:]]
                    args[args.index("--model") + 1] = model
                    for names in ("offset", "mode,offset"):
                        with self.subTest(mode=mode, model=model, names=names), contextlib.redirect_stdout(io.StringIO()) as out:
                            self.assertEqual(hil.main([*args, "--bind", "--campaign", names]), 2)
                            self.assertIn("no hardware offset", json.loads(out.getvalue())["reason"])
            grant.assert_not_called()
            opened.assert_not_called()

    def test_finite_selections_match_before_planning_or_dispatch(self):
        invalid = [
            ["--soak-ready", "1"], ["--soak-interval-ms", "0"], ["--soak-interval-ms", "2147483648"],
            ["--soak-window", "0"], ["--soak-window", "65536"], ["--soak-poll-ms", "-1"],
            ["--soak-poll-ms", "1001"], ["--soak-snapshot-s", "0.5"], ["--repeat", "0"],
            ["--poll-ready", "--soak-ready", "1", "--soak-snapshot-s", "1e308"],
            ["--repeat", "2"], ["--campaign", "mode", "--repeat", "1001"], ["--baud", "0"],
            ["--bus-hz", "0"], ["--bus-hz", "400001"], ["--timeout", "0"],
            ["--expect-absent", "--campaign", "jobs"], ["--expect-absent", "--soak-watch", "1"],
            ["--reboot-recovery"], ["--reboot-command", "reset"], ["--reboot-recovery", "--reboot-command", " "],
        ]
        for flag in ("--timeout", "--soak-poll-ms", "--soak-snapshot-s"):
            invalid.extend([[flag, value] for value in ("nan", "inf")])
        for flag in ("--soak-watch", "--soak-oneshot", "--soak-ready"):
            prefix = ["--poll-ready"] if flag == "--soak-ready" else []
            invalid.extend([[*prefix, flag, count] for count in ("0", "-1", "1000001")])
        with patch.object(hil, "open_port") as opened, patch.object(hil, "grant_bytes") as read_grant:
            for options in invalid:
                with self.subTest(options=options):
                    errors = []
                    for argv in (["dry-run", "--model", "TMP117", *options], self.with_options(*options)):
                        with contextlib.redirect_stdout(io.StringIO()) as out:
                            self.assertEqual(hil.main(argv), 2)
                        errors.append(json.loads(out.getvalue()))
                    self.assertEqual(errors[0], errors[1])
                    self.assertEqual(errors[0]["physical"], "BLOCKED")
            for count, window, interval, poll in (("1", "1", "1", "0"), ("1000000", "65535", "2147483647", "1000")):
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(hil.main(["dry-run", "--soak-ready", count, "--poll-ready", "--soak-watch", count,
                                               "--soak-window", window, "--soak-interval-ms", interval,
                                               "--soak-poll-ms", poll, "--campaign", "mode", "--repeat", "1000"]), 0)
            read_grant.assert_not_called()
            opened.assert_not_called()

    def test_dry_run_uses_requested_or_admitted_protocol(self):
        with patch.object(hil, "open_port") as opened:
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(["dry-run"]), 0)
            unresolved = json.loads(out.getvalue())
            self.assertIn("unresolved", unresolved["protocol"])
            self.assertIn("eeprom (v1) or unique-id (v2)", unresolved["commands"])
            for version in (1, 2):
                if version == 2:
                    self.install_v2()
                for options in (["--protocol", str(version)], self.argv[1:]):
                    with contextlib.redirect_stdout(io.StringIO()) as out:
                        self.assertEqual(hil.main(["dry-run", *options]), 0)
                    plan = json.loads(out.getvalue())
                    self.assertEqual(plan["required_protocol"], version)
                    self.assertEqual(plan["commands"], hil.observation_commands(version))
                    self.assertIn("eeprom" if version == 1 else "unique-id", plan["commands"])
                for mode in ("dry-run", "serial"):
                    with contextlib.redirect_stdout(io.StringIO()) as out:
                        self.assertEqual(hil.main([mode, *self.argv[1:], "--protocol", str(3 - version)]), 2)
                    self.assertIn("protocol", json.loads(out.getvalue())["reason"])
            for extra in (["--protocol", "1", "--model", "TMP117", "--adopt", *ADOPT],
                          ["--image", str(self.args.image)], self.with_options("--build", "f" * 64)[1:]):
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(hil.main(["dry-run", *extra]), 2)
            self.args.image.unlink()
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(hil.main(["dry-run", *self.argv[1:]]), 2)
            opened.assert_not_called()

    def test_cold_bind_requires_explicit_grant_and_v2_image(self):
        argv = [*self.argv, "--bind"]
        args = hil.parser().parse_args(argv)
        scope = dict(FIELDS, campaigns="observe,bind", exclusive="yes")
        self.original.write_bytes(grant(scope))
        with patch.object(hil, "open_port") as opened:
            for mode in ("dry-run", "serial"):
                with contextlib.redirect_stdout(io.StringIO()) as out:
                    self.assertEqual(hil.main([mode, *argv[1:]]), 2)
                self.assertIn("protocol 2", json.loads(out.getvalue())["reason"])
            self.install_v2()
            self.assertEqual(hil.accepted_image(args)["protocol"], 2)
            for change in (dict(campaigns="observe"), dict(campaigns="bind"), dict(exclusive="no"),
                           dict(model="TMP117M"), dict(address=73)):
                self.original.write_bytes(grant(dict(scope, **change)))
                with self.subTest(change=change), contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(hil.main(argv), 2)
            prose = b"Exclusively bind the specified target and observe only."
            review = dict(grant_sha256=sha256(prose).hexdigest(), note="simulated cold binding",
                          scope=dict(FIELDS, exclusive=True), bus_hz=100000, poll_ready=False, trial_cycle=None)
            with self.assertRaises(hil.Blocked):
                hil.check_grant(prose, args, json.dumps(review).encode())
            hil.check_grant(prose, args, json.dumps(dict(review, bind=True)).encode())
            for options in (["--model", "TMP117"], ["--address", "72"], ["--model", "TMP117", "--address", "74"],
                            [*self.argv[1:], "--protocol", "1"], [*self.argv[1:], "--bind"],
                            [*self.argv[1:], "--restore-baseline", "f" * 64],
                            [*self.argv[1:], "--reboot-recovery", "--reboot-command", "reset"],
                            [*self.argv[1:], "--segment-action", "alert-response"]):
                with self.subTest(options=options), contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(hil.main(["dry-run", "--bind", *options]), 2)
            opened.assert_not_called()

    def test_v2_image_intersections_before_open(self):
        self.original.write_bytes(grant({**FIELDS, "exclusive": "yes",
                                         "campaigns": "observe,volatile,volatile-cycle,addressed-reset"}))
        self.install_v2()
        for options in ([], ["--adopt", *ADOPT], ["--power-on-image", *WITNESS]):
            self.assertEqual(hil.accepted_image(hil.parser().parse_args(self.argv + options))["protocol"], 2)
        with patch.object(hil, "open_port") as opened:
            for options, missing, other in (
                    (["--adopt", *ADOPT, "--retained-temp"], "retained-temp", ["trigger-only"]),
                    (["--adopt", *SHUTDOWN, "--trigger-only", "quiescent"], "trigger-only", ["volatile-cycle"]),
                    (["--reset-unverified"], "addressed-reset", ["volatile-cycle"]),
                    (["--campaign", "reset"], "addressed-reset", ["volatile-cycle"]),
                    (["--campaign", "reset"], "volatile-cycle", ["addressed-reset"]),
                    (["--trial-cycle", "2"], "volatile-cycle", ["trigger-only"])):
                with self.subTest(options=options, missing=missing):
                    self.install_v2(*other)
                    with contextlib.redirect_stdout(io.StringIO()) as out:
                        self.assertEqual(hil.main(self.argv + options), 2)
                    self.assertIn(missing, json.loads(out.getvalue())["reason"])
                    self.install_v2(*other, missing)
                    args = hil.parser().parse_args(self.argv + options)
                    if missing == "retained-temp":
                        args.target, args.address, args.add0 = "esp32s3", 0x4B, "SCL"
                    row = hil.accepted_image(args)
                    self.assertIn(missing, row["route_classes"])
            self.install_v2("volatile-cycle")
            self.args.trace_sweep = "guarded"
            with self.assertRaises(hil.TraceUnavailable):
                hil.accepted_image(self.args)
            self.install_v2("trace")
            with self.assertRaisesRegex(hil.Blocked, "volatile-cycle"):
                hil.accepted_image(self.args)
            self.args.trace_sweep = "bind-only"
            hil.accepted_image(self.args)
            opened.assert_not_called()

    def test_exact_grant_or_visible_message(self):
        for raw in (grant(FIELDS), json.dumps({**FIELDS, "address": 72, "campaigns": ["observe"]}).encode()):
            hil.check_grant(hil.grant_bytes("-", io.BytesIO(raw)), self.args)
        for key in FIELDS:
            with self.subTest(key=key):
                with self.assertRaises(hil.Blocked):
                    hil.check_grant(grant({**FIELDS, key: "different"}), self.args)
        for raw in (grant(FIELDS) + b"\nport=COM17", grant(FIELDS) + b"\nDo not use this bench.",
                    grant({**FIELDS, "exclude": "TMP117"}), b"the prior agent approved it"):
            with self.assertRaises(hil.Blocked):
                hil.check_grant(raw, self.args)
        with self.assertRaises(hil.Blocked):
            hil.grant_bytes("-", io.BytesIO(b"x" * 65537))

    def test_explicit_volatile_scope(self):
        self.args.trial_cycle = 0
        with self.assertRaises(hil.Blocked):
            hil.check_grant(grant(FIELDS), self.args)
        fields = {**FIELDS, "campaigns": "observe,volatile-cycle"}
        with self.assertRaises(hil.Blocked):
            hil.check_grant(grant(fields), self.args)
        hil.check_grant(grant({**fields, "exclusive": "yes"}), self.args)

    def test_power_on_scope_and_image_refusals(self):
        options = ["--power-on-image", *WITNESS, "--compare-defaults", *DEFAULTS]
        args = hil.parser().parse_args(self.argv + options)
        scope = {**FIELDS, "exclusive": "yes"}
        for encode in (grant, lambda fields: json.dumps(fields).encode()):
            hil.check_grant(encode(scope), args)
            for narrow in (FIELDS, {**scope, "campaigns": "power-cycle"}):
                with self.assertRaises(hil.Blocked):
                    hil.check_grant(encode(narrow), args)
        prose = b"Exclusive observation of the same freshly reloaded sensor. Compare the selected defaults."
        review = {"grant_sha256": sha256(prose).hexdigest(), "note": "100 kHz direct, read-only",
                  "scope": scope, "bus_hz": 100000, "poll_ready": False, "trial_cycle": None,
                  "power_on_image": WITNESS, "compare_defaults": DEFAULTS}
        hil.check_grant(prose, args, json.dumps(review).encode())
        for original, change in ((prose + b" Changed.", {}), (prose, {"power_on_image": WITNESS[:-1]}),
                                 (prose, {"compare_defaults": ["7", *ADOPT]}), (prose, {"scope": FIELDS})):
            with self.assertRaises(hil.Blocked):
                hil.check_grant(original, args, json.dumps({**review, **change}).encode())
        self.original.write_bytes(grant(scope))
        with patch.object(hil, "open_port") as opened:
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(self.argv + options), 2)
            self.assertIn("protocol 2 observation image", json.loads(out.getvalue())["reason"])
            dry = ["dry-run", "--model", "TMP117"]
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(dry + options), 0)
            commands = json.loads(out.getvalue())["commands"]
            self.assertEqual([cmd.split()[0] for cmd in commands],
                             ["version", "bus", "xfer", "power-on-image", "xfer", "compare-defaults", "xfer"])
            for other in (["--trial-cycle", "1"], ["--poll-ready"], ["--expect-absent"], ["--adopt", *ADOPT]):
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(hil.main(dry + options + other), 2)
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(hil.main(dry + options[6:]), 2)
                self.assertEqual(hil.main(dry + options[:-1] + ["unmanaged"]), 2)
                self.assertEqual(hil.main(["dry-run", "--model", "TMP116N", *options]), 2)
            opened.assert_not_called()

    def test_comparator_plan_describes_the_live_comparison(self):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(hil.main(["dry-run", "--model", "TMP117", "--campaign", "reset"]), 0)
        plan = " ".join(json.loads(out.getvalue())["campaigns"]["reset"])
        self.assertIn("DIRTY trust to pass", plan)
        self.assertIn("restore only with consistent evidence", plan)
        self.assertNotIn("reload", plan)

    def test_addressed_reset_intersection(self):
        scope = {**FIELDS, "exclusive": "yes", "campaigns": "observe,volatile,addressed-reset"}
        prose = b"Exclusive volatile access to the direct TMP117 fixture. Observe and issue an addressed reset."
        for options, selection in ((["--reset-unverified"], {"reset_unverified": True}),
                                   (["--campaign", "reset"], {"campaign": ["reset"]})):
            args = hil.parser().parse_args(self.argv + options)
            self.assertTrue(hil.mutating(args))
            for encode in (grant, lambda fields: json.dumps(fields).encode()):
                hil.check_grant(encode(scope), args)
                for change in ({"exclusive": "no"}, {"campaigns": "observe,volatile"},
                               {"campaigns": "volatile,addressed-reset"}, {"campaigns": "observe,addressed-reset"},
                               {"campaigns": "observe,volatile-reset,addressed-reset"},
                               {"campaigns": "observe,volatile,volatile-reset"}):
                    with self.assertRaises(hil.Blocked):
                        hil.check_grant(encode({**scope, **change}), args)
            review = {"grant_sha256": sha256(prose).hexdigest(), "scope": scope, "note": "100 kHz direct",
                      "bus_hz": 100000, "poll_ready": False, "trial_cycle": None}
            with self.assertRaises(hil.Blocked):
                hil.check_grant(prose, args, json.dumps(review).encode())
            review.update(selection)
            hil.check_grant(prose, args, json.dumps(review).encode())
            for source, change in ((prose + b" Changed.", {}), (prose, {"reset_unverified": 1}),
                                   (prose, {"scope": {**scope, "campaigns": "observe,volatile"}})):
                with self.assertRaises(hil.Blocked):
                    hil.check_grant(source, args, json.dumps({**review, **change}).encode())
            with self.assertRaisesRegex(ValueError, "addressed-reset"):
                hil.check_image_routes(args, {"protocol": 2, "route_classes": ["observe", "volatile-cycle"]})
            with self.assertRaises(ValueError):
                hil.check_image_routes(args, {"protocol": 2, "route_classes": ["addressed-reset"]})
            if args.campaign:
                self.assertEqual(hil.accepted_image(args)["protocol"], 1)
            else:
                with self.assertRaisesRegex(hil.Blocked, "protocol 2"):
                    hil.accepted_image(args)

    def test_reset_marker_requires_witness_unit_and_named_permission(self):
        argv = [*self.argv, "--physical-unit", "device-17", *MARKER]
        args = hil.parser().parse_args(argv)
        with patch.object(hil, "open_port") as opened:
            for model in ("TMP117", "TMP117M", "TMP117N", "TMP119"):
                with contextlib.redirect_stdout(io.StringIO()) as out:
                    self.assertEqual(hil.main(["dry-run", "--model", model, *MARKER]), 0)
                plan = json.loads(out.getvalue())
                self.assertEqual(plan["required_protocol"], 2)
                self.assertEqual(plan["commands"][2:5], ["xfer", "power-on-image " + " ".join(WITNESS), "xfer"])
                self.assertIn("unique-id", plan["commands"])
                self.assertEqual(list(plan["campaigns"]), ["reset-marker"])
            for model in ("TMP116", "TMP116N"):
                with contextlib.redirect_stdout(io.StringIO()) as out:
                    self.assertEqual(hil.main(["dry-run", "--model", model, *MARKER]), 2)
                self.assertIn("no addressed reset", json.loads(out.getvalue())["reason"])
            for selection in (MARKER[:2], [*MARKER[:-1], "writes"], [*MARKER, "--protocol", "1"],
                              ["--campaign", "reset", *MARKER],
                              [*MARKER, "--compare-defaults", *DEFAULTS], [*MARKER, "--reset-unverified"],
                              [*MARKER, "--trial-cycle", "0"], [*MARKER, "--adopt", *ADOPT],
                              [*MARKER, "--soak-oneshot", "1"], [*MARKER, "--soak-watch", "1"],
                              [*MARKER, "--poll-ready"], [*MARKER, "--repeat", "2"],
                              ["--campaign", "reset-marker,reset", "--power-on-image", *WITNESS]):
                with self.subTest(selection=selection), contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(hil.main(["dry-run", "--model", "TMP117", *selection]), 2)
            for encode in (grant, lambda fields: json.dumps(fields).encode()):
                hil.check_grant(encode(MARKER_SCOPE), args)
                for missing in MARKER_SCOPE["campaigns"].split(","):
                    kept = [name for name in MARKER_SCOPE["campaigns"].split(",") if name != missing]
                    with self.subTest(missing=missing), self.assertRaises(hil.Blocked):
                        hil.check_grant(encode(dict(MARKER_SCOPE, campaigns=",".join(kept))), args)
                for change in (dict(exclusive="no"), dict(physical_unit="another"), dict(model="TMP117M")):
                    with self.assertRaises(hil.Blocked):
                        hil.check_grant(encode(dict(MARKER_SCOPE, **change)), args)
            prose = b"Simulated unit device-17. Exclusive volatile THIGH marker and addressed reset."
            review = dict(grant_sha256=sha256(prose).hexdigest(), note="simulated owner witness",
                          scope=dict(MARKER_SCOPE, campaigns="observe,volatile,addressed-reset"),
                          bus_hz=100000, poll_ready=False, trial_cycle=None, campaign=["reset-marker"],
                          power_on_image=WITNESS, physical_unit="device-17")
            hil.check_grant(prose, args, json.dumps(review).encode())
            for change in (dict(campaign=["reset"]), dict(power_on_image=WITNESS[:-1]), dict(physical_unit="device-19")):
                with self.assertRaises(hil.Blocked):
                    hil.check_grant(prose, args, json.dumps(dict(review, **change)).encode())
            self.original.write_bytes(grant(MARKER_SCOPE))
            for classes, reason in ((None, "protocol 2"), (["volatile-cycle"], "addressed-reset"),
                                    (["addressed-reset"], "volatile-cycle")):
                if classes:
                    self.install_v2(*classes)
                with contextlib.redirect_stdout(io.StringIO()) as out:
                    self.assertEqual(hil.main(argv), 2)
                self.assertIn(reason, json.loads(out.getvalue())["reason"])
            self.install_v2("volatile-cycle", "addressed-reset")
            self.assertEqual(hil.accepted_image(args)["protocol"], 2)
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(self.argv + MARKER), 2)
            self.assertIn("--physical-unit", json.loads(out.getvalue())["reason"])
            with patch.object(hil.restoration, "outstanding", return_value=[(self.root, {"baseline_sha256": "open"})]), \
                    contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(argv), 2)
            self.assertIn("outstanding restoration", json.loads(out.getvalue())["reason"])
            opened.assert_not_called()

    def test_reset_unverified_selection(self):
        self.original.write_bytes(grant({**FIELDS, "exclusive": "yes", "campaigns": "observe,volatile,addressed-reset"}))
        with patch.object(hil, "open_port") as opened:
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(self.argv + ["--reset-unverified"]), 2)
            self.assertIn("protocol 2", json.loads(out.getvalue())["reason"])
            dry = ["dry-run", "--reset-unverified", "--model", "TMP117"]
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(dry), 0)
            plan = json.loads(out.getvalue())
            self.assertEqual(plan["commands"][-4:], ["reset-unverified", "xfer", "health", "settings"])
            self.assertEqual(plan["required_protocol"], 2)
            for extra in (["--adopt", *ADOPT], ["--campaign", "reset"], ["--trial-cycle", "1"],
                          ["--poll-ready"], ["--model", "TMP116"], ["--model", "TMP116N"],
                          ["--power-on-image", *WITNESS], ["--repeat", "2"], ["--soak-watch", "1"]):
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(hil.main(dry + extra), 2)
            self.install_v2("addressed-reset")
            with contextlib.redirect_stdout(io.StringIO()), \
                    patch.object(hil.restoration, "outstanding", return_value=[(self.root, {"baseline_sha256": "open"})]):
                self.assertEqual(hil.main(self.argv + ["--reset-unverified"]), 2)
            opened.assert_not_called()

    def test_scratch_scope(self):
        argv = self.argv + ["--physical-unit", "device-17", "--scratch-write", *SCRATCH]
        args = hil.parser().parse_args(argv)
        prose = b"One exclusive TMP117 device-17 observation and volatile scratch of word 3 to 42330, traceability loss allowed."
        review = dict(grant_sha256=sha256(prose).hexdigest(), note="one scratch word", bus_hz=100000,
                      physical_unit="device-17", scratch_write=SCRATCH, poll_ready=False, trial_cycle=None)
        for change in ({}, {"campaigns": "observe,volatile"}, {"campaigns": "observe,traceability-loss,volatile-cycle"},
                       {"campaigns": "volatile,traceability-loss"}, {"exclusive": "no"}, {"scratch_write": "2 42330"},
                       {"scratch_write": "3 0"}, {"scratch_write": ""}, {"physical_unit": "device-18"},
                       {"physical_unit": None}, {"physical_unit": ""}):
            scope = {**SCRATCH_SCOPE, **change}
            for raw, manual in ((grant(scope), None), (json.dumps(scope).encode(), None),
                                (prose, json.dumps(dict(review, scope=scope)).encode())):
                if change:
                    with self.assertRaises(hil.Blocked):
                        hil.check_grant(raw, args, manual)
                else:
                    self.assertEqual(hil.check_grant(raw, args, manual)["scope"]["scratch_write"], "3 42330")
        for source, change in ((prose + b" Changed", {}), (prose, {"scratch_write": None}),
                               (prose, {"physical_unit": "other-unit"}),
                               (prose, {"scratch_write": ["3", "0", SCRATCH[2]]}),
                               (prose, {"scratch_write": [3, 42330, SCRATCH[2]]})):
            with self.assertRaises(hil.Blocked):
                hil.check_grant(source, args, json.dumps({**review, **change, "scope": SCRATCH_SCOPE}).encode())

        self.original.write_bytes(grant(SCRATCH_SCOPE))
        with patch.object(hil, "open_port") as opened, contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(hil.main(argv), 2)  # v1
            self.install_v2("volatile-cycle", "addressed-reset")
            self.assertEqual(hil.main(argv), 2)
            for extra in (["--trial-cycle", "0"], ["--repeat", "2"], ["--reset-unverified"],
                          ["--adopt", *ADOPT], ["--poll-ready"], ["--campaign", "jobs"]):
                self.assertEqual(hil.main(["dry-run", "--model", "TMP117", "--scratch-write", *SCRATCH, *extra]), 2)
            for index, raw, ack in (("4", "0", SCRATCH[2]), ("1", "65536", SCRATCH[2]), ("3", "0", "yes"),
                                    ("01", "0", SCRATCH[2]), ("1", "01", SCRATCH[2])):
                self.assertEqual(hil.main(["dry-run", "--model", "TMP117", "--scratch-write", index, raw, ack]), 2)
            opened.assert_not_called()

    def test_scratch_replay(self):
        self.install_v2("scratch-write", "traceability-loss")
        argv = self.argv + ["--physical-unit", "device-17", "--scratch-write", *SCRATCH]
        argv[argv.index("esp32s2")] = "esp32s3"
        argv[argv.index("0x48")] = "0x4B"
        argv[argv.index("GND")] = "SCL"
        stored = Path(__file__).with_name("cli") / "scratch.golden"
        lines = [line.rsplit(" *", 1)[0] for line in stored.read_text().splitlines()]
        bootstrap = lines[1].replace("req=1 ", "req=55 ").replace("last_req=1", "last_req=0")
        prose = b"Exclusive volatile scratch for device-17 with observation, traceability loss and one word only."
        review = self.root / "review.json"
        scope = dict(SCRATCH_SCOPE, address=75)
        app = self.args.image.read_bytes()
        # Record sequence after the bootstrap replaces the announcement.
        changes = {"no-cap": (5, "scratch_write=1", "scratch_write=0"),
                   "program": (5, "scratch_write=1", "scratch_write=1 program=1"),
                   "program-reset": (5, "scratch_write=1", "scratch_write=1 program_reset=1"),
                   "broadcast": (5, "scratch_write=1", "scratch_write=1 general_call_reset=1"),
                   "segment": (5, "scratch_write=1", "scratch_write=1 alert_response=1"),
                   "retained": (5, "retained_temp=0", "retained_temp=1"),
                   "stale-job": (6, "op_status=null", "op_status=OK"),
                   "saturation": (7, "data_writes=0", "data_writes=4294967294"),
                   "busy": (9, "raw=0 at=102 unlocked=0 busy=0", "raw=16384 at=102 unlocked=0 busy=1"),
                   "writes": (14, "data_writes=0", "data_writes=1"),
                   "guard": (19, "raw=0 at=119 unlocked=0", "raw=32768 at=119 unlocked=1"),
                   "prefix": (16, "raw=4369", "raw=0"), "counts": (21, "reads=10", "reads=9"),
                   "callback": (20, "transfer_status=OK", "transfer_status=I2C_TIMEOUT"),
                   "lost-ack": (20, "status=OK", "status=I2C_TIMEOUT"),
                   "unchanged": (26, "raw=42330", "raw=17476"), "neighbor": (24, "raw=4369", "raw=1")}
        for fault, expected, sent in (("", 0, 1), ("original", 2, 0), ("review", 2, 0), ("image", 2, 0),
                                      ("program", 1, 0), ("segment", 1, 0), ("retained", 1, 0),
                                      ("program-reset", 1, 0), ("broadcast", 1, 0), ("stale-job", 1, 0),
                                      ("no-cap", 1, 0), ("saturation", 1, 0), ("busy", 1, 0), ("writes", 1, 0), ("guard", 1, 1),
                                      ("prefix", 1, 1), ("counts", 1, 1), ("callback", 1, 1),
                                      ("lost-ack", 1, 1), ("unchanged", 1, 1), ("neighbor", 1, 1)):
            self.args.image.write_bytes(app)
            self.original.write_bytes(prose)
            review.write_text(json.dumps(dict(grant_sha256=sha256(prose).hexdigest(), scope=scope, note="one word",
                                               bus_hz=100000, poll_ready=False, trial_cycle=None, scratch_write=SCRATCH,
                                               physical_unit="device-17")))
            records = []
            for i, line in enumerate([bootstrap, *lines[1:]], 2):
                body = line.replace("addr=72", "addr=75").replace("authorized_mask=1", "authorized_mask=8")
                body = body.replace("target=native", "target=esp32s3").replace("host-fixture", self.firmware)
                body = body.replace("scripted", self.elf)
                if fault in changes and (changes[fault][0] == i or (fault == "saturation" and i == 14)):
                    _, old, new = changes[fault]
                    self.assertIn(old, body)
                    body = body.replace(old, new)
                tokens = body.split()
                tokens[2] = "seq=" + str(i)
                raw = " ".join(tokens).encode()
                records.append(raw + b" *" + checksum(raw) + b"\n")

            changed = {"original": self.original, "review": review, "image": self.args.image}.get(fault)

            class Port(FakePort):
                def read(self, size):
                    chunk = super().read(size)
                    if changed and b" req=7 cmd=xfer " in chunk:
                        changed.write_bytes(b"withdrawn")
                    return chunk

            port = Port(records)
            with self.subTest(fault=fault), \
                    patch.object(hil.subprocess, "run", return_value=SimpleNamespace(stdout=self.firmware)), \
                    patch.object(hil.secrets, "randbelow", return_value=54), patch.object(hil, "open_port", return_value=port), \
                    contextlib.redirect_stdout(io.StringIO()) as out:
                rc = hil.main(argv + ["--grant-interpretation", str(review)])
                path = Path(json.loads(out.getvalue())["summary"])
                summary = json.loads(path.read_text())
                self.assertEqual(rc, expected, summary.get("error"))
                self.assertEqual(port.frames.count(b" scratch-write "), sent)
                if sent or changed:
                    saved = json.loads(path.with_name("scratch-preimage.json").read_text())
                    self.assertEqual(saved["fixture"]["physical_unit"], "device-17")
                    self.assertEqual(saved["preimage"]["rows"][-1]["raw"], "17476")
                    self.assertEqual(saved["before"]["data_writes"], "0")
                if fault in ("", "lost-ack", "unchanged", "neighbor"):
                    result = summary["scratch_write"]
                    self.assertIn("readback_match", result, summary.get("error"))
                    self.assertEqual(result["readback_match"], fault in ("", "lost-ack"))
                    self.assertEqual(result["ok"], not fault)
                    self.assertEqual(result["final"]["data_writes"], "1")
                    self.assertEqual(summary["restoration"], "NOT RUN")

    def test_reset_unverified_serial_replay(self):
        # Join the compiled golden boot with a random session-zero bootstrap before request 1.
        stored = Path(__file__).with_name("cli") / "reset-unverified.golden"
        lines = [line.rsplit(" *", 1)[0] for line in stored.read_text().splitlines()]
        bootstrap = lines[1].replace("req=1 ", "req=55 ").replace("last_req=1", "last_req=0")
        records = []
        for i, line in enumerate([bootstrap, *lines[1:15]], 2):
            tokens = line.split()
            tokens[2] = "seq=" + str(i)
            body = " ".join(tokens).replace("host-fixture", self.firmware).replace("scripted", self.elf)
            raw = body.replace("target=native", "target=esp32s2").encode()
            records.append(raw + b" *" + checksum(raw) + b"\n")
        self.install_v2("addressed-reset")
        prose = b"Exclusive TMP117 volatile and observe scope, one unverified addressed reset."
        review = self.root / "review.json"
        scope = {**FIELDS, "exclusive": True, "campaigns": ["observe", "volatile", "addressed-reset"]}
        for withdraw in (None, self.original, review, "fragment", self.args.image):
            self.original.write_bytes(prose)
            review.write_text(json.dumps({"grant_sha256": sha256(prose).hexdigest(), "scope": scope,
                                         "note": "one reset", "bus_hz": 100000, "reset_unverified": True,
                                         "poll_ready": False, "trial_cycle": None}))

            class Port(FakePort):
                def write(self, data):
                    count = super().write(data)
                    if withdraw == "fragment" and self.frames.endswith(b"Q2 37 10 "):
                        review.write_bytes(b"withdrawn")
                    return count

                def read(self, size):
                    chunk = super().read(size)
                    if isinstance(withdraw, Path) and b" req=9 cmd=xfer " in chunk:
                        withdraw.write_bytes(b"withdrawn")
                    return chunk

            port = Port(records)
            with patch.object(hil.subprocess, "run", return_value=SimpleNamespace(stdout=self.firmware)), \
                    patch.object(hil.secrets, "randbelow", return_value=54), patch.object(hil, "open_port", return_value=port), \
                    contextlib.redirect_stdout(io.StringIO()) as out:
                rc = hil.main(self.argv + ["--reset-unverified", "--grant-interpretation", str(review)])
            summary = json.loads(Path(json.loads(out.getvalue())["summary"]).read_text())
            self.assertEqual(rc, 2 if withdraw else 0, summary.get("error"))
            self.assertEqual(port.frames.count(b" reset-unverified "), int(not withdraw))
            if withdraw == "fragment":
                self.assertTrue(port.frames.endswith(b"Q2 37 10 "))
            self.assertEqual(summary["suites"], {"reset-unverified": "BLOCKED" if withdraw else "PASS"})
            if not withdraw:
                self.assertEqual(summary["reset_unverified"]["issue"]["command_word"], "1026")
                self.assertEqual(summary["counts"]["requests_sent"], 14)
                self.assertEqual(summary["restoration"], "NOT RUN")

    def test_trigger_only_permissions_and_preflight(self):
        options = ["--trigger-only", "quiescent", "--adopt", *SHUTDOWN]
        args = hil.parser().parse_args(self.argv + options)
        self.assertTrue(hil.mutating(args))
        scope = {**FIELDS, "exclusive": "yes", "campaigns": "observe,volatile"}
        for encode in (grant, lambda fields: json.dumps(fields).encode()):
            hil.check_grant(encode(scope), args)
            for change in ({"exclusive": "no"}, {"campaigns": "observe"}, {"campaigns": "volatile"},
                           {"campaigns": "observe,volatile-cycle"}, {"campaigns": "observe,volatile-soak"}):
                with self.assertRaises(hil.Blocked):
                    hil.check_grant(encode({**scope, **change}), args)
        prose = b"Isolated fixture. Adopt shutdown and trigger once with exclusive access."
        review = {"grant_sha256": sha256(prose).hexdigest(), "note": "100 kHz direct",
                  "scope": scope, "bus_hz": 100000, "poll_ready": False, "trial_cycle": None, "adopt": SHUTDOWN}
        with self.assertRaisesRegex(hil.Blocked, "trigger_only"):
            hil.check_grant(prose, args, json.dumps(review).encode())
        review["trigger_only"] = "quiescent"
        hil.check_grant(prose, args, json.dumps(review).encode())
        for source, change in ((prose + b" Changed.", {}), (prose, {"trigger_only": True}),
                               (prose, {"adopt": ADOPT}), (prose, {"scope": {**scope, "campaigns": "observe"}})):
            with self.assertRaises(hil.Blocked):
                hil.check_grant(source, args, json.dumps({**review, **change}).encode())
        self.original.write_bytes(grant(scope))
        with patch.object(hil, "open_port") as opened:
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(self.argv + options), 2)
            self.assertIn("protocol 2", json.loads(out.getvalue())["reason"])
            dry = ["dry-run", "--model", "TMP117"]
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(dry + options), 0)
            plan = json.loads(out.getvalue())
            self.assertEqual(plan["commands"][-4:], ["trigger-only", "xfer", "config", "xfer"])
            self.assertEqual(plan["required_protocol"], 2)
            for selection in (options[:2], options[:3] + ADOPT, options + ["--retained-temp"],
                              options + ["--trial-cycle", "1"], options + ["--poll-ready"]):
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(hil.main(dry + selection), 2)
            opened.assert_not_called()

    def test_retained_temp_permissions_and_preflight(self):
        options = ["--retained-temp", "--adopt", *ADOPT]
        args = hil.parser().parse_args(self.argv + options)
        scope = {**FIELDS, "exclusive": "yes"}
        for encode in (grant, lambda fields: json.dumps(fields).encode()):
            hil.check_grant(encode(scope), args)
            for narrow in (FIELDS, {**scope, "campaigns": "volatile"}):
                with self.assertRaises(hil.Blocked):
                    hil.check_grant(encode(narrow), args)
        prose = b"Exclusive observation with adoption and retained TEMP."
        review = {"grant_sha256": sha256(prose).hexdigest(), "note": "100 kHz direct",
                  "scope": scope, "bus_hz": 100000, "poll_ready": False, "trial_cycle": None, "adopt": ADOPT}
        with self.assertRaisesRegex(hil.Blocked, "retained_temp"):
            hil.check_grant(prose, args, json.dumps(review).encode())
        review["retained_temp"] = True
        hil.check_grant(prose, args, json.dumps(review).encode())
        for original, change in ((prose + b" Changed.", {}), (prose, {"retained_temp": 1}),
                                 (prose, {"retained_temp": False}), (prose, {"scope": FIELDS})):
            with self.assertRaises(hil.Blocked):
                hil.check_grant(original, args, json.dumps({**review, **change}).encode())
        self.original.write_bytes(grant(scope))
        with patch.object(hil, "open_port") as opened:
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(self.argv + options), 2)
            self.assertIn("protocol 2 observation image", json.loads(out.getvalue())["reason"])
            dry = ["dry-run", "--model", "TMP117"]
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(dry + options), 0)
            self.assertEqual(json.loads(out.getvalue())["commands"], hil.observation_commands(2, ADOPT, True))
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(hil.main(dry + ["--retained-temp"]), 2)
            opened.assert_not_called()

    def test_adoption_grant_and_v1_refusal(self):
        self.args.adopt = ADOPT
        prose = b"Observe and adopt this profile on the isolated s2 fixture, TMP117 COM17 at 0x48."
        review = {"grant_sha256": sha256(prose).hexdigest(), "note": "100 kHz direct, adoption only",
                  "scope": FIELDS, "bus_hz": 100000, "poll_ready": False, "trial_cycle": None}
        for raw in (grant(FIELDS), json.dumps(FIELDS).encode()):
            hil.check_grant(raw, self.args)
        with self.assertRaisesRegex(hil.Blocked, "adopt"):
            hil.check_grant(prose, self.args, json.dumps(review).encode())
        review["adopt"] = ADOPT
        hil.check_grant(prose, self.args, json.dumps(review).encode())
        for source, selection in ((prose + b" Changed.", ADOPT), (prose, [*ADOPT[:-1], "0"])):
            with self.assertRaises(hil.Blocked):
                hil.check_grant(source, self.args, json.dumps({**review, "adopt": selection}).encode())
        with patch.object(hil, "open_port") as opened:
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(self.argv + ["--adopt", *ADOPT]), 2)
            self.assertIn("protocol 2 observation image", json.loads(out.getvalue())["reason"])
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(["dry-run", "--model", "TMP117", "--adopt", *ADOPT]), 0)
            self.assertEqual(json.loads(out.getvalue())["commands"], hil.observation_commands(2, ADOPT))
            for other in (["--trial-cycle", "1"], ["--poll-ready"], ["--expect-absent"]):
                with contextlib.redirect_stdout(io.StringIO()):
                    self.assertEqual(hil.main(["dry-run", "--model", "TMP117", "--adopt", *ADOPT, *other]), 2)
            opened.assert_not_called()

    def test_prose_review_is_bound_to_original_and_selected_campaign(self):
        prose = b"Only observe the TMP117 on the isolated s2 fixture. Use COM17 at 0x48. No changes."
        review = {"grant_sha256": sha256(prose).hexdigest(), "note": "100 kHz direct read-only campaign",
                  "scope": FIELDS, "bus_hz": 100000, "poll_ready": False, "trial_cycle": None}
        def check(source, interpreted):
            return hil.check_grant(source, self.args, json.dumps(interpreted).encode())
        self.assertEqual(check(prose, review)["method"], "reviewed-prose")
        for annotated in (b"[Bench scope]\n" + prose, prose + b"\nSCL=100000 Hz is the only allowed rate."):
            self.assertEqual(check(annotated, {**review, "grant_sha256": sha256(annotated).hexdigest()})["scope"],
                             check(prose, review)["scope"])
        for source, changed in (
            (b"trace_plan=bind-only\n" + prose, {**review, "grant_sha256": sha256(b"trace_plan=bind-only\n" + prose).hexdigest()}),
            (prose + b" Stop.", review),
            (prose, {**review, "bus_hz": 400000}),
            (prose, {**review, "poll_ready": True}),
            (prose, {**review, "scope": {**FIELDS, "port": "COM3"}}),
            (prose, {**review, "note": ""}),
        ):
            with self.subTest(changed=changed), self.assertRaises(hil.Blocked):
                check(source, changed)
        for structured in (grant(FIELDS), json.dumps(FIELDS).encode(), json.dumps([FIELDS]).encode(),
                           b"[Bench scope]\n" + grant(FIELDS), grant(FIELDS) + b"\nOnly read identity."):
            with self.assertRaisesRegex(hil.Blocked, "cannot override"):
                check(structured, {**review, "grant_sha256": sha256(structured).hexdigest()})
        self.args.trial_cycle = 2
        with self.assertRaisesRegex(hil.Blocked, "exclusive fixture scope"):
            check(prose, {**review, "trial_cycle": 2})

    def test_excessive_json_nesting_blocks_before_open(self):
        nested = b'{"value":' + b"[" * 11000 + b"]" * 11000 + b"}"
        review = self.root / "review.json"
        review.write_bytes(nested)
        with patch.object(hil, "open_port") as open_port:
            for original, options in ((nested, []), (b"Observe this fixture.", ["--grant-interpretation", str(review)])):
                self.original.write_bytes(original)
                with contextlib.redirect_stdout(io.StringIO()) as out:
                    self.assertEqual(hil.main(self.argv + options), 2)
                self.assertEqual(json.loads(out.getvalue())["physical"], "BLOCKED")
            open_port.assert_not_called()

    def test_prose_grant_rechecked_before_port_open(self):
        prose = b"Observe the isolated s2 fixture at COM17, direct TMP117 at 0x48."
        self.original.write_bytes(prose)
        review = self.root / "review.json"
        review.write_text(json.dumps({"grant_sha256": sha256(prose).hexdigest(), "note": "observe only",
                                     "scope": FIELDS, "bus_hz": 100000, "poll_ready": True, "trial_cycle": None}))
        def change_grant(args):
            image = hil.match_image(args, hil.INVENTORY)
            self.original.write_bytes(prose + b" Withdrawn.")
            return image
        with patch.object(hil, "accepted_image", change_grant), patch.object(hil, "open_port") as open_port, \
                patch.object(hil.subprocess, "run", return_value=SimpleNamespace(stdout=self.firmware)), \
                contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(hil.main(self.argv + ["--poll-ready", "--grant-interpretation", str(review)]), 2)
        open_port.assert_not_called()
        path = Path(json.loads(out.getvalue())["summary"])
        summary = json.loads(path.read_text())
        self.assertEqual(summary["grant_sha256"], sha256(prose).hexdigest())
        self.assertEqual(summary["grant_interpretation"]["method"], "reviewed-prose")
        self.assertTrue(summary["grant_interpretation"]["poll_ready"])
        self.assertIn("changed", summary["error"])

    def test_withdrawn_observation_review_blocks_port_open(self):
        prose = b"Observe the isolated fixture."
        self.original.write_bytes(prose)
        review = self.root / "review.json"
        review.write_text(json.dumps({"grant_sha256": sha256(prose).hexdigest(), "note": "observe only",
                                     "scope": FIELDS, "bus_hz": 100000, "poll_ready": False, "trial_cycle": None}))

        def withdraw(args):
            image = hil.match_image(args, hil.INVENTORY)
            review.write_bytes(b"withdrawn")
            return image

        with patch.object(hil, "accepted_image", withdraw), patch.object(hil, "open_port") as opening, \
                patch.object(hil.subprocess, "run", return_value=SimpleNamespace(stdout=self.firmware)), \
                contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(hil.main(self.argv + ["--grant-interpretation", str(review)]), 2)
        opening.assert_not_called()
        summary = json.loads(Path(json.loads(out.getvalue())["summary"]).read_text())
        self.assertIn("interpretation changed", summary["error"])

    def test_dry_run_and_denied_grants_never_open(self):
        with patch.object(hil, "open_port", side_effect=AssertionError), contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(hil.main(["dry-run"]), 0)
            plan = json.loads(out.getvalue())
            self.assertEqual(plan["physical"], "NOT RUN")
            self.assertIn("identity", plan["commands"])
            self.assertNotIn("discover", plan["commands"])
            with contextlib.redirect_stdout(io.StringIO()) as trial_out:
                self.assertEqual(hil.main(["dry-run", "--trial-cycle", "3"]), 0)
            steps = " ".join(json.loads(trial_out.getvalue())["volatile_steps"])
            for term in ("baseline.json", "begin", "cycle 3", "cycle <original>", "end", "read back"):
                self.assertIn(term, steps)
            self.assertEqual(hil.main(["serial"]), 2)
            self.original.unlink()
            self.assertEqual(hil.main(self.argv), 2)
            self.original.write_bytes(grant({**FIELDS, "port": "COM18"}))
            self.assertEqual(hil.main(self.argv), 2)
            self.original.write_bytes(grant(FIELDS))
            self.assertEqual(hil.main(self.argv + ["--trial-cycle", "0"]), 2)

    def test_image_selection_and_hash(self):
        with patch.object(hil, "HANDOFF", self.handoff):
            image = hil.accepted_image(self.args)
            self.assertEqual((image["source"], image["address_mask"]), (self.firmware, 1))
            for name, value in (("firmware", "unknown"), ("target", "native"), ("build", "scripted"), ("address", 73)):
                with patch.object(self.args, name, value), self.assertRaises(hil.Blocked):
                    hil.accepted_image(self.args)
            self.args.image.write_bytes(b"different firmware")
            with self.assertRaises(hil.Blocked):
                hil.accepted_image(self.args)

    def test_missing_dependency(self):
        with patch.dict(sys.modules, {"serial": None}), self.assertRaisesRegex(hil.Blocked, "optional pyserial"):
            hil.open_port(self.args)

    def test_noise_and_short_writes_are_retrievable(self):
        prose = b"Observe the TMP117 on the isolated s2 fixture, COM17, direct bus at 100 kHz and address 0x48."
        self.original.write_bytes(prose)
        review = self.root / "review.json"
        review.write_text(json.dumps({"grant_sha256": sha256(prose).hexdigest(), "scope": FIELDS,
                                     "note": "Register reads only", "bus_hz": 100000,
                                     "poll_ready": False, "trial_cycle": None}))
        port = FakePort([b"noise", b" PASS\n"])
        revision = type("Revision", (), {"stdout": "a" * 40})()
        with patch.object(hil.subprocess, "run", return_value=revision), patch.object(hil, "open_port", return_value=port), \
                contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(hil.main(self.argv + ["--grant-interpretation", str(review)]), 1)
        self.assertTrue(port.closed)
        path = Path(json.loads(out.getvalue())["summary"])
        summary = json.loads(path.read_text())
        self.assertEqual(summary["physical"], "FAIL")
        self.assertEqual(summary["counts"]["requests_sent"], 1)
        self.assertEqual(summary["grant_sha256"], sha256(self.original.read_bytes()).hexdigest())
        self.assertEqual(summary["grant_interpretation"]["method"], "reviewed-prose")
        self.assertEqual(summary["grant_interpretation"]["note"], "Register reads only")
        manifest_path, = self.root.glob("docs/hil/*/*/manifest.json")
        manifest = json.loads(manifest_path.read_text())
        self.assertEqual(manifest["sha256"]["summary.json"], hil.digest(path))
        raw = manifest_path.parent / "transcript.jsonl"
        self.assertEqual(manifest["sha256"]["transcript.jsonl"], hil.digest(raw))
        records = [json.loads(line) for line in raw.read_text().splitlines()]
        def contents(direction):
            return b"".join(bytes.fromhex(r["hex"]) for r in records if r["dir"] == direction)
        self.assertEqual(contents("tx"), port.frames)
        self.assertEqual(contents("tx"), contents("tx_intent"))
        self.assertEqual(contents("rx"), b"noise PASS\n")
        self.assertRegex(contents("tx"), rb"^Q1 0 [1-9][0-9]* version \*[0-9a-f]{8}\n$")

    def test_partial_read_retained_on_timeout(self):
        transcript = io.StringIO()
        wire = hil.SerialWire(FakePort([b"half a line"]), transcript)
        async def run():
            with self.assertRaises(asyncio.TimeoutError):
                await asyncio.wait_for(wire.readline(), .03)
        asyncio.run(run())
        self.assertEqual(wire.lines, 0)
        self.assertEqual(bytes.fromhex(json.loads(transcript.getvalue())["hex"]), b"half a line")

    def test_deadline_between_serial_writes_preserves_incomplete_frame(self):
        port = FakePort([])
        transcript = io.StringIO()
        wire = hil.SerialWire(port, transcript)

        async def run():
            loop = asyncio.get_running_loop()
            clock = loop.time
            elapsed = 0

            def slow_write(data):
                nonlocal elapsed
                count = len(data) if port.frames else len(data) - 1
                port.frames.extend(data[:count])
                elapsed += self.args.timeout
                return count

            with patch.object(port, "write", slow_write), patch.object(loop, "time", lambda: clock() + elapsed):
                with self.assertRaises(asyncio.TimeoutError):
                    await hil.run_session(self.args, wire, {"image": hil.accepted_image(self.args)}, self.root, lambda: None)

        asyncio.run(run())
        intent, accepted = (json.loads(line) for line in transcript.getvalue().splitlines())
        frame = bytes.fromhex(intent["hex"])
        self.assertEqual((intent["dir"], accepted["dir"]), ("tx_intent", "tx"))
        self.assertTrue(frame.endswith(b"\n"))
        self.assertEqual(bytes.fromhex(accepted["hex"]), frame[:-1])
        self.assertEqual(port.frames, frame[:-1])
        self.assertEqual(wire.requests, 0)

    def test_operator_interrupt_archives_partial_acquisition(self):
        self.original.write_bytes(grant({**FIELDS, "campaigns": "observe,volatile-cycle", "exclusive": "yes"}))
        for during_trial in (False, True):
            port = FakePort([])

            def interrupted(args, wire, summary, run, verify_scope, **options):
                wire.record("rx", b"partial")
                summary["active_suite"] = "observe"
                if during_trial:
                    summary["active_suite"] = "volatile-cycle"
                    summary["suites"]["observe"] = summary["primary"] = "PASS"
                    hil.write_json(run / "baseline.json", {"cycle": 2})
                raise KeyboardInterrupt

            with self.subTest(during_trial=during_trial), patch.object(hil, "run_session", interrupted), \
                    patch.object(hil, "open_port", return_value=port), \
                    patch.object(hil.subprocess, "run", return_value=SimpleNamespace(stdout="a" * 40)), \
                    contextlib.redirect_stdout(io.StringIO()) as output:
                self.assertEqual(hil.main(self.argv + ["--trial-cycle", "3"]), 1)
                self.assertTrue(port.closed)
                path = Path(json.loads(output.getvalue())["summary"])
                summary = json.loads(path.read_text())
                self.assertEqual((summary["physical"], summary["primary"]), ("FAIL", "FAIL"))
                self.assertEqual(summary["restoration"], "BLOCKED" if during_trial else "NOT RUN")
                self.assertEqual(summary["suites"]["observe"], "PASS" if during_trial else "FAIL")
                self.assertEqual(summary["suites"]["volatile-cycle"], "FAIL" if during_trial else "NOT RUN")
                archive = self.root / "docs/hil" / path.parent.parent.name / path.parent.name
                hashes = json.loads((archive / "manifest.json").read_text())["sha256"]
                self.assertEqual(hashes["summary.json"], hil.digest(path))
                self.assertEqual(hashes["transcript.jsonl"], hil.digest(path.with_name("transcript.jsonl")))
                self.assertEqual("baseline.json" in hashes, during_trial)

        # A later operator selecting a different acquisition disk still encounters the legacy preimage.
        with patch.object(hil, "open_port") as open_port, \
                contextlib.redirect_stdout(io.StringIO()) as output:
            self.assertEqual(hil.main(self.with_options("--trial-cycle", "3", "--output", str(self.root / "other"))), 2)
        open_port.assert_not_called()
        self.assertIn("outstanding restoration", output.getvalue())

    def test_interrupted_repeat_is_held_even_without_summary_or_manifest(self):
        baseline = {"hardware": {"cycle": 2}, "desired": {"cycle": 2}, "initialized": 1, "trust": "VERIFIED"}
        unit = {name: getattr(self.args, name) for name in hil.restoration.UNIT_FIELDS}
        archive = self.root / "docs/hil"
        directory = archive / "2026-12-10-unit" / "123456-test"
        disposition = hil.restoration.Disposition(directory / hil.restoration.DISPOSITION, unit, 1)
        disposition.begin("volatile-avg", 1, baseline, 10)
        disposition.finish({"restoration": "PASS", "restoration_readback": baseline})
        disposition.begin("volatile-avg", 2, baseline, 24)
        pending = hil.restoration.outstanding(archive, self.root / "other", unit, "unit")
        self.assertEqual(len(pending), 1)
        self.assertEqual((pending[0][1]["iteration"], pending[0][1]["data_writes"]), (2, 24))
        with self.assertRaisesRegex(ValueError, "differs"):
            disposition.finish({"restoration": "PASS", "restoration_readback": {**baseline, "initialized": 0}})
        self.assertEqual(1, len(hil.restoration.outstanding(archive, self.root / "other", unit, "unit")))
        disposition.finish({"restoration": "PASS", "restoration_readback": baseline})
        self.assertEqual(hil.restoration.outstanding(archive, self.root / "other", unit, "unit"), [])

    def test_held_restoration_requires_the_exact_review_and_exclusive_class(self):
        self.args.restore_baseline = "a" * 64
        prose = b"Restore the original cycle from this acquisition only on the exclusive fixture."
        review = {"scope": {**FIELDS, "campaigns": ["observe", "volatile-restore"], "exclusive": True},
                  "note": "Restore only the captured cycle", "grant_sha256": sha256(prose).hexdigest(),
                  "bus_hz": 100000, "poll_ready": False, "trial_cycle": None, "restore_baseline": "a" * 64}
        hil.check_grant(prose, self.args, json.dumps(review).encode())
        for altered in ({**review, "restore_baseline": "b" * 64},
                        {**review, "scope": {**review["scope"], "campaigns": ["observe", "volatile"]}},
                        {**review, "scope": {**review["scope"], "exclusive": False}}):
            with self.assertRaises(hil.Blocked):
                hil.check_grant(prose, self.args, json.dumps(altered).encode())
        with self.assertRaises(hil.Blocked):
            hil.check_grant(json.dumps(review["scope"]).encode(), self.args)

    def test_reviewed_witness_must_be_later_published_and_for_this_unit(self):
        archive = self.root / "docs/hil"
        directory = archive / "2026-12-10-unit" / "123456-test"
        directory.mkdir(parents=True)
        readback = {"hardware": {}, "desired": {}, "trust": "UNKNOWN", "initialized": 0,
                    "dump": [{"reg": "EEPROM1", "raw": "100"}]}
        unit = {name: getattr(self.args, name) for name in hil.restoration.UNIT_FIELDS}
        record = {"unit": unit, "opened_utc": "2026-12-10T01:00:00+00:00", "baseline": readback}
        path = directory / "summary.json"
        hil.write_json(path, {"utc": "2026-12-10T02:00:00+00:00", "fixture": unit, "trial": {
            "restoration": "PASS", "restoration_readback": readback}})
        sha = hil.digest(path)
        with self.assertRaises(ValueError):
            hil.restoration.verify_witness(archive, sha, record)
        hil.write_json(directory / "manifest.json", {"sha256": {"summary.json": sha}})
        hil.restoration.verify_witness(archive, sha, record)
        for changed in ({"opened_utc": "2026-12-10T03:00:00+00:00"}, {"unit": {**unit, "port": "COM18"}},
                        {"baseline": {**readback, "initialized": 1}},
                        {"baseline": {**readback, "dump": [{"reg": "EEPROM1", "raw": "101"}]}}):
            with self.assertRaises(ValueError):
                hil.restoration.verify_witness(archive, sha, {**record, **changed})

    def test_restore_dry_run_lists_real_preflight_commands(self):
        prefix = ["version (bootstrap)", "bus", "identity",
                  "version", "bus", "xfer", "identity", "xfer",
                  "dump", "settings", "health", "xfer"]
        base = ["dry-run", "--protocol", "2", "--model", "TMP117", "--address", "0x4B",
                "--restore-baseline", "a" * 64]
        with patch.object(hil, "open_port") as opened:
            for extra in ([], ["--restore-witness", "b" * 64]):
                with contextlib.redirect_stdout(io.StringIO()) as out:
                    self.assertEqual(hil.main(base + extra), 0)
                plan = json.loads(out.getvalue())
                self.assertEqual(plan["commands"], prefix)
                self.assertEqual(plan["physical"], "NOT RUN")
            opened.assert_not_called()

    def test_explicit_restoration_publishes_close_next_to_held_preimage(self):
        baseline = {"hardware": {}, "desired": {}, "initialized": 0, "trust": "UNKNOWN"}
        unit = {name: getattr(self.args, name) for name in hil.restoration.UNIT_FIELDS}
        archive = self.root / "docs/hil"
        directory = archive / "2026-12-10-unit" / "123456-test"
        disposition = hil.restoration.Disposition(directory / hil.restoration.DISPOSITION, unit, 1)
        disposition.begin("volatile-cycle", 1, baseline, 5)
        sha = disposition.record["baseline_sha256"]
        prose = b"Restore only the saved cycle under exclusive control on COM17."
        self.original.write_bytes(prose)
        review = self.root / "review.json"
        hil.write_json(review, {"scope": {**FIELDS, "campaigns": ["observe", "volatile-restore"], "exclusive": True},
                                "note": "restore the original cycle", "grant_sha256": sha256(prose).hexdigest(),
                                "bus_hz": 100000, "poll_ready": False, "trial_cycle": None, "restore_baseline": sha})
        outcome = {"restoration": "PASS", "restoration_readback": baseline, "restore_steps": [],
                   "writes_before": 5, "writes_after": 5}
        class Connected:
            session = 10
            async def connect(self, bootstrap_id): pass
            async def observe(self, command):
                return SimpleNamespace(terminal={"status": "OK", "bus_hz": "100000", "authorized_mask": "1"})
        with patch.object(hil.subprocess, "run", return_value=SimpleNamespace(stdout="f" * 40)), \
                patch.object(hil, "open_port", return_value=FakePort([])), \
                patch("hil_tmp11x_runner.ObservationSession", return_value=Connected()), \
                patch.object(hil.restoration, "restore", return_value=outcome), \
                contextlib.redirect_stdout(io.StringIO()):
            self.assertEqual(hil.main(self.argv + ["--restore-baseline", sha, "--grant-interpretation", str(review)]), 0)
        close = json.loads((directory / f"restored-{sha}.json").read_bytes())
        self.assertEqual((close["readback"], close["interpretation_sha256"]), (baseline, hil.digest(review)))
        self.assertEqual(hil.restoration.outstanding(archive, self.root / "other", unit, "unit"), [])

    def observation_replay(self, mask=1, suffix=b"", trial_cycle=None, poll_ready=False, soak_ready=None,
                           bus_hz=100000, verify_scope=lambda: None, campaign=None, repeat=1, trace_caps=None,
                           protocol=1, adopt=None, power_on=False, retained=None, trigger=False,
                           marker=False, extra_reads=0, bind=False):
        stored = Path(__file__).with_name("cli") / "campaign.golden"
        records = [line.rsplit(" *", 1)[0].split() for line in stored.read_text().splitlines()]
        bootstrap = records[1].copy()
        bootstrap[3] = "req=55"
        bootstrap[-1] = "last_req=0"
        bus = records[2][:13] + ["bus_hz=100000", f"authorized_mask={mask}"]
        bus[2:5] = ["seq=3", "req=1", "cmd=bus"]
        if marker:
            # Insert the three power-on requests before the observation baseline on this boot.
            scan = stored.with_name("power-on-image.golden").read_text().splitlines()[1:13]
            prefix = [line.rsplit(" *", 1)[0].split() for line in scan]
            for row in prefix:
                if "reg=CONFIG" in row:
                    row[row.index("raw=256")] = "raw=0"
                if "reg=OFFSET" in row:
                    row[row.index("raw=0")] = "raw=13107"
                    row[row.index("counts=0")] = "counts=13107"
            for row in records[1:]:
                row[2] = "seq=" + str(int(row[2][4:]) + len(prefix))
                row[3] = "req=" + str(int(row[3][4:]) + 3)
                row[9] = "id=279"
                for i, token in enumerate(row):
                    key, _, value = token.partition("=")
                    if key in ("reads", "pointer_writes"):
                        row[i] = f"{key}={int(value) + 9 + extra_reads}"
                    elif key == "startup_proven":
                        row[i] = "startup_proven=1"
            records[1][-1] = "last_req=5"
            records[1:1] = prefix
        elif power_on:
            scan = stored.with_name("power-on-image.golden").read_text().splitlines()[1:15]
            records[1:] = [line.rsplit(" *", 1)[0].split() for line in scan]
            comparison = next(row for row in records if "cmd=compare-defaults" in row)
            comparison[-3:] = ["image_req=3", "selected_fields=15", "matching_fields=15"]
        else:
            records[1][-1] = "last_req=2"
        for tokens in records[1:]:
            tokens[2] = "seq=" + str(int(tokens[2][4:]) + 2)
            tokens[3] = "req=" + str(int(tokens[3][4:]) + 1)
        if trace_caps is not None:
            caps = next(row for row in records if "cmd=caps" in row)
            caps[:] = [field for field in caps if not field.startswith(("trace=", "clock_us="))]
            caps.extend(trace_caps)
        def frame(tokens):
            if protocol == 2:
                if "cmd=xfer" in tokens and not any(t.startswith("retained_reads=") for t in tokens):
                    tokens = [*tokens, "retained_reads=0"]
                if "cmd=caps" in tokens and not any(t.startswith("retained_temp=") for t in tokens):
                    tokens = [*tokens, f"retained_temp={int(bool(retained))}"]
                if "cmd=config" in tokens:
                    tokens = [*tokens, "trigger_ready=0"]
                if trigger and "reg=CONFIG" in tokens:
                    tokens = ["raw=" + str(int(t[4:]) | 0x400) if t.startswith("raw=") else t for t in tokens]
                if "cmd=eeprom" in tokens:
                    tokens = ["cmd=unique-id" if t == "cmd=eeprom" else t for t in tokens]
                    if "type=end" in tokens:
                        tokens.append("provenance=UNKNOWN")
                tokens = ["R2", *("protocol=2" if t == "protocol=1" else t for t in tokens[1:])]
            body = " ".join(tokens).encode("ascii")
            return body + b" *" + checksum(body) + b"\n"
        args = SimpleNamespace(library="1.1.0", firmware="host-fixture", build="scripted", target="native",
                               model="TMP117", address=72, timeout=3, bus_hz=bus_hz,
                               trial_cycle=trial_cycle, poll_ready=poll_ready, soak_ready=soak_ready,
                               soak_snapshot_s=600.0, soak_poll_ms=None, campaign=campaign, repeat=repeat,
                               alert="open", adopt=adopt, trigger_only="quiescent" if trigger else None)
        if power_on:
            args.power_on_image, args.compare_defaults = WITNESS, DEFAULTS
        if marker:
            args.campaign, args.power_on_image, args.compare_defaults = ["reset-marker"], WITNESS, None
        if retained is not None:
            args.retained_temp = True
            caps = next(row for row in records if "cmd=caps" in row).copy()
            caps[2:4] = ["seq=4", "req=2"]
            caps[9] = "id=null"
            records[1][-1] = "last_req=3"
            for tokens in records[1:]:
                tokens[2] = "seq=" + str(int(tokens[2][4:]) + 1)
                tokens[3] = "req=" + str(int(tokens[3][4:]) + 1)
            records.insert(1, caps)
        prefix = []
        if bind:
            # The two-address image boots on 0x48. The requested BOM target is at 0x49.
            args.bind, args.model, args.address = True, "TMP117M", 73
            lines = stored.with_name("reset-unverified.golden").read_text().splitlines()
            boot = [line.rsplit(" *", 1)[0].split() for line in lines]
            prefix = [bus.copy(), boot[6], boot[4], boot[7], boot[7][:13], boot[7].copy()]
            prefix[4][4] = "cmd=bind"
            for i, row in enumerate(prefix):
                row[2:4] = [f"seq={i + 3}", f"req={i + 1}"]
            for row in (bus, *records[1:]):
                row[2:4] = ["seq=" + str(int(row[2][4:]) + 6), "req=" + str(int(row[3][4:]) + 6)]
            records[1][-1] = "last_req=8"
            for row in (*prefix[4:], bus, *records[1:]):
                row[7:9] = ["model=TMP117M", "addr=73"]
        data = b"".join(frame(t) for t in (records[0], bootstrap, *prefix, bus, *records[1:]))
        port = FakePort([bytes([b]) for b in data + suffix])
        wire = hil.SerialWire(port, io.StringIO())
        summary = {"physical": "NOT RUN", "suites": {}, "restoration": "NOT RUN",
                   "image": {"address_mask": 1, "protocol": protocol, "route_classes": ["observe"]}}
        if bind:
            summary["image"]["address_mask"] = 3
        if trial_cycle is not None or campaign:
            summary["image"]["route_classes"].append("volatile-cycle")
        if marker:
            summary["image"]["route_classes"].extend(("volatile-cycle", "addressed-reset"))
        if trace_caps is not None:
            args.trace_sweep = "guarded"
            args.trace_plan = {"cells": [{"limits": {"max_clock_us": 10}, "interval_us": 1000}]}
            summary["image"]["route_classes"] = ["observe", "volatile-cycle", "trace"]
        return port, summary, hil.run_session(args, wire, summary, self.root, verify_scope)

    def test_cold_bind_from_48_to_49_before_observation(self):
        with patch.object(hil.secrets, "randbelow", return_value=54):
            port, summary, run = self.observation_replay(protocol=2, mask=3, bind=True)
            self.assertTrue(asyncio.run(run))
            self.assertEqual(summary["suites"], {"bind": "PASS", "observe": "PASS"})
            for key, model, address in (("before", "TMP117", "72"), ("after", "TMP117M", "73")):
                record = summary["bind"][key]
                self.assertEqual((record["model"], record["addr"], record["id"]), (model, address, "null"))
                for field in ("reads", "pointer_writes", "retained_reads", "data_writes", "mux_writes"):
                    self.assertEqual(record[field], "0")
            with contextlib.redirect_stdout(io.StringIO()) as out:
                self.assertEqual(hil.main(["dry-run", "--model", "TMP117M", "--address", "73", "--bind"]), 0)
            plan = json.loads(out.getvalue())
            self.assertEqual(plan["bind_scope"], ["observe", "exclusive", "bind"])
            sent = [" ".join(line.decode().split()[3:-1]) for line in port.frames.splitlines()]
            self.assertEqual(sent[5], "bind TMP117M 73")
            self.assertEqual(["version (bootstrap)", *sent[1:]], plan["commands"])

    def test_cold_bind_refuses_used_boot_or_changed_scope_before_sensor_access(self):
        with patch.object(hil.secrets, "randbelow", return_value=54):
            for index, old, new in ((0, "model=TMP117", "model=TMP119"), (0, "addr=72", "addr=73"),
                                    (1, "id=null", "id=279"), (1, "last_req=0", "last_req=9"),
                                    (2, "authorized_mask=3", "authorized_mask=1"), (3, "state=FREE", "state=ACTIVE"),
                                    (4, "initialized=0", "initialized=1"), (4, "failures=0", "failures=1"),
                                    (5, "reads=0", "reads=1"), (5, "data_writes=0", "data_writes=1"),
                                    (6, "model=TMP117M", "model=TMP117"), (6, "addr=73", "addr=72"),
                                    (7, "data_writes=0", "data_writes=1")):
                port, _, run = self.observation_replay(protocol=2, mask=3, bind=True)
                lines = b"".join(port.chunks).splitlines(keepends=True)
                body = lines[index].rsplit(b" *", 1)[0]
                self.assertIn(old.encode(), body)
                body = body.replace(old.encode(), new.encode())
                lines[index] = body + b" *" + checksum(body) + b"\n"
                port.chunks = lines
                with self.subTest(index=index, new=new), self.assertRaises(hil.ProtocolError):
                    asyncio.run(run)
                self.assertEqual(b" bind " in port.frames, index >= 6)
                self.assertNotIn(b" identity ", port.frames)
            for at in range(4):
                approvals = iter([True] * at + [False])
                port, _, run = self.observation_replay(protocol=2, mask=3, bind=True, verify_scope=lambda: next(approvals))
                with self.assertRaisesRegex(hil.ProtocolError, "scope denied"):
                    asyncio.run(run)
                self.assertEqual(b" bind " in port.frames, at == 3)
                self.assertNotIn(b" identity ", port.frames)

    def test_reset_marker_only_after_a_fresh_continuous_witness(self):
        with patch.object(hil.secrets, "randbelow", return_value=54), \
                patch("hil_tmp11x_campaigns.run_campaign") as campaign:
            port, _, run = self.observation_replay(protocol=2, marker=True)
            # A single sensor read predating the witnessed capture invalidates this boot.
            lines = b"".join(port.chunks).splitlines(keepends=True)
            initial = lines[3].rsplit(b" *", 1)[0].replace(b"pointer_writes=0", b"pointer_writes=1")
            initial = initial.replace(b" reads=0", b" reads=1")
            lines[3] = initial + b" *" + checksum(initial) + b"\n"
            port.chunks = lines
            with self.assertRaisesRegex(hil.ProtocolError, "untouched"):
                asyncio.run(run)
            self.assertNotIn(b"power-on-image", port.frames)
            permissions = iter((True, False))
            port, _, run = self.observation_replay(protocol=2, marker=True, verify_scope=lambda: next(permissions))
            with self.assertRaisesRegex(hil.ProtocolError, "scope denied"):
                asyncio.run(run)
            self.assertIn(b"power-on-image", port.frames)
            self.assertNotIn(b" identity ", port.frames)
            port, _, run = self.observation_replay(protocol=2, marker=True, extra_reads=1)
            with self.assertRaisesRegex(hil.ProtocolError, "between power-on image"):
                asyncio.run(run)
            self.assertNotIn(b" reset ", port.frames)
            campaign.assert_not_called()
            for restoration in ("BLOCKED", "PASS"):
                campaign.return_value = {"primary": "PASS", "restoration": restoration}
                port, summary, run = self.observation_replay(protocol=2, marker=True)
                self.assertEqual(asyncio.run(run), restoration == "PASS")
                self.assertEqual(campaign.call_args.args[1], "reset-marker")
                fixture = campaign.call_args.kwargs["fixture"]
                self.assertTrue(fixture["power_on_image"].ok)
                self.assertEqual(fixture["power_on_image"].after_capture["reads"], "9")
                self.assertEqual(fixture["reset_image"]["high_counts"], 0)
                self.assertEqual(summary["suites"]["power-on-image"], "PASS")
                self.assertEqual(summary["suites"]["volatile-reset-marker"], "PASS" if restoration == "PASS" else "FAIL")
                commands = [line.split()[3] for line in port.frames.splitlines()]
                self.assertEqual(commands[:5], [b"version", b"bus", b"xfer", b"power-on-image", b"xfer"])
                self.assertEqual(commands.count(b"power-on-image"), 1)

    def test_power_on_standalone_replay_and_scope_rechecks(self):
        with patch.object(hil.secrets, "randbelow", return_value=54):
            port, summary, run = self.observation_replay(protocol=2, power_on=True)
            self.assertTrue(asyncio.run(run))
            self.assertEqual(summary["suites"], {"power-on-image": "PASS"})
            self.assertEqual(summary["power_on_image"]["comparison"]["matching_fields"], "15")
            self.assertEqual([frame.split()[3] for frame in port.frames.splitlines()],
                             [b"version", b"bus", b"xfer", b"power-on-image", b"xfer", b"compare-defaults", b"xfer"])
            for withdraw_at, forbidden in ((1, b"power-on-image"), (2, b"compare-defaults")):
                calls = []
                def withdraw():
                    calls.append(True)
                    if len(calls) == withdraw_at:
                        raise hil.Blocked("grant withdrawn")
                port, _, run = self.observation_replay(protocol=2, power_on=True, verify_scope=withdraw)
                with self.assertRaises(hil.Blocked):
                    asyncio.run(run)
                self.assertNotIn(forbidden, port.frames)
            for protocol, routes in ((1, ["observe"]), (2, ["volatile-cycle"])):
                port, summary, run = self.observation_replay(protocol=protocol, power_on=True)
                summary["image"]["route_classes"] = routes
                with self.assertRaises(hil.Blocked):
                    asyncio.run(run)
                self.assertFalse(port.frames)

    def test_adoption_observation_and_scope_recheck(self):
        def terminal(seq, req, cmd, fields):
            body = (f"R2 session=37 seq={seq} req={req} cmd={cmd} type=end index=0 model=TMP117 addr=72 id=279 "
                    f"status=OK detail=0 rows=0 {fields}").encode()
            return body + b" *" + checksum(body) + b"\n"
        def counts(n):
            return f"pointer_writes={n} data_writes=0 reads={n} retained_reads=0 mux_writes=0 saturated=0"
        before = terminal(33, 16, "xfer", counts(18))
        end = terminal(34, 17, "adopt", "config_raw=0 config_at=110 high_raw=0 high_at=111 low_raw=0 low_at=112 "
                       "offset_raw=13107 offset_at=113 failed_ptr=null observed_flags=0 possible_loss=0 live_match=1 "
                       "defaults_match=0 route_may_clear=57344 write_possible=0 write_attempts=0 profile_trust=VERIFIED")
        settings = terminal(36, 19, "settings", "trust=VERIFIED generation=1 verified_at=110 dirty_reason=0 affected=0 "
                            "verified_fields=0 mode=0 cycle=0 avg_code=0 alert_mode=0 polarity=0 pin=0 low_counts=0 "
                            "high_counts=0 managed_offset=null")
        with patch.object(hil.secrets, "randbelow", return_value=54):
            suffix = before + end + terminal(35, 18, "xfer", counts(24)) + settings
            port, summary, run = self.observation_replay(protocol=2, adopt=ADOPT, suffix=suffix)
            self.assertTrue(asyncio.run(run))
            self.assertEqual(summary["suites"], {"observe": "PASS", "adopt": "PASS"})
            sent = [" ".join(line.decode().split()[3:-1]) for line in port.frames.splitlines()]
            self.assertEqual(["version (bootstrap)", *sent[1:]], hil.observation_commands(2, ADOPT))
            def withdrawn():
                raise hil.Blocked("grant changed")
            port, summary, run = self.observation_replay(protocol=2, adopt=ADOPT, suffix=before, verify_scope=withdrawn)
            with self.assertRaisesRegex(hil.Blocked, "grant changed"):
                asyncio.run(run)
            self.assertNotIn(b" adopt ", port.frames)
            self.assertEqual(summary["suites"]["observe"], "PASS")
            for protocol, classes in ((1, ["observe"]), (2, ["volatile-cycle"])):
                port, summary, run = self.observation_replay(protocol=protocol, adopt=ADOPT)
                summary["image"]["route_classes"] = classes
                with self.assertRaises(hil.Blocked):
                    asyncio.run(run)
                self.assertFalse(port.frames)

    def test_trigger_only_replay_and_refusals(self):
        suffix = bytearray()
        stored = Path(__file__).with_name("cli") / "trigger-only.golden"
        for line in stored.read_text().splitlines()[1:16]:
            tokens = line.rsplit(" *", 1)[0].split()
            for i, t in enumerate(tokens):
                key, _, value = t.partition("=")
                if key in ("reads", "pointer_writes", "seq", "req", "last_req"):
                    shift = {"seq": 31, "req": 15, "last_req": 15}.get(key, 18)
                    tokens[i] = key + "=" + str(int(value) + shift)
                elif key == "id":
                    tokens[i] = "id=279"
            body = " ".join(tokens).encode()
            suffix.extend(body + b" *" + checksum(body) + b"\n")
        with patch.object(hil.secrets, "randbelow", return_value=54):
            for protocol, classes in ((1, ["observe", "trigger-only"]), (2, ["trigger-only"]),
                                      (2, ["observe", "volatile-cycle"])):
                port, summary, run = self.observation_replay(protocol=protocol, adopt=SHUTDOWN, trigger=True)
                summary["image"]["route_classes"] = classes
                with self.assertRaises(hil.Blocked):
                    asyncio.run(run)
                self.assertFalse(port.frames)
            for stop in (None, 3, 4):
                calls = 0
                def verify():
                    nonlocal calls
                    calls += 1
                    if calls == stop:
                        raise hil.Blocked("withdrawn")
                port, summary, run = self.observation_replay(protocol=2, adopt=SHUTDOWN, trigger=True,
                                                             suffix=suffix, verify_scope=verify)
                summary["image"]["route_classes"].append("trigger-only")
                if stop:
                    with self.assertRaisesRegex(hil.Blocked, "withdrawn"):
                        asyncio.run(run)
                    self.assertEqual(port.frames.count(b" trigger-only "), int(stop == 4))
                    continue
                self.assertTrue(asyncio.run(run))
                self.assertEqual(summary["suites"], {"observe": "PASS", "adopt": "PASS", "trigger-only": "PASS"})
                self.assertEqual(summary["trigger_only"]["config"]["trigger_ready"], "1")
                self.assertEqual(summary["trigger_only"]["final"]["data_writes"], "1")
                self.assertEqual(calls, 4)

    def test_retained_temp_replay_and_refusals(self):
        # Insert a passive capability check before the observation baseline.
        # The baseline adds 18 reads before adoption and the TEMP pair.
        stored = Path(__file__).with_name("cli") / "retained-temp.golden"
        suffix = bytearray()
        for line in stored.read_text().splitlines()[1:14]:
            tokens = line.rsplit(" *", 1)[0].split()
            tokens[2] = "seq=" + str(int(tokens[2][4:]) + 32)
            tokens[3] = "req=" + str(int(tokens[3][4:]) + 16)
            for i, t in enumerate(tokens):
                key, _, value = t.partition("=")
                if key in ("reads", "pointer_writes"):
                    tokens[i] = key + "=" + str(int(value) + 18)
                elif key == "id":
                    tokens[i] = "id=279"
                elif key in ("cycle", "config_raw", "offset_raw"):
                    tokens[i] = key + ("=13107" if key == "offset_raw" else "=0")
                elif (key == "at" or key.endswith("_at")) and value != "null":
                    tokens[i] = key + "=" + str(int(value) + 100)
            body = " ".join(tokens).encode()
            suffix.extend(body + b" *" + checksum(body) + b"\n")
        profile = ADOPT
        with patch.object(hil.secrets, "randbelow", return_value=54):
            for supported, admitted in ((True, True), (False, True), (True, False)):
                port, summary, run = self.observation_replay(protocol=2, adopt=profile, retained=supported, suffix=suffix)
                if admitted:
                    summary["image"]["route_classes"].append("retained-temp")
                if not supported or not admitted:
                    with self.assertRaises(hil.Blocked):
                        asyncio.run(run)
                    self.assertNotIn(b" identity ", port.frames)
                    if not admitted:
                        self.assertFalse(port.frames)
                    continue
                self.assertTrue(asyncio.run(run))
                sent = [" ".join(line.decode().split()[3:-1]) for line in port.frames.splitlines()]
                self.assertEqual(["version (bootstrap)", *sent[1:]], hil.observation_commands(2, profile, True))
                self.assertEqual(summary["suites"], {"observe": "PASS", "adopt": "PASS", "retained-temp": "PASS"})
                self.assertEqual(summary["retained_temp"]["final"]["retained_reads"], "1")

    def test_serial_framing_follows_the_image_before_bootstrap(self):
        with patch.object(hil.secrets, "randbelow", return_value=54):
            port, summary, run = self.observation_replay(protocol=2)
            self.assertTrue(asyncio.run(run))
            self.assertTrue(port.frames.startswith(b"Q2 0 55 version *680f80d8\nQ2 37 1 bus *4fc3d4bd\n"))
            self.assertTrue(all(line.startswith(b"Q2 ") for line in port.frames.splitlines()))
            commands = [line.split()[3].decode() for line in port.frames.splitlines()]
            self.assertEqual(["version (bootstrap)", *commands[1:]], hil.observation_commands(2))
            self.assertIn("unique-id", commands)
            self.assertNotIn("eeprom", commands)
            self.assertEqual(summary["observation"]["eeprom"]["terminal"]["provenance"], "UNKNOWN")
            for selected, received in ((1, 2), (2, 1)):
                with self.subTest(selected=selected):
                    port, summary, run = self.observation_replay(protocol=received)
                    summary["image"]["protocol"] = selected
                    with self.assertRaises(hil.ProtocolError):
                        asyncio.run(run)
                    self.assertEqual(len(port.frames.splitlines()), 1)
                    self.assertTrue(port.frames.startswith(f"Q{selected} 0 55 version ".encode()))

    def test_invalid_unique_id_stops_after_counter_snapshot(self):
        for field, replacement in ((b"provenance=UNKNOWN", b"provenance=FACTORY"),
                                   (b"pointer_writes=8", b"pointer_writes=7"),
                                   (b"data_writes=0", b"data_writes=1")):
            with self.subTest(field=field), patch.object(hil.secrets, "randbelow", return_value=54):
                port, summary, run = self.observation_replay(protocol=2, trial_cycle=3)
                lines = b"".join(port.chunks).splitlines(keepends=True)
                end = next(i for i, line in enumerate(lines) if b"provenance=UNKNOWN" in line)
                index = end if field.startswith(b"provenance") else end + 1
                self.assertIn(field, lines[index])
                body = lines[index].split(b" *")[0].replace(field, replacement)
                lines[index] = body + b" *" + checksum(body) + b"\n"
                port.chunks = lines[:end + 2]
                self.assertFalse(asyncio.run(run))
                self.assertEqual(summary["suites"]["observe"], "FAIL")
                self.assertIsNone(summary["observation"]["registers"])
                self.assertEqual([r.split()[3] for r in port.frames.splitlines()][-2:], [b"unique-id", b"xfer"])

    def test_trace_clock_and_capability_refuse_before_write(self):
        for caps in ([], ["trace=0", "clock_us=1"], ["trace=1", "clock_us=0"], ["trace=1", "clock_us=11"]):
            with self.subTest(caps=caps), patch.object(hil.secrets, "randbelow", return_value=54):
                port, _, run = self.observation_replay(trace_caps=caps)
                with self.assertRaisesRegex(hil.Blocked, "trace clock"):
                    asyncio.run(run)
                commands = {row.split()[3] for row in bytes(port.frames).splitlines()}
                self.assertLessEqual(commands, {b"version", b"bus", b"caps", b"identity", b"config",
                                                b"read", b"eeprom", b"dump", b"xfer"})

    def test_complete_replay_keeps_host_evidence_separate(self):
        for mask, suffix in ((1, b""), (1, b"noise"), (0, b""), (2, b""), (3, b"")):
            port, summary, run = self.observation_replay(mask, suffix)
            with patch.object(hil.secrets, "randbelow", return_value=54):
                if mask != 1:
                    with self.assertRaisesRegex(hil.ProtocolError, "address mask"):
                        asyncio.run(run)
                    self.assertEqual([row.split()[3] for row in port.frames.splitlines()], [b"version", b"bus"])
                elif suffix:
                    with self.assertRaisesRegex(hil.ProtocolError, "trailing"):
                        asyncio.run(run)
                    self.assertEqual(summary["suites"]["observe"], "FAIL")
                else:
                    self.assertTrue(asyncio.run(run))
                    self.assertEqual(summary["observed_profile"]["config_ready_indications"], 1)
                    self.assertEqual(summary["observed_profile"]["offset_counts"], 0x3333)
            self.assertEqual(summary["physical"], "NOT RUN")

    def test_volatile_suite_requires_verified_restoration(self):
        for restoration in ("FAIL", "BLOCKED", "PASS"):
            trial = {"primary": "PASS", "restoration": restoration}
            with self.subTest(restoration=restoration), patch.object(hil.secrets, "randbelow", return_value=54), \
                    patch("hil_tmp11x_trial.run_cycle_trial", return_value=trial):
                _, summary, run = self.observation_replay(trial_cycle=3)
                self.assertEqual(asyncio.run(run), restoration == "PASS")
                self.assertEqual((summary["primary"], summary["restoration"]), ("PASS", restoration))
                verdict = "PASS" if restoration == "PASS" else "FAIL"
                self.assertEqual(summary["suites"], {"observe": "PASS", "volatile-cycle": verdict})

    def test_polling_verdict_controls_following_trial(self):
        with patch.object(hil.secrets, "randbelow", return_value=54), \
                patch("hil_tmp11x_runner.ObservationSession.run_polling_campaign",
                      return_value={"ok": False, "failure": "device reported an impossible READY"}), \
                patch("hil_tmp11x_trial.run_cycle_trial") as trial:
            _, summary, run = self.observation_replay(trial_cycle=3, poll_ready=True)
            self.assertFalse(asyncio.run(run))
            self.assertEqual(summary["suites"], {"observe": "PASS", "poll-ready": "FAIL"})
            self.assertEqual(summary["error"], summary["polling"]["failure"])
            trial.assert_not_called()

    def test_unresolved_polling_is_not_a_device_failure(self):
        trial = {"primary": "PASS", "restoration": "PASS"}
        for verdict in ("INCONCLUSIVE", "NOT RUN"):
            polling = {"ok": False, "verdict": verdict, "failure": f"{verdict}: unresolved READY spacing"}
            with self.subTest(verdict=verdict), patch.object(hil.secrets, "randbelow", return_value=54), \
                    patch("hil_tmp11x_runner.ObservationSession.run_polling_campaign", return_value=polling), \
                    patch("hil_tmp11x_trial.run_cycle_trial", return_value=trial) as called:
                _, summary, run = self.observation_replay(trial_cycle=3, poll_ready=True)
                self.assertFalse(asyncio.run(run))
                self.assertEqual(summary["suites"], {"observe": "PASS", "poll-ready": verdict, "volatile-cycle": "PASS"})
                # A requested suite that could not resolve or run keeps the session from a PASS.
                self.assertTrue(summary["inconclusive"])
                called.assert_called_once()

    def test_live_bus_rate_mismatch_stops_at_admission(self):
        # The firmware reports 100 kHz; the run declared and admitted the 400 kHz image.
        port, summary, run = self.observation_replay(bus_hz=400000, poll_ready=True)
        with patch.object(hil.secrets, "randbelow", return_value=54), \
                self.assertRaisesRegex(hil.ProtocolError, "declared bus speed"):
            asyncio.run(run)
        self.assertEqual([row.split()[3] for row in port.frames.splitlines()], [b"version", b"bus"])

    def test_grant_change_between_observation_and_polling_stops_before_polling(self):
        def withdrawn():
            raise hil.Blocked("original fixture authorization changed during this session")
        _, summary, run = self.observation_replay(poll_ready=True, verify_scope=withdrawn)
        with patch.object(hil.secrets, "randbelow", return_value=54), \
                patch("hil_tmp11x_runner.ObservationSession.run_polling_campaign") as polling, \
                self.assertRaisesRegex(hil.Blocked, "changed during this session"):
            asyncio.run(run)
        polling.assert_not_called()
        self.assertEqual(summary["suites"], {"observe": "PASS"})

    def test_volatile_campaign_scope_and_selection(self):
        self.args.campaign = ["limits"]
        for fields in ({**FIELDS, "campaigns": "observe,volatile-cycle", "exclusive": "yes"},
                       {**FIELDS, "campaigns": "observe,volatile"}):
            with self.subTest(fields=fields), self.assertRaisesRegex(hil.Blocked, "volatile"):
                hil.check_grant(grant(fields), self.args)
        hil.check_grant(grant({**FIELDS, "campaigns": "observe,volatile", "exclusive": "yes"}), self.args)
        # Least privilege: a class per campaign grants that campaign alone.
        hil.check_grant(grant({**FIELDS, "campaigns": "observe,volatile-limits", "exclusive": "yes"}), self.args)
        self.args.campaign = ["limits", "offset"]
        with self.assertRaisesRegex(hil.Blocked, "volatile-offset"):
            hil.check_grant(grant({**FIELDS, "campaigns": "observe,volatile-limits", "exclusive": "yes"}), self.args)
        self.args.campaign = None
        self.args.soak_watch = 10
        hil.check_grant(grant(FIELDS), self.args)
        self.args.soak_watch, self.args.soak_oneshot = None, 10
        with self.assertRaisesRegex(hil.Blocked, "volatile"):
            hil.check_grant(grant(FIELDS), self.args)
        prose = b"Run volatile trials on the isolated s2 fixture at COM17, direct TMP117 at 0x48."
        review = {"grant_sha256": sha256(prose).hexdigest(), "note": "volatile campaigns",
                  "scope": {**FIELDS, "campaigns": ["observe", "volatile"], "exclusive": "yes"},
                  "bus_hz": 100000, "poll_ready": False, "trial_cycle": None, "soak_oneshot": 10,
                  "soak_interval_ms": 1000, "soak_window": 600}
        self.args.campaign = ["mode", "offset"]
        for cadence in ({"soak_interval_ms": 500}, {"soak_window": "600"}):
            with self.subTest(cadence=cadence), self.assertRaisesRegex(hil.Blocked, "soak_"):
                hil.check_grant(prose, self.args, json.dumps({**review, "campaign": ["mode", "offset"],
                                                              **cadence}).encode())
        for interpreted in (review, {**review, "campaign": ["mode"]}, {**review, "campaign": "mode,offset"}):
            with self.subTest(interpreted=interpreted), self.assertRaisesRegex(hil.Blocked, "campaign"):
                hil.check_grant(prose, self.args, json.dumps(interpreted).encode())
        checked = hil.check_grant(prose, self.args, json.dumps({**review, "campaign": ["mode", "offset"]}).encode())
        self.assertEqual(checked["campaign"], ["mode", "offset"])
        self.assertEqual(hil.parser().parse_args(["dry-run", "--campaign", "offset,mode"]).campaign, ["mode", "offset"])
        for bad in ("mode,mode", "power", ""):
            with self.subTest(bad=bad), contextlib.redirect_stderr(io.StringIO()), self.assertRaises(SystemExit):
                hil.parser().parse_args(["dry-run", "--campaign", bad])

    def test_expect_absent_runs_alone_and_is_bound(self):
        with patch.object(hil, "open_port", side_effect=AssertionError) as open_port:
            for options in (["--expect-absent", "--poll-ready"], ["--expect-absent", "--campaign", "jobs"],
                            ["--expect-absent", "--soak-watch", "5"]):
                with self.subTest(options=options), contextlib.redirect_stdout(io.StringIO()) as out:
                    self.assertEqual(hil.main(self.argv + options), 2)
                self.assertIn("alone", json.loads(out.getvalue())["reason"])
            open_port.assert_not_called()
        prose = b"Check that the empty address 0x48 on the isolated s2 fixture at COM17 fails cleanly."
        review = {"grant_sha256": sha256(prose).hexdigest(), "note": "negative test", "scope": FIELDS,
                  "bus_hz": 100000, "poll_ready": False, "trial_cycle": None}
        self.args.expect_absent = True
        with self.assertRaisesRegex(hil.Blocked, "expect_absent"):
            hil.check_grant(prose, self.args, json.dumps(review).encode())
        hil.check_grant(prose, self.args, json.dumps({**review, "expect_absent": True}).encode())
        self.args.expect_absent = False
        # An unset flag needs no interpretation field.
        hil.check_grant(prose, self.args, json.dumps(review).encode())

    def test_repeat_and_reboot_selections_are_bound(self):
        self.args.campaign, self.args.repeat = ["mode"], 3
        fields = {**FIELDS, "campaigns": "observe,volatile", "exclusive": "yes"}
        # A structured grant cannot bind the count, so endurance needs a reviewed interpretation.
        with self.assertRaisesRegex(hil.Blocked, "reviewed interpretation"):
            hil.check_grant(grant(fields), self.args)
        prose = b"Repeat the mode campaign on the isolated s2 fixture at COM17, TMP117 at 0x48."
        review = {"grant_sha256": sha256(prose).hexdigest(), "note": "endurance", "bus_hz": 100000,
                  "scope": {**FIELDS, "campaigns": ["observe", "volatile"], "exclusive": "yes"},
                  "poll_ready": False, "trial_cycle": None, "campaign": ["mode"]}
        with self.assertRaisesRegex(hil.Blocked, "repeat"):
            hil.check_grant(prose, self.args, json.dumps(review).encode())
        hil.check_grant(prose, self.args, json.dumps({**review, "repeat": 3}).encode())
        self.args.repeat = 1
        hil.check_grant(prose, self.args, json.dumps(review).encode())
        self.args.campaign, self.args.reboot_recovery, self.args.reboot_command = None, True, "reset COM17"
        with self.assertRaisesRegex(hil.Blocked, "reviewed interpretation"):
            hil.check_grant(grant({**FIELDS, "campaigns": "observe,volatile-reboot", "exclusive": "yes"}), self.args)
        reboot = {**review, "campaign": None, "reboot_recovery": True, "reboot_command": "reset COM17",
                  "scope": {**FIELDS, "campaigns": ["observe", "volatile-limits"], "exclusive": "yes"}}
        del reboot["campaign"]
        with self.assertRaisesRegex(hil.Blocked, "volatile-reboot"):
            hil.check_grant(prose, self.args, json.dumps(reboot).encode())
        for changed in ({"reboot_command": "reset COM18"}, {"reboot_command": None}):
            with self.subTest(changed=changed), self.assertRaisesRegex(hil.Blocked, "reboot_command"):
                hil.check_grant(prose, self.args, json.dumps({**reboot, **changed}).encode())
        hil.check_grant(prose, self.args, json.dumps({**reboot, "scope": {**reboot["scope"], "campaigns": [
            "observe", "volatile-reboot"]}}).encode())
        with patch.object(hil, "open_port", side_effect=AssertionError):
            for options in (["--reboot-recovery"], ["--reboot-command", "x"], ["--repeat", "2"],
                            ["--campaign", "mode", "--repeat", "0"]):
                with self.subTest(options=options), contextlib.redirect_stdout(io.StringIO()) as out:
                    self.assertEqual(hil.main(self.argv + options), 2)
                self.assertEqual(json.loads(out.getvalue())["physical"], "BLOCKED")

    def test_repeat_runs_each_campaign_every_iteration(self):
        outcome = {"primary": "PASS", "restoration": "PASS", "inconclusive": []}
        calls = []

        async def campaign(session, name, persist, scope, **kwargs):
            calls.append(name)
            persist({"campaign": name})
            return dict(outcome)
        with patch.object(hil.secrets, "randbelow", return_value=54), \
                patch("hil_tmp11x_campaigns.run_campaign", campaign):
            _, summary, run = self.observation_replay(campaign=["mode", "offset"], repeat=3)
            self.assertTrue(asyncio.run(run))
        self.assertEqual(calls, ["mode", "offset"] * 3)
        self.assertEqual(summary["repeat"], {"iterations": 3, "verdicts": {"mode": ["PASS"] * 3,
                                                                           "offset": ["PASS"] * 3}})
        self.assertTrue((self.root / "baseline-mode.json").is_file())
        rows = (self.root / "repeat-baselines.jsonl").read_text().splitlines()
        self.assertEqual([json.loads(r)["iteration"] for r in rows], [2, 2, 3, 3])

    def test_repeat_keeps_the_worst_iteration_verdict(self):
        outcomes = iter([{"primary": "PASS", "restoration": "PASS", "inconclusive": ["AVG 1 timing"]},
                         {"primary": "PASS", "restoration": "PASS", "inconclusive": []}])

        async def campaign(session, name, persist, scope, **kwargs):
            persist({"campaign": name})
            return next(outcomes)
        with patch.object(hil.secrets, "randbelow", return_value=54),                 patch("hil_tmp11x_campaigns.run_campaign", campaign):
            _, summary, run = self.observation_replay(campaign=["avg"], repeat=2)
            self.assertFalse(asyncio.run(run))
        self.assertEqual(summary["repeat"]["verdicts"]["avg"], ["INCONCLUSIVE", "PASS"])
        self.assertEqual(summary["repeat"]["notes"], [{"iteration": 1, "campaign": "avg", "verdict": "INCONCLUSIVE",
                                                       "inconclusive": ["AVG 1 timing"]}])
        self.assertEqual(summary["suites"]["volatile-avg"], "INCONCLUSIVE")
        self.assertTrue(summary["inconclusive"])

    def test_mutating_selection_needs_volatile_image_route(self):
        inventory = json.loads(hil.INVENTORY.read_text())
        inventory[0]["route_classes"] = ["observe"]
        hil.INVENTORY.write_text(json.dumps(inventory))
        hil.accepted_image(self.args)
        for key, value in (("campaign", ["mode"]), ("soak_oneshot", 5), ("trial_cycle", 2)):
            with self.subTest(key=key), patch.object(self.args, key, value, create=True), \
                    self.assertRaisesRegex(hil.Blocked, "volatile-cycle route"):
                hil.accepted_image(self.args)

    def test_campaign_dry_run_and_baseline_archive(self):
        with contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(hil.main(["dry-run", "--campaign", "avg,limits", "--soak-oneshot", "3"]), 0)
        plan = json.loads(out.getvalue())
        self.assertEqual(list(plan["campaigns"]), ["avg", "limits"])
        self.assertIn("confirm exclusive scope", plan["before_each_mutation"])
        self.assertIn("3 samples", " ".join(plan["watch_soaks"]))
        run = self.root / "acquisition" / "volatile"
        run.mkdir(parents=True)
        for name in ("summary.json", "baseline-offset.json", "transcript.jsonl"):
            (run / name).write_bytes(b"{}\n")
        archive = self.root / "docs" / "hil" / "volatile"
        hil.publish(run, archive, archive_raw=True)
        self.assertEqual(sorted(p.name for p in archive.iterdir()), ["baseline-offset.json", "manifest.json",
                                                                     "summary.json"])

    def test_soak_scope_is_bound_and_blocks_before_open(self):
        prose = b"Observe the isolated s2 fixture at COM17, direct TMP117 at 0x48, and soak it."
        review = {"grant_sha256": sha256(prose).hexdigest(), "note": "read-only soak",
                  "scope": FIELDS, "bus_hz": 100000, "poll_ready": True, "trial_cycle": None}
        self.args.poll_ready = True
        def check(interpreted):
            return hil.check_grant(prose, self.args, json.dumps(interpreted).encode())
        check(review)
        for selected, interpreted in ((None, {**review, "soak_ready": 10}), (10, review),
                                      (10, {**review, "soak_ready": 11}), (10, {**review, "soak_ready": "10"})):
            self.args.soak_ready = selected
            with self.subTest(selected=selected, interpreted=interpreted), \
                    self.assertRaisesRegex(hil.Blocked, "soak_ready"):
                check(interpreted)
        self.args.soak_ready = 10
        self.assertEqual(check({**review, "soak_ready": 10})["soak_ready"], 10)
        inside = Path(hil.ROOT) / "build" / "soak-test"
        with patch.object(hil, "open_port", side_effect=AssertionError) as open_port:
            for options in (["--soak-ready", "10"], ["--poll-ready", "--soak-ready", "0"],
                            ["--poll-ready", "--soak-ready", "10", "--soak-snapshot-s", "0.5"],
                            ["--poll-ready", "--soak-ready", "10", "--soak-poll-ms", "-1"],
                            ["--poll-ready", "--soak-ready", "10", "--soak-poll-ms", "nan"],
                            ["--poll-ready", "--archive-raw", "--output", str(inside)]):
                with self.subTest(options=options), contextlib.redirect_stdout(io.StringIO()) as out:
                    self.assertEqual(hil.main(self.argv + options), 2)
                self.assertEqual(json.loads(out.getvalue())["physical"], "BLOCKED")
            open_port.assert_not_called()
        self.assertFalse(inside.exists())
        with contextlib.redirect_stdout(io.StringIO()) as out:
            self.assertEqual(hil.main(["dry-run", "--poll-ready", "--soak-ready", "5"]), 0)
        self.assertIn("5 samples", " ".join(json.loads(out.getvalue())["soak_steps"]))

    def test_host_timer_resolution_is_requested_and_released(self):
        calls = []
        winmm = SimpleNamespace(timeBeginPeriod=lambda ms: calls.append(("begin", ms)) or 0,
                                timeEndPeriod=lambda ms: calls.append(("end", ms)) or 0)
        summary = {}
        with patch.object(hil.sys, "platform", "win32"), patch("ctypes.WinDLL", return_value=winmm, create=True):
            with hil.host_timer_resolution(summary):
                self.assertEqual(calls, [("begin", 1)])
        self.assertEqual((calls, summary["host_timer_resolution_ms"]), ([("begin", 1), ("end", 1)], 1))
        with patch.object(hil.sys, "platform", "linux"), hil.host_timer_resolution(summary):
            self.assertIsNone(summary["host_timer_resolution_ms"])

    def test_archive_raw_publishes_summary_and_external_digests(self):
        run = self.root / "acquisition" / "run"
        run.mkdir(parents=True)
        for name, body in (("summary.json", b"{}\n"), ("transcript.jsonl", b"raw\n"), ("soak.jsonl", b"rows\n")):
            (run / name).write_bytes(body)
        archive = self.root / "docs" / "hil" / "run"
        hil.publish(run, archive, archive_raw=True)
        self.assertEqual(sorted(path.name for path in archive.iterdir()), ["manifest.json", "summary.json"])
        manifest = json.loads((archive / "manifest.json").read_text())
        self.assertEqual(manifest["sha256"], {"summary.json": hil.digest(run / "summary.json")})
        self.assertEqual(manifest["external"]["transcript.jsonl"],
                         {"sha256": hil.digest(run / "transcript.jsonl"), "bytes": 4})
        self.assertEqual(set(manifest["external"]), {"transcript.jsonl", "soak.jsonl"})
        self.assertEqual(manifest["acquisition_directory"], str(run.resolve()))

    def test_soak_follows_polling_and_keeps_its_verdict(self):
        async def soak(self_, observation, samples, result, *, snapshot_ms, sink, poll_ms):
            sink({"i": 0, "counts": 2944})
            result.update({"ok": False, "failure": "READY interval 2080 ms outside the nominal 1000 ms window"})
        with patch.object(hil.secrets, "randbelow", return_value=54), \
                patch("hil_tmp11x_runner.ObservationSession.run_polling_campaign", return_value={"ok": True}), \
                patch("hil_tmp11x_runner.ObservationSession.run_soak_campaign", soak):
            _, summary, run = self.observation_replay(poll_ready=True, soak_ready=3)
            self.assertFalse(asyncio.run(run))
        self.assertEqual(summary["suites"], {"observe": "PASS", "poll-ready": "PASS", "soak-ready": "FAIL"})
        self.assertEqual(summary["error"], summary["soak"]["failure"])
        self.assertEqual(json.loads((self.root / "soak.jsonl").read_text()), {"i": 0, "counts": 2944})


if __name__ == "__main__":
    unittest.main()
