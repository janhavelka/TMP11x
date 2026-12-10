"""Cadence bounds in device-clock microseconds from read-to-clear READY evidence."""

from dataclasses import dataclass
from fractions import Fraction

from hil_tmp11x_observations import TMP116_MODELS
from hil_tmp11x_protocol import MODELS


def conversion_criterion_us(model):
    """Derived CONV 000 per-sample limits, independent of the fit's period domain.

    SBOS740A specifies TMP116 single-conversion active time. SNOSD82D gives
    TMP117 one-shot time, and SNIS236 gives TMP119 time without averaging.
    Scaling by AVG assumes back-to-back conversions without standby.
    """
    if model not in MODELS:
        raise ValueError(f"unknown exact model {model!r}")
    return (13500, 17000) if model in TMP116_MODELS else (13000, 17500)


@dataclass(frozen=True)
class PeriodFit:
    intervals: tuple
    assignments: int
    missing_range: tuple | None
    missing_per_gap: tuple
    exhausted: bool


def fit_periods(brackets, domain, max_missing, search_budget=20000):
    """Project all allowed integer count assignments onto a closed period domain.

    With count n_i at bracket [a_i,b_i], the unknown phase must lie in the
    intersection of [a_i-n_i*P,b_i-n_i*P]. For each i < j the intersection
    requires (a_j-b_i)/(n_j-n_i) <= P <= (b_j-a_i)/(n_j-n_i). Together all
    pairs are sufficient. Prune a prefix only at an empty intersection, keeping
    singletons. An exhausted search yields no bounds or missing-count claims.
    """
    if len(brackets) < 2 or domain[0] <= 0 or domain[0] > domain[1] or max_missing < 0:
        raise ValueError("invalid constant-period fit domain or count allowance")
    if any(left > right for left, right in brackets):
        raise ValueError("reversed onset bracket")

    intervals = []
    assignments = 0
    least_missing = most_missing = None
    missing_per_gap = []
    # A stack frame tries each admissible count increment at this depth.
    counts = [0]
    stack = [(iter(range(1, max_missing + 2)), Fraction(domain[0]), Fraction(domain[1]))]
    while stack:
        increments, low, high = stack[-1]
        increment = next(increments, None)
        if increment is None:
            stack.pop()
            counts.pop()
            continue
        if search_budget <= 0:
            return PeriodFit((), 0, None, (), True)
        search_budget -= 1
        index = len(counts)
        count = counts[-1] + increment
        left, right = brackets[index]
        for earlier, (a, b) in zip(counts, brackets):
            distance = count - earlier
            low = max(low, Fraction(left - b, distance))
            high = min(high, Fraction(right - a, distance))
            if low > high:
                break
        if low > high:
            continue
        missing = count - index
        if index + 1 == len(brackets):
            intervals.append((low, high))
            assignments += 1
            least_missing = missing if least_missing is None else min(least_missing, missing)
            most_missing = missing if most_missing is None else max(most_missing, missing)
            missing_counts = [y - x - 1 for x, y in zip(counts, counts[1:] + [count])]
            if not missing_per_gap:
                missing_per_gap = [(n, n) for n in missing_counts]
            else:
                missing_per_gap = [(min(n, a), max(n, b))
                                   for n, (a, b) in zip(missing_counts, missing_per_gap)]
        else:
            counts.append(count)
            stack.append((iter(range(1, max_missing - missing + 2)), low, high))

    union = []
    for low, high in sorted(intervals):
        if union and low <= union[-1][1]:
            union[-1] = (union[-1][0], max(union[-1][1], high))
        else:
            union.append((low, high))
    missing_range = (least_missing, most_missing) if assignments else None
    return PeriodFit(tuple(union), assignments, missing_range, tuple(missing_per_gap), False)


@dataclass(frozen=True)
class ReadyRead:
    """One observed indication, with its immediately preceding physical read."""
    index: int
    start_us: int
    end_us: int
    previous_start_us: int | None
    previous_end_us: int | None
    raw: int
    previous_raw: int | None


@dataclass(frozen=True)
class TraceSummary:
    """Normalized final publication. All times are relative to the same trace."""
    capture_status: str
    page_count: int
    polls: int
    indications: int
    interval_us: int
    clock_resolution_us: int
    skipped_slots: int
    max_spacing_us: int
    max_read_us: int
    max_gap_us: int  # Previous read start to next read completion, over ALL polls.
    requested_polls: int
    deadline_us: int
    min_spacing_us: int


@dataclass(frozen=True)
class TraceLimits:
    """Predeclared schedule, quality limits and inference assumptions for this cell."""
    interval_us: int
    max_spacing_us: int
    max_read_us: int
    max_clock_us: int
    max_skipped_slots: int
    min_brackets: int
    max_missing: int  # Between first and last usable indications.
    period_domain_us: tuple[int, int]  # Block cadence, independent of acceptance.
    requested_polls: int
    deadline_us: int
    min_spacing_us: int


def _read_error(summary, ready):
    last = None
    for r in ready:
        if not (0 <= r.index < summary.polls and 0 <= r.start_us <= r.end_us < summary.deadline_us
                and r.end_us - r.start_us <= summary.max_read_us and 0 <= r.raw <= 65535 and r.raw & 0x2000):
            return True
        if r.index == 0:
            if any(v is not None for v in (r.previous_start_us, r.previous_end_us, r.previous_raw)):
                return True
        elif (r.previous_start_us is None or r.previous_end_us is None or r.previous_raw is None
              or not 0 <= r.previous_raw <= 65535
              or bool(r.previous_raw & 0x2000) != (last is not None and r.index == last.index + 1)
              or not 0 <= r.previous_start_us <= r.previous_end_us <= r.start_us
              or r.previous_end_us - r.previous_start_us > summary.max_read_us
              or not summary.min_spacing_us <= r.start_us - r.previous_start_us <= summary.max_spacing_us
              or r.end_us - r.previous_start_us > summary.max_gap_us):
            return True
        if last is not None:
            if r.index <= last.index:
                return True
            if r.index == last.index + 1:
                if (r.previous_start_us, r.previous_end_us, r.previous_raw) != (last.start_us, last.end_us, last.raw):
                    return True
            else:
                # The unpublished polls must fit between their known neighbors
                # under the reported maximum spacing over the entire capture.
                steps = r.index - last.index - 1
                gap = r.previous_start_us - last.start_us
                if (r.previous_start_us < last.end_us
                        or not steps * summary.min_spacing_us <= gap <= steps * summary.max_spacing_us):
                    return True
        last = r
    return False


def schedule_qualified(summary, limits):
    """Check clock and achieved schedule independently of observed READY frequency."""
    return (summary.interval_us == limits.interval_us and summary.interval_us > 0
            and summary.deadline_us == limits.deadline_us and summary.deadline_us > 0
            and 0 < summary.clock_resolution_us <= limits.max_clock_us
            and 0 <= summary.skipped_slots <= limits.max_skipped_slots
            and 0 <= summary.max_read_us <= limits.max_read_us
            and 0 <= limits.min_spacing_us <= summary.min_spacing_us <= summary.max_spacing_us
            and summary.max_spacing_us <= limits.max_spacing_us
            and summary.max_spacing_us <= summary.max_gap_us <= summary.max_spacing_us + summary.max_read_us)


def estimate_trace(model, samples, summary, ready, *, pages, xfer_delta, limits, cycle=0, search_budget=20000):
    """Estimate a constant block period conditional on the declared domain and skip cap.

    The collector supplies the indices of fully validated pages, parsed timed
    reads and unsaturated direct-route counter deltas around capture. All
    times use the MCU clock; brackets are widened by one clock quantum at
    each end. No independent oscillator calibration is assumed. The first
    READY may predate the setter and is always excluded from the fit.
    """
    result = {"method": "firmware-trace", "model": model, "samples": samples, "cycle": cycle,
              "estimand": "constant block period in device-clock microseconds",
              "variation_model": "one period and phase throughout the capture",
              "period_domain_us": list(limits.period_domain_us), "max_missing": limits.max_missing,
              "observed_ready": summary.indications, "polls": summary.polls, "capture_status": summary.capture_status,
              "clock_resolution_us": summary.clock_resolution_us, "max_gap_us": summary.max_gap_us,
              "interval_us": summary.interval_us, "skipped_slots": summary.skipped_slots,
              "max_spacing_us": summary.max_spacing_us, "max_read_us": summary.max_read_us,
              "verdict": "INCONCLUSIVE", "inferred_missing_between_usable": None}

    def inconclusive(reason):
        result["reason"] = reason
        return result

    if summary.capture_status != "OK":
        return inconclusive("partial_capture")
    if (summary.page_count < 1 or len(pages) != summary.page_count
            or sorted(pages) != list(range(summary.page_count))
            or not 0 <= summary.indications == len(ready) <= summary.polls
            or summary.polls != summary.requested_polls or summary.polls != limits.requested_polls):
        return inconclusive("incomplete_publication")
    expected = {"reads": summary.polls, "pointer_writes": summary.polls, "data_writes": 0, "mux_writes": 0,
                "saturated": False}
    if any(xfer_delta.get(k) != v for k, v in expected.items()):
        return inconclusive("inconsistent_transfer_counts")
    if not schedule_qualified(summary, limits):
        return inconclusive("schedule_quality")
    if _read_error(summary, ready):
        return inconclusive("inconsistent_read_times")
    if len(ready) - 1 < max(3, limits.min_brackets):
        return inconclusive("insufficient_usable_brackets")
    if (limits.min_brackets < 3 or limits.max_missing < 0 or model not in MODELS
            or samples not in (1, 8, 32, 64) or cycle not in range(8)
            or not 0 < limits.period_domain_us[0] <= limits.period_domain_us[1]):
        return inconclusive("unsupported_assumptions")
    # MOD x0 selects continuous conversions. Refuse shutdown, BUSY or an
    # observed AVG/CONV change. HIGH/LOW and READY are read-to-clear flags.
    profile = cycle << 7 | (1, 8, 32, 64).index(samples) << 5
    if any((word & 0x17e0) != profile for r in ready for word in (r.raw, r.previous_raw) if word is not None):
        return inconclusive("observed_profile_mismatch")

    quantum = summary.clock_resolution_us
    brackets = [(r.previous_start_us - quantum, r.end_us + quantum) for r in ready[1:]]
    result["discarded_first_ready_index"] = ready[0].index
    result["usable_brackets"] = len(brackets)
    fit = fit_periods(brackets, limits.period_domain_us, limits.max_missing, search_budget)
    if fit.exhausted:
        return inconclusive("search_exhausted")
    result["count_assignments"] = fit.assignments
    # Publish exact rationals as strings. Decisions below use the original fractions.
    result["block_period_intervals_us"] = [[str(a), str(b)] for a, b in fit.intervals]
    result["inferred_missing_between_usable"] = list(fit.missing_range) if fit.missing_range else None
    result["candidate_missing_gaps"] = [
        {"from_ready_poll": left.index, "to_ready_poll": right.index, "missing": [a, b]}
        for left, right, (a, b) in zip(ready[1:], ready[2:], fit.missing_per_gap) if b
    ]
    # Strict inequality bounds coalescence under the declared minimum period.
    # Even here a set coinciding with a CONFIG read can go unobserved.
    result["short_gap"] = summary.max_gap_us + 2 * quantum < limits.period_domain_us[0]
    if not fit.intervals:
        return inconclusive("empty_feasible_set")
    if not result["short_gap"]:
        return inconclusive("minimum_period_gap_unresolved")
    if fit.assignments != 1:
        return inconclusive("unresolved_count_alias")
    if cycle != 0:
        return inconclusive("cycle_cadence_only")

    lo, hi = conversion_criterion_us(model)
    result["derived_per_sample_criterion_us"] = [lo, hi]
    a, b = fit.intervals[0]
    result["block_period_divided_by_avg_us"] = [str(a / samples), str(b / samples)]
    if lo * samples <= a and b <= hi * samples:
        result.update(verdict="PASS", reason="inside_derived_criterion")
    elif b < lo * samples or a > hi * samples:
        result.update(verdict="FAIL", reason="outside_derived_criterion")
    else:
        result["reason"] = "straddles_derived_limit"
    return result
