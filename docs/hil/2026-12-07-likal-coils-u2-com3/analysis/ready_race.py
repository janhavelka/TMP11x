"""DATA_READY read/set race analysis for the 2026-12-07 READY soak transcripts.

Usage: python -B ready_race.py <raw run directory>... > ready_race.json

Each raw run directory holds the runner's transcript.jsonl and soak.jsonl, kept in the
external archive named in the run manifest. Needs Python 3.8+ and NumPy.

Every observed conversion brackets its end between the read before the READY=1 CONFIG poll and
that poll (device floor-ms completion ticks). A local linear conversion grid over the W brackets
on each side predicts the end of a conversion whose indication was never observed. A read that
completes inside that window is coincident. Under a read/set race with window w, a conversion is
lost with probability w / g, where g is the read spacing around its end, so the expected loss
count is w * sum(1/g) and w = losses / sum(1/g). Independent sensor dropouts would not depend
on g or on the SCL rate.

The control repeats the prediction for every tenth observed conversion with that conversion left
out. It reports how often the true bracket overlaps the prediction (calibration) and how often a
read lands in the predicted window under the same rule (the coincidence rate without a race).
"""
import json
import math
import re
import statistics
import sys

import numpy as np

NOMINAL_PERIOD_MS = 1024.5
WINDOW = 40
SCAN_MS = 3.0
SCAN_STEP_MS = 0.002
LATCH_MS = 0.3  # a read samples the register at most this long before its completion tick


def records(path):
    rx = bytearray()
    with open(path) as f:
        for line in f:
            r = json.loads(line)
            if r["dir"] != "rx":
                continue
            rx.extend(bytes.fromhex(r["hex"]))
            while b"\n" in rx:
                i = rx.index(b"\n")
                text = bytes(rx[:i]).decode(errors="replace")
                del rx[:i + 1]
                yield dict(re.findall(r"(\w+)=(\S+)", text))


def reads(path):
    return [(int(f["at"]), f["cmd"], f.get("ready")) for f in records(path)
            if f.get("type") == "end" and f.get("cmd") in ("config", "read") and f.get("status") == "OK"
            and f.get("at", "null") != "null"]


def soak_start(path):
    with open(path) as f:
        return json.loads(f.readline())["ready_at"]


def poisson_ci(k, conf=0.95):
    a = (1 - conf) / 2

    def cdf(n, mu):
        return sum(math.exp(-mu) * mu ** i / math.factorial(i) for i in range(n + 1))

    def solve(f, lo, hi):
        for _ in range(200):
            mid = (lo + hi) / 2
            (lo, hi) = (mid, hi) if f(mid) else (lo, mid)
        return (lo + hi) / 2

    lower = 0.0 if k == 0 else solve(lambda mu: cdf(k - 1, mu) > 1 - a, 0, 10 * k + 10)
    upper = solve(lambda mu: cdf(k, mu) > a, 0, 10 * k + 20)
    return lower, upper


def brackets(rs, start):
    out = []  # (previous read tick, READY poll tick, index of the READY poll in rs)
    for i in range(1, len(rs)):
        at, cmd, ready = rs[i]
        if cmd == "config" and ready == "1" and at >= start:
            out.append((rs[i - 1][0], at, i))
    ks = [0]
    for (_, h1, _), (_, h2, _) in zip(out, out[1:]):
        ks.append(ks[-1] + round((h2 - h1) / NOMINAL_PERIOD_MS))
    return out, ks


def predict(L, H, K, sel, k):
    """Return the window of conversion k from the brackets in sel, or None if infeasible."""
    l, h, kk = L[sel], H[sel], K[sel]
    pc = (h[-1] - h[0]) / (kk[-1] - kk[0])
    pt = pc - SCAN_MS + np.arange(int(2 * SCAN_MS / SCAN_STEP_MS) + 1) * SCAN_STEP_MS
    lo = (l[None, :] - kk[None, :] * pt[:, None]).max(1)
    hi = (h[None, :] + 1 - kk[None, :] * pt[:, None]).min(1)
    ok = hi >= lo
    if not ok.any():
        return None
    return float((lo[ok] + k * pt[ok]).min()), float((hi[ok] + k * pt[ok]).max())


def coincidence(rs, first, last, window):
    polls = [r[0] for r in rs[first:last] if r[1] == "config"]
    hits = [at for at in polls if at + 1 >= window[0] and at - LATCH_MS <= window[1]]
    spacing = [y - x for x, y in zip(polls, polls[1:])]
    g = statistics.median(spacing) if spacing else None
    p = round(min(1.0, (window[1] - window[0] + 1 + LATCH_MS) / g), 4) if g else None
    return hits, g, p


def analyse(run_dir):
    rs = reads(run_dir + "/transcript.jsonl")
    b, ks = brackets(rs, soak_start(run_dir + "/soak.jsonl"))
    L = np.array([x[0] for x in b], float)
    H = np.array([x[1] for x in b], float)
    K = np.array(ks, float)
    exposure = sum(1 / max(h - l, 1) for l, h, _ in b)
    events = []
    for j in range(1, len(b)):
        sel = list(range(max(0, j - WINDOW), min(len(b), j + WINDOW)))
        for kmiss in range(ks[j - 1] + 1, ks[j]):
            ev = {"k": kmiss, "after_ready_at": b[j - 1][1], "next_ready_at": b[j][1], "set_window": None}
            window = predict(L, H, K, sel, kmiss)
            if window:
                hits, g, p = coincidence(rs, b[j - 1][2] + 1, b[j][2], window)
                ev.update(set_window=[round(window[0], 2), round(window[1], 2)], coincident_reads=hits,
                          read_spacing_ms=g, p_coincidence_without_race=p)
                exposure += 1 / g if g else 0
            events.append(ev)
    tested = calibrated = placebo = 0
    placebo_expected = 0.0
    for j in range(WINDOW, len(b) - WINDOW, 10):
        if ks[j] - ks[j - 1] != 1:
            continue
        sel = [i for i in range(j - WINDOW, j + WINDOW) if i != j]
        window = predict(L, H, K, sel, ks[j])
        if not window:
            continue
        tested += 1
        calibrated += b[j][0] <= window[1] and b[j][1] + 1 >= window[0]
        hits, _, p = coincidence(rs, b[j - 1][2] + 1, b[j][2] + 1, window)
        placebo += bool(hits)
        placebo_expected += p or 0
    misses = len(events)
    lo, hi = poisson_ci(misses)
    coincident = [e for e in events if e.get("coincident_reads")]
    return {
        "run": run_dir.replace("\\", "/").rstrip("/").split("/")[-1],
        "conversions": ks[-1] + 1 if b else 0,
        "observed": len(b),
        "unobserved": misses,
        "unobserved_with_coincident_read": len(coincident),
        "median_read_spacing_before_ready_ms": statistics.median(h - l for l, h, _ in b) if b else None,
        "exposure_per_ms": round(exposure, 4),
        "race_window_us": round(1000 * misses / exposure, 2) if exposure else None,
        "race_window_us_95ci": [round(1000 * lo / exposure, 2), round(1000 * hi / exposure, 2)] if exposure else None,
        "control": {"tested": tested, "bracket_overlaps_prediction": int(calibrated),
                    "read_in_predicted_window": placebo,
                    "read_in_predicted_window_expected": round(placebo_expected, 1)},
        "events": events,
    }


if __name__ == "__main__":
    print(json.dumps([analyse(d) for d in sys.argv[1:]], indent=1))
