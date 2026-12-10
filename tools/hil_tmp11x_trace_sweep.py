"""One independent sweep capture and its profile/restoration evidence."""

from hil_tmp11x_trace_capture import capture_trace
from hil_tmp11x_trial import ContinuityLost, Trial


def config_word(snapshot):
    return next(int(row["raw"]) for row in snapshot["dump"] if row["reg"] == "CONFIG")


async def sweep_trial(session, cell, guarded, baseline, verify_scope, *, identity, bus, as_found):
    trial = Trial(session, baseline, verify_scope, qualified_id=identity, qualified_bus=bus,
                  name="trace-sweep", fields={"mode", "cycle", "avg_code"} if guarded else set())
    if not guarded:
        await trial.guard()
        before = await trial.snapshot()
        stable = before["hardware"]
        if (before["initialized"] or stable != as_found or
                (stable["mode"], stable["cycle"], stable["avg_code"]) != (0, 4, 1)):
            trial.result.update(primary="NOT RUN", primary_error="unchanged bound-only continuous 1 s / AVG 8 profile required")
            return trial.result
        trial.result["trace"] = await capture_trace(session, cell, identity=trial.identity,
                                                   expected_config=config_word(before), verify_scope=verify_scope)
        if trial.result["trace"].get("continuity_lost"):
            trial.result.update(continuity_lost=True, primary_error=trial.result["trace"]["reason"])
            return trial.result
        after = await trial.snapshot()
        if (after["initialized"] or stable != after["hardware"] or before["desired"] != after["desired"]
                or before["trust"] != after["trust"] or trial.expected_writes != 0):
            raise ContinuityLost("bound-only trace profile or ownership changed during the sweep")
        trial.result["primary"] = "PASS"
        return trial.result

    async def primary(t):
        before = t.baseline
        for field, command, argument in (("mode", "mode", "continuous"), ("cycle", "cycle", "0"),
                                         ("avg_code", "avg", "1")):
            if before["hardware"][field]:
                before = await t.change(command, argument, **{field: 0})
        t.result["trace"] = await capture_trace(session, cell, identity=t.identity,
                                                expected_config=config_word(before), verify_scope=t.scope)
        if t.result["trace"].get("continuity_lost"):
            raise ContinuityLost(t.result["trace"]["reason"])
        if not t.mutation_attempted:
            # An already initialized AVG 1 / CONV 0 baseline still needs a verified close.
            await t.verify_unchanged()

    return await trial.run(primary)
