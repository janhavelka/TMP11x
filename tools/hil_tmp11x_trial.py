"""Explicitly authorized volatile trials and their restoration on one continuous direct route."""

import asyncio

from hil_tmp11x_observations import check_config, check_identity, check_scan, expect
from hil_tmp11x_protocol import ProtocolError, U32_MAX, integer
from hil_tmp11x_restoration import shadows

SETTINGS = ("mode", "cycle", "avg_code", "alert_mode", "polarity", "pin", "low_counts", "high_counts")
AVERAGING = ("1", "8", "32", "64")
MODES = ("continuous", "shutdown")
COMPARATORS = ("alert", "therm")
POLARITIES = ("low", "high")
PINS = ("threshold", "ready")


class TrialFailure(ValueError):
    """A correlated device failure or failed readback on the same connection."""


class ContinuityLost(ValueError):
    """The original device can no longer be qualified for restoration."""


class NotRun(ValueError):
    """The fixture or model cannot establish the campaign's conditions; nothing was written."""


def successful(reply):
    from hil_tmp11x_runner import TERMINAL_STATUSES, TRANSPORT_ERRORS

    record = reply.terminal
    status = record["status"]
    if status not in TERMINAL_STATUSES:
        raise ProtocolError(f"unknown status {status}")
    if status in TRANSPORT_ERRORS or status in {"IDENTITY_MISMATCH", "I2C_NOT_STARTED"}:
        raise ContinuityLost(f"{record['cmd']} returned {status}")
    if status != "OK":
        raise TrialFailure(f"{record['cmd']} returned {status}")
    return record


def _profile(dump, model, identity, after_shot=False, *, protocol=1):
    if dump.terminal["id"] != identity or (dump.rows and dump.rows[0].get("raw") != identity):
        raise ContinuityLost("snapshot device word changed")
    try:
        check_scan(dump, identity, model, protocol=protocol)
    except ProtocolError as error:
        raise TrialFailure(f"incomplete or inconsistent register snapshot: {error}") from error
    raw = {row["reg"]: int(row["counts"] if row["counts"] != "null" else row["raw"]) for row in dump.rows}
    config = raw["CONFIG"]
    mode = (config >> 10) & 3
    # MOD readback after a completed owned shot is undocumented; it maps to shutdown only then.
    if (mode == 3 and not after_shot) or config & 0x1000 or raw["EEPROM_UL"] & 0xc000:
        raise TrialFailure("one-shot mode, busy or unlocked EEPROM prevents trial")
    return {"mode": mode & 1, "cycle": (config >> 7) & 7, "avg_code": (config >> 5) & 3,
            "alert_mode": (config >> 4) & 1, "polarity": (config >> 3) & 1,
            "pin": (config >> 2) & 1, "low_counts": raw["TLOW"], "high_counts": raw["THIGH"],
            "offset_counts": raw.get("OFFSET")}


class Trial:
    """Guarded mutations, readback and restoration of the stable profile on one exclusive connection.

    The caller supplies the directly verified exclusive fixture scope and a durable,
    creation-only baseline writer; both raise on failure. ``fields`` names the settings
    the campaign may change ("offset" covers the hardware word and its management).
    Restoration refuses any other changed field. Each request has its own session
    deadline, so a campaign may span many conversion cycles.
    """

    def __init__(self, session, persist_baseline, verify_scope, *, qualified_id, qualified_bus, name, fields):
        self.session = session
        self.persist_baseline = persist_baseline
        self.verify_scope = verify_scope
        self.fields = frozenset(fields)
        self.qualified = (qualified_id, qualified_bus)
        self.boot = session.session
        self.identity = qualified_id["raw"]
        self.bus = (integer(qualified_bus, "bus_hz", 1, U32_MAX), integer(qualified_bus, "authorized_mask", 0, 15))
        self.result = {"campaign": name, "primary": "BLOCKED", "restoration": "NOT RUN", "primary_error": None,
                       "restoration_error": None, "baseline": None, "trial_readback": None,
                       "restoration_readback": None, "continuity_lost": False, "steps": [], "restore_steps": [],
                       "not_run": [], "inconclusive": []}
        self.baseline = None
        self.changes = {}
        self.initialized = None
        self.mutation_attempted = False
        self.restoring = False
        self.reset_settings = None
        # Set only after a campaign proves a completed owned shot; MOD=11 is accepted only then.
        self.shot = False
        self.guard_at = None
        self.expected_writes = session._last_counts["data_writes"] if session._last_counts is not None else None

    async def request(self, command, *args):
        return await self.session._bounded(self.session._request, command, *args)

    async def sleep(self, seconds):
        await self.session._poll_sleep(seconds)

    def scope(self):
        try:
            if self.verify_scope() is False:
                raise ValueError("fixture scope denied")
        except Exception as error:
            raise ContinuityLost(f"fixture scope unavailable: {error}") from error

    async def direct_counters(self, *, after_write=False):
        counters = successful(await self.request("xfer"))
        if self.session._counter_error or integer(counters, "mux_writes", 0, U32_MAX):
            raise ContinuityLost("lost direct-route counter evidence")
        writes = integer(counters, "data_writes", 0, U32_MAX)
        if not after_write and self.expected_writes is not None and writes != self.expected_writes:
            raise ContinuityLost("unattributed sensor data write during exclusive trial")
        self.expected_writes = writes
        return counters

    def expect_after_reset(self, changed, affected):
        """Check the retained target through the last identity guard before recovery."""
        self.reset_settings = dict(changed["desired"], generation=changed["dump"][0]["generation"],
                                   trust="DIRTY" if affected else "UNKNOWN", verified_fields=15,
                                   affected=affected, dirty_reason=int(bool(affected)))
        if self.reset_settings["managed_offset"] is None:
            self.reset_settings["managed_offset"] = "null"

    def check_reset_word(self, word):
        expect(word, startup_proven=1, generation=self.reset_settings["generation"],
               trust=self.reset_settings["trust"])

    async def guard(self):
        self.scope()
        version = successful(await self.request("version"))
        route = successful(await self.request("bus"))
        counters = await self.direct_counters()
        actual_bus = (integer(route, "bus_hz", 1, U32_MAX), integer(route, "authorized_mask", 0, 15))
        if actual_bus != self.bus:
            raise ContinuityLost("bus declaration changed")
        if version["session"] != str(self.boot) or any(row["id"] != version["id"] for row in (route, counters)):
            raise ContinuityLost("boot or cached identity changed")
        if version["id"] != self.identity:
            raise ContinuityLost("cached target ID changed")
        observed = successful(await self.request("identity"))
        check_identity(observed, version["id"], self.session.expected.model)
        if self.reset_settings:
            expect(observed, detail=0)
            self.check_reset_word(observed)
        if observed["raw"] != self.identity:
            raise ContinuityLost("target ID changed")
        after = await self.direct_counters()
        if after["id"] != self.identity or int(after["reads"]) != int(counters["reads"]) + 1:
            raise ContinuityLost("counter evidence does not confirm the identity read")
        self.scope()
        # The device tick of the last sensor read before a following command.
        self.guard_at = int(observed["at"])
        return int(counters["data_writes"])

    async def snapshot(self, *, after_shot=False):
        self.scope()
        if self.reset_settings:
            reads = self.session._last_counts["reads"]
        dump = await self.request("dump")
        # Even a failed or busy scan can contradict continuity. Check every
        # returned EEPROM word before a profile error could trigger replay.
        if self.baseline is not None:
            saved = shadows(self.baseline)
            for row in dump.rows:
                if row.get("reg") in saved and row.get("raw") != saved[row["reg"]]:
                    raise ContinuityLost("EEPROM snapshot changed during trial")
        successful(dump)
        profile = _profile(dump, self.session.expected.model, self.identity, after_shot or self.shot,
                           protocol=self.session.expected.protocol)
        settings = successful(await self.request("settings"))
        health = successful(await self.request("health"))
        counters = await self.direct_counters()
        if any(record["id"] != self.identity for record in (settings, health, counters)):
            raise ContinuityLost("snapshot target changed")
        initialized = integer(health, "initialized", 0, 1)
        desired = {}
        for key, high in (("mode", 1), ("cycle", 7), ("avg_code", 3), ("alert_mode", 1),
                          ("polarity", 1), ("pin", 1), ("low_counts", 32767), ("high_counts", 32767)):
            desired[key] = integer(settings, key, -32768 if high == 32767 else 0, high)
        offset = settings.get("managed_offset")
        desired["managed_offset"] = None if offset == "null" else integer(settings, "managed_offset", -32768, 32767)
        config = next(int(row["raw"]) for row in dump.rows if row["reg"] == "CONFIG")
        if self.reset_settings:
            if int(counters["reads"]) != reads + len(dump.rows):
                raise ContinuityLost("counter evidence does not confirm the register dump")
            expect(health, initialized=0, online=0)
            expect(settings, **self.reset_settings)
            for row in dump.rows:
                self.check_reset_word(row)
        return {"hardware": profile, "desired": desired, "initialized": initialized,
                "trust": settings.get("trust"), "mod_bits": (config >> 10) & 3, "dump": dump.rows}

    async def mutate(self, command, *args, needs_write=False):
        """Send one typed guarded command and attribute its data writes; return its terminal."""
        before = await self.guard()
        self.mutation_attempted = True
        reply = await self.request(command, *args)
        response = reply.terminal
        cleared_id = command == "end" and response["status"] == "OK" and response["id"] == "null"
        if response["id"] != self.identity and not cleared_id:
            raise ContinuityLost("mutation reply target changed")
        refusal = None
        try:
            successful(reply)
        except TrialFailure as error:
            # A correlated failure can follow a dispatched write.
            refusal = error
        after = await self.direct_counters(after_write=command != "end")
        if after["id"] != response["id"]:
            raise ContinuityLost("mutation counter snapshot target changed")
        delta = int(after["data_writes"]) - before
        if command != "end" and integer(response, "write_attempts", 0, U32_MAX) != delta:
            raise ContinuityLost("unattributed sensor data write across mutation")
        if refusal is not None:
            raise refusal
        wrote = delta > 0
        if command == "end":
            return response
        if response.get("profile_trust") != "VERIFIED":
            raise TrialFailure(f"{command} lacks verified completion")
        if response.get("write_possible") != str(int(wrote)) or (needs_write and not wrote):
            raise TrialFailure(f"{command} lacks consistent data-write evidence")
        if command == "recover":
            self.reset_settings = None
        return response

    def expected(self, changes):
        hardware = dict(self.baseline["hardware"])
        desired = dict(self.baseline["desired"])
        for key, value in changes.items():
            if key in SETTINGS:
                hardware[key] = desired[key] = value
            elif key == "offset_counts":
                hardware[key] = value
            elif key == "managed_offset":
                desired[key] = value
            else:
                raise ValueError(f"unknown profile field {key}")
        return hardware, desired

    def compare(self, observed, initialized, changes):
        hardware, desired = self.expected(changes)
        if (observed["hardware"] != hardware or observed["desired"] != desired
                or observed["initialized"] != initialized
                or observed["trust"] != ("VERIFIED" if initialized else "UNKNOWN")):
            raise TrialFailure("hardware or owned profile does not match expected readback")

    async def change(self, command, *args, needs_write=True, **changes):
        """Apply one typed setter, then verify hardware and desired readback."""
        response = await self.mutate(command, *args, needs_write=needs_write)
        self.changes.update(changes)
        readback = await self.snapshot()
        self.compare(readback, 1, self.changes)
        checkpoint = getattr(self.session, "restoration_checkpoint", None)
        if checkpoint:
            checkpoint(readback, self.expected_writes)
        self.result["steps"].append({"command": " ".join((command, *args)),
                                     "write_attempts": int(response["write_attempts"])})
        return readback

    async def observe(self, command, *args):
        end = successful(await self.request(command, *args))
        if end["id"] != self.identity:
            raise ContinuityLost(f"{command} target changed")
        return end

    async def config(self):
        end = await self.observe("config")
        check_config(end, protocol=self.session.expected.protocol)
        integer(end, "at", 0, U32_MAX)
        return end

    async def temperature(self):
        end = await self.observe("read")
        return integer(end, "counts", -32768, 32767), end

    async def wait_ready(self, limit_ms, *, poll_s=0.0):
        """Poll CONFIG until DATA_READY or the device clock passes ``limit_ms``; return the polls."""
        polls = [await self.config()]
        start = int(polls[0]["at"])
        while polls[-1]["ready"] != "1":
            if (int(polls[-1]["at"]) - start) & U32_MAX > limit_ms:
                raise TrialFailure(f"no DATA_READY within {limit_ms} ms")
            await self.sleep(poll_s)
            polls.append(await self.config())
        return polls

    async def verify_unchanged(self):
        """Close a persisted but unwritten trial through read-only verification."""
        if self.mutation_attempted:
            raise TrialFailure("read-only closure requires an unwritten trial")
        self.restoring = True
        self.result["restoration"] = "BLOCKED"
        try:
            await self.guard()
            readback = await self.snapshot()
            self.compare(readback, self.baseline["initialized"], {})
        except TrialFailure as error:
            raise ContinuityLost(f"cannot verify unwritten baseline: {error}") from error
        self.result.update(restoration="PASS", restoration_readback=readback)

    async def restore(self):
        """Return every changed field to the baseline through typed guarded setters."""
        self.restoring = True
        base_hw, base_ds = self.baseline["hardware"], self.baseline["desired"]
        await self.guard()
        current = await self.snapshot()
        if self.reset_settings and current["hardware"] != self.result["trial_readback"]["hardware"]:
            raise ContinuityLost("profile changed before restoration")
        changed = set()
        for part, base in (("hardware", base_hw), ("desired", base_ds)):
            changed |= {"offset" if key in ("offset_counts", "managed_offset") else key
                        for key, value in base.items() if current[part][key] != value}
        if changed - self.fields:
            raise TrialFailure("unrelated field changed (" + ", ".join(sorted(changed - self.fields))
                               + "); cannot restore within the campaign scope")
        hw, ds = current["hardware"], current["desired"]
        managed = ds["managed_offset"]

        async def step(command, *args, needs_write):
            entry = {"command": " ".join((command, *args)), "status": "FAIL"}
            self.result["restore_steps"].append(entry)
            await self.mutate(command, *args, needs_write=needs_write)
            entry["status"] = "OK"

        if self.initialized and not current["initialized"]:
            # A lifecycle step such as invalidate cleared owned state; replay the profile first.
            await step("recover", needs_write=False)
            current = await self.snapshot()
            hw, ds = current["hardware"], current["desired"]

        def differs(*keys):
            return any(hw[key] != base_hw[key] or ds[key] != base_ds[key] for key in keys)

        def written(*keys):
            return any(hw[key] != base_hw[key] for key in keys)

        raw = base_hw["offset_counts"]
        if raw is not None and (hw["offset_counts"] != raw
                                or (base_ds["managed_offset"] is not None and managed != base_ds["managed_offset"])):
            # Restore the captured calibration through the typed guarded offset path first.
            await step("offset", str(raw), needs_write=hw["offset_counts"] != raw)
            managed = raw
            # Verify the exact restored calibration before management is released.
            if (await self.snapshot())["hardware"]["offset_counts"] != raw:
                raise TrialFailure("restored offset word differs from the captured preimage")
        if base_ds["managed_offset"] is None and managed is not None:
            await step("offset", "unmanaged", needs_write=False)
        limits = ("limits", str(base_hw["low_counts"]), str(base_hw["high_counts"]))
        alert = ("alert", COMPARATORS[base_hw["alert_mode"]], POLARITIES[base_hw["polarity"]], PINS[base_hw["pin"]])
        limit_keys, alert_keys = ("low_counts", "high_counts"), ("alert_mode", "polarity", "pin")
        # Therm mode needs ordered limits: an ordered baseline restores limits first.
        order = [(limits, limit_keys), (alert, alert_keys)]
        if base_hw["low_counts"] > base_hw["high_counts"]:
            order.reverse()
        order += [(("avg", AVERAGING[base_hw["avg_code"]]), ("avg_code",)),
                  (("cycle", str(base_hw["cycle"])), ("cycle",)),
                  (("mode", MODES[base_hw["mode"]]), ("mode",))]
        for command, keys in order:
            if differs(*keys):
                await step(*command, needs_write=written(*keys))
        if not self.baseline["initialized"] and current["initialized"]:
            await step("end", needs_write=False)
        # end may clear the software ID cache. Re-establish the compatible ID
        # on this same exclusive connection through the identity-first dump.
        self.result["restoration_readback"] = readback = await self.snapshot()
        self.changes = {}
        self.compare(readback, self.baseline["initialized"], {})
        self.result["restoration"] = "PASS"

    async def capture(self, precheck=None):
        """Capture, check and persist the baseline before any write; return it."""
        result = self.result
        await self.guard()
        # src/OperationBudget.h allows 3 ms after a complete compatible ID
        # under stable power. Capture a post-startup baseline even before begin.
        await asyncio.sleep(0.003)
        baseline = await self.snapshot()
        result["baseline"] = {"boot": self.boot, "model": self.session.expected.model,
                              "address": self.session.expected.address, "id": self.identity,
                              "bus_hz": self.bus[0], **baseline}
        hardware, desired = baseline["hardware"], baseline["desired"]
        if any(desired[k] != v for k, v in hardware.items() if k != "offset_counts"):
            raise TrialFailure("initialization would change another stable field or owned desired setting")
        if desired["managed_offset"] is not None and desired["managed_offset"] != hardware["offset_counts"]:
            raise TrialFailure("managed calibration differs from hardware")
        if baseline["trust"] != ("VERIFIED" if baseline["initialized"] else "UNKNOWN"):
            raise TrialFailure("baseline lacks a restorable configuration trust state")
        self.baseline = baseline
        self.initialized = baseline["initialized"]
        if precheck is not None:
            precheck(baseline)
        try:
            self.persist_baseline(result["baseline"])
        except OSError as error:
            raise TrialFailure(f"baseline persistence failed: {error}") from error
        return baseline

    async def _execute(self, primary, precheck):
        result = self.result
        baseline = await self.capture(precheck)
        try:
            if not baseline["initialized"]:
                await self.mutate("begin")
                self.initialized = 1
                self.compare(await self.snapshot(), 1, {})
            await primary(self)
            result["primary"] = "PASS"
        except TrialFailure as error:
            result["primary"] = "FAIL"
            result["primary_error"] = str(error)
        if self.mutation_attempted:
            await self.restore()

    async def run(self, primary, precheck=None, *, inspect_remaining=True):
        result = self.result
        if not self.session.session:
            result["primary_error"] = "an open session is required"
            return result
        if any(record["session"] != str(self.boot) for record in self.qualified):
            result.update(primary_error="observation belongs to another boot", continuity_lost=True)
            return result
        try:
            await self._execute(primary, precheck)
        except NotRun as error:
            result.update(primary="NOT RUN", primary_error=str(error))
        except (ContinuityLost, ProtocolError, asyncio.TimeoutError, OSError, TrialFailure, ValueError) as error:
            lost = isinstance(error, (ContinuityLost, ProtocolError, asyncio.TimeoutError, OSError))
            result["continuity_lost"] = lost
            message = str(error) or type(error).__name__
            if self.restoring:
                result["restoration"] = "BLOCKED" if lost else "FAIL"
                result["restoration_error"] = message
                if not lost and inspect_remaining:
                    # Record what a partial restoration left, without further writes.
                    try:
                        remaining = await self.snapshot()
                        result["remaining_state"] = {"hardware": remaining["hardware"],
                                                     "desired": remaining["desired"],
                                                     "initialized": remaining["initialized"]}
                    except (ContinuityLost, ProtocolError, asyncio.TimeoutError, OSError, TrialFailure,
                            ValueError) as error:
                        result["remaining_state"] = f"unknown: {error or type(error).__name__}"
            else:
                result["primary"] = "FAIL" if self.mutation_attempted else "BLOCKED"
                result["primary_error"] = message
                if self.mutation_attempted:
                    result["restoration"] = "BLOCKED"
                    result["restoration_error"] = "discontinued before verified restoration"
        return result


async def run_cycle_trial(session, code, persist_baseline, verify_scope, *, qualified_id, qualified_bus):
    """Change one cycle code and verify restoration without reopening the transport."""
    if type(code) is not int or not 0 <= code <= 7 or not session.session:
        return {"primary": "BLOCKED", "restoration": "NOT RUN", "requested_cycle": code,
                "primary_error": "an open session and cycle code 0 through 7 are required", "baseline": None,
                "restoration_error": None, "trial_readback": None, "restoration_readback": None,
                "continuity_lost": False}
    trial = Trial(session, persist_baseline, verify_scope, qualified_id=qualified_id,
                  qualified_bus=qualified_bus, name="volatile-cycle", fields={"cycle"})
    trial.result["requested_cycle"] = code

    def precheck(baseline):
        if code == baseline["hardware"]["cycle"]:
            raise TrialFailure("select a different cycle code")

    async def primary(t):
        t.result["trial_readback"] = await t.change("cycle", str(code), cycle=code)

    return await trial.run(primary, precheck)
