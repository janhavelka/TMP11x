"""Verify the typed diagnostic commands on the adopted v2 defaults fixture."""

from hil_tmp11x_observations import TMP116_MODELS, check_alert_history, decode_id, expect
from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer


async def run_checks(session):
    """Keep the original binding through verification, pointer loss and invalidation."""
    target = session.expected
    if target.protocol != 2 or target.target != "native":
        raise ValueError("checks require a protocol 2 fixture")
    offset = target.model not in TMP116_MODELS
    raw = 0x0117 if offset else 0x1116
    records = {}

    async def query(command, *, label=None, status="OK", **fields):
        reply = await session._bounded(session._request, command)
        end = records[label or command] = reply.terminal
        expect(end, id=raw, rows=0, status=status, **fields)
        return end

    async def counters(label, reads):
        snapshot = await query("xfer", label=label, retained_reads=0, saturated=0)
        count = session._direct_observation_counts(snapshot)["reads"]
        if reads is not None and count != reads:
            raise ProtocolError(f"unexpected transfer count after {label}")
        return count

    before = await counters("before", None)
    initial = await query("health", label="initial_health", initialized=1)
    group, revision = decode_id(raw)
    await query("probe", group=group, compatible=1, revision=revision)
    await query("health", label="probe_health", successes=initial["successes"], failures=initial["failures"])
    await counters("after_probe", before + 1)
    settings = await query("settings", trust="VERIFIED", cycle=4, avg_code=1, managed_offset="null")
    verified = await query("verify", trust="VERIFIED", generation=settings["generation"], route_may_clear=57344,
                           verified_fields=15 if offset else 7, low_counts=-32768, high_counts=24576,
                           dirty_reason=0, affected=0)
    integer(verified, "verified_at", 0, U32_MAX)
    await query("read-limits", low_counts=-32768, high_counts=24576)
    if offset:
        await query("read-offset", offset_counts=0)
    else:
        refused = await query("read-offset", status="UNSUPPORTED")
        if "offset_counts" in refused:
            raise ProtocolError("unsupported OFFSET returned a value")
    total = before + (8 if offset else 6)
    await counters("after_profile", total)
    for label in ("events", "empty"):
        events = await query("take-events", label=label, last_clear_mask=57344, ara_raw="null",
                             pending_low=0, pending_high=0, mixed=0, alert_loss=0, last_config_source=2)
        check_alert_history(events, 2)
    await counters("after_events", total)
    await query("read", valid=1, source="LATEST", fresh=0, trust="VERIFIED", cleared=8192)
    await query("forget-pointer")
    await query("read-retained", status="MEASUREMENT_NOT_READY", valid=0, possible_cleared=0)
    await query("invalidate")
    await query("health", label="invalidated", initialized=0)
    await query("verify", label="refused", status="NOT_INITIALIZED")
    await counters("after_invalidation", total + 1)
    return {"ok": True, **records}
