"""The last volatile preimage and its restoration disposition in each acquisition archive."""

import hashlib
import json
import os
from datetime import datetime, timezone
from pathlib import Path
import tempfile
import time


UNIT_FIELDS = ("fixture", "port", "model", "address", "route", "peers")
STATE_FIELDS = ("hardware", "desired", "initialized", "trust")
DISPOSITION = "restoration.json"


def selected_unit(fields):
    """Keep the original route fields and any owner-supplied stable unit label."""
    unit = {key: fields.get(key) for key in UNIT_FIELDS}
    if fields.get("physical_unit"):
        unit["physical_unit"] = fields["physical_unit"]
    return unit


def overlaps(saved, unit):
    # A fixture or port still requires review even when the owner changes labels.
    return (saved["fixture"] == unit["fixture"] or saved["port"] == unit["port"]
            or ("physical_unit" in unit and saved.get("physical_unit") == unit["physical_unit"]))


def state(snapshot):
    return {key: snapshot[key] for key in STATE_FIELDS}


def shadows(snapshot):
    return {r["reg"]: r["raw"] for r in snapshot["dump"] if r["reg"].startswith("EEPROM")}


def encoded(data):
    return (json.dumps(data, sort_keys=True, indent=2, allow_nan=False) + "\n").encode()


def digest(raw):
    return hashlib.sha256(raw).hexdigest()


def replace_json(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    fd, filename = tempfile.mkstemp(dir=path.parent)
    try:
        with os.fdopen(fd, "wb") as file:
            file.write(encoded(data))
            file.flush()
            os.fsync(file.fileno())
        # A Windows reader can briefly deny replacement even after our
        # handle closes. Keep the same synced file and the caller's locks.
        # Never retry a write, a flush or the enclosing transaction.
        for attempt in range(5):
            try:
                os.replace(filename, path)
                break
            except PermissionError as error:
                if getattr(error, "winerror", None) not in (5, 32) or attempt == 4:
                    raise
                time.sleep(0.01 * 2**attempt)
    finally:
        Path(filename).unlink(missing_ok=True)


class Disposition:
    """Publish the preimage before dispatch; retain it across process loss or a change of output disk."""

    def __init__(self, path, unit, mask):
        self.path = path
        self.unit = unit
        self.mask = mask
        self.record = None

    def begin(self, suite, iteration, baseline, writes):
        if self.record and self.record["status"] == "OPEN":
            raise ValueError("previous baseline has no verified restoration")
        self.record = {"status": "OPEN", "opened_utc": datetime.now(timezone.utc).isoformat(),
                       "unit": self.unit, "mask": self.mask, "suite": suite,
                       "iteration": iteration, "baseline": baseline, "baseline_sha256": digest(encoded(baseline)),
                       "data_writes": writes, "last_verified": state(baseline)}
        replace_json(self.path, self.record)

    def checkpoint(self, snapshot, writes):
        # Only a successfully attributed setter followed by complete readback reaches this point.
        self.record.update(last_verified=state(snapshot), data_writes=writes)
        replace_json(self.path, self.record)

    def finish(self, outcome):
        if not self.record or self.record["status"] != "OPEN" or outcome["restoration"] != "PASS":
            return
        readback = state(outcome["restoration_readback"])
        if readback != state(self.record["baseline"]):
            raise ValueError("restoration readback differs from persisted preimage")
        self.record.update(status="VERIFIED", readback=readback)
        replace_json(self.path, self.record)


def legacy_baselines(directory, unit, slug):
    files = sorted(directory.glob("baseline*.json"))
    if not files:
        return
    summary_path = directory / "summary.json"
    raw = summary_path.read_bytes() if summary_path.exists() else None
    summary = json.loads(raw) if raw is not None else {}
    fixture = selected_unit(summary.get("fixture", {}))
    if not overlaps(fixture, unit) and directory.parent.name[11:] != slug:
        return
    manifest = directory / "manifest.json"
    hashes = json.loads(manifest.read_bytes())["sha256"] if manifest.exists() else {}
    for path in files:
        baseline_raw = path.read_bytes()
        baseline = json.loads(baseline_raw)
        key = path.stem.removeprefix("baseline-")
        outcome = summary.get("campaigns", {}).get(key) or summary.get(
            {"baseline": "trial", "soak-oneshot": "soak_oneshot", "reboot": "reboot"}.get(key), {})
        sha = digest(baseline_raw)
        published = hashes.get(path.name) == sha and raw and hashes.get("summary.json") == digest(raw)
        if (published
                and outcome.get("restoration") == "PASS" and outcome.get("restoration_readback")
                and state(outcome["restoration_readback"]) == state(baseline)):
            continue
        yield {"unit": fixture, "baseline_sha256": sha,
               "baseline": baseline, "suite": key, "status": "OPEN",
               "mask": summary["image"]["address_mask"] if published else None,
               "opened_utc": summary["utc"] if published else None}


def verify_witness(archive, sha, record):
    """A reviewed stock run already restored this unit to the same complete preimage."""
    for path in archive.glob("*/*/summary.json"):
        raw = path.read_bytes()
        if digest(raw) != sha:
            continue
        summary = json.loads(raw)
        manifest = path.with_name("manifest.json")
        if (not record.get("opened_utc") or not manifest.is_file()
                or json.loads(manifest.read_bytes())["sha256"].get("summary.json") != sha
                or datetime.fromisoformat(summary["utc"]) <= datetime.fromisoformat(record["opened_utc"])
                or any(summary.get("fixture", {}).get(k) != v for k, v in record["unit"].items())):
            break
        outcomes = [summary.get(k) for k in ("trial", "reboot", "soak_oneshot")]
        outcomes.extend(summary.get("campaigns", {}).values())
        for outcome in outcomes:
            if outcome and outcome.get("restoration") == "PASS":
                seen = outcome["restoration_readback"]
                if state(seen) == state(record["baseline"]) and shadows(seen) == shadows(record["baseline"]):
                    return
        break
    raise ValueError("reviewed restoration witness lacks published, matching unit and preimage readback")


def outstanding(archive, output, unit, slug):
    """Check stock archive and any interrupted acquisition in the selected output tree."""
    dirs = {p.relative_to(root) for root in {archive, output} for p in root.glob("*/*")
            if p.is_dir() and len(p.parent.name) > 11 and p.parent.name[10] == "-"}
    found = []
    for relative in sorted(dirs):
        archived = archive / relative
        disposition = archived / DISPOSITION
        if disposition.exists():
            raw = disposition.read_bytes()
            record = json.loads(raw)
            saved = record["unit"]
            if not overlaps(saved, unit):
                continue
            manifest = archived / "manifest.json"
            if manifest.exists() and json.loads(manifest.read_bytes())["sha256"].get(DISPOSITION) != digest(raw):
                raise ValueError(f"restoration disposition differs from published manifest in {archived}")
            if (record["baseline_sha256"] != digest(encoded(record["baseline"]))
                    or record["status"] not in ("VERIFIED", "OPEN")):
                raise ValueError(f"invalid restoration disposition in {archived}")
            if record["status"] == "VERIFIED":
                if record["readback"] != state(record["baseline"]):
                    raise ValueError(f"unverified restoration in {archived}")
                continue
            records = [record]
        else:
            directory = archived if (archived / "manifest.json").exists() else output / relative
            if not directory.is_dir():
                directory = archived
            records = legacy_baselines(directory, unit, slug)
        for record in records:
            close = archived / ("restored-" + record["baseline_sha256"] + ".json")
            if close.exists():
                evidence = json.loads(close.read_bytes())
                if (evidence["unit"] != record["unit"] or evidence["baseline_sha256"] != record["baseline_sha256"]
                        or evidence["readback"] != state(record["baseline"]) or not evidence["grant_sha256"]
                        or not evidence["interpretation_sha256"]):
                    raise ValueError(f"unverified restoration close in {archived}")
                continue
            found.append((archived, record))
    return found


async def restore(session, bus, record, verify_scope, *, witnessed=False):
    """Restore from an attributable checkpoint, or verify a witnessed repair on a quiet boot."""
    from hil_tmp11x_campaigns import FIELDS
    from hil_tmp11x_trial import Trial, successful

    baseline = record["baseline"]
    if (session.expected.model != baseline["model"] or session.expected.address != baseline["address"]
            or int(bus["authorized_mask"]) != record.get("mask")):
        raise ValueError("model, address or route differs from the held baseline")
    if not witnessed and (session.session != baseline["boot"] or int(bus["bus_hz"]) != baseline["bus_hz"]
                          or record.get("data_writes") is None):
        raise ValueError("boot, bus or write attribution differs from the held baseline")
    identity = successful(await session.observe("identity"))
    if identity["raw"] != baseline["id"]:
        raise ValueError("identity differs from the held baseline")
    fields = set() if witnessed else {**FIELDS, "cycle": {"cycle"}, "reboot": {"cycle"},
                                      "trace-sweep": {"mode", "cycle", "avg_code"}}[
        record["suite"].removeprefix("volatile-")]
    trial = Trial(session, None, verify_scope, qualified_id=identity, qualified_bus=bus, name="restore", fields=fields)
    trial.baseline = baseline
    trial.expected_writes = 0 if witnessed else record["data_writes"]
    trial.result["writes_before"] = trial.expected_writes
    await trial.guard()
    observed = await trial.snapshot()
    expected = state(baseline) if witnessed else record.get("last_verified")
    if shadows(observed) != shadows(baseline) or state(observed) != expected:
        raise ValueError("unit or current profile differs from last attributable readback")
    if witnessed:
        trial.result.update(restoration="PASS", restoration_readback=observed)
    else:
        trial.initialized = observed["initialized"]
        await trial.restore()
    trial.result["writes_after"] = trial.expected_writes
    return trial.result
