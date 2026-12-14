"""Execute a reviewed firmware trace cell on an already qualified direct session."""

import asyncio

from hil_tmp11x_observations import TRANSPORT_ERRORS, check_config
from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer
from hil_tmp11x_trace import TraceLimits, estimate_trace, schedule_qualified
from hil_tmp11x_trace_pages import read_trace_pages
from hil_tmp11x_trial import ContinuityLost, successful


async def capture_trace(session, cell, *, identity, expected_config, verify_scope):
    """Run one capture, keeping the publication separate from its timing verdict.

    The caller owns receipt, live capability and grant admission. The two
    boundary CONFIG reads consume flags outside the capture counter interval.
    """
    available = session.remaining
    allowance = min(available, cell["capture_byte_limit"])
    session.remaining = allowance
    try:
        result = await _capture(session, cell, identity, expected_config, verify_scope)
        result["capture_bytes"] = allowance - session.remaining
        return result
    finally:
        session.remaining += available - allowance


async def _capture(session, cell, identity, expected_config, verify_scope):
    async def request(command, *args):
        reply = await session._bounded(session._request, command, *args)
        if reply.terminal["id"] != identity:
            raise ContinuityLost(f"{command} target changed during trace")
        return successful(reply)

    async def config():
        record = await request("config")
        check_config(record, protocol=session.expected.protocol)
        return record

    # Canonical stable CONFIG[10:2], plus EEPROM_BUSY must remain clear.
    stable = expected_config & 0x07fc
    samples, cycle = cell["samples"], cell["cycle"]
    profile = cycle << 7 | (1, 8, 32, 64).index(samples) << 5
    if stable & 0x07e0 != profile:
        raise ValueError("trace cell does not match expected continuous profile")
    if verify_scope() is False:
        raise ContinuityLost("fixture scope denied before trace")
    before_config = await config()
    if int(before_config["raw"]) & 0x17fc != stable:
        raise ContinuityLost("CONFIG differs from the authorized trace profile")
    before_record = await request("xfer")
    if session._counter_error or int(before_record["mux_writes"]):
        raise ContinuityLost("missing direct-route counters for trace")
    before = dict(session._last_counts)
    await session._poll_sleep(cell["start_offset_us"] / 1_000_000)
    if verify_scope() is False:
        raise ContinuityLost("fixture scope denied at trace admission")
    count, interval, deadline = cell["polls"], cell["interval_us"], cell["deadline_us"]
    admission = await request("trace-ready", str(count), str(interval), str(deadline))
    token = integer(admission, "trace_req", 1, U32_MAX)
    if (admission["req"] != str(token) or admission.get("capture_status") != "IN_PROGRESS"
            or admission.get("route_may_clear") != str(0xe000)):
        raise ProtocolError("trace admission does not identify a flag-consuming capture")

    # The MCU schedules the reads, including while its admission reply drains.
    # Give nominal capture time before the first pull. Bound both extra pulls
    # and wall time when the MCU skips slots or fails to finish.
    loop = asyncio.get_running_loop()
    wait_until = loop.time() + deadline / 1_000_000 + session.timeout
    await session._poll_sleep((count - 1) * interval / 1_000_000)
    for probe in range(9):
        publication = await read_trace_pages(session, session.session, token, identity)
        if publication is not None:
            break
        left = wait_until - loop.time()
        if left <= 0 or probe == 8:
            raise ProtocolError("firmware trace did not publish within the host deadline")
        pause = left / (8 - probe)
        wake = loop.time() + min(pause, 0.25)
        await session._poll_sleep(pause)
        # A virtual clock advances instantly; allow the independent fixture
        # owner to run between two page probes on a real subprocess pipe.
        if loop.time() < wake:
            await asyncio.sleep(wake - loop.time())

    released = await request("trace-release", str(token))
    after_record = await request("xfer")
    actual = {key: None for key in before}
    if not session._counter_error:
        actual = {key: value - before[key] for key, value in session._last_counts.items()}
    actual["saturated"] = after_record.get("saturated") != "0"
    summary = publication["summary"]
    rows = publication["rows"]
    published = publication["xfer_delta"]
    limits = TraceLimits(**cell["limits"])
    timing = estimate_trace(session.expected.model, samples, summary, publication["ready"],
                            pages=publication["pages"], xfer_delta=actual,
                            limits=limits, cycle=cycle)
    changed = any(int(row[key]) & 0x17fc != stable
                  for row in rows[3:] for key in ("raw", "prev_raw")
                  if row.get(key) not in (None, "null"))
    reason = None
    after_config = None
    if int(rows[0]["bus_hz"]) != cell["bus_hz"]:
        reason = "observed_bus_mismatch"
    elif actual != published or actual != dict(reads=summary.polls, pointer_writes=summary.polls,
                                               data_writes=0, mux_writes=0, saturated=False):
        reason = "inconsistent_transfer_counts"
    elif changed:
        reason = "observed_profile_mismatch"
    elif summary.capture_status in TRANSPORT_ERRORS or summary.capture_status == "IDENTITY_MISMATCH":
        # A successful page request only confirms delivery. The failed
        # sensor transfer breaks continuity even when both counters agree.
        reason = "partial_capture"
    else:
        if verify_scope() is False:
            raise ContinuityLost("fixture scope denied before trace readback")
        after_config = await config()
        if int(after_config["raw"]) & 0x17fc != stable:
            reason = "observed_profile_mismatch"
    if reason:
        # A fit conditional on invalid evidence cannot support inferred counts.
        timing = {key: timing[key] for key in ("method", "model", "samples", "cycle", "capture_status",
                                                "polls", "observed_ready")}
        timing.update(verdict="INCONCLUSIVE", reason=reason, inferred_missing_between_usable=None)
    complete = (reason is None and summary.capture_status == "OK" and summary.requested_polls == summary.polls == count
                and summary.interval_us == interval and summary.deadline_us == deadline)
    timing.update(continuity_lost=reason is not None, capture_complete=complete,
                  schedule_qualified=complete and schedule_qualified(summary, limits),
                  admission=admission, release=released, pages=publication["pages"], publication=rows,
                  profile_before=before_config, profile_after=after_config, xfer_before=before_record, xfer_after=after_record,
                  xfer_delta=actual, published_xfer_delta=published)
    return timing
