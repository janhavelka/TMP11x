"""Read an identified firmware trace without issuing another sensor transfer."""

from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer
from hil_tmp11x_trace import ReadyRead, TraceSummary


async def read_trace_pages(session, boot, token, identity):
    """Fetch one immutable publication. None means capture is still running.

    The caller owns the capture deadline, byte budget, admission and release.
    A reconnect can repeat this entire read using the original boot and token.
    """
    from hil_tmp11x_runner import READ_STATUSES

    if boot != session.session or not boot:
        raise ProtocolError("trace belongs to another boot")
    rows = []
    page = 0
    header = None
    while True:
        reply = await session._bounded(session._request, "trace-page", str(token), str(page))
        end = reply.terminal
        if end.get("trace_req") != str(token) or end["id"] != identity:
            raise ProtocolError("trace page identity changed")
        status = end.get("capture_status")
        if page == 0 and end["status"] == status == "IN_PROGRESS" and not reply.rows:
            return None
        if end["status"] != "OK" or status not in READ_STATUSES or integer(end, "page", 0, 16) != page:
            raise ProtocolError("invalid trace page terminal")
        total = integer(end, "records", 3, 132)
        pages = integer(end, "pages", 1, 17)
        if pages != (total + 7) // 8 or len(reply.rows) != min(8, total - len(rows)):
            raise ProtocolError("incomplete trace page")
        if page and header != (status, pages, total):
            raise ProtocolError("trace publication changed between pages")
        header = status, pages, total
        for row in reply.rows:
            if row["id"] != identity or integer(row, "record", 0, 131) != len(rows):
                raise ProtocolError("missing or duplicate trace record")
            rows.append(row)
        page += 1
        if page == pages:
            return decode_trace(status, pages, rows)


def decode_trace(status, pages, rows):
    """Validate metadata and overlapping poll evidence before cadence inference."""
    from hil_tmp11x_runner import READ_STATUSES

    def value(row, key):
        return integer(row, key, 0, U32_MAX)

    if len(rows) < 3 or [r.get("kind") for r in rows[:3]] != ["capture", "schedule", "transfers"]:
        raise ProtocolError("missing trace summary")
    capture, schedule, transfers = rows[:3]
    polls = integer(capture, "polls", 0, 65535)
    requested = integer(capture, "requested", 1, 65535)
    nready = integer(capture, "brackets", 0, 96)
    nwindow = integer(capture, "window_polls", 0, 32)
    interval = integer(capture, "interval_us", 1, 0x7fffffff)
    stride = value(capture, "window_stride_slots")
    deadline = integer(capture, "deadline_us", 1, 0x7fffffff)
    bus_hz = integer(capture, "bus_hz", 1, 400000)
    wire_us = (45000000 + bus_hz - 1) // bus_hz
    if (stride != max(8, (requested + 3) // 4) or polls > requested
            or value(capture, "cutoff_us") != deadline - wire_us
            or (requested - 1) * interval + wire_us >= deadline):
        raise ProtocolError("invalid trace schedule or windows")
    first = 3 + bool(polls)
    if len(rows) != first + nready + nwindow:
        raise ProtocolError("trace row count differs from publication")
    summary = TraceSummary(
        capture_status=status, page_count=pages, polls=polls, indications=value(capture, "ready"),
        interval_us=interval, clock_resolution_us=value(capture, "clock_us"),
        skipped_slots=value(schedule, "missed_slots"), max_spacing_us=value(schedule, "max_spacing_us"),
        min_spacing_us=value(schedule, "min_spacing_us"), max_read_us=value(schedule, "max_read_us"),
        max_gap_us=value(schedule, "max_separation_us"), requested_polls=requested,
        deadline_us=deadline)
    counts = {key: None if transfers.get(key) == "null" else value(transfers, key)
              for key in ("reads", "pointer_writes", "data_writes", "mux_writes")}
    counts["saturated"] = any(count is None for count in counts.values())
    known = {}
    details = {}
    ready = []
    windows = []

    def retain(index, start, end, raw, read_status):
        evidence = start, end, raw, read_status
        if start > end or known.setdefault(index, evidence) != evidence:
            raise ProtocolError("conflicting physical trace read")

    for i, row in enumerate(rows[3:], 3):
        index = integer(row, "poll", 0, polls - 1)
        start, end = value(row, "start_us"), value(row, "end_us")
        read_status = row.get("read_status")
        if read_status not in READ_STATUSES or (read_status != "OK" and row.get("raw") != "null"):
            raise ProtocolError("invalid trace read outcome")
        detail = integer(row, "read_detail", -(1 << 31), (1 << 31) - 1)
        # A READY predecessor has no detail. All full copies of a poll do.
        if details.setdefault(index, detail) != detail:
            raise ProtocolError("conflicting physical trace read detail")
        raw = integer(row, "raw", 0, 65535) if read_status == "OK" else None
        if raw is not None:
            mask = 0x2000 if raw & 0x10 else 0xe000
            if "possible_cleared" in row or value(row, "cleared") != mask:
                raise ProtocolError("incorrect CONFIG clear mask in trace")
        elif "cleared" in row or value(row, "possible_cleared") != 0xe000:
            raise ProtocolError("failed CONFIG read lacks its possible clear mask")
        if read_status != "OK" and (index != polls - 1 or read_status != status):
            raise ProtocolError("failed CONFIG read did not end capture")
        retain(index, start, end, raw, read_status)
        if i < first:
            if row.get("kind") != "last" or index != polls - 1:
                raise ProtocolError("missing final physical read")
            if start // interval + 1 != polls + summary.skipped_slots:
                raise ProtocolError("trace slot accounting differs from final poll")
        elif i < first + nready:
            if row.get("kind") != "ready" or raw is None or not raw & 0x2000:
                raise ProtocolError("invalid READY record")
            previous = [None, None, None]
            keys = ("prev_start_us", "prev_end_us", "prev_raw")
            if index:
                previous = [value(row, keys[0]), value(row, keys[1]), integer(row, keys[2], 0, 65535)]
                retain(index - 1, *previous, "OK")
            elif any(key in row for key in keys):
                raise ProtocolError("initial READY has a predecessor")
            ready.append(ReadyRead(index, start, end, previous[0], previous[1], raw, previous[2]))
        else:
            slot = start // interval
            window = integer(row, "window", 0, 3)
            if (row.get("kind") != "window" or window != slot // stride or slot % stride >= 8
                    or (windows and index <= windows[-1]["poll"])
                    or (windows and windows[-1]["window"] == window and index != windows[-1]["poll"] + 1)):
                raise ProtocolError("invalid contiguous trace window")
            windows.append(dict(window=window, poll=index, start_us=start, end_us=end, raw=raw,
                                read_status=read_status, read_detail=detail))
    observed_indices = [r.index for r in ready]
    if observed_indices != sorted(set(observed_indices)):
        raise ProtocolError("duplicate or unordered READY read")
    if status == "WORK_LIMIT":
        # Firmware stops on the first READY that does not fit in the 96 brackets.
        if nready != 96 or polls - 1 in observed_indices:
            raise ProtocolError("invalid READY overflow")
        observed_indices.append(polls - 1)
    if summary.indications != len(observed_indices) or (status == "OK" and polls != requested):
        raise ProtocolError("trace has inconsistent poll or READY counts")
    for idx, (_, _, raw, _) in known.items():
        if bool(raw is not None and raw & 0x2000) != (idx in observed_indices):
            raise ProtocolError("trace READY count contradicts a published poll")
    minimum_duration = value(schedule, "min_read_us")
    if minimum_duration > summary.max_read_us:
        raise ProtocolError("invalid trace read duration range")
    # Each successful adjacent pair contributes spacing plus the second read's duration.
    if status == "OK" and polls >= 2:
        if not minimum_duration <= summary.max_gap_us - summary.max_spacing_us <= summary.max_read_us:
            raise ProtocolError("trace separation contradicts spacing and read durations")
        # Only poll zero can be the longest read without ending an adjacent pair.
        if (0 in known and known[0][1] - known[0][0] < summary.max_read_us
                and summary.min_spacing_us + summary.max_read_us > summary.max_gap_us):
            raise ProtocolError("longest trace read cannot fit the reported separation")
    prior = None
    skipped = 0
    for idx, (start, end, _, read_status) in sorted(known.items()):
        # One dispatch per slot. Even across unpublished polls the cumulative
        # number of skipped slots can only increase, up to the final count.
        missed_before = start // interval - idx
        if not skipped <= missed_before <= summary.skipped_slots:
            raise ProtocolError("trace poll contradicts slot accounting")
        skipped = missed_before
        if (not minimum_duration <= end - start <= summary.max_read_us or start >= deadline - wire_us
                or (status == "OK" and end >= deadline)):
            raise ProtocolError("physical read exceeds published maximum duration")
        if prior:
            previous, a, b = prior
            distance = idx - previous
            if (start < b or not distance * summary.min_spacing_us <= start - a <= distance * summary.max_spacing_us
                    or (distance == 1 and read_status == "OK" and end - a > summary.max_gap_us)):
                raise ProtocolError("trace read timing differs from schedule")
        prior = idx, start, end
    # Count overlapping observations once. Unpublished starts may be late
    # or on time, subject to the spacing extrema over the entire capture.
    late = value(schedule, "late_starts")
    known_late = sum(start % interval != 0 for start, _, _, _ in known.values())
    if not known_late <= late <= known_late + polls - len(known):
        raise ProtocolError("late start count contradicts trace polls")
    shortest, longest = summary.min_spacing_us, summary.max_spacing_us
    if late == 0 and (shortest % interval or longest % interval):
        raise ProtocolError("on-time starts require whole-slot spacing")
    # Constant whole-slot spacing preserves the initial offset throughout.
    if shortest == longest and shortest % interval == 0 and late not in (0, polls):
        raise ProtocolError("late start count contradicts fixed slot spacing")
    if polls and summary.skipped_slots == 0:
        expected = [w * stride + j for w in range(4) for j in range(8) if w * stride + j < polls]
        if [r["poll"] for r in windows] != expected:
            raise ProtocolError("elapsed-time trace window is incomplete")
    return {"summary": summary, "ready": ready, "windows": windows, "xfer_delta": counts, "rows": rows,
            "pages": list(range(pages))}
