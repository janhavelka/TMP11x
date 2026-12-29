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
import shlex
import shutil
import subprocess
import sys
import time
from dataclasses import asdict
from datetime import datetime, timezone
from uuid import uuid4

from hil_tmp11x_images import INVENTORY, TraceUnavailable, accepted_image as match_image, mutating, profile_mutation
from hil_tmp11x_images import SEGMENT_PROFILES, check_image_routes, selects_reset
from hil_tmp11x_segment import direct_plan, run_direct, validate_direct
from hil_tmp11x_adoption import candidate_settings
import hil_tmp11x_budget as cycles
from hil_tmp11x_observations import TMP116_MODELS
from hil_tmp11x_reset import run_reset_unverified
from hil_tmp11x_scratch import run_scratch, validate_scratch
from hil_tmp11x_trigger import run_trigger_only
from hil_tmp11x_power_on import WITNESS, validate_power_on
from hil_tmp11x_protocol import MODELS, ProtocolError, integer, require_scope
from hil_tmp11x_trace_plan import build_trace_plan, capture_cell
import hil_tmp11x_restoration as restoration


ROOT = Path(__file__).resolve().parents[1]
HANDOFF = ROOT / "docs" / "firmware-cli-handoff.md"
GRANT_FIELDS = (*restoration.UNIT_FIELDS, "campaigns")
SEGMENT_ACTIONS = tuple(SEGMENT_PROFILES.values())
SCOPE_FIELDS = {*GRANT_FIELDS, "exclusive", "scratch_write", "physical_unit", *cycles.PROGRAM_FIELDS,
                "participants", "capacity"}
# Grant classes: observe (reads, read-only soaks), volatile-cycle (the cycle trial),
# volatile (stage 41 campaigns, the one-shot soak and trigger-only), upload and power-cycle.
CAMPAIGN_NAMES = ("mode", "avg", "limits", "offset", "recover", "reset", "reset-marker", "jobs")
# All reset paths require volatile AND addressed-reset. A legacy volatile-reset
# token can appear in existing grants but cannot supply either permission.
GRANT_CLASSES = {"observe", "trace", "volatile-trace", "volatile-cycle", "volatile", "volatile-soak", "volatile-reboot", "volatile-restore", "upload", "power-cycle",
                 "addressed-reset", "traceability-loss", *("volatile-" + name for name in CAMPAIGN_NAMES)}
SELECTIONS = ("physical_unit", *cycles.PROGRAM_FIELDS, "provision_log", "segment_action", "participants", "capacity", "bind",
              "adopt", "retained_temp", "trigger_only", "reset_unverified", "scratch_write", "power_on_image", "compare_defaults",
              "soak_ready", "campaign", "soak_oneshot", "soak_watch",
              "expect_absent", "repeat", "reboot_recovery", "reboot_command", "restore_baseline", "restore_witness")
# Bound only when a watch soak is selected, because both have defaults.
CADENCE = ("soak_interval_ms", "soak_window")
SEVERITY = ("PASS", "NOT RUN", "INCONCLUSIVE", "BLOCKED", "FAIL")
LIMIT = 1024 * 1024
CAMPAIGN_BYTES = 4 * 1024 * 1024
WATCH_SAMPLE_BYTES = 2048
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
    scope_keys = {*SCOPE_FIELDS, "trace_plan", "segment_action"}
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
    if not isinstance(interpreted, dict) or not required <= set(interpreted) <= {*required, *SELECTIONS, *CADENCE, "trace_plan"}:
        raise Blocked("manual grant interpretation has missing or unknown fields")
    check_trace_plan(interpreted, args)
    watch = getattr(args, "soak_watch", None) is not None or getattr(args, "soak_oneshot", None) is not None
    for key in CADENCE:
        selected = getattr(args, key, None) if watch else None
        if (selected is not None or key in interpreted) and (
                type(interpreted.get(key)) is not type(selected) or interpreted[key] != selected):
            raise Blocked(f"reviewed grant and selected {key} differ")
    # Each optional selection is bound in both directions with its exact JSON type.
    for key in SELECTIONS:
        selected = getattr(args, key, None)
        if selected is False or (key == "repeat" and selected == 1):
            selected = None  # An unset flag or a single pass needs no interpretation field.
        if (selected is not None or key in interpreted) and (
                type(interpreted.get(key)) is not type(selected) or interpreted[key] != selected):
            raise Blocked(f"reviewed grant and selected {key} differ")
    if interpreted["grant_sha256"] != hashlib.sha256(raw).hexdigest():
        raise Blocked("interpretation does not match the original grant digest")
    if not isinstance(interpreted["note"], str) or not interpreted["note"].strip():
        raise Blocked("manual grant interpretation needs the applicable restrictions")
    for key in ("bus_hz", "poll_ready", "trial_cycle"):
        selected = getattr(args, key)
        if type(interpreted[key]) is not type(selected) or interpreted[key] != selected:
            raise Blocked(f"reviewed grant and selected {key} differ")
    return interpreted


def check_trace_plan(fields, args):
    selected = getattr(args, "trace_plan", None)
    if selected is None and (getattr(args, "trace_sweep", None) or getattr(args, "avg_timing", None) == "trace"):
        raise Blocked("the trace selection has no frozen plan")
    if selected is not None or "trace_plan" in fields:
        # JSON encoding distinguishes nested integers and booleans during the comparison.
        if selected is None or json.dumps(fields.get("trace_plan"), sort_keys=True) != json.dumps(selected, sort_keys=True):
            raise Blocked("authorized trace_plan differs from the frozen selection")


def reset_marker(args):
    return "reset-marker" in (getattr(args, "campaign", None) or ())


def require_binding(args):
    if (args.model not in MODELS or args.address not in (72, 73, 75)
            or any(getattr(args, key, None) for key in ("segment_action", "reboot_recovery", "restore_baseline",
                                                        "restore_witness", "program_words"))):
        raise Blocked("--bind requires a model and an admitted direct address without segment, PROGRAM, reboot or restore")


def require_marker(args):
    other = ("compare_defaults", "adopt", "retained_temp", "trigger_only", "reset_unverified", "scratch_write",
             "expect_absent", "poll_ready", "reboot_recovery", "restore_baseline", "restore_witness",
             "trace_plan", "segment_action")
    if (args.campaign != ["reset-marker"] or tuple(getattr(args, "power_on_image", None) or ()) != WITNESS
            or args.model not in MODELS or args.model in TMP116_MODELS or getattr(args, "repeat", 1) != 1
            or any(getattr(args, key, None) for key in other)
            or any(getattr(args, key, None) is not None for key in ("trial_cycle", "soak_ready", "soak_watch", "soak_oneshot"))):
        raise Blocked("reset-marker needs a supported model and runs alone with --power-on-image")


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
        scope_fields = SCOPE_FIELDS.copy()
        if review is None:
            scope_fields.add("trace_plan")
        if not isinstance(fields, dict) or set(fields) - scope_fields:
            raise ValueError("unrecognized fields")
        if review is None:
            check_trace_plan(fields, args)
        for key in GRANT_FIELDS:
            if key not in fields:
                raise ValueError(f"missing {key}")
        address = fields["address"]
        if type(address) is not int:
            address = int(address, 0)
        for key in ("fixture", "port", "model", "route", "peers"):
            if fields[key] != getattr(args, key):
                raise Blocked(f"grant and selected {key} differ")
        provisioning = getattr(args, "provision_log", False)
        if (75 if provisioning else args.address) != address or args.route != "direct":
            raise Blocked("grant requires a different address or route")
        campaigns = fields["campaigns"]
        if isinstance(campaigns, str):
            campaigns = [name.strip() for name in campaigns.split(",")]
        if not isinstance(campaigns, list) or not all(isinstance(name, str) for name in campaigns):
            raise ValueError("invalid campaign list")
        programming = getattr(args, "program_words", None) is not None
        program_reset = programming and args.reload == "general-call-reset" and (
            args.mode == "program-budget" or
            (args.mode == "program-dispatch" and getattr(args, "confirm_general_call_reset", False) is True))
        host_segment = getattr(args, "mode", None) == "segment-fixture"
        segment = host_segment or bool(getattr(args, "segment_action", None))
        allowed = set(SEGMENT_ACTIONS) | {"observe"} if segment else GRANT_CLASSES
        if getattr(args, "bind", False):
            require_binding(args)
            allowed = allowed | {"bind"}
        if program_reset:
            allowed = allowed | {"general-call-reset"}
        if provisioning:
            if (args.mode != "program-fixture" or not programming
                    or args.restore_after_reload != args.restart_before_reload
                    or fields.get("physical_unit") != "native-unit.1" or "provision-log" not in campaigns):
                raise Blocked("log provisioning requires the direct native fixture and explicit permission")
            allowed = allowed | {"provision-log"}
        if set(campaigns) - allowed - ({"nonvolatile"} if programming else set()):
            raise Blocked("unsupported campaign qualification or restriction in grant")
        if "observe" not in campaigns:
            raise Blocked("observation is outside the grant")
        if getattr(args, "trace_plan", None) and "trace" not in campaigns:
            raise Blocked("firmware trace polling is outside the grant")
        if ("exclusive" in fields and type(fields["exclusive"]) is not bool
                and fields["exclusive"] not in ("yes", "no")):
            raise ValueError("invalid exclusive field")
        exclusive = fields.get("exclusive") is True or fields.get("exclusive") == "yes"
        if getattr(args, "bind", False) and (not exclusive or (review is None and "bind" not in campaigns)):
            raise Blocked("--bind requires exclusive scope and explicit bind permission")
        if segment:
            action = args.segment_action
            if not host_segment:
                validate_direct(args)
            if (action not in SEGMENT_ACTIONS or action not in campaigns or not exclusive or programming
                    or {"scratch_write", "physical_unit"} & fields.keys()
                    or (not host_segment and set(campaigns) != {"observe", action})):
                raise Blocked("segment fixture requires exclusive scope and the named action")
            if args.participants != ("72,72,73" if host_segment else "75") or fields.get("participants") != args.participants:
                raise Blocked("grant must match the exact participants in order")
            if action == "alert-response":
                capacity = fields.get("capacity")
                if evidence["method"] == "key-value" and capacity in ("1", "2", "3", "4", "5"):
                    capacity = int(capacity)
                if (type(capacity) is not int or type(args.capacity) is not int
                        or not 1 <= capacity <= 5 or capacity != args.capacity):
                    raise Blocked("grant must match the selected alert-response capacity")
            elif args.capacity is not None or "capacity" in fields:
                raise Blocked("general-call-reset takes no capacity")
        elif program_reset:
            if getattr(args, "capacity", None) is not None or "capacity" in fields:
                raise Blocked("general-call-reset takes no capacity")
            if args.bus_hz != 100000 or getattr(args, "participants", None) != "75":
                raise Blocked("PROGRAM reset requires --participants 75 and --bus-hz 100000")
        elif {"participants", "capacity"} & fields.keys() or getattr(args, "participants", None) is not None:
            raise Blocked("segment scope requires a segment selection")
        scratch = getattr(args, "scratch_write", None)
        if (programming or scratch or reset_marker(args) or "physical_unit" in fields
                or getattr(args, "physical_unit", None) is not None):
            cycles.check_unit(fields.get("physical_unit"))
            if fields["physical_unit"] != getattr(args, "physical_unit", None):
                raise Blocked("grant and selected physical unit differ")
        if programming:
            if scratch or "scratch_write" in fields:
                raise Blocked("programming and locked scratch require separate selections")
            for name in cycles.PROGRAM_FIELDS:
                if fields.get(name) != getattr(args, name):
                    raise Blocked(f"grant and selected {name} differ")
            cycles.check_plan({**fields, "address": address, "campaigns": campaigns}, allow_reset=program_reset)
        elif set(cycles.PROGRAM_FIELDS).intersection(fields):
            raise Blocked("programming fields require a programming selection")
        if programming or segment:
            evidence["grant_sha256"] = hashlib.sha256(raw).hexdigest()
            evidence["interpretation_sha256"] = hashlib.sha256(review).hexdigest() if review else None
        if scratch:
            index, raw_word = validate_scratch(args.model, scratch)
            if not exclusive or not {"volatile", "traceability-loss"}.issubset(campaigns):
                raise Blocked("scratch-write requires volatile, traceability-loss and exclusive scope")
            if fields.get("scratch_write") != f"{index} {raw_word}":
                raise Blocked("grant must name the exact scratch_write index and raw value")
        if selects_reset(args) and (not exclusive or not {"volatile", "addressed-reset"}.issubset(campaigns)):
            raise Blocked("addressed reset requires volatile, addressed-reset and exclusive scope")
        if reset_marker(args):
            # A reviewed interpretation already binds the exact campaign and witness.
            if review is None and "volatile-reset-marker" not in campaigns:
                raise Blocked("structured grant must explicitly include volatile-reset-marker")
            require_marker(args)
        if getattr(args, "trigger_only", None) and (not exclusive or "volatile" not in campaigns):
            raise Blocked("trigger-only requires volatile and exclusive scope")
        if getattr(args, "retained_temp", False) and not exclusive:
            raise Blocked("retained TEMP requires exclusive scope")
        if getattr(args, "power_on_image", None) and not exclusive:
            raise Blocked("power-on image requires exclusive scope")
        if getattr(args, "restore_baseline", None) and (
                review is None or not exclusive or "volatile-restore" not in campaigns):
            raise Blocked("restoration requires an exclusive reviewed interpretation naming the baseline and volatile-restore")
        frozen_repeat = getattr(args, "trace_plan", None) and (getattr(args, "trace_sweep", None)
                                                               or getattr(args, "campaign", None) == ["avg"])
        if review is None and ((getattr(args, "repeat", 1) > 1 and not frozen_repeat) or getattr(args, "reboot_recovery", False)):
            raise Blocked("--repeat and --reboot-recovery need a reviewed interpretation that binds the count "
                          "and the reset command")
        if args.trial_cycle is not None and ("volatile-cycle" not in campaigns or not exclusive):
            raise Blocked("volatile cycle and restoration require explicit exclusive fixture scope")
        needed = ["volatile-" + name for name in getattr(args, "campaign", None) or ()]
        if getattr(args, "trace_sweep", None) == "guarded":
            needed.append("volatile-trace")
        if getattr(args, "soak_oneshot", None) is not None:
            needed.append("volatile-soak")
        if getattr(args, "reboot_recovery", False):
            needed.append("volatile-reboot")
        for name in needed:
            if not exclusive or ("volatile" not in campaigns and name not in campaigns):
                raise Blocked(f"{name} and its restoration require the volatile or {name} class and exclusive scope")
        evidence["scope"] = {**fields, "address": address, "campaigns": campaigns}
        return evidence
    except Blocked:
        raise
    except (ValueError, TypeError, RecursionError) as error:
        raise Blocked(f"cannot validate grant fields (see --grant-interpretation for prose): {error}") from error


def reduce_verdict(summary):
    """FAIL over BLOCKED over INCONCLUSIVE; PASS only when run_session confirmed it."""
    verdicts = summary["suites"].values()
    if "FAIL" in verdicts:
        return "FAIL"
    if "BLOCKED" in verdicts:
        return "BLOCKED"
    return "INCONCLUSIVE" if summary.get("inconclusive") or "INCONCLUSIVE" in verdicts else "FAIL"


def campaign_list(text):
    names = [name.strip() for name in text.split(",")]
    if not names or any(name not in CAMPAIGN_NAMES for name in names) or len(set(names)) != len(names):
        raise argparse.ArgumentTypeError("expected distinct names from " + ",".join(CAMPAIGN_NAMES))
    # Run in the stage 41 order regardless of the order given.
    return [name for name in CAMPAIGN_NAMES if name in names]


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
        image = match_image(args, INVENTORY)
        check_protocol(args, image)
        return image
    except TraceUnavailable:
        raise
    except (OSError, ValueError) as error:
        raise Blocked(str(error)) from error


def check_protocol(args, image):
    if getattr(args, "protocol", None) not in (None, image["protocol"]):
        raise Blocked("selected --protocol differs from the accepted image")
    if getattr(args, "bind", False):
        require_binding(args)
        if image["protocol"] != 2 or image["address_mask"] not in (1, 3, 8) or not (
                image["address_mask"] & (1 << (args.address - 72))):
            raise Blocked("--bind requires a protocol 2 image authorizing the exact address")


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
        self.before_write = None
        self.before_continue = None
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

    async def readline(self, limit=1024):
        while True:
            end = self.input.find(b"\n")
            if end >= 0:
                line = bytes(self.input[:end + 1])
                del self.input[:end + 1]
                self.lines += 1
                return line
            if len(self.input) >= limit:
                raise ProtocolError(f"serial reply exceeded {limit} bytes including LF")
            data = self.port.read(min(256, limit - len(self.input)))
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
            if self.before_write is not None:
                self.before_write()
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
            if self.output and self.before_continue is not None:
                # The remaining fragment can contain the LF that dispatches the command.
                self.before_continue()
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


def open_port(args, *, exclusive=False):
    try:
        import serial
    except ImportError as error:
        raise Blocked("serial mode requires the optional pyserial package") from error
    if not hasattr(serial, "Serial"):
        raise Blocked("serial mode requires pyserial (serial.Serial unavailable)")
    # Windows opens serial ports exclusively. On POSIX, serialize mutations and witnessed captures at open.
    exclusive = (exclusive or mutating(args) or getattr(args, "power_on_image", None)
                 or getattr(args, "retained_temp", False) or getattr(args, "bind", False))
    options = {"exclusive": True} if os.name == "posix" and exclusive else {}
    port = serial.Serial(port=None, baudrate=args.baud, timeout=0, write_timeout=min(.05, args.timeout), **options)
    try:
        port.dtr = False
        port.rts = False
        port.port = args.port
        port.open()
    except BaseException:
        port.close()
        raise
    return port


async def run_sweep(session, plan, observation, bus, as_found, summary, run, verify_scope, disposition):
    from hil_tmp11x_trace_sweep import sweep_trial

    guarded = plan["selection"] == "guarded"
    suite = summary["active_suite"] = "trace-sweep"
    results = summary["trace_sweep"] = []
    summary["suites"][suite] = "INCONCLUSIVE"
    for cell_index, template in enumerate(plan["cells"]):
        cell_result = {"interval_us": template["interval_us"], "requested_repetitions": plan["repetitions"],
                       "repetitions": [], "verdict": "INCONCLUSIVE"}
        results.append(cell_result)
        for repetition in range(plan["repetitions"] + 1):
            verify_scope()
            cell = capture_cell(template, repetition)
            label = f"trace-{cell_index}-{repetition}"

            def persist(baseline):
                write_json(run / f"baseline-{label}.json", baseline)
                if disposition:
                    disposition.begin(suite, repetition, baseline, session._last_counts["data_writes"])
                    session.restoration_checkpoint = disposition.checkpoint
                summary["restorations"][suite] = "BLOCKED"

            try:
                outcome = await sweep_trial(session, cell, guarded, persist, verify_scope, identity=observation.identity,
                                            bus=bus, as_found=as_found)
            except (OSError, ValueError, asyncio.TimeoutError, KeyboardInterrupt) as error:
                interrupted = {"capture_complete": False, "verdict": "INCONCLUSIVE", "repetition": repetition,
                               "reason": str(error) or type(error).__name__, "start_offset_us": cell["start_offset_us"]}
                if repetition:
                    cell_result["repetitions"].append(interrupted)
                else:
                    cell_result["qualification"] = {**interrupted, "schedule_qualified": False}
                raise
            if disposition:
                disposition.finish(outcome)
                if disposition.record and disposition.record["status"] == "OPEN" and outcome["restoration"] == "NOT RUN":
                    outcome.update(restoration="BLOCKED", restoration_error="persisted preimage has no verified close")
            if guarded:
                summary["restorations"][suite] = outcome["restoration"]
            trace = outcome.get("trace", {})
            path = run / f"{label}.json"
            write_json(path, {"cell": cell, "repetition": repetition, "outcome": outcome})
            verified = not guarded or outcome["restoration"] == "PASS"
            complete = bool(verified and outcome["primary"] == "PASS" and trace.get("capture_complete"))
            verdict = trace.get("verdict", "INCONCLUSIVE") if complete else "INCONCLUSIVE"
            if not guarded and complete and trace.get("reason") == "cycle_cadence_only":
                verdict = "PASS"  # Cycle fit resolved; no per-conversion timing verdict at 1 s.
            entry = {"capture_complete": complete, "verdict": verdict, "repetition": repetition,
                     "evidence": path.name, "sha256": digest(path),
                     "reason": outcome.get("primary_error") or outcome.get("restoration_error") or trace.get("reason"),
                     "restoration": outcome["restoration"], "start_offset_us": cell["start_offset_us"]}
            if repetition == 0:
                cell_result["qualification"] = {**entry, "schedule_qualified": complete and trace["schedule_qualified"]}
            else:
                cell_result["repetitions"].append(entry)
                verdicts = [r["verdict"] for r in cell_result["repetitions"]]
                if "FAIL" in verdicts:
                    cell_result["verdict"] = "FAIL"
                elif len(verdicts) == plan["repetitions"] and all(v == "PASS" for v in verdicts):
                    cell_result["verdict"] = "PASS"
            if outcome.get("continuity_lost") or (guarded and outcome["restoration"] in ("BLOCKED", "FAIL")):
                raise Blocked(entry["reason"] or "sweep lost its verified restoration")
            if not repetition and not cell_result["qualification"]["schedule_qualified"]:
                break
    summary["suites"][suite] = max((cell["verdict"] for cell in results), key=SEVERITY.index)
    summary["primary"] = summary["suites"][suite]


async def run_session(args, wire, summary, run, verify_scope, *, disposition=None, held=None):
    from hil_tmp11x_runner import ExpectedTarget, ObservationSession
    adopt = getattr(args, "adopt", None)
    witness = getattr(args, "power_on_image", None)
    retained = getattr(args, "retained_temp", False)
    trigger = getattr(args, "trigger_only", None)
    reset = getattr(args, "reset_unverified", False)
    marker = reset_marker(args)
    bind = getattr(args, "bind", False)
    scratch = getattr(args, "scratch_write", None)
    segment = getattr(args, "segment_action", None)
    check_protocol(args, summary["image"])
    try:
        check_image_routes(args, summary["image"])
    except ValueError as error:
        raise Blocked(str(error)) from error
    if trigger:
        require_trigger(args)
    if retained and not adopt:
        raise Blocked("retained TEMP requires explicit adoption")
    if marker:
        require_marker(args)
    summary["active_suite"] = "reset-unverified" if reset else "power-on-image" if witness else "observe"
    if scratch:
        summary["active_suite"] = "scratch-write"
    if segment:
        summary["active_suite"] = segment
        verify_scope()
    if bind:
        selected_suite = summary["active_suite"]
        summary["active_suite"] = "bind"
        require_scope(verify_scope)
    expected = ExpectedTarget(args.library, args.firmware, args.build, args.target, args.model, args.address,
                              protocol=summary["image"]["protocol"])
    session = ObservationSession(wire, wire, expected, timeout=args.timeout, byte_limit=wire.limit,
                                 boot_default="TMP117" if segment or bind else None)
    # A prior connection's captured, checksummed bootstrap must not satisfy this opening.
    await session.connect(bootstrap_id=1 + secrets.randbelow(0xffffffff))
    summary["session"] = session.session
    if bind:
        summary["bind"] = await session.bind_selected(args.model, bus_hz=args.bus_hz,
                                                      address_mask=summary["image"]["address_mask"],
                                                      verify_scope=verify_scope)
        require_scope(verify_scope)
        summary["suites"]["bind"] = "PASS"
        summary["active_suite"] = selected_suite
    if reset or scratch or segment:
        if segment:
            result = summary["segment"] = {}
            await run_direct(session, args, result, verify_scope)
            if not result["ok"]:
                summary["error"] = result["error"]
        elif scratch:
            def save_preimage(record):
                summary["scratch_write"] = record
                write_json(run / "scratch-preimage.json", dict(record, selection=scratch, image=summary["image"],
                                                               fixture=summary["fixture"], grant_sha256=summary["grant_sha256"]))

            result = await run_scratch(session, scratch, verify_scope=verify_scope, save_preimage=save_preimage,
                                       bus_hz=args.bus_hz, address_mask=summary["image"]["address_mask"])
            summary["scratch_write"] = result
            if not result["ok"]:
                summary["error"] = result["error"]
        else:
            result = await run_reset_unverified(session, verify_scope=verify_scope, bus_hz=args.bus_hz,
                                                address_mask=summary["image"]["address_mask"])
            summary["reset_unverified"] = result
            if not result["ok"]:
                summary["error"] = "reset-unverified stopped at " + result.get("issue", result["identity"])["status"]
        summary["bus"] = result["bus"]
        pending = wire.port.read(1024)
        if pending:
            wire.record("rx", pending)
        if wire.input or pending:
            raise ProtocolError("unexpected trailing serial bytes")
        verdict = "PASS" if result["ok"] else result.get("verdict", "FAIL")
        summary["suites"][summary["active_suite"]] = summary["primary"] = verdict
        return result["ok"]
    bus = (await session.observe("bus")).terminal
    summary["bus"] = bus
    if bus["status"] != "OK" or bus.get("bus_hz") != str(args.bus_hz):
        raise ProtocolError("firmware did not confirm declared bus speed")
    if integer(bus, "authorized_mask", 0, 15) != summary["image"]["address_mask"]:
        raise ProtocolError("firmware address mask differs from the accepted image profile")
    if retained:
        caps = (await session.observe("caps")).terminal
        if caps["status"] != "OK" or caps.get("retained_temp") != "1":
            raise Blocked("live binding does not support retained TEMP")
        verify_scope()
    if witness:
        power_on = await session.run_power_on_image(*witness, compare=args.compare_defaults,
                                                    verify_scope=verify_scope, fresh=marker)
        summary["power_on_image"] = asdict(power_on)
        summary["suites"]["power-on-image"] = summary["primary"] = "PASS" if power_on.ok else "FAIL"
        if not power_on.ok:
            status = (power_on.comparison or power_on.capture.terminal)["status"]
            summary["error"] = "selected defaults differ" if status == "OK" else f"power-on image returned {status}"
        if not marker or not power_on.ok:
            pending = wire.port.read(1024)
            if pending:
                wire.record("rx", pending)
            if wire.input or pending:
                raise ProtocolError("unexpected trailing serial bytes")
            return power_on.ok
        summary["active_suite"] = "observe"
        require_scope(verify_scope)
    if held:
        summary["active_suite"] = "restore"
        verify_scope()
        directory, record = held
        try:
            outcome = await restoration.restore(session, bus, record, verify_scope, witnessed=bool(args.restore_witness))
        except (ValueError, KeyError) as error:
            raise Blocked(f"held baseline could not be restored: {error}") from error
        pending = wire.port.read(1024)
        if pending:
            wire.record("rx", pending)
        if wire.input or pending:
            raise ProtocolError("unexpected serial bytes after restoration")
        verify_scope()
        proof = {"unit": record["unit"], "baseline_sha256": record["baseline_sha256"],
                 "readback": restoration.state(outcome["restoration_readback"]), "session": session.session,
                 "grant_sha256": summary["grant_sha256"], "interpretation_sha256": summary["interpretation_sha256"],
                 "run": f"{run.parent.name}/{run.name}", "steps": outcome["restore_steps"],
                 "data_writes": [outcome["writes_before"], outcome["writes_after"]],
                 "witness_sha256": args.restore_witness}
        restoration.replace_json(directory / ("restored-" + record["baseline_sha256"] + ".json"), proof)
        summary["restore"] = outcome
        summary["suites"]["restore"] = summary["primary"] = summary["restoration"] = "PASS"
        return True
    if getattr(args, "expect_absent", False):
        # Negative test: the selected address holds no device on this bus.
        from hil_tmp11x_campaigns import run_absent_campaign
        summary["active_suite"] = "absent"
        verify_scope()
        absent = summary["absent"] = await run_absent_campaign(session)
        summary["suites"]["absent"] = summary["primary"] = "PASS" if absent["ok"] else "FAIL"
        if not absent["ok"]:
            summary["error"] = absent["failure"]
        pending = wire.port.read(1024)
        if pending:
            wire.record("rx", pending)
        if wire.input or pending:
            summary["suites"]["absent"] = summary["primary"] = "FAIL"
            raise ProtocolError("unexpected trailing serial bytes")
        return absent["ok"]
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
    suites = summary["suites"]

    def proceed():
        # Unresolved timing or a NOT RUN experiment is not a device failure.
        return not any(verdict in ("FAIL", "BLOCKED") for verdict in suites.values())

    reset_image = None
    if result.ok:
        # The comparator trial compares against these live values observed before any write.
        from hil_tmp11x_trial import _profile
        try:
            reset_image = _profile(result.registers, args.model, result.identity["raw"], protocol=expected.protocol)
        except ValueError:
            reset_image = None
    trace_plan = getattr(args, "trace_plan", None)
    if trace_plan and result.ok:
        summary["active_suite"] = "trace-sweep" if args.trace_sweep else "volatile-avg"
        caps = result.capabilities
        clock_limit = min(c["limits"]["max_clock_us"] for c in trace_plan["cells"])
        try:
            clock = integer(caps, "clock_us", 1, clock_limit)
        except ProtocolError as error:
            raise Blocked(f"unqualified live trace clock: {error}") from error
        if ("trace" not in summary["image"]["route_classes"] or caps.get("trace") != "1"
                or any(c["interval_us"] < clock for c in trace_plan["cells"])):
            raise Blocked("receipt and live capabilities do not qualify the requested trace clock")
        if mutating(args) and "volatile-cycle" not in summary["image"]["route_classes"]:
            raise Blocked("trace mutation requires a qualified volatile image")
        verify_scope()

    fixture = {"alert_wired": args.alert.strip().lower() not in ("not connected", "open", "none", "nc")
               if isinstance(getattr(args, "alert", None), str) else False,
               "power_cycle": "power-cycle" in (summary.get("grant_interpretation") or {}).get("scope", {}).get(
                   "campaigns", []),
               "reset_image": reset_image}
    if marker and result.ok:
        # A new observation must start on this boot, at the exact end of the witnessed scan.
        for key in ("id", "reads", "pointer_writes", "data_writes", "retained_reads", "mux_writes"):
            if result.initial[key] != power_on.after_capture[key]:
                raise ProtocolError(f"{key} changed between power-on image and reset-marker observation")
        if result.identity["raw"] != power_on.capture.terminal["id"] or reset_image is None:
            raise Blocked("reset-marker requires the original identity and a safe live profile")
        fixture["power_on_image"] = power_on

    def sink_to(name):
        samples = (run / name).open("x", encoding="ascii", newline="\n")
        def sink(row):
            samples.write(json.dumps(row, sort_keys=True) + "\n")
            samples.flush()
        return samples, sink

    def record_mutation(suite, outcome):
        if disposition:
            disposition.finish(outcome)
        summary["primary"] = outcome["primary"]
        restored = outcome["restoration"]
        summary["restorations"][suite] = restored
        if outcome["primary"] in ("NOT RUN", "BLOCKED") and restored == "NOT RUN":
            suites[suite] = outcome["primary"]
        elif outcome["primary"] == "PASS" and restored == "PASS":
            # A measured step the host could not resolve keeps the suite from a PASS.
            suites[suite] = "INCONCLUSIVE" if outcome.get("inconclusive") else "PASS"
        else:
            suites[suite] = "FAIL"
        if outcome.get("primary_error") or outcome.get("restoration_error"):
            summary["error"] = outcome.get("restoration_error") or outcome["primary_error"]

    summary.setdefault("restorations", {})

    def persist_baseline(baseline, filename, iteration=1, name=None):
        if disposition:
            disposition.begin(summary["active_suite"], iteration, baseline, session._last_counts["data_writes"])
            session.restoration_checkpoint = disposition.checkpoint
        if iteration == 1:
            write_json(run / filename, baseline)
        else:
            with (run / "repeat-baselines.jsonl").open("a", encoding="utf-8", newline="\n") as out:
                out.write(json.dumps({"iteration": iteration, "campaign": name, "baseline": baseline},
                                     sort_keys=True) + "\n")
                out.flush()
                os.fsync(out.fileno())
    if result.ok and adopt:
        summary["active_suite"] = "adopt"
        adoption = await session.run_adopt(*adopt, verify_scope=verify_scope)
        summary["adoption"] = asdict(adoption)
        status = adoption.terminal["status"]
        suites["adopt"] = summary["primary"] = "PASS" if status == "OK" else "FAIL"
        if status != "OK":
            summary["error"] = f"adoption returned {status}"
        elif trigger:
            summary["active_suite"] = "trigger-only"
            shot = await run_trigger_only(session, adoption, adopt, quiescent=trigger, verify_scope=verify_scope,
                                          bus_hz=args.bus_hz, address_mask=summary["image"]["address_mask"])
            summary["trigger_only"] = shot
            suites["trigger-only"] = summary["primary"] = "PASS" if shot["ok"] else "FAIL"
            if not shot["ok"]:
                failure = shot.get("config", shot["issue"])
                summary["error"] = f"{failure['cmd']} returned {failure['status']}"
        elif retained:
            summary["active_suite"] = "retained-temp"
            pair = await session.run_retained_temp(verify_scope=verify_scope)
            summary["retained_temp"] = asdict(pair)
            suites["retained-temp"] = summary["primary"] = "PASS" if pair.ok else "FAIL"
            if not pair.ok:
                failure = pair.retained or pair.ordinary
                summary["error"] = f"{failure['cmd']} returned {failure['status']}"
    if result.ok and args.poll_ready:
        summary["active_suite"] = "poll-ready"
        verify_scope()
        polling = await session.run_polling_campaign(result)
        summary["polling"] = polling
        suites["poll-ready"] = summary["primary"] = polling.get("verdict", "PASS" if polling["ok"] else "FAIL")
        if not polling["ok"]:
            summary["error"] = polling["failure"]
    # The READY soak depends on a resolved polling campaign; later independent suites do not.
    if proceed() and args.soak_ready is not None and suites.get("poll-ready") == "PASS":
        summary["active_suite"] = "soak-ready"
        verify_scope()
        soak = summary["soak"] = {}
        samples, sink = sink_to("soak.jsonl")
        with samples:
            await session.run_soak_campaign(result, args.soak_ready, soak,
                                            snapshot_ms=round(args.soak_snapshot_s * 1000), sink=sink,
                                            poll_ms=args.soak_poll_ms)
        failure = soak.get("failure") or ""
        suites["soak-ready"] = summary["primary"] = (
            "PASS" if soak["ok"] else "NOT RUN" if failure.startswith("NOT RUN") else "FAIL")
        if not soak["ok"]:
            summary["error"] = soak["failure"]
    if proceed() and args.trial_cycle is not None:
        summary["active_suite"] = "volatile-cycle"
        from hil_tmp11x_trial import run_cycle_trial
        def persist(baseline):
            persist_baseline(baseline, "baseline.json")
        trial = await run_cycle_trial(session, args.trial_cycle, persist, verify_scope,
                                      qualified_id=result.identity, qualified_bus=bus)
        summary["trial"] = trial
        record_mutation("volatile-cycle", trial)
    from hil_tmp11x_campaigns import run_campaign, run_oneshot_soak, run_watch_soak
    repeat = getattr(args, "repeat", 1) or 1
    if proceed() and getattr(args, "trace_sweep", None):
        await run_sweep(session, trace_plan, result, bus, reset_image, summary, run, verify_scope, disposition)
    for iteration in range(1, repeat + 1):
        for name in getattr(args, "campaign", None) or ():
            if not proceed():
                break
            suite = summary["active_suite"] = "volatile-" + name
            verify_scope()
            # This attempt's restoration is unverified until it completes.
            summary["restorations"].pop(suite, None)
            def persist(baseline, name=name, iteration=iteration):
                persist_baseline(baseline, f"baseline-{name}.json", iteration, name)
            trace_options = {}
            if name == "avg" and trace_plan:
                trace_options["trace_cells"] = [capture_cell(cell, iteration) for cell in trace_plan["cells"]]
            outcome = await run_campaign(session, name, persist, verify_scope,
                                         qualified_id=result.identity, qualified_bus=bus, fixture=fixture, **trace_options)
            if trace_options:
                raw_path = run / f"trace-avg-{iteration}.json"
                write_json(raw_path, outcome)
                summary.setdefault("avg_trace_files", []).append({"iteration": iteration, "evidence": raw_path.name,
                                                                 "sha256": digest(raw_path)})
                for timing in outcome.get("avg", {}).get("timing", []):
                    timing.pop("publication", None)
            summary.setdefault("campaigns", {})[name] = outcome
            record_mutation(suite, outcome)
            if repeat > 1:
                history = summary.setdefault("repeat", {"iterations": 0, "verdicts": {}})
                history["verdicts"].setdefault(name, []).append(suites[suite])
                history["iterations"] = iteration
                if suites[suite] != "PASS":
                    # Only the last outcome is kept in full; keep why each other iteration differed.
                    history.setdefault("notes", []).append(
                        {"iteration": iteration, "campaign": name, "verdict": suites[suite],
                         **{key: outcome.get(key) for key in ("primary_error", "restoration_error",
                                                               "inconclusive", "not_run") if outcome.get(key)}})
                # The suite keeps the worst verdict of all its iterations.
                suites[suite] = max(history["verdicts"][name], key=SEVERITY.index)
        if not proceed():
            break
    if proceed() and getattr(args, "soak_watch", None) is not None:
        summary["active_suite"] = "soak-watch"
        verify_scope()
        watch = summary["soak_watch"] = {}
        samples, sink = sink_to("soak-watch.jsonl")
        with samples:
            await run_watch_soak(session, args.soak_watch, args.soak_interval_ms, watch,
                                 window_samples=args.soak_window, sink=sink)
        suites["soak-watch"] = summary["primary"] = "PASS" if watch["ok"] else "FAIL"
        if not watch["ok"]:
            summary["error"] = watch["failure"]
    if proceed() and getattr(args, "soak_oneshot", None) is not None:
        summary["active_suite"] = "soak-oneshot"
        verify_scope()
        def persist(baseline):
            persist_baseline(baseline, "baseline-soak-oneshot.json")
        samples, sink = sink_to("soak-oneshot.jsonl")
        with samples:
            outcome = await run_oneshot_soak(session, args.soak_oneshot, args.soak_interval_ms, persist,
                                             verify_scope, qualified_id=result.identity, qualified_bus=bus,
                                             window_samples=args.soak_window, sink=sink)
        summary["soak_oneshot"] = outcome
        record_mutation("soak-oneshot", outcome)
    if proceed() and getattr(args, "reboot_recovery", False):
        summary["active_suite"] = "reboot"
        verify_scope()
        from hil_tmp11x_campaigns import run_reboot_recovery
        from hil_tmp11x_runner import ObservationSession

        async def reconnect():
            # Reboot the MCU with the sensor powered, then join the new boot on the same journal.
            transport = summary.setdefault("reboot_transport", {"command": args.reboot_command})
            verify_scope()
            pending = wire.port.read(1024)
            if pending:
                wire.record("rx", pending)
            if wire.input or pending:
                raise ProtocolError("unexpected serial bytes before the reboot")
            wire.port.close()
            summary["control_lines"]["reset_command"] = True
            # The exit status is advisory: esptool can fail on the vanished USB port after a
            # successful reset. The new boot's session and counters decide; the same boot is
            # restored in place by the campaign.
            try:
                done = await asyncio.to_thread(subprocess.run, shlex.split(args.reboot_command), capture_output=True,
                                               text=True, errors="replace", timeout=120)
                transport.update(command_exit=done.returncode, command_output=(done.stdout + done.stderr)[-2000:])
            except (subprocess.SubprocessError, OSError) as error:
                transport["command_error"] = str(error) or type(error).__name__
            verify_scope()
            for _ in range(60):
                await asyncio.sleep(1)
                try:
                    port = open_port(args)
                    break
                except (OSError, ValueError):
                    continue
            else:
                raise OSError("the serial port did not return after the reboot")
            wire.port = port
            wire.input.clear()
            # Boot output queued before this open is journaled but not parsed; drain until quiet.
            queued, quiet = b"", 0
            for _ in range(50):
                await asyncio.sleep(0.1)
                chunk = port.read(4096)
                queued += chunk
                quiet = 0 if chunk else quiet + 1
                if quiet >= 5:
                    break
            else:
                raise OSError("boot output did not settle after the reboot")
            if queued:
                wire.record("rx_preamble", queued)
            transport["preamble_bytes"] = len(queued)
            fresh = ObservationSession(wire, wire, expected, timeout=args.timeout, byte_limit=wire.limit)
            await fresh.connect(bootstrap_id=1 + secrets.randbelow(0xffffffff))
            transport["new_session"] = fresh.session
            return fresh

        def persist(baseline):
            persist_baseline(baseline, "baseline-reboot.json")
        outcome = await run_reboot_recovery(session, reconnect, persist, verify_scope,
                                            qualified_id=result.identity, qualified_bus=bus)
        summary["reboot"] = outcome
        record_mutation("reboot", outcome)
    # Capture any unsolicited bytes already queued at the final terminal boundary.
    if not getattr(wire.port, "is_open", True):
        raise OSError(summary.get("error") or "the serial port closed during the session")
    pending = wire.port.read(1024)
    if pending:
        wire.record("rx", pending)
    if wire.input or pending:
        suites[summary["active_suite"]] = summary["primary"] = "FAIL"
        raise ProtocolError("unexpected trailing serial bytes")
    restorations = list(summary["restorations"].values())
    summary["restoration"] = (next((r for r in restorations if r not in ("PASS", "NOT RUN")), None)
                              or ("PASS" if "PASS" in restorations else "NOT RUN"))
    # A requested suite that stayed unresolved or NOT RUN keeps the run from a PASS without failing it.
    requested = {"observe", "power-on-image" if witness else None,
                 "adopt" if adopt else None, "retained-temp" if retained else None,
                 "trigger-only" if trigger else None,
                 "poll-ready" if args.poll_ready else None,
                 "soak-ready" if args.soak_ready is not None else None,
                 "volatile-cycle" if args.trial_cycle is not None else None,
                 "trace-sweep" if getattr(args, "trace_sweep", None) else None,
                 *("volatile-" + name for name in getattr(args, "campaign", None) or ()),
                 "soak-watch" if getattr(args, "soak_watch", None) is not None else None,
                 "soak-oneshot" if getattr(args, "soak_oneshot", None) is not None else None,
                 "reboot" if getattr(args, "reboot_recovery", False) else None} - {None}
    if proceed() and any(suites.get(name, "NOT RUN") in ("INCONCLUSIVE", "NOT RUN") for name in requested):
        summary["inconclusive"] = True
    return proceed() and not summary.get("inconclusive") and summary["restoration"] in ("PASS", "NOT RUN")


def fixture_slug(fixture):
    return re.sub(r"[^A-Za-z0-9_-]+", "-", fixture).strip("-")[:64] or "fixture"


def publish(run, manifest_dir, *, archive_raw=False):
    # Keep a reviewable copy with the manifest, even when the acquisition disk goes offline.
    # With archive_raw, raw files stay in the external acquisition directory and the
    # manifest records their digests; only the summary and any baseline are copied.
    colocated = manifest_dir.resolve() == run.resolve()
    if not colocated and not (manifest_dir / restoration.DISPOSITION).exists():
        manifest_dir.mkdir(parents=True, exist_ok=False)
    hashes = {}
    external = {}
    for path in sorted(run.iterdir()):
        if path.name == restoration.DISPOSITION:
            continue
        archived = manifest_dir / path.name
        if archive_raw and not (path.name == "summary.json" or path.name.startswith("baseline")):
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
    if (manifest_dir / restoration.DISPOSITION).exists():
        hashes[restoration.DISPOSITION] = digest(manifest_dir / restoration.DISPOSITION)
    manifest = {"sha256": hashes, "acquisition_directory": str(run.resolve()), "artifact_location": "."}
    if archive_raw:
        manifest["external"] = external
    write_json(manifest_dir / "manifest.json", manifest)


CAMPAIGN_PLAN = {
    "mode": ["shutdown", "three managed one-shots with readback of MOD after each", "restore the baseline mode"],
    "avg": ["CONV 0, then bound block cadence at AVG 1, 8, 32 and 64 against the selected model's derived criterion",
            "at AVG 64 write shutdown half a block after READY: no READY and an unchanged TEMP for 1.5 blocks",
            "resume: the first block must be a full one", "restore averaging, cycle and mode"],
    "limits": ["read TEMP; alert mode: HIGH latch, acknowledging CONFIG read and re-arm; LOW latch",
               "therm mode: HIGH set, kept by CONFIG reads, hysteresis band and release",
               "restore limits and comparator in the order that keeps therm limits ordered"],
    "offset": ["capture the raw offset preimage or refuse", "apply a managed +1 C offset and check the TEMP shift",
               "restore the exact raw word through the guarded offset path, then release management"],
    "reset": ["change polarity and pin routing, retaining those desired settings across reset",
              "one attributed addressed reset write and readback matching the initial register values",
              "require CONFIG_MISMATCH at CONFIG, initialization cleared and DIRTY trust to pass",
              "restore only with consistent evidence, including a coherent retained-routing failure"],
    "reset-marker": ["capture stored THIGH on a fresh boot after a separately witnessed reload",
                     "verify the unchanged live profile, identity and counters, then persist the baseline",
                     "adopt without writing, then limits LOW MARKER (4 writes) and verify the changed THIGH",
                     "reset once (1 write), require CONFIG_MISMATCH at THIGH and the original live profile",
                     "recover explicitly replays the marker (4 writes), then limits LOW ORIGINAL (4 writes)",
                     "end without writing and verify the full baseline. Stop on uncertainty and retain the hold."],
    "jobs": ["read --fresh until a new conversion", "jobs read and tryfresh under owner polling",
             "cancel a tryfresh job before its first transfer", "jobs recover, configure (same profile) and init",
             "one-shot job in desired shutdown", "TEMP watch stopped after two samples", "restore the baseline mode"],
    "reboot": ["change the cycle under a persisted baseline", "close the port and run --reboot-command",
               "reopen, join the new boot: no write since boot, same ID and EEPROM words, the changed cycle "
               "still in hardware, bound-only with the default desired profile",
               "begin restores the owned profile; end if the baseline was bound-only"],
    "recover": ["invalidate (bus-silent): initialization and trust cleared",
                "recover: replay the owned profile and verify readback; power loss stays NOT RUN"],
}


def parser(*, budget_only=False, program_fixture=False, segment_fixture=False):
    p = argparse.ArgumentParser(description=__doc__, allow_abbrev=False)
    modes = ("program-budget",) if budget_only else ("dry-run", "serial")
    if segment_fixture:
        modes = ("segment-fixture",)
    p.add_argument("mode", choices=("program-fixture",) if program_fixture else modes)
    p.add_argument("--grant", help="original user-written grant path, or - for the visible original message")
    p.add_argument("--grant-interpretation", type=Path,
                   help="reviewed prose scope and original digest in a separate JSON file (see docs/testing.md)")
    if not segment_fixture:
        p.add_argument("--physical-unit", help="stable owner label for this device across fixture moves")
    p.add_argument("--model", choices=sorted(MODELS))
    if not (budget_only or program_fixture):
        p.add_argument("--segment-action", choices=SEGMENT_ACTIONS, required=segment_fixture)
        p.add_argument("--participants", choices=("72,72,73",) if segment_fixture else ("75",), required=segment_fixture)
        p.add_argument("--capacity", type=int, choices=range(1, 6), help="alert-response callback limit")
        confirmation = p.add_mutually_exclusive_group(required=segment_fixture)
        for action in SEGMENT_ACTIONS:
            confirmation.add_argument("--confirm-" + action, dest="confirmed", action="store_const", const=action)
    if segment_fixture:
        p.set_defaults(fixture="host-fixture", port="pipe", address=0x48, route="direct", peers="73",
                       bus_hz=100000, poll_ready=False, trial_cycle=None)
        p.add_argument("--executable", type=Path, required=True, help="compiled tmp11x_cli_segment_fixture")
        p.add_argument("--library", required=True, help="expected linked library version")
        return p
    if program_fixture:
        p.set_defaults(fixture="host-fixture", port="pipe", address=0x48, route="direct", peers="none", bus_hz=100000)
        p.add_argument("--executable", type=Path, required=True, help="compiled PROGRAM fixture")
        p.add_argument("--provision-log", action="store_true",
                       help="enroll a new synthetic direct PROGRAM fixture at address 75")
        p.add_argument("--library", required=True, help="expected linked library version")
        p.add_argument("--output", type=Path, required=True, help="new directory for simulated evidence only")
        p.add_argument("--confirm-nonvolatile", action="store_true", required=True)
        p.add_argument("--acknowledge-traceability-loss", action="store_true")
        p.add_argument("--job-timeout-ms", type=int, default=1000)
        p.add_argument("--cancel-after-steps", type=int)
        p.add_argument("--restore-after-reload", action="store_true",
                       help="verify the simulated power cycle, restore the reserved preimage and verify again")
        p.add_argument("--restart-before-reload", action="store_true",
                       help="restart the controller on the same powered fake before the first reload")
    else:
        p.add_argument("--fixture", help="board/fixture identifier in the grant")
        p.add_argument("--port", help="explicit physical USB serial port")
        p.add_argument("--address", type=lambda s: int(s, 0), choices=range(72, 76))
        p.add_argument("--route", choices=("direct",))
        p.add_argument("--peers", help="exact bus participants from the grant; use none for an isolated device")
        p.add_argument("--bus-hz", type=int)
    if budget_only or program_fixture:
        p.set_defaults(poll_ready=False, trial_cycle=None)
        if budget_only:
            p.add_argument("--ledger", type=Path, required=True, help="existing owner ledger, read only")
            p.add_argument("--participants", choices=("75",), help="sole participant for general-call reset preview")
        p.add_argument("--program-words", required=True, help="ordered pointer:raw pairs separated by commas")
        p.add_argument("--restore-words", required=True, help="original stored words in the same format")
        p.add_argument("--cycle-budget", required=True, help="cumulative pointer:ceiling pairs")
        p.add_argument("--reload", required=True, choices=("power-cycle", "general-call-reset") if budget_only
                       else ("power-cycle",))
        return p
    p.add_argument("--baud", type=int)
    p.add_argument("--package")
    p.add_argument("--supply", help="supply with units, labeled measured or nominal, or unknown")
    p.add_argument("--add0", help="ADD0 wiring")
    p.add_argument("--alert", help="ALERT wiring")
    p.add_argument("--library", help="expected linked library version")
    p.add_argument("--firmware", help="expected firmware source SHA")
    p.add_argument("--build", help="expected application ELF SHA-256")
    p.add_argument("--target", help="expected firmware target chip")
    p.add_argument("--image", type=Path, help="application BIN listed in docs/accepted-images.json")
    p.add_argument("--protocol", type=int, choices=(1, 2),
                   help="plan the selected wire version and require an exact match when using an image")
    p.add_argument("--bind", action="store_true",
                   help="v2 only, select the granted model and address from a fresh TMP117 boot before sensor access")
    p.add_argument("--timeout", type=float, help="positive finite host deadline in seconds")
    p.add_argument("--output", type=Path, help="acquisition directory; each run gets a new directory")
    p.add_argument("--poll-ready", action="store_true", help="run the read-only DATA_READY polling campaign")
    p.add_argument("--power-on-image", nargs=5, metavar="ASSERTION",
                   help="v2 only, witness an already completed reload with " + " ".join(WITNESS))
    p.add_argument("--compare-defaults", nargs=10,
                   metavar=("MASK", "MODE", "CYCLE", "AVG", "LOW", "HIGH", "ALERT", "POL", "PIN", "OFFSET"),
                   help="require selected defaults to match the witnessed image")
    p.add_argument("--retained-temp", action="store_true",
                   help="after --adopt, check an ordinary TEMP read and a two-byte receive under exclusive scope")
    p.add_argument("--trigger-only", choices=("quiescent",),
                   help="assert no outstanding conversion at shutdown adoption, issue once and read CONFIG once")
    p.add_argument("--reset-unverified", action="store_true",
                   help="issue one addressed reset on an uninitialized v2 target without replay or readback")
    p.add_argument("--scratch-write", nargs=3, metavar=("INDEX", "RAW", "ACK"),
                   help="write one locked shadow on a dedicated v2 image, ACK must be acknowledge-traceability-loss")
    p.add_argument("--adopt", nargs=9, metavar=("MODE", "CYCLE", "AVG", "LOW", "HIGH", "ALERT", "POL", "PIN", "OFFSET"),
                   help="v2 only, verify and adopt this live profile after observation without register writes")
    p.add_argument("--trial-cycle", type=int, choices=range(8), help="opt in to a volatile cycle change and restoration")
    p.add_argument("--soak-ready", type=int, metavar="N",
                   help="after --poll-ready, read TEMP after each of N DATA_READY indications (read-only)")
    p.add_argument("--soak-snapshot-s", type=float, default=600.0, metavar="S",
                   help="soak counter snapshot and aggregate window in seconds (default 600)")
    p.add_argument("--soak-poll-ms", type=float, metavar="MS",
                   help="host sleep between soak CONFIG polls (default cycle/64, at least 5 ms; 0 polls back to back)")
    p.add_argument("--campaign", type=campaign_list, metavar="NAMES",
                   help="volatile campaigns, comma-separated from " + ",".join(CAMPAIGN_NAMES)
                        + ". Each restores its baseline. reset-marker runs alone with --power-on-image.")
    p.add_argument("--avg-timing", choices=("console", "trace"), default="console",
                   help="timing method for the guarded avg campaign")
    p.add_argument("--trace-sweep", choices=("guarded", "bind-only"),
                   help="trace AVG 1 / CONV 0 with restoration, or observe the unchanged 1 s / AVG 8 profile")
    p.add_argument("--trace-intervals-us", metavar="US,...", help="sweep intervals or four intervals in AVG order")
    p.add_argument("--trace-exposure-us", type=int, help="scheduled exposure per sweep cell in microseconds")
    p.add_argument("--trace-seed", type=int, help="freeze the random start offsets before acquisition")
    p.add_argument("--soak-watch", type=int, metavar="N", help="read-only firmware-paced TEMP watch of N samples")
    p.add_argument("--expect-absent", action="store_true",
                   help="negative test at an address with no device: every transfer must fail with no data write")
    p.add_argument("--soak-oneshot", type=int, metavar="N",
                   help="N managed one-shots in desired shutdown, then restore the baseline mode (volatile)")
    p.add_argument("--soak-interval-ms", type=int, default=1000, metavar="MS",
                   help="watch and one-shot soak interval in milliseconds (default 1000)")
    p.add_argument("--soak-window", type=int, default=600, metavar="N",
                   help="samples per watch window and counter snapshot (default 600)")
    p.add_argument("--reboot-recovery", action="store_true",
                   help="change the cycle, reboot the MCU with --reboot-command while the sensor stays powered, "
                        "then reconnect, check retention and restore with begin")
    p.add_argument("--reboot-command", metavar="CMD",
                   help="command that resets the MCU through this port, for example an esptool read_mac call")
    p.add_argument("--restore-baseline", metavar="SHA256",
                   help="only restore the named outstanding preimage under an explicit reviewed interpretation")
    p.add_argument("--restore-witness", metavar="SHA256", help="with --restore-baseline, verify a previous "
                   "guarded restoration from this archived summary digest and a fresh zero-write live readback")
    p.add_argument("--repeat", type=int, default=1, metavar="N",
                   help="independent repetitions of the campaign list or each qualified trace sweep cell")
    p.add_argument("--archive-raw", action="store_true",
                   help="keep the transcript and samples in --output outside the repository; "
                        "commit only the summary and a manifest with their digests")
    return p


def require_trigger(args):
    if (args.trigger_only != "quiescent" or not args.adopt or args.adopt[0] != "shutdown"
            or getattr(args, "retained_temp", False) or profile_mutation(args)):
        raise Blocked("--trigger-only quiescent requires --adopt shutdown alone")


def observation_commands(protocol, adopt=None, retained=False):
    from hil_tmp11x_observations import observation_steps
    commands = ["version (bootstrap)", "bus"]
    if retained:
        commands.append("caps")
    commands.extend(("version", "xfer"))
    for command, _field in observation_steps(protocol):
        commands.extend((command, "xfer"))
    if adopt:
        commands.extend(("xfer", "adopt " + " ".join(adopt), "xfer", "settings"))
    if retained:
        commands.extend(("caps", "health", "settings", "xfer", "read", "xfer", "read-retained", "xfer", "latest"))
    return commands


def validate_run(args):
    """Validate bounds and combinations before computing either plan's transfer budget."""
    if args.timeout is not None and not (math.isfinite(args.timeout) and args.timeout > 0):
        raise Blocked("--timeout must be positive and finite")
    if args.baud is not None and args.baud <= 0:
        raise Blocked("--baud must be positive")
    if args.bus_hz is not None and not 1 <= args.bus_hz <= 400000:
        raise Blocked("--bus-hz must be 1 through 400000")
    if args.soak_ready is not None and not args.poll_ready:
        raise Blocked("the soak requires --poll-ready")
    for key in ("soak_ready", "soak_watch", "soak_oneshot"):
        count = getattr(args, key)
        if count is not None and not 1 <= count <= 1_000_000:
            raise Blocked(f"--{key.replace('_', '-')} must be 1 through 1000000")
    if not math.isfinite(args.soak_snapshot_s * 1000) or args.soak_snapshot_s < 1:
        raise Blocked("--soak-snapshot-s must be at least one second and finite in milliseconds")
    if args.soak_poll_ms is not None and not (math.isfinite(args.soak_poll_ms) and 0 <= args.soak_poll_ms <= 1000):
        raise Blocked("--soak-poll-ms must be 0 through 1000")
    if not 1 <= args.soak_interval_ms <= 0x7fffffff or not 1 <= args.soak_window <= 65535:
        raise Blocked("--soak-interval-ms must be 1 through 2147483647 and --soak-window 1 through 65535")
    if args.reboot_recovery != (args.reboot_command is not None):
        raise Blocked("--reboot-recovery and --reboot-command go together")
    if args.reboot_recovery:
        try:
            command = shlex.split(args.reboot_command)
            if not command or not command[0]:
                raise ValueError("empty")
        except ValueError as error:
            raise Blocked(f"--reboot-command is not a usable argument vector: {error}") from error
    if not 1 <= args.repeat <= 1000 or (args.repeat > 1 and not (args.campaign or args.trace_sweep)):
        raise Blocked("--repeat must be 1 through 1000 and needs --campaign or --trace-sweep")
    if args.expect_absent and (args.poll_ready or mutating(args) or args.soak_watch is not None
                               or args.soak_ready is not None):
        raise Blocked("--expect-absent runs alone")
    if args.archive_raw and args.output is not None and args.output.resolve().is_relative_to(ROOT):
        raise Blocked("--archive-raw needs an --output directory outside the repository")


def execute(args):
    if args.mode in ("program-fixture", "segment-fixture"):
        if not args.grant or not args.model:
            raise Blocked(f"{args.mode} requires --grant and --model")
        if args.mode == "program-fixture":
            from hil_tmp11x_program import run_fixture
            if not args.physical_unit:
                raise Blocked("program-fixture requires --physical-unit")
        else:
            from hil_tmp11x_segment import run_fixture
        # A visible stdin grant is immutable for this invocation. Read file
        # grants and any interpretation again before every possible mutation.
        original = grant_bytes("-") if args.grant == "-" else None

        def verify():
            review = grant_bytes(args.grant_interpretation, label="grant interpretation") if args.grant_interpretation else None
            return check_grant(original or grant_bytes(args.grant), args, review)

        evidence = asyncio.run(run_fixture(args, verify))
        print(json.dumps(evidence))
        return 0 if evidence["ok"] else 1
    if args.mode == "program-budget":
        required = (*restoration.UNIT_FIELDS, "grant", "physical_unit", "bus_hz")
        if not all(getattr(args, name) for name in required) or args.bus_hz <= 0:
            raise Blocked("budget preview requires the grant, physical unit, full fixture scope and positive bus Hz")
        review = grant_bytes(args.grant_interpretation, label="grant interpretation") if args.grant_interpretation else None
        grant = check_grant(grant_bytes(args.grant), args, review)
        estimate = cycles.preview(args.ledger, grant["scope"])
        result = dict(mode=args.mode, physical="NOT RUN", reserved=False, estimate=estimate)
        if args.reload == "general-call-reset":
            result.update(reload=args.reload, participants=args.participants)
        print(json.dumps(result))
        return 0
    validate_run(args)
    if args.model in TMP116_MODELS and "offset" in (args.campaign or ()):
        raise Blocked("TMP116/N has no hardware offset")
    marker = reset_marker(args)
    plan = {"trial_cycle": args.trial_cycle,
            "read_effects": "CONFIG and TEMP can acknowledge flags; EEPROM reads observe volatile shadows",
            "restoration_scope": "the stable settings each volatile suite changes, then prior initialization"
                                 if mutating(args) else "none"}
    args.trace_plan = build_trace_plan(args)
    if args.segment_action or args.confirmed or args.participants or args.capacity is not None:
        plan.update(direct_plan(args))
    if args.scratch_write:
        validate_scratch(args.model, args.scratch_write)
        if (args.adopt or args.expect_absent or args.trace_plan or args.poll_ready or profile_mutation(args)
                or args.power_on_image or args.reset_unverified or args.soak_ready is not None
                or args.soak_watch is not None or args.repeat != 1):
            raise Blocked("--scratch-write runs alone")
        plan.update(required_protocol=2, scratch_scope=["observe", "volatile", "exclusive", "traceability-loss", "physical_unit"],
                    commands=["version (bootstrap)", "version", "bus", "caps", "jobs", "xfer", "unique-id", "xfer",
                              "scratch-write " + " ".join(args.scratch_write), "xfer", "unique-id", "xfer"],
                    read_effects="Reads identity, lock and data shadows without acknowledging CONFIG or TEMP flags.",
                    restoration_scope="One volatile word until reload. No retry, restoration, unlock or NVM debit.")
    if selects_reset(args):
        if args.model in TMP116_MODELS:
            raise Blocked("TMP116/N has no addressed reset")
        plan["reset_scope"] = ["observe", "volatile", "addressed-reset", "exclusive"]
    if marker:
        require_marker(args)
        plan["reset_scope"].extend(["physical_unit", "volatile-reset-marker (structured grant)"])
    if args.reset_unverified:
        if (not args.model or args.adopt or args.expect_absent or args.trace_plan or args.poll_ready
                or profile_mutation(args) or args.power_on_image or args.soak_ready is not None
                or args.soak_watch is not None or args.repeat != 1):
            raise Blocked("--reset-unverified requires --model and runs alone")
        plan.update(required_protocol=2, commands=["version (bootstrap)", "version", "bus", "caps", "health",
                    "settings", "jobs", "xfer", "identity", "xfer", "reset-unverified", "xfer", "health", "settings"],
                    read_effects="CONFIG can acknowledge flags. The addressed reset can erase live settings.",
                    restoration_scope="none, issuance only. No replay or implied reload.")
    if args.trigger_only:
        require_trigger(args)
    if args.retained_temp and not args.adopt:
        raise Blocked("--retained-temp requires --adopt")
    if args.compare_defaults and not args.power_on_image:
        raise Blocked("--compare-defaults requires --power-on-image")
    if args.power_on_image:
        if not marker and (not args.model or args.adopt or args.expect_absent or args.trace_plan or args.poll_ready
                           or mutating(args) or args.soak_ready is not None or args.soak_watch is not None
                           or args.repeat != 1):
            raise Blocked("--power-on-image needs --model and runs alone")
        validate_power_on(args.model, args.power_on_image, args.compare_defaults)
        plan["required_protocol"] = 2
        plan["read_effects"] = "CONFIG can acknowledge flags. The owner must witness the reload separately."
        plan["commands"] = ["version (bootstrap)", "bus", "xfer",
                            "power-on-image " + " ".join(args.power_on_image), "xfer"]
        if args.compare_defaults:
            plan["commands"].extend(("compare-defaults <capture request> " + " ".join(args.compare_defaults), "xfer"))
        if marker:
            plan["commands"].extend(observation_commands(2)[2:])
            plan["read_effects"] = "CONFIG and TEMP can acknowledge flags. The owner must witness the prior reload."
    if args.adopt:
        if (not args.model or args.expect_absent or args.trace_plan or args.poll_ready or profile_mutation(args)
                or args.soak_ready is not None or args.soak_watch is not None):
            raise Blocked("--adopt needs --model and runs with the observation baseline alone")
        plan["adopt"] = candidate_settings(args.model, args.adopt)
        plan["commands"] = observation_commands(2, args.adopt, args.retained_temp)
        plan["required_protocol"] = 2
        plan["restoration_scope"] = "on match the driver keeps the verified live profile, no sensor writes"
        if args.trigger_only:
            plan["trigger_only"] = args.trigger_only
            plan["commands"].extend(("version", "bus", "health", "settings", "xfer", "identity", "xfer",
                                     "trigger-only", "xfer", "config", "xfer"))
            plan["restoration_scope"] = ("one volatile trigger in verified shutdown, no stable setting change or "
                                         "restoration. A shot may remain in progress. No retry or TEMP read after issuance.")
    sample_limit = SOAK_SAMPLE_BYTES if args.soak_poll_ms is None or args.soak_poll_ms >= 5 else DENSE_SAMPLE_BYTES
    budget = (LIMIT + (args.soak_ready or 0) * sample_limit
              + len(args.campaign or ()) * args.repeat * CAMPAIGN_BYTES
              + ((args.soak_watch or 0) + (args.soak_oneshot or 0)) * WATCH_SAMPLE_BYTES
              + (CAMPAIGN_BYTES if args.soak_oneshot is not None else 0)
              + (CAMPAIGN_BYTES if args.reboot_recovery else 0))
    if args.trace_plan:
        budget += args.trace_plan["trace_byte_budget"]
        args.trace_plan["session_byte_limit"] = budget
        plan["trace_plan"] = args.trace_plan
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
    if args.campaign:
        plan["campaigns"] = {name: CAMPAIGN_PLAN[name] for name in args.campaign}
    if args.reboot_recovery:
        plan["reboot_steps"] = CAMPAIGN_PLAN["reboot"] + [f"reset command: {args.reboot_command}"]
    if args.repeat > 1:
        plan["repeat"] = (args.repeat if args.trace_sweep
                          else f"run the campaign list {args.repeat} times; each campaign restores every time")
    if args.expect_absent:
        plan["commands"] = ["version (bootstrap)", "bus", "xfer", "health", "identity", "xfer", "config", "xfer",
                            "read", "xfer", "health"]
    if args.soak_watch is not None or args.soak_oneshot is not None:
        plan["watch_soaks"] = [
            f"read-only TEMP watch: {args.soak_watch} samples" if args.soak_watch is not None else None,
            f"managed one-shots in desired shutdown: {args.soak_oneshot} samples, then restore the baseline mode"
            if args.soak_oneshot is not None else None,
            f"interval {args.soak_interval_ms} ms; counter snapshot every {args.soak_window} samples; "
            "fail on a sensor status, a step above 1 C, a value outside 0..60 C or unattributed writes",
        ]
        plan["watch_soaks"] = [step for step in plan["watch_soaks"] if step]
    if args.segment_action:
        plan["before_each_mutation"] = ["check idle jobs, direct bus and capability", "bind and verify identity and counters",
                                        "recheck outstanding restorations, image and exclusive grant"]
    elif args.scratch_write:
        plan["before_each_mutation"] = ["check live scratch capability and idle jobs", "check and save preimage",
                                        "recheck outstanding restorations, image and exclusive grant"]
    elif mutating(args):
        plan["before_each_mutation"] = ["check outstanding unit restorations", "verify original grant", "version", "bus", "xfer", "identity", "xfer",
                                        "confirm exclusive scope"]
    if args.restore_baseline:
        if (not re.fullmatch(r"[a-f0-9]{64}", args.restore_baseline) or args.campaign or args.trial_cycle is not None
                or args.reboot_recovery or args.poll_ready or args.expect_absent or args.soak_oneshot is not None
                or args.soak_ready is not None or args.soak_watch is not None):
            raise Blocked("--restore-baseline selects exactly one SHA-256 and runs alone")
        # Show the common preflight. Any subsequent setters depend on the held state.
        plan.update(commands=["version (bootstrap)", "bus", "identity",
                              "version", "bus", "xfer", "identity", "xfer",
                              "dump", "settings", "health", "xfer"],
                    restore_baseline=args.restore_baseline,
                    restoration_scope="match boot, unit, counters and last verified state; restore only the original "
                                      "suite's fields through guarded setters; verify full preimage before closing")
    if args.restore_witness:
        if not args.restore_baseline or not re.fullmatch(r"[a-f0-9]{64}", args.restore_witness):
            raise Blocked("--restore-witness needs --restore-baseline and a published summary SHA-256")
        plan.update(restore_witness=args.restore_witness,
                    restoration_scope="verify matching guarded restoration evidence and current preimage with zero writes")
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
    if args.bind:
        require_binding(args)
        plan["required_protocol"] = 2
        plan["bind_scope"] = ["observe", "exclusive", "bind"]
        plan.setdefault("commands", observation_commands(2))[1:1] = [
            "bus", "jobs", "health", "xfer", f"bind {args.model} {args.address}", "xfer"]
    if args.protocol is not None:
        if plan.get("required_protocol", args.protocol) != args.protocol:
            raise Blocked("selected operation requires protocol 2")
        plan["required_protocol"] = args.protocol
    if args.mode == "dry-run":
        if args.image is not None:
            if not all((args.firmware, args.build, args.target, args.address, args.bus_hz, args.route)):
                raise Blocked("--image requires --firmware, --build, --target, --address, --bus-hz and --route")
            plan["required_protocol"] = accepted_image(args)["protocol"]
        if "required_protocol" in plan:
            plan.setdefault("commands", observation_commands(plan["required_protocol"]))
        else:
            plan["protocol"] = "unresolved until --protocol or --image is selected"
            plan.setdefault("commands", ["eeprom (v1) or unique-id (v2)" if cmd == "eeprom" else cmd
                                         for cmd in observation_commands(1)])
        print(json.dumps({"mode": "dry-run", "physical": "NOT RUN", "model": args.model,
                          "address": args.address, "port": args.port, **plan}))
        return 0
    required = ("grant", "fixture", "port", "baud", "model", "address", "route", "peers", "package", "supply",
                "add0", "alert", "bus_hz", "library", "firmware", "build", "target", "image", "timeout", "output")
    if args.scratch_write or marker or args.physical_unit is not None:
        required += ("physical_unit",)
    missing = [key for key in required if getattr(args, key) is None or getattr(args, key) == ""]
    if missing:
        raise Blocked("serial mode requires " + ", ".join("--" + key.replace("_", "-") for key in missing))
    original = grant_bytes(args.grant)
    review = grant_bytes(args.grant_interpretation, label="grant interpretation") if args.grant_interpretation else None
    interpretation = check_grant(original, args, review)
    image = accepted_image(args)
    plan.setdefault("commands", observation_commands(image["protocol"]))
    now = datetime.now(timezone.utc)
    run_id = now.strftime("%H%M%S") + "-" + uuid4().hex[:12]
    slug = fixture_slug(args.fixture)
    group = now.date().isoformat() + "-" + slug
    run = args.output.resolve() / group / run_id
    archive = ROOT / "docs/hil"
    unit = restoration.selected_unit(vars(args))

    def check_hold():
        if not mutating(args):
            return None
        try:
            pending = restoration.outstanding(archive, args.output.resolve(), unit, slug)
        except (ValueError, KeyError, TypeError, OSError) as error:
            raise Blocked(f"unreadable restoration evidence: {error}") from error
        if args.restore_baseline and len(pending) == 1:
            _, record = pending[0]
            if record["baseline_sha256"] == args.restore_baseline and record["unit"] == unit:
                try:
                    if args.restore_witness:
                        restoration.verify_witness(archive, args.restore_witness, record)
                except (ValueError, KeyError, TypeError, OSError) as error:
                    raise Blocked(f"unverified restoration witness: {error}") from error
                return pending[0]
        if pending or args.restore_baseline:
            ids = ", ".join(f"{r['baseline_sha256']} at {p}" for p, r in pending) or "none"
            raise Blocked(f"outstanding restoration check for {args.fixture}: {ids}")
        return None

    def verify_files():
        # Compare admitted bytes on short writes without rescanning restoration history.
        if args.grant != "-" and grant_bytes(args.grant) != original:
            raise Blocked("original fixture authorization changed during this session")
        if review is not None and grant_bytes(args.grant_interpretation, label="grant interpretation") != review:
            raise Blocked("grant interpretation changed during this session")
        if mutating(args) or args.bind:
            try:
                if digest(INVENTORY) != image["inventory_sha256"] or digest(args.image) != image["bin_sha256"]:
                    raise Blocked("image admission changed during this session")
            except OSError as error:
                raise Blocked("cannot recheck image admission") from error

    def verify_scope():
        verify_files()
        return check_grant(original, args, review)

    def verify_single_write_scope():
        check_hold()
        return verify_scope()

    check_hold()
    revision = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT, timeout=5,
                              capture_output=True, text=True, check=True).stdout.strip()
    run.mkdir(parents=True, exist_ok=False)
    rows = ["R%02d" % n for n in range(1, 18)
            if not (n == 14 and args.model not in {"TMP116", "TMP116N"}
                    or n in (15, 16) and args.model in {"TMP116", "TMP116N"})]
    suites = {"observe": "NOT RUN", "poll-ready": "NOT RUN", "soak-ready": "NOT RUN", "volatile-cycle": "NOT RUN"}
    if args.adopt:
        suites["adopt"] = "NOT RUN"
        rows.append("F21")
    if args.retained_temp:
        suites["retained-temp"] = "NOT RUN"
        rows.append("X04")
    if args.trigger_only:
        suites["trigger-only"] = "NOT RUN"
        rows.append("F06")
    suites.update({"volatile-" + name: "NOT RUN" for name in args.campaign or ()})
    if args.trace_sweep:
        suites["trace-sweep"] = "NOT RUN"
    suites.update({name: "NOT RUN" for name in ("soak-watch", "soak-oneshot")
                   if getattr(args, name.replace("-", "_")) is not None})
    if args.reboot_recovery:
        suites["reboot"] = "NOT RUN"
    if marker:
        suites = {"power-on-image": "NOT RUN", "observe": "NOT RUN", "volatile-reset-marker": "NOT RUN"}
    elif args.power_on_image:
        suites = {"power-on-image": "NOT RUN"}
    if args.reset_unverified:
        suites = {"reset-unverified": "NOT RUN"}
    if args.scratch_write:
        suites = {"scratch-write": "NOT RUN"}
    if args.expect_absent:
        suites = {"absent": "NOT RUN"}
    if args.restore_baseline:
        suites = {"restore": "NOT RUN"}
    summary = {"physical": "BLOCKED", "primary": "NOT RUN", "restoration": "NOT RUN", "mode": "serial",
               "suites": suites,
               "utc": now.isoformat(), "runner_revision": revision, "python": sys.version,
               "platform": platform.platform(), "handoff_sha256": digest(HANDOFF),
               "protocol_sha256": digest(ROOT / "docs/cli-protocol.md"), "image": image,
               "fixture": {name: getattr(args, name) for name in required if name not in {"grant", "output", "image"}},
               "grant_source": args.grant, "grant_sha256": hashlib.sha256(original).hexdigest(),
               "interpretation_sha256": hashlib.sha256(review).hexdigest() if review else None,
               "grant_interpretation": interpretation,
               "applicable_rows": ["F21"] if args.power_on_image else rows + ["F01", "F03", "F11", "F13", "F15"],
               "unresolved": ["F08 word coherence", "F09 latch and re-arm", "F10 saturation and comparator ordering",
                              "averaging timing; observations describe sequential register reads"],
               "control_lines": {"dtr_requested": False, "rts_requested": False, "reset_command": False,
                                 "reset_on_open": "unmeasured; OS or USB adapter may pulse control lines"},
               "runner_files_sha256": {p.name: digest(p) for p in Path(__file__).parent.glob("hil_tmp11x_*.py")},
               "plan": plan}
    if marker:
        summary["applicable_rows"] = ["R11", "R12", "F12", "F21"]
        summary["unresolved"].append("Addressed reset behavior is measured only on the witnessed target")
    if args.reset_unverified:
        summary["applicable_rows"] = ["R11", "F12"]
        summary["unresolved"] = ["Addressed reset reload, EUN and bus availability are unverified"]
    if args.scratch_write:
        summary["applicable_rows"] = ["R14" if args.model in TMP116_MODELS else "R15", "F13", "X01"]
        summary["unresolved"] = ["Shadow readback cannot establish factory provenance or NVM contents"]
    if args.segment_action:
        reset = args.segment_action == "general-call-reset"
        summary["suites"] = {args.segment_action: "NOT RUN"}
        summary["applicable_rows"] = ["X02" if reset else "X03"]
        summary["unresolved"] = ["Aggregate ACK proves no individual reload" if reset else
                                 "Responder direction cannot establish CONFIG flags or pin state"]
    if args.bind:
        summary["suites"]["bind"] = "NOT RUN"
    wire = None
    try:
        with (run / "transcript.jsonl").open("x", encoding="ascii", newline="\n") as transcript:
            single = args.reset_unverified or args.scratch_write or args.segment_action or args.trigger_only
            scope = verify_single_write_scope if single else verify_scope
            scope()
            with host_timer_resolution(summary), open_port(args) as port:
                held = check_hold()
                summary["physical"] = "FAIL"
                wire = SerialWire(port, transcript, budget)
                if mutating(args) or args.bind:
                    wire.before_continue = verify_files
                try:
                    disposition = restoration.Disposition(archive / group / run_id / restoration.DISPOSITION,
                                                          unit, image["address_mask"]) if mutating(args) else None
                    ok = asyncio.run(run_session(args, wire, summary, run, scope,
                                                 disposition=disposition, held=held))
                finally:
                    if wire.port is not port:
                        wire.port.close()
                summary["physical"] = "PASS" if ok else reduce_verdict(summary)
    except (OSError, ValueError, asyncio.TimeoutError, KeyboardInterrupt) as error:
        summary["error"] = str(error) or type(error).__name__
        if wire is not None:
            summary["continuity"] = "unconfirmed after interrupted session"
            active = summary.get("active_suite", "observe")
            # A withdrawn or changed authorization blocks the suite; anything else fails it.
            summary["suites"][active] = summary["primary"] = "BLOCKED" if isinstance(error, Blocked) else "FAIL"
            summary["physical"] = reduce_verdict(summary)
            restorations = list(summary.get("restorations", {}).values())
            if restorations:
                summary["restoration"] = next((r for r in restorations if r not in ("PASS", "NOT RUN")), None) \
                    or ("PASS" if "PASS" in restorations else "NOT RUN")
            if active == "soak-ready" and "soak" in summary:
                # Sensor statuses end the soak inside the campaign; this is the host side.
                summary["soak"]["loss"] = "host link or protocol: " + summary["error"]
            baseline = {"volatile-cycle": "baseline.json", "soak-oneshot": "baseline-soak-oneshot.json"}.get(
                active, "baseline-" + active.removeprefix("volatile-") + ".json")
            if active not in summary.get("restorations", {}) and (run / baseline).exists():
                # The first mutation may already have reached this target.
                summary["restoration"] = "BLOCKED"
            if active == "restore":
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
    return {"PASS": 0, "FAIL": 1, "BLOCKED": 2, "INCONCLUSIVE": 3}[summary["physical"]]


def main(argv):
    args = parser(budget_only=argv[:1] == ["program-budget"], program_fixture=argv[:1] == ["program-fixture"],
                  segment_fixture=argv[:1] == ["segment-fixture"]).parse_args(argv)
    try:
        # argparse otherwise lets the last occurrence replace an earlier scope.
        options = [token.partition("=")[0] for token in argv if token.startswith("--")]
        if len(options) != len(set(options)):
            raise Blocked("duplicate runner option")
        return execute(args)
    except TraceUnavailable as error:
        print(json.dumps({"physical": "NOT RUN", "reason": str(error)}))
        return 3
    except (ValueError, OSError, asyncio.TimeoutError, subprocess.SubprocessError) as error:
        print(json.dumps({"physical": "BLOCKED", "reason": str(error)}))
        return 2
