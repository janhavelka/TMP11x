"""Stage 40 read-only bench campaign for one manually reviewed, message-only fixture grant.

Reuses the stage 39 runner's protocol-v1 session, serial journal and observation
checks unmodified. Adds read-to-clear and repeated CONFIG/TEMP polling. Sends only
passive and register-read commands; aborts on any sensor data-write attempt.
"""

import argparse
import asyncio
import hashlib
import json
import platform
import secrets
import subprocess
import sys
import time
from dataclasses import asdict
from datetime import datetime, timezone
from pathlib import Path
from types import SimpleNamespace
from uuid import uuid4

READ_COMMANDS = {"identity", "config", "read", "eeprom", "dump"}
PASSIVE_COMMANDS = {"version", "bus", "health", "settings", "caps", "xfer", "latest"}
# TMP117 continuous cycle time in seconds by CONV code and AVG code (SNOSD82D Table 7-7).
CYCLE_S = {0: (0.0155, 0.125, 0.5, 1.0), 1: (0.125, 0.125, 0.5, 1.0), 2: (0.25, 0.25, 0.5, 1.0),
           3: (0.5, 0.5, 0.5, 1.0), 4: (1.0,) * 4, 5: (4.0,) * 4, 6: (8.0,) * 4, 7: (16.0,) * 4}


def utc():
    return datetime.now(timezone.utc).isoformat()


class Bench:
    def __init__(self, session, modules):
        self.s = session
        self.m = modules
        self.steps = []

    async def ask(self, command, label, status="OK"):
        if command not in READ_COMMANDS | PASSIVE_COMMANDS:
            raise ValueError("bench refuses non-observation command")
        started = time.monotonic()
        reply = await self.s.observe(command)
        self.steps.append({"label": label, "cmd": command, "host_utc": utc(),
                           "host_rtt_ms": round((time.monotonic() - started) * 1000, 2),
                           "rows": reply.rows, "terminal": reply.terminal})
        end = reply.terminal
        if command == "config":
            self.m.check_config(end)
        elif command == "read":
            self.m.expect(end, source="REGISTER")
            self.m.check_ordinary_read(end)
        if end["status"] != status:
            raise self.m.ProtocolError(f"{label}: {command} returned {end['status']}, expected {status}")
        return end

    async def counters(self, label, expected_reads=None, previous=None):
        end = await self.ask("xfer", label)
        counts = self.s._direct_observation_counts(end)  # zero data/mux writes, unsaturated, monotonic
        if previous is not None and expected_reads is not None:
            if counts["reads"] - previous["reads"] != expected_reads:
                raise self.m.ProtocolError(f"{label}: read attempts {counts['reads'] - previous['reads']} "
                                           f"differ from {expected_reads} requested reads")
        return dict(counts)


def bit(word, n):
    return int(word["raw"]) >> n & 1


async def campaign(bench, cycle_override, poll_seconds):
    s = bench.s
    out = {}
    await s.connect(bootstrap_id=1 + secrets.randbelow(0xffffffff))
    out["session"] = str(s.session)
    bus = await bench.ask("bus", "pre-bus")
    if bus.get("bus_hz") != "100000" or bus.get("authorized_mask") != "8":
        raise bench.m.ProtocolError("bus clock or address mask differs from the 0x4B 100 kHz image")
    for command in ("health", "settings", "caps"):
        await bench.ask(command, "pre-" + command)
    start = await bench.counters("start")
    if any(start[k] for k in ("pointer_writes", "reads", "data_writes", "mux_writes")):
        out["start_note"] = "nonzero counters at campaign start: earlier traffic on this boot"
    out["start_counters"] = start

    result = await s.run_observation_campaign()
    out["standard"] = asdict(result)
    out["standard_ok"] = result.ok
    if not result.ok:
        raise bench.m.ProtocolError("standard campaign failed: " + str(result.failure))
    previous = dict(s._last_counts)
    config = int(result.configuration["raw"])
    mode, conv, avg = config >> 10 & 3, config >> 7 & 7, config >> 5 & 3
    cycle = cycle_override or CYCLE_S[conv][avg]
    out["derived_profile"] = {"config_raw": f"0x{config:04x}", "mode_bits": mode, "conv": conv,
                              "avg_code": avg, "avg_samples": (1, 8, 32, 64)[avg],
                              "therm_mode": config >> 4 & 1, "polarity": config >> 3 & 1,
                              "dr_alert": config >> 2 & 1, "cycle_s_from_table": CYCLE_S[conv][avg]}
    if mode == 1 or mode == 3:
        out["experiments"] = "NOT RUN: shutdown/one-shot mode, no conversions without a write"
        out["final"] = await bench.counters("final")
        return out
    wait = cycle * 1.3 + 0.3

    # A: two CONFIG reads after more than one cycle. The first may report and acknowledge READY.
    await asyncio.sleep(wait)
    a1 = await bench.ask("config", "A1-config-after-cycle")
    a2 = await bench.ask("config", "A2-config-immediate")
    # B: TEMP after more than one cycle, then CONFIG. TEMP acknowledges READY.
    await asyncio.sleep(wait)
    b1 = await bench.ask("read", "B1-temp-after-cycle")
    b2 = await bench.ask("config", "B2-config-after-temp")
    previous = await bench.counters("after-A-B", 4, previous)
    out["read_to_clear"] = {
        "A": {"first_ready": bit(a1, 13), "second_ready": bit(a2, 13), "first_at": a1["at"], "second_at": a2["at"]},
        "B": {"temp_raw": b1["raw"], "temp_at": b1["at"], "config_ready_after_temp": bit(b2, 13),
              "config_at": b2["at"]},
        "alert_flags_seen": [bit(w, 15) or bit(w, 14) for w in (a1, a2, b2)],
    }

    # C: poll CONFIG; on READY read TEMP once. Records ready spacing and a temperature series.
    period = min(max(cycle / 8, 0.1), 1.0)
    deadline = time.monotonic() + poll_seconds
    polls, series, reads = [], [], 0
    while time.monotonic() < deadline:
        c = await bench.ask("config", f"C-config-{len(polls)}")
        reads += 1
        polls.append({"at": c["at"], "ready": bit(c, 13), "busy": bit(c, 12), "high": bit(c, 15), "low": bit(c, 14)})
        if bit(c, 13):
            t = await bench.ask("read", f"C-temp-{len(series)}")
            reads += 1
            series.append({"config_at": c["at"], "temp_at": t["at"], "raw": t["raw"], "counts": int(t["counts"]),
                           "celsius": int(t["counts"]) / 128})
        await asyncio.sleep(period)
    previous = await bench.counters("after-C", reads, previous)
    ready_ticks = [p["at"] for p in polls if p["ready"]]
    out["poll"] = {"period_s": period, "duration_s": poll_seconds, "config_reads": len(polls),
                   "ready_count": len(ready_ticks), "polls": polls, "series": series,
                   "ready_intervals_ms": [int(b) - int(a) for a, b in zip(ready_ticks, ready_ticks[1:])]}
    for command in ("health", "settings"):
        await bench.ask(command, "post-" + command)
    # Bound-only register reads never publish a managed sample.
    latest = await bench.ask("latest", "post-latest", status="MEASUREMENT_NOT_READY")
    bench.m.expect(latest, valid=0, raw="null")
    out["final"] = await bench.counters("final", 0, previous)
    return out


def main(argv):
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--root", type=Path, required=True)
    p.add_argument("--port", required=True)
    p.add_argument("--fixture", required=True)
    p.add_argument("--image", type=Path, required=True)
    p.add_argument("--firmware", required=True)
    p.add_argument("--build", required=True)
    p.add_argument("--bin-sha256", required=True)
    p.add_argument("--grant-note", required=True)
    p.add_argument("--fixture-json", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    p.add_argument("--poll-seconds", type=float, default=10.0)
    p.add_argument("--cycle-override", type=float)
    args = p.parse_args(argv)
    sys.path.insert(0, str(args.root / "tools"))
    from hil_tmp11x_protocol import ProtocolError
    from hil_tmp11x_runner import ExpectedTarget, ObservationSession, _check_ordinary_read
    from hil_tmp11x_observations import check_config, expect
    from hil_tmp11x_serial import LIMIT, SerialWire, digest, open_port, publish, write_json
    modules = SimpleNamespace(ProtocolError=ProtocolError, check_config=check_config, expect=expect,
                              check_ordinary_read=_check_ordinary_read)
    if digest(args.image) != args.bin_sha256:
        print(json.dumps({"physical": "BLOCKED", "reason": "BIN differs from the flashed image"}))
        return 2
    now = datetime.now(timezone.utc)
    run_id = now.strftime("%H%M%S") + "-" + uuid4().hex[:12]
    group = now.date().isoformat() + "-" + args.fixture
    run = args.output.resolve() / group / run_id
    run.mkdir(parents=True, exist_ok=False)
    revision = subprocess.run(["git", "rev-parse", "HEAD"], cwd=args.root, capture_output=True, text=True,
                              check=True).stdout.strip()
    summary = {"physical": "FAIL", "utc": now.isoformat(), "mode": "serial-bench", "port": args.port,
               "grant": args.grant_note, "fixture": json.loads(args.fixture_json.read_text(encoding="utf-8")),
               "image": {"source": args.firmware, "elf_sha256": args.build, "bin_sha256": args.bin_sha256,
                         "path": str(args.image.resolve()), "target": "esp32s3", "address_mask": 8},
               "repo_head": revision, "python": sys.version, "platform": platform.platform(),
               "bench_sha256": digest(Path(__file__)),
               "runner_files_sha256": {f.name: digest(f) for f in (args.root / "tools").glob("hil_tmp11x_*.py")},
               "control_lines": {"dtr_requested": False, "rts_requested": False}}
    wire = None
    try:
        with (run / "transcript.jsonl").open("x", encoding="ascii", newline="\n") as transcript:
            with open_port(SimpleNamespace(port=args.port, baud=115200, timeout=10.0)) as port:
                wire = SerialWire(port, transcript)
                expected = ExpectedTarget("0.1.0", args.firmware, args.build, "esp32s3", "TMP117", 0x4B)
                session = ObservationSession(wire, wire, expected, timeout=10.0, byte_limit=LIMIT)
                bench = Bench(session, modules)
                try:
                    summary["results"] = asyncio.run(campaign(bench, args.cycle_override, args.poll_seconds))
                    pending = port.read(1024)
                    if pending:
                        wire.record("rx", pending)
                    if wire.input or pending:
                        raise ProtocolError("unexpected trailing serial bytes")
                    summary["physical"] = "PASS"
                finally:
                    summary["steps"] = bench.steps
    except Exception as error:  # retain evidence for every failure
        summary["error"] = f"{type(error).__name__}: {error}"
    summary["counts"] = {"requests_sent": wire.requests if wire else 0, "lines_read": wire.lines if wire else 0}
    write_json(run / "summary.json", summary)
    if wire is not None:
        publish(run, args.root / "docs/hil" / group / run_id)
    print(json.dumps({"physical": summary["physical"], "run": str(run), "error": summary.get("error")}))
    return 0 if summary["physical"] == "PASS" else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
