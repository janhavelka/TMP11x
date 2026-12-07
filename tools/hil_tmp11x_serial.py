"""Physical transport, directly scoped fixture authorization and evidence for the HIL CLI."""

import argparse
import asyncio
import contextlib
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import re
import secrets
import shutil
import subprocess
import sys
import time
from dataclasses import asdict
from datetime import datetime, timezone
from uuid import uuid4

from hil_tmp11x_images import INVENTORY, accepted_image as match_image
from hil_tmp11x_protocol import MODELS, ProtocolError, integer


ROOT = Path(__file__).resolve().parents[1]
HANDOFF = ROOT / "docs" / "firmware-cli-handoff.md"
GRANT_FIELDS = ("fixture", "port", "model", "address", "route", "peers", "campaigns")
LIMIT = 1024 * 1024
# Raw serial bytes allowed per soak sample: about eight CONFIG polls and one TEMP read,
# or about 120 at the densest polling.
SOAK_SAMPLE_BYTES = 8192
DENSE_SAMPLE_BYTES = 32768


class Blocked(ValueError):
    """Preconditions for opening or mutating this fixture could not be established."""


def _unique_pairs(pairs):
    fields = {}
    for key, value in pairs:
        if key in fields:
            raise Blocked(f"duplicate grant field {key!r}")
        fields[key] = value
    return fields


def reviewed_prose_scope(raw, source, review, args):
    scope_keys = {*GRANT_FIELDS, "exclusive"}
    structured = False
    for line in source.splitlines():
        key, separator, _ = line.partition("=")
        if line.lstrip(" \t[").startswith("{") or (separator and key.strip() in scope_keys):
            structured = True
            break
    if not structured and source.startswith("["):
        # A bracketed prose heading is valid; a JSON array is structured input.
        try:
            json.JSONDecoder().raw_decode(source)
        except json.JSONDecodeError:
            pass
        else:
            structured = True
    if structured:
        raise Blocked("a manual interpretation cannot override structured grant fields")
    interpreted = json.loads(review.decode("utf-8-sig"), object_pairs_hook=_unique_pairs)
    required = {"grant_sha256", "note", "scope", "bus_hz", "poll_ready", "trial_cycle"}
    if not isinstance(interpreted, dict) or not required <= set(interpreted) <= {*required, "soak_ready"}:
        raise Blocked("manual grant interpretation has missing or unknown fields")
    if (args.soak_ready is not None or "soak_ready" in interpreted) and (
            type(interpreted.get("soak_ready")) is not int or interpreted["soak_ready"] != args.soak_ready):
        raise Blocked("reviewed grant and selected soak_ready differ")
    if interpreted["grant_sha256"] != hashlib.sha256(raw).hexdigest():
        raise Blocked("interpretation does not match the original grant digest")
    if not isinstance(interpreted["note"], str) or not interpreted["note"].strip():
        raise Blocked("manual grant interpretation needs the applicable restrictions")
    for key in ("bus_hz", "poll_ready", "trial_cycle"):
        selected = getattr(args, key)
        if type(interpreted[key]) is not type(selected) or interpreted[key] != selected:
            raise Blocked(f"reviewed grant and selected {key} differ")
    return interpreted


def check_grant(raw, args, review=None):
    """Match the original authorization or a digest-bound interpretation of prose."""
    try:
        source = raw.decode("utf-8-sig").strip()
        if not source:
            raise Blocked("original fixture authorization is empty")
        if review is not None:
            evidence = reviewed_prose_scope(raw, source, review, args)
            fields = evidence["scope"]
            evidence["method"] = "reviewed-prose"
        elif source.startswith("{"):
            fields = json.loads(source, object_pairs_hook=_unique_pairs)
            evidence = {"method": "flat-json"}
        else:
            fields = _unique_pairs(tuple(part.strip() for part in line.split("=", 1))
                                   for line in source.splitlines() if line.strip())
            evidence = {"method": "key-value"}
        if not isinstance(fields, dict) or set(fields) - {*GRANT_FIELDS, "exclusive"}:
            raise ValueError("unrecognized fields")
        for key in GRANT_FIELDS:
            if key not in fields:
                raise ValueError(f"missing {key}")
        address = fields["address"]
        if type(address) is not int:
            address = int(address, 0)
        for key in ("fixture", "port", "model", "route", "peers"):
            if fields[key] != getattr(args, key):
                raise Blocked(f"grant and selected {key} differ")
        if args.address != address or args.route != "direct":
            raise Blocked("grant requires a different address or route")
        campaigns = fields["campaigns"]
        if isinstance(campaigns, str):
            campaigns = [name.strip() for name in campaigns.split(",")]
        if not isinstance(campaigns, list) or not all(isinstance(name, str) for name in campaigns):
            raise ValueError("invalid campaign list")
        if set(campaigns) - {"observe", "volatile-cycle", "upload", "power-cycle"}:
            raise Blocked("unsupported campaign qualification or restriction in grant")
        if "observe" not in campaigns:
            raise Blocked("observation is outside the grant")
        if ("exclusive" in fields and type(fields["exclusive"]) is not bool
                and fields["exclusive"] not in ("yes", "no")):
            raise ValueError("invalid exclusive field")
        if args.trial_cycle is not None and ("volatile-cycle" not in campaigns
                or not (fields.get("exclusive") is True or fields.get("exclusive") == "yes")):
            raise Blocked("volatile cycle and restoration require explicit exclusive fixture scope")
        evidence["scope"] = {**fields, "address": address, "campaigns": campaigns}
        return evidence
    except Blocked:
        raise
    except (ValueError, TypeError, RecursionError) as error:
        raise Blocked(f"cannot validate grant fields (see --grant-interpretation for prose): {error}") from error


def grant_bytes(path, stream=None, *, label="original fixture grant"):
    try:
        if path == "-":
            raw = (stream or sys.stdin.buffer).read(65537)
        else:
            with Path(path).open("rb") as file:
                raw = file.read(65537)
    except OSError as error:
        raise Blocked(f"cannot read {label}: {error}") from error
    if not raw or len(raw) > 65536:
        raise Blocked(f"missing or oversized {label}")
    return raw


def digest(path):
    with path.open("rb") as file:
        value = hashlib.sha256()
        for block in iter(lambda: file.read(65536), b""):
            value.update(block)
    return value.hexdigest()


def accepted_image(args):
    try:
        return match_image(args, INVENTORY)
    except (OSError, ValueError) as error:
        raise Blocked(str(error)) from error


def write_json(path, data):
    with path.open("x", encoding="utf-8", newline="\n") as out:
        json.dump(data, out, sort_keys=True, indent=2, allow_nan=False)
        out.write("\n")
        out.flush()
        os.fsync(out.fileno())


class SerialWire:
    """One finite stream. Raw chunks include partial reads and accepted short writes."""

    def __init__(self, port, transcript, limit=LIMIT):
        self.port = port
        self.transcript = transcript
        self.limit = limit
        self.input = bytearray()
        self.output = b""
        self.bytes = 0
        self.requests = 0
        self.lines = 0

    def record(self, direction, data):
        self.transcript.write(json.dumps({"monotonic_ns": time.monotonic_ns(), "dir": direction,
                                          "hex": data.hex()}) + "\n")
        self.transcript.flush()
        if direction != "tx_intent":
            self.bytes += len(data)
            if self.bytes > self.limit:
                raise ProtocolError("serial transcript byte budget exhausted")

    async def readline(self):
        while True:
            end = self.input.find(b"\n")
            if end >= 0:
                line = bytes(self.input[:end + 1])
                del self.input[:end + 1]
                self.lines += 1
                return line
            if len(self.input) >= 1024:
                raise ProtocolError("serial reply exceeded 1024 bytes including LF")
            data = self.port.read(min(256, 1024 - len(self.input)))
            if data:
                self.record("rx", data)
                self.input.extend(data)
            else:
                await asyncio.sleep(.001)

    def write(self, data):
        if self.output:
            raise ProtocolError("pending serial request")
        self.output = data
        self.record("tx_intent", data)

    async def drain_until(self, deadline):
        loop = asyncio.get_running_loop()
        while self.output:
            if loop.time() >= deadline:
                raise asyncio.TimeoutError("serial write deadline expired")
            count = self.port.write(self.output)
            if type(count) is not int or not 0 <= count <= len(self.output):
                raise ProtocolError("invalid serial write count")
            if count:
                self.record("tx", self.output[:count])
                self.output = self.output[count:]
            # Yield even on progress so short writes cannot monopolize the deadline.
            await asyncio.sleep(0 if count else .005)
        self.requests += 1


@contextlib.contextmanager
def host_timer_resolution(summary):
    """Request 1 ms Windows timer resolution so short sleeps and serial polls are not 15.6 ms ticks."""
    winmm = None
    if sys.platform == "win32":
        try:
            import ctypes
            winmm = ctypes.WinDLL("winmm")
            if winmm.timeBeginPeriod(1) != 0:
                winmm = None
        except (OSError, AttributeError):
            winmm = None
    summary["host_timer_resolution_ms"] = 1 if winmm else None
    try:
        yield
    finally:
        if winmm:
            winmm.timeEndPeriod(1)


def open_port(args):
    try:
        import serial
    except ImportError as error:
        raise Blocked("serial mode requires the optional pyserial package") from error
    if not hasattr(serial, "Serial"):
        raise Blocked("serial mode requires pyserial (serial.Serial unavailable)")
    port = serial.Serial(port=None, baudrate=args.baud, timeout=0, write_timeout=min(.05, args.timeout))
    try:
        port.dtr = False
        port.rts = False
        port.port = args.port
        port.open()
    except BaseException:
        port.close()
        raise
    return port


async def run_session(args, wire, summary, run, verify_scope):
    from hil_tmp11x_runner import ExpectedTarget, ObservationSession
    summary["active_suite"] = "observe"
    expected = ExpectedTarget(args.library, args.firmware, args.build, args.target, args.model, args.address)
    session = ObservationSession(wire, wire, expected, timeout=args.timeout, byte_limit=wire.limit)
    # A prior connection's captured, checksummed bootstrap must not satisfy this opening.
    await session.connect(bootstrap_id=1 + secrets.randbelow(0xffffffff))
    summary["session"] = session.session
    bus = (await session.observe("bus")).terminal
    summary["bus"] = bus
    if bus["status"] != "OK" or bus.get("bus_hz") != str(args.bus_hz):
        raise ProtocolError("firmware did not confirm declared bus speed")
    if integer(bus, "authorized_mask", 0, 15) != summary["image"]["address_mask"]:
        raise ProtocolError("firmware address mask differs from the accepted image profile")
    result = await session.run_observation_campaign()
    summary["observation"] = asdict(result)
    if result.ok:
        words = {row["reg"]: row for row in result.registers.rows}
        config = int(words["CONFIG"]["raw"])
        summary["observed_profile"] = {
            "mode_bits": (config >> 10) & 3, "cycle_code": (config >> 7) & 7,
            "averaging_samples": (1, 8, 32, 64)[(config >> 5) & 3],
            "low_counts": int(words["TLOW"]["counts"]), "high_counts": int(words["THIGH"]["counts"]),
            "offset_counts": int(words["OFFSET"]["counts"]) if "OFFSET" in words else None,
            "config_ready_indications": int(result.configuration["ready"]) + ((config >> 13) & 1),
            "temp_words": 2,
        }
    summary["primary"] = "PASS" if result.ok else "FAIL"
    summary["suites"]["observe"] = summary["primary"]
    if result.ok and args.poll_ready:
        summary["active_suite"] = "poll-ready"
        verify_scope()
        polling = await session.run_polling_campaign(result)
        summary["polling"] = polling
        summary["suites"]["poll-ready"] = summary["primary"] = "PASS" if polling["ok"] else "FAIL"
        if not polling["ok"]:
            summary["error"] = polling["failure"]
    if summary["primary"] == "PASS" and args.soak_ready is not None:
        summary["active_suite"] = "soak-ready"
        verify_scope()
        soak = summary["soak"] = {}
        with (run / "soak.jsonl").open("x", encoding="ascii", newline="\n") as samples:
            def sink(row):
                samples.write(json.dumps(row, sort_keys=True) + "\n")
                samples.flush()
            await session.run_soak_campaign(result, args.soak_ready, soak,
                                            snapshot_ms=round(args.soak_snapshot_s * 1000), sink=sink,
                                            poll_ms=args.soak_poll_ms)
        summary["suites"]["soak-ready"] = summary["primary"] = "PASS" if soak["ok"] else "FAIL"
        if not soak["ok"]:
            summary["error"] = soak["failure"]
    if summary["primary"] == "PASS" and args.trial_cycle is not None:
        summary["active_suite"] = "volatile-cycle"
        from hil_tmp11x_trial import run_cycle_trial
        def persist(baseline):
            write_json(run / "baseline.json", baseline)
        trial = await run_cycle_trial(session, args.trial_cycle, persist, verify_scope,
                                      qualified_id=result.identity, qualified_bus=bus)
        summary["trial"] = trial
        summary["primary"] = trial["primary"]
        summary["restoration"] = trial["restoration"]
        summary["suites"]["volatile-cycle"] = trial["primary"]
        if trial["primary"] == "PASS" and trial["restoration"] != "PASS":
            summary["suites"]["volatile-cycle"] = "FAIL"
    # Capture any unsolicited bytes already queued at the final terminal boundary.
    pending = wire.port.read(1024)
    if pending:
        wire.record("rx", pending)
    if wire.input or pending:
        summary["suites"][summary["active_suite"]] = summary["primary"] = "FAIL"
        raise ProtocolError("unexpected trailing serial bytes")
    expected_restore = "PASS" if args.trial_cycle is not None else "NOT RUN"
    return summary["primary"] == "PASS" and summary["restoration"] == expected_restore


def publish(run, manifest_dir, *, archive_raw=False):
    # Keep a reviewable copy with the manifest, even when the acquisition disk goes offline.
    # With archive_raw, raw files stay in the external acquisition directory and the
    # manifest records their digests; only the summary and any baseline are copied.
    colocated = manifest_dir.resolve() == run.resolve()
    if not colocated:
        manifest_dir.mkdir(parents=True, exist_ok=False)
    hashes = {}
    external = {}
    for path in sorted(run.iterdir()):
        archived = manifest_dir / path.name
        if archive_raw and path.name not in {"summary.json", "baseline.json"}:
            external[path.name] = {"sha256": digest(path), "bytes": path.stat().st_size}
            continue
        if not colocated:
            with path.open("rb") as src, archived.open("xb") as dst:
                shutil.copyfileobj(src, dst)
                dst.flush()
                os.fsync(dst.fileno())
        hashes[path.name] = digest(archived)
        if hashes[path.name] != digest(path):
            raise OSError("archived evidence digest mismatch")
    manifest = {"sha256": hashes, "acquisition_directory": str(run.resolve()), "artifact_location": "."}
    if archive_raw:
        manifest["external"] = external
    write_json(manifest_dir / "manifest.json", manifest)


def parser():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("mode", choices=("dry-run", "serial"))
    p.add_argument("--grant", help="original user-written grant path, or - for the visible original message")
    p.add_argument("--grant-interpretation", type=Path,
                   help="reviewed prose scope and original digest in a separate JSON file (see docs/testing.md)")
    p.add_argument("--fixture", help="board/fixture identifier in the grant")
    p.add_argument("--port", help="explicit physical USB serial port")
    p.add_argument("--baud", type=int)
    p.add_argument("--model", choices=sorted(MODELS))
    p.add_argument("--address", type=lambda s: int(s, 0), choices=range(72, 76))
    p.add_argument("--route", choices=("direct",))
    p.add_argument("--peers", help="exact bus participants from the grant; use none for an isolated device")
    p.add_argument("--package")
    p.add_argument("--supply", help="measured supply including units")
    p.add_argument("--add0", help="ADD0 wiring")
    p.add_argument("--alert", help="ALERT wiring")
    p.add_argument("--bus-hz", type=int)
    p.add_argument("--library", help="expected linked library version")
    p.add_argument("--firmware", help="expected firmware source SHA")
    p.add_argument("--build", help="expected application ELF SHA-256")
    p.add_argument("--target", help="expected firmware target chip")
    p.add_argument("--image", type=Path, help="application BIN listed in docs/accepted-images.json")
    p.add_argument("--timeout", type=float, help="positive finite host deadline in seconds")
    p.add_argument("--output", type=Path, help="acquisition directory; each run gets a new directory")
    p.add_argument("--poll-ready", action="store_true", help="run the read-only DATA_READY polling campaign")
    p.add_argument("--trial-cycle", type=int, choices=range(8), help="opt in to a volatile cycle change and restoration")
    p.add_argument("--soak-ready", type=int, metavar="N",
                   help="after --poll-ready, read TEMP after each of N DATA_READY indications (read-only)")
    p.add_argument("--soak-snapshot-s", type=float, default=600.0, metavar="S",
                   help="soak counter snapshot and aggregate window in seconds (default 600)")
    p.add_argument("--soak-poll-ms", type=float, metavar="MS",
                   help="host sleep between soak CONFIG polls (default cycle/64, at least 5 ms; 0 polls back to back)")
    p.add_argument("--archive-raw", action="store_true",
                   help="keep the transcript and samples in --output outside the repository; "
                        "commit only the summary and a manifest with their digests")
    return p


def execute(args):
    from hil_tmp11x_runner import OBSERVATION_STEPS
    commands = ["version (bootstrap)", "bus", "version", "xfer"]
    for command, _field in OBSERVATION_STEPS:
        commands.extend((command, "xfer"))
    plan = {"commands": commands, "trial_cycle": args.trial_cycle,
            "read_effects": "CONFIG and TEMP can acknowledge flags; EEPROM reads observe volatile shadows",
            "restoration_scope": "cycle and prior stable settings" if args.trial_cycle is not None else "none"}
    if args.poll_ready:
        plan["polling_steps"] = [
            "confirm bound-only state, continuous mode and observed conversion cycle",
            "after more than one cycle read CONFIG twice, then wait again and read TEMP followed by CONFIG",
            "poll CONFIG for READY and read TEMP on each indication; compare spacing to the observed profile",
            "check passive latest and compare transfer counters for zero data writes",
        ]
    if args.soak_ready is not None:
        plan["soak_steps"] = [
            "after a passing polling campaign take a counter snapshot and read CONFIG",
            "near each expected READY poll CONFIG every "
            + ("cycle/64 (at least 5 ms)" if args.soak_poll_ms is None else f"{args.soak_poll_ms:g} ms")
            + " plus the request round trip; on READY read TEMP and record one sample",
            f"stop after {args.soak_ready} samples or on a sensor status, a READY interval off the cycle grid, "
            "a step above 1 C or a value outside 0..60 C",
            "count READY intervals of two or three cycles as unobserved indications (sensor or host side); "
            "fail above 1% of expected conversions",
            f"every {args.soak_snapshot_s:g} s compare the read counter to the requested words and check zero writes",
        ]
    if args.trial_cycle is not None:
        plan["volatile_steps"] = [
            "confirm the observation boot, firmware, bus and compatible identity",
            "dump, settings and health: verify stable hardware and desired profile",
            "persist baseline.json before the first possible write",
            "if bound-only: begin and verify the unchanged baseline by readback",
            f"cycle {args.trial_cycle} and read back hardware and desired profile",
            "if changed: cycle <original>, then end if initialized by trial",
            "account for data-write attempts at each mutation and reject changes between mutations",
            "read back original hardware, desired ownership and initialization state, then verify final counters",
        ]
        plan["before_each_mutation"] = ["verify original grant", "version", "bus", "xfer", "identity", "xfer",
                                        "confirm exclusive scope"]
    if args.mode == "dry-run":
        print(json.dumps({"mode": "dry-run", "physical": "NOT RUN", "model": args.model,
                          "address": args.address, "port": args.port, **plan}))
        return 0
    required = ("grant", "fixture", "port", "baud", "model", "address", "route", "peers", "package", "supply",
                "add0", "alert", "bus_hz", "library", "firmware", "build", "target", "image", "timeout", "output")
    missing = [key for key in required if getattr(args, key) is None or getattr(args, key) == ""]
    if missing:
        raise Blocked("serial mode requires " + ", ".join("--" + key.replace("_", "-") for key in missing))
    if not math.isfinite(args.timeout) or args.timeout <= 0 or args.baud <= 0 or args.bus_hz <= 0:
        raise Blocked("expected positive finite timeout, baud and bus frequency")
    if args.soak_ready is not None:
        if not args.poll_ready:
            raise Blocked("the soak requires --poll-ready")
        if not 1 <= args.soak_ready <= 1_000_000:
            raise Blocked("--soak-ready must be 1 through 1000000")
        if not math.isfinite(args.soak_snapshot_s) or args.soak_snapshot_s < 1:
            raise Blocked("--soak-snapshot-s must be at least one second")
        if args.soak_poll_ms is not None and not (math.isfinite(args.soak_poll_ms) and 0 <= args.soak_poll_ms <= 1000):
            raise Blocked("--soak-poll-ms must be 0 through 1000")
    if args.archive_raw and args.output.resolve().is_relative_to(ROOT):
        raise Blocked("--archive-raw needs an --output directory outside the repository")
    original = grant_bytes(args.grant)
    review = grant_bytes(args.grant_interpretation, label="grant interpretation") if args.grant_interpretation else None
    def verify_scope():
        raw = original if args.grant == "-" else grant_bytes(args.grant)
        if raw != original:
            raise Blocked("original fixture authorization changed during this session")
        return check_grant(raw, args, review)
    interpretation = verify_scope()
    image = accepted_image(args)
    now = datetime.now(timezone.utc)
    run_id = now.strftime("%H%M%S") + "-" + uuid4().hex[:12]
    fixture_slug = re.sub(r"[^A-Za-z0-9_-]+", "-", args.fixture).strip("-")[:64] or "fixture"
    group = now.date().isoformat() + "-" + fixture_slug
    run = args.output.resolve() / group / run_id
    revision = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, timeout=5,
                              capture_output=True, text=True, check=True).stdout.strip()
    run.mkdir(parents=True, exist_ok=False)
    rows = ["R%02d" % n for n in range(1, 18)
            if not (n == 14 and args.model not in {"TMP116", "TMP116N"}
                    or n in (15, 16) and args.model in {"TMP116", "TMP116N"})]
    summary = {"physical": "BLOCKED", "primary": "NOT RUN", "restoration": "NOT RUN", "mode": "serial",
               "suites": {"observe": "NOT RUN", "poll-ready": "NOT RUN", "soak-ready": "NOT RUN",
                          "volatile-cycle": "NOT RUN"},
               "utc": now.isoformat(), "runner_revision": revision, "python": sys.version,
               "platform": platform.platform(), "handoff_sha256": digest(HANDOFF),
               "protocol_sha256": digest(ROOT / "docs/cli-protocol.md"), "image": image,
               "fixture": {name: getattr(args, name) for name in required if name not in {"grant", "output", "image"}},
               "grant_source": args.grant, "grant_sha256": hashlib.sha256(original).hexdigest(),
               "grant_interpretation": interpretation,
               "applicable_rows": rows + ["F01", "F03", "F11", "F13", "F15"],
               "unresolved": ["F08 word coherence", "F09 latch and re-arm", "F10 saturation and comparator ordering",
                              "averaging timing; observations describe sequential register reads"],
               "control_lines": {"dtr_requested": False, "rts_requested": False, "reset_command": False,
                                 "reset_on_open": "unmeasured; OS or USB adapter may pulse control lines"},
               "runner_files_sha256": {p.name: digest(p) for p in Path(__file__).parent.glob("hil_tmp11x_*.py")},
               "plan": plan}
    wire = None
    try:
        with (run / "transcript.jsonl").open("x", encoding="ascii", newline="\n") as transcript:
            verify_scope()
            with host_timer_resolution(summary), open_port(args) as port:
                summary["physical"] = "FAIL"
                per_sample = SOAK_SAMPLE_BYTES if args.soak_poll_ms is None or args.soak_poll_ms >= 5 else DENSE_SAMPLE_BYTES
                wire = SerialWire(port, transcript, LIMIT + (args.soak_ready or 0) * per_sample)
                ok = asyncio.run(run_session(args, wire, summary, run, verify_scope))
                summary["physical"] = "PASS" if ok else "FAIL"
    except (OSError, ValueError, asyncio.TimeoutError, KeyboardInterrupt) as error:
        summary["error"] = str(error) or type(error).__name__
        if wire is not None:
            summary["physical"] = "FAIL"
            summary["continuity"] = "unconfirmed after interrupted session"
            active = summary.get("active_suite", "observe")
            summary["suites"][active] = summary["primary"] = "FAIL"
            if active == "soak-ready" and "soak" in summary:
                # Sensor statuses end the soak inside the campaign; this is the host side.
                summary["soak"]["loss"] = "host link or protocol: " + summary["error"]
            if active == "volatile-cycle" and "trial" not in summary and (run / "baseline.json").exists():
                # The first mutation may already have reached this target.
                summary["restoration"] = "BLOCKED"
    summary.pop("active_suite", None)
    verdicts = summary["suites"].values()
    summary["counts"] = {"requests_sent": wire.requests if wire else 0, "lines_read": wire.lines if wire else 0,
                         "suites_passed": sum(v == "PASS" for v in verdicts),
                         "suites_attempted": sum(v != "NOT RUN" for v in verdicts)}
    try:
        write_json(run / "summary.json", summary)
        if wire is not None:
            publish(run, ROOT / "docs/hil" / group / run_id, archive_raw=args.archive_raw)
    except OSError as error:
        print(json.dumps({"physical": "FAIL" if wire else "BLOCKED", "primary": summary["primary"],
                          "restoration": summary["restoration"], "acquisition_directory": str(run),
                          "reason": f"could not retain complete campaign evidence: {error}"}))
        return 1 if wire else 2
    print(json.dumps({"physical": summary["physical"], "summary": str(run / "summary.json"),
                      "reason": summary.get("error")}))
    return {"PASS": 0, "FAIL": 1, "BLOCKED": 2}[summary["physical"]]


def main(argv):
    args = parser().parse_args(argv)
    try:
        return execute(args)
    except (ValueError, OSError, subprocess.SubprocessError) as error:
        print(json.dumps({"physical": "BLOCKED", "reason": str(error)}))
        return 2
