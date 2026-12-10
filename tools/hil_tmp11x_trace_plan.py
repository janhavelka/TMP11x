"""Freeze the firmware trace schedule before the first fixture request."""

import math
import random
from dataclasses import asdict

from hil_tmp11x_trace import TraceLimits


CAPTURE_BYTES = 128 * 1024
TRIAL_BYTES = 512 * 1024  # Guards, setters, snapshots and verified restoration.
ABORT_CONFIG_POLLS = {"anchor": 202, "shutdown": 64, "resume": 200}


def build_trace_plan(args):
    sweep = args.trace_sweep
    avg = args.avg_timing == "trace"
    if not (sweep or avg):
        if any(value is not None for value in (args.trace_intervals_us, args.trace_exposure_us, args.trace_seed)):
            raise ValueError("trace schedule options need --trace-sweep or --avg-timing trace")
        return None
    if avg and (sweep or "avg" not in (args.campaign or ())):
        raise ValueError("--avg-timing trace needs the avg campaign")
    if args.restore_baseline or args.expect_absent:
        raise ValueError("restoration and absent-device runs cannot capture a trace")
    if args.timeout is not None and not (math.isfinite(args.timeout) and args.timeout > 0):
        raise ValueError("trace request timeout must be positive and finite")
    if sweep and (args.campaign or args.trial_cycle is not None or args.soak_oneshot is not None
                  or args.reboot_recovery):
        raise ValueError("a trace sweep takes its own profile and repetition baseline")
    if args.model is None or args.address is None or not args.bus_hz or not 1 <= args.bus_hz <= 400000:
        raise ValueError("trace plans need the BOM model, address and bus rate (1..400000 Hz)")
    if not 1 <= args.repeat <= 1000:
        raise ValueError("trace repetitions must be 1 through 1000")
    if args.trace_intervals_us is not None:
        try:
            intervals = [int(value) for value in args.trace_intervals_us.split(",")]
        except ValueError as error:
            raise ValueError("expected comma-separated integer trace intervals in microseconds") from error
    else:
        intervals = [1000, 4000, 8000, 16000] if avg else [1000]
    if (not intervals or len(intervals) > 16 or min(intervals) < 1 or max(intervals) > 0x7fffffff
            or (avg and len(intervals) != 4) or (sweep and len(set(intervals)) != len(intervals))):
        raise ValueError("expected four AVG intervals or up to 16 distinct sweep intervals, in microseconds")
    if avg and args.trace_exposure_us is not None:
        raise ValueError("--trace-exposure-us applies to the fixed-profile sweep")

    seed = args.trace_seed if args.trace_seed is not None else 0
    phases = random.Random(seed)
    cells = []
    wire_us = (45000000 + args.bus_hz - 1) // args.bus_hz
    for i, interval in enumerate(intervals):
        samples = (1, 8, 32, 64)[i] if avg else 8 if sweep == "bind-only" else 1
        cycle = 4 if sweep == "bind-only" else 0
        nominal = 1000000 if cycle else 15500 * samples
        minimum = (41, 12, 6, 5)[i] if avg else 3 if cycle else 41
        exposure = ((minimum + 4) * (1000000 if cycle else 17500 * samples)
                    if args.trace_exposure_us is None else args.trace_exposure_us)
        polls = 1 + (exposure + interval - 1) // interval
        span = (polls - 1) * interval
        deadline = span + max(10000, interval * 2, wire_us + 1)
        if not (exposure > 0 and 2 <= polls <= 65535 and deadline <= 0x7fffffff):
            raise ValueError("trace exposure, poll count or deadline exceeds firmware limits")
        limits = TraceLimits(interval_us=interval, min_spacing_us=interval * 3 // 4,
                             max_spacing_us=(interval * 5 + 3) // 4, max_read_us=max(2 * wire_us, 500),
                             max_clock_us=10, max_skipped_slots=0, min_brackets=minimum,
                             max_missing=max(1, minimum // 10),
                             period_domain_us=[750000, 1500000] if cycle else [9750 * samples, 26250 * samples],
                             requested_polls=polls, deadline_us=deadline)
        # Offsets are relative host waits before admission; true conversion phase is unknown.
        cells.append({"samples": samples, "cycle": cycle, "polls": polls, "bus_hz": args.bus_hz,
                      "interval_us": interval, "deadline_us": deadline, "exposure_us": exposure,
                      "scheduled_span_us": span, "window_stride_slots": max(8, (polls + 3) // 4),
                      "window_count": 4, "window_width_slots": 8, "capture_byte_limit": CAPTURE_BYTES,
                      "limits": asdict(limits), "start_offsets_us": [phases.randrange(nominal)
                                                                   for _ in range(args.repeat)]})
    # A full preliminary capture qualifies each sweep schedule before its independent repetitions.
    captures = args.repeat + bool(sweep)
    return {"selection": sweep or "avg", "model": args.model, "address": args.address, "route": "direct",
            "target": args.target, "firmware": args.firmware, "elf_sha256": args.build,
            "bus_hz": args.bus_hz, "request_timeout_s": args.timeout, "repetitions": args.repeat, "phase_seed": seed,
            "qualification_captures_per_cell": int(bool(sweep)), "qualification_start_offset_us": 0,
            "cells": cells, "trace_poll_budget": sum(c["polls"] for c in cells) * captures,
            "profile_reads_per_capture": 2, "capture_count": len(cells) * captures,
            "abort_config_polls_per_campaign": ABORT_CONFIG_POLLS.copy() if avg else {},
            "trace_byte_budget": len(cells) * captures * (CAPTURE_BYTES + (TRIAL_BYTES if sweep == "guarded" else 0))}


def capture_cell(template, repetition):
    cell = dict(template)
    offsets = cell.pop("start_offsets_us")
    cell["start_offset_us"] = offsets[repetition - 1] if repetition else 0
    return cell
