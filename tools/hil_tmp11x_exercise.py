"""Finite protocol 2 exercises on an isolated, clocked CLI fixture."""

import json
import tempfile
from dataclasses import asdict
from pathlib import Path
from types import SimpleNamespace

from hil_tmp11x_observations import TMP116_MODELS, expect, identity_fields
from hil_tmp11x_power_on import WITNESS
from hil_tmp11x_protocol import MODELS, ProtocolError, U32_MAX, integer


EXERCISES = ("checks", "discover", "jobs", "watch", "soak-oneshot", "mode", "cycle", "avg", "limits",
             "offset", "recover", "reset", "reset-marker", "trace", "trace-bind")
PROFILE = ("continuous", "4", "8", "-32768", "24576", "alert", "low", "threshold", "unmanaged")


def validate_exercise(model, protocol, arguments):
    if protocol != 2 or model not in MODELS or len(arguments) != 1 or arguments[0] not in EXERCISES:
        raise ValueError("exercise requires --protocol 2 and one of " + ", ".join(EXERCISES))
    if model in TMP116_MODELS and arguments[0] in ("offset", "reset", "reset-marker"):
        raise ValueError("TMP116/N has no hardware offset or addressed reset")


async def _start(session, model):
    """Prove that binding and passive requests leave this boot's counters at zero."""
    header = await session.connect()
    binding = await session.bind_selected(model, bus_hz=100000, address_mask=1,
                                          verify_scope=lambda: session.expected.target == "native")
    records = {"session": header, "binding": binding}
    for command in ("help", "model", "addr", "health", "settings", "jobs", "bus", "latest", "xfer"):
        reply = await session._bounded(session._request, command)
        end = records[command] = reply.terminal
        expect(end, id="null", status="MEASUREMENT_NOT_READY" if command == "latest" else "OK")
        if command == "help":
            records["help_rows"] = reply.rows
    expect(records["bus"], bus_hz=100000, authorized_mask=1)
    expect(records["jobs"], state="FREE")
    expect(records["health"], initialized=0, successes=0, failures=0)
    expect(records["settings"], trust="UNKNOWN", generation=0)
    expect(records["latest"], valid=0)
    expect(records["xfer"], reads=0, pointer_writes=0, data_writes=0, mux_writes=0, retained_reads=0, saturated=0)
    return records


async def _discover(session):
    """The direct host fixture authorizes exactly 72. No other exercise requests discovery."""
    version = (await session.observe("version")).terminal
    expect(version, status="OK", id="null")
    reply = await session._bounded(session._request, "discover")
    expect(reply.terminal, status="OK", rows=1)
    candidate, = reply.rows
    model = session.expected.model
    expect(candidate, candidate_addr=72, candidate_model=model, candidate_status="OK", compatible=1)
    if not identity_fields(candidate, model):
        raise ProtocolError("unexpected discovery identity")
    integer(candidate, "at", 0, U32_MAX)
    after = (await session.observe("xfer")).terminal
    expect(after, id=candidate["raw"], reads=1, pointer_writes=1, retained_reads=0)
    session._direct_observation_counts(after)
    return {"version": version, "reply": asdict(reply), "after": after}


async def _cancel_waiting_read(session, baseline_at):
    """Hold a cancelled result, reject a stale take and retrieve the original exactly once."""
    from hil_tmp11x_runner import _check_operation_evidence

    before = (await session.observe("xfer")).terminal
    stale = await session.run_job("read", 3000)
    if not stale.ok:
        raise ProtocolError("managed latest job failed before the wait test")
    previous = stale.operation["token"]
    records = {"before": before, "latest": asdict(stale)}

    async def command(label, *tokens, status="OK", **evidence):
        reply = await session._bounded(session._request, *tokens)
        expect(reply.terminal, status=status, id=before["id"], **evidence)
        records[label] = reply.terminal
        return reply

    admitted = await command("admission", "job", "start", "tryfresh", "3000",
                             kind="READ", read_kind="CONTINUOUS_FRESH")
    token = str(integer(admitted.terminal, "token", 1, U32_MAX))
    await command("guard", "job", "step", status="IN_PROGRESS")
    await command("wait", "wait-hint", state="ACTIVE", token=token, kind="READ", read_kind="CONTINUOUS_FRESH",
                  op_status="null", next_poll_ms=(baseline_at + 1001) & U32_MAX)
    await command("cancel", "job", "cancel", status="CANCELLED", token=token, write_possible=0)
    await command("stale", "job", "result", previous, status="TOKEN_MISMATCH", rows=0)
    await command("pending", "jobs", state="RESULT_PENDING", token=token, op_status="CANCELLED")
    result = await command("take", "job", "result", token, rows=1)
    op = records["operation"] = result.rows[0]
    expect(op, token=token, kind="READ", read_kind="CONTINUOUS_FRESH", op_status="CANCELLED",
           callbacks=1, last_ptr=4, last_raw=0, cleared=0, possible_cleared=0, write_possible=0)
    _check_operation_evidence(op, "CONTINUOUS_FRESH")
    await command("duplicate", "job", "result", token, status="RESULT_NOT_AVAILABLE", rows=0)
    await command("auto", "job", "auto", "1", auto=1)
    after = await command("after", "xfer", reads=int(before["reads"]) + 2, data_writes=0, mux_writes=0)
    session._direct_observation_counts(after.terminal)
    return records


def _trace_plan(session, selection, bus):
    from hil_tmp11x_trace_plan import build_trace_plan

    target = session.expected
    sweep = {"trace": "guarded", "trace-bind": "bind-only"}.get(selection)
    return build_trace_plan(SimpleNamespace(
        trace_sweep=sweep, avg_timing="trace" if selection == "avg" else "console",
        model=target.model, address=target.address, target=target.target, build=target.build, firmware=target.firmware,
        bus_hz=int(bus["bus_hz"]), timeout=session.timeout, repeat=1, trace_seed=0,
        trace_intervals_us=None, trace_exposure_us=None, restore_baseline=None, expect_absent=False,
        campaign=["avg"] if selection == "avg" else None, trial_cycle=None, soak_oneshot=None, reboot_recovery=False))


async def _sweep(session, selection, observation, bus, hardware, scope, directory):
    """Keep the stock qualification and one independent capture, including their raw trial records."""
    from hil_tmp11x_serial import run_sweep

    plan = _trace_plan(session, selection, bus)
    summary = {"suites": {}, "restorations": {}, "plan": plan}
    await run_sweep(session, plan, observation, bus, hardware, summary, directory, scope, None)
    summary["captures"] = {p.name: json.loads(p.read_bytes()) for p in directory.glob("trace-*.json")}
    return summary


async def run_exercise(executable, model, library, selection):
    """Start a new fake for each explicit recipe. Nothing here opens a serial port."""
    from hil_tmp11x_campaigns import run_campaign, run_oneshot_soak, run_watch_soak
    from hil_tmp11x_runner import compiled_fixture
    from hil_tmp11x_serial import write_json
    from hil_tmp11x_trace_plan import capture_cell
    from hil_tmp11x_trial import _profile, run_cycle_trial

    validate_exercise(model, 2, (selection,))
    # The fixture supplies one ADC result every 15.5 ms, or 125 ms for the
    # unchanged AVG 8 / 1 s trace. The trial's stable profile starts at 0220.
    async with compiled_fixture(executable, model, library, protocol=2, boot_default=True, stimulus="continuous",
                                stimulus_period_us=125000 if selection == "trace-bind" else 15500,
                                reset_image="defaults", retained_temp=selection == "checks") as session:
        passive = await _start(session, model)
        evidence = {"exercise": selection, "ok": False, "passive": passive}
        if selection == "discover":
            evidence.update(discovery=await _discover(session), ok=True)
            return evidence
        fixture = {}
        if selection == "reset-marker":
            image = await session.run_power_on_image(*WITNESS, fresh=True)
            evidence["power_on_image"] = asdict(image)
            if not image.ok:
                return evidence
            fixture["power_on_image"] = image
        observation = await session.run_observation_campaign()
        evidence["observation"] = asdict(observation)
        if not observation.ok:
            return evidence
        if selection in ("avg", "trace", "trace-bind"):
            expect(observation.capabilities, trace=1, clock_us=1)
        if selection == "checks":
            expect(observation.capabilities, retained_temp=1)
        identity, bus = observation.identity, passive["bus"]
        hardware = _profile(observation.registers, model, identity["raw"], protocol=2)
        if selection in ("reset", "reset-marker"):
            fixture["reset_image"] = hardware
        if selection not in ("trace-bind", "reset-marker"):
            adoption = await session.run_adopt(*PROFILE)
            evidence["adoption"] = adoption.terminal
            if adoption.terminal["status"] != "OK":
                return evidence
        if selection == "checks":
            from hil_tmp11x_checks import run_checks
            evidence["checks"] = await run_checks(session)
            evidence["ok"] = evidence["checks"]["ok"]
            return evidence
        if selection == "watch":
            await session._poll_sleep(1)
            evidence["watch"] = await run_watch_soak(session, 3, 10, {}, window_samples=2)
            evidence["ok"] = evidence["watch"]["ok"]
            return evidence
        if selection == "jobs":
            evidence["cancel"] = await _cancel_waiting_read(session, int(adoption.terminal["config_at"]))

        def scope():
            if session.expected.model != model or session.expected.target != "native":
                raise ProtocolError("fixture selection changed")

        # A disposable fake has no post-exit state. Persist the preimage before
        # mutation and include it and the checked restoration in the JSON reply.
        root = Path(__file__).resolve().parents[1] / "build"
        root.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=root) as work:
            directory = Path(work)

            def persist(baseline):
                write_json(directory / "baseline.json", baseline)

            if selection in ("trace", "trace-bind"):
                result = await _sweep(session, selection, observation, bus, hardware, scope, directory)
                ok = result["primary"] == "PASS"
            else:
                options = dict(qualified_id=identity, qualified_bus=bus)
                if selection == "soak-oneshot":
                    result = await run_oneshot_soak(session, 3, 10, persist, scope, window_samples=2, **options)
                elif selection == "cycle":
                    result = await run_cycle_trial(session, 2, persist, scope, **options)
                else:
                    if selection == "avg":
                        plan = _trace_plan(session, selection, bus)
                        options["trace_cells"] = [capture_cell(cell, 1) for cell in plan["cells"]]
                    result = await run_campaign(session, selection, persist, scope, fixture=fixture, **options)
                ok = result["primary"] == result["restoration"] == "PASS" and not result["inconclusive"]
            evidence.update(trial=result, ok=ok)
            return evidence
