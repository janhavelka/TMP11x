"""Operator commands for one enrolled direct PROGRAM boot. No enrollment or power controls."""

import argparse
import asyncio
from contextlib import suppress
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import platform
import secrets
import stat
import subprocess
import sys
from uuid import uuid4

import hil_tmp11x_serial as serial
from hil_tmp11x_program_serial import finish_pending, program_and_restore
from hil_tmp11x_restoration import replace_json


def _parse(argv):
    dispatch = argv[0] == "program-dispatch"
    p = argparse.ArgumentParser(description=(
        "Program and restore on one exclusive boot." if dispatch else
        "Verify only the saved PENDING result on a fresh boot. Never start a job."), allow_abbrev=False)
    p.add_argument("mode", choices=("program-dispatch" if dispatch else "program-finish",))
    for name in ("grant", "fixture", "port", "physical-unit", "package", "supply", "add0", "alert",
                 "library", "firmware", "build", "flash-sha256", "program-words", "restore-words", "cycle-budget"):
        p.add_argument("--" + name, required=True)
    for name in ("ledger", "checkpoint", "image", "output"):
        p.add_argument("--" + name, type=Path, required=True)
    p.add_argument("--grant-interpretation", type=Path)
    p.add_argument("--target", choices=("esp32s3",), required=True)
    p.add_argument("--model", choices=sorted(serial.MODELS), required=True)
    p.add_argument("--route", choices=("direct",), required=True)
    p.add_argument("--peers", choices=("none",), required=True)
    p.add_argument("--address", type=lambda s: int(s, 0), choices=(75,), required=True)
    p.add_argument("--bus-hz", type=int, choices=(100000,), required=True)
    p.add_argument("--baud", type=int, required=True)
    p.add_argument("--timeout", type=float, required=True, help="seconds per request including witness, at most 5")
    reloads = ("power-cycle", "general-call-reset") if dispatch else ("power-cycle",)
    p.add_argument("--reload", choices=reloads, required=True)
    p.add_argument("--confirm-nonvolatile", action="store_true", required=True)
    p.add_argument("--acknowledge-traceability-loss", action="store_true")
    p.add_argument("--witness-dir", help="existing local directory for independent reload evidence")
    if dispatch:
        p.add_argument("--participants", choices=("75",), help="sole participant for general-call reload")
        p.add_argument("--confirm-general-call-reset", action="store_true",
                       help="confirm a general-call reset after each eligible job on this boot")
        p.add_argument("--job-timeout-ms", type=int, required=True)
        p.add_argument("--power-on-image", nargs=5, required=True, metavar="ASSERTION",
                       help="initial witnessed-reload same-target stable-power exclusive no-writes")
    p.set_defaults(poll_ready=False, trial_cycle=None)
    args = p.parse_args(argv)
    options = [token.partition("=")[0] for token in argv if token.startswith("--")]
    if len(options) != len(set(options)):
        raise serial.Blocked("duplicate PROGRAM option")
    if dispatch:
        reset = args.reload == "general-call-reset"
        if reset != args.confirm_general_call_reset or reset != (args.participants == "75"):
            raise serial.Blocked("only general-call reload requires --participants 75 and --confirm-general-call-reset")
    # Check the raw option first. Path("") silently selects the current directory.
    if args.witness_dir is not None:
        if not args.witness_dir.strip():
            raise serial.Blocked("empty --witness-dir")
        args.witness_dir = Path(args.witness_dir)
    elif not dispatch or args.program_words != args.restore_words:
        raise serial.Blocked("external --witness-dir required for possible unlock")
    if args.baud <= 0 or any(isinstance(v, str) and not v.strip() for v in vars(args).values()):
        raise serial.Blocked("expected positive baud and explicit fixture and image details")
    return args


async def _witness(directory, request, entries, save):
    """Publish correlation only. The independent observer supplies every assertion."""
    nonce = secrets.token_hex(16)
    exchange = directory / nonce
    exchange.mkdir()
    entry = dict(request=dict(request, nonce=nonce))
    entries.append(entry)
    save()
    replace_json(exchange / "request.json", entry["request"])
    reply = exchange / "witness.json"
    # The caller enforces the same timeout as for a serial command. The
    # observer must atomically publish a complete regular file on local disk.
    while True:
        try:
            info = reply.lstat()
        except FileNotFoundError:
            await asyncio.sleep(.01)
            continue
        if not stat.S_ISREG(info.st_mode) or info.st_nlink != 1 or info.st_size > 2048:
            raise serial.Blocked("expected a small regular PROGRAM witness")
        flags = os.O_RDONLY | (os.O_NONBLOCK | os.O_NOFOLLOW if os.name == "posix" else os.O_BINARY)
        with os.fdopen(os.open(reply, flags), "rb") as stream:
            if not os.path.samestat(info, os.fstat(stream.fileno())):
                raise serial.Blocked("PROGRAM witness file changed")
            raw = stream.read(2049)
        if len(raw) > 2048:
            raise serial.Blocked("oversized PROGRAM witness")
        # These are received bytes. Only the owner's checked release can
        # establish their relationship to the live idle or reset request.
        entry["reply_hex"] = raw.hex()
        save()
        witness = json.loads(raw.decode("utf-8"), object_pairs_hook=serial._unique_pairs)
        if not isinstance(witness, dict) or witness.pop("nonce", None) != nonce:
            raise serial.Blocked("unrelated PROGRAM witness")
        # The owner checks the exact typed observations under both locks.
        return witness


def _run(args):
    # Creating the acquisition tree must never supply a missing observer directory.
    if args.witness_dir and not args.witness_dir.is_dir():
        raise serial.Blocked("expected an existing --witness-dir")
    now = datetime.now(timezone.utc)
    group = now.date().isoformat() + "-" + serial.fixture_slug(args.fixture)
    run_id = now.strftime("%H%M%S") + "-" + uuid4().hex[:12]
    archive = serial.ROOT / "docs/hil"
    revision = subprocess.run(["git", "rev-parse", "HEAD"], cwd=serial.ROOT, timeout=5,
                              capture_output=True, text=True, check=True).stdout.strip()
    run = args.output.resolve() / group / run_id
    run.mkdir(parents=True)
    reset = args.reload == "general-call-reset"
    summary = dict(physical="INCONCLUSIVE", mode=args.mode, utc=now.isoformat(), runner_revision=revision,
                   python=sys.version, platform=platform.platform(), applicable_rows=["X01", "X02"] if reset else ["X01"],
                   selection={k: str(v) if isinstance(v, Path) else v for k, v in vars(args).items()},
                   runner_files_sha256={p.name: serial.digest(p) for p in Path(__file__).parent.glob("hil_tmp11x_*.py")},
                   protocol_sha256=serial.digest(serial.ROOT / "docs/cli-protocol.md"),
                   handoff_sha256=serial.digest(serial.HANDOFF), evidence={})
    path = run / "summary.json"

    def record(**fields):
        # Also retain the first job if the next witness, capture or dispatch fails.
        summary["evidence"].update(fields)
        replace_json(path, summary)

    entries = []

    def save_exchanges():
        record(**{"resets" if reset else "cycles": entries})

    async def observe(request):
        return await _witness(exchange, request, entries, save_exchanges)

    record()
    try:
        exchange = None
        if args.witness_dir:
            exchange = args.witness_dir.resolve() / run_id
            exchange.mkdir()
        with ((run / "transcript.jsonl").open("x", encoding="ascii", newline="\n") as log,
              serial.host_timer_resolution(summary)):
            if args.mode == "program-dispatch":
                observer = observe if exchange else None
                result = asyncio.run(program_and_restore(args, log, witness=args.power_on_image,
                                                         power_cycle=None if reset else observer,
                                                         reset_witness=observer if reset else None, record=record))
                verdict = "PASS" if result["closed"] else "FAIL"
            else:
                result = asyncio.run(finish_pending(args, log, power_cycle=observe, record=record))
                proof = result["finish"]
                result["closed"] = proof["verified"] and proof["phase"] == "restore"
                verdict = "PASS" if result["closed"] else "INCONCLUSIVE" if proof["verified"] else "FAIL"
            record(**result)
        summary["physical"] = verdict
    except (ValueError, OSError, asyncio.TimeoutError, KeyboardInterrupt, RecursionError, KeyError, TypeError) as error:
        summary["error"] = str(error) or type(error).__name__
        if not summary["evidence"] or isinstance(error, serial.Blocked):
            summary["physical"] = "BLOCKED"
    try:
        replace_json(path, summary)
        if summary["evidence"]:
            serial.publish(run, archive / group / run_id)
    except (OSError, KeyboardInterrupt) as error:
        reason = f"evidence publication: {error or type(error).__name__}"
        summary.update(physical="FAIL", publication_error=reason)
        with suppress(OSError):
            replace_json(path, summary)
        print(json.dumps(dict(physical="FAIL", acquisition_directory=str(run), reason=reason)))
        return 1
    print(json.dumps(dict(physical=summary["physical"], summary=str(path),
                          closed=summary["evidence"].get("closed"), reason=summary.get("error"))))
    return {"PASS": 0, "FAIL": 1, "BLOCKED": 2, "INCONCLUSIVE": 3}[summary["physical"]]


def main(argv):
    try:
        return _run(_parse(argv))
    except (ValueError, OSError, KeyError, TypeError, RecursionError, subprocess.SubprocessError) as error:
        print(json.dumps(dict(physical="BLOCKED", reason=str(error))))
        return 2
