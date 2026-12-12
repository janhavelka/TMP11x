# 56 — Extend the silicon policy and API contract to every chip feature

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [5](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/5_register-ledger.md), [7](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/7_eeprom-reset-policy.md), [8](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/8_api-architecture.md), [9](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/9_owner-deadline-contract.md), [43](43_ci-checkpoint.md).
Produces: `full-feature-contract`.
Consumes: `register-ledger`, `register-validator`, `safety-policy`, `api-contract`, `owner-contract`, `ci-record`.

## Objective and boundaries

The owner directed on 2026-12-05 that the library be general purpose and that
every documented chip feature be usable through the public API, while the
application decides what to use. Replace the first-release exclusions with a
precise contract for explicit opt-in operations: verify-only adoption,
trigger-only one-shot, addressed reset from an unverified device, EEPROM
programming and power-on defaults, general-purpose EEPROM word writes,
general-call reset, SMBus alert response and retained TEMP reads. This stage
changes policy, ledger, validator and contracts only. Stages 57–61 implement
them. Keep the core compatible with FieldCore-node without tailoring it to one
product, board or fixture.

## Source audit

Reread the EEPROM, reset, alert, alert-response, pointer, power-up, endurance
and storable-bit sections of every pinned datasheet: TMP116 SBOS740A pp.5–6,
13–31, 35; TMP117 SNOSD82D pp.6–7, 14–32, 34; TMP119 SNIS236 pp.7–8,
16–26, 29, 32–39. Printed page numbers equal PDF page numbers in all three.
Read the [intake](../reports/prompt_56.md) and the
[2026-12-07 response](audit-full-feature-extension.md#response--2026-12-07)
to the extension review; both are leads, not evidence, so confirm every fact
on its page. Read [eeprom-and-reset-policy](../eeprom-and-reset-policy.md),
[api-contracts](../api-contracts.md), [owner-operations](../owner-operations.md),
[ENGINEERING](ENGINEERING.md), the register ledger and validator, and
FULL_COVERAGE rows R11, R13–R16, F03, F05, F06, F09, F12–F14, F21 and X01–X04.
Reconcile older audit dispositions that this extension supersedes: BEH-1,
BEH-5, BEH-7, API-10, SAF-4, SAF-5, SAF-6 and TOOL-8 in [audit](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/audit.md).

## Complete implementation work

- **Ordinary routes.** Rewrite the safety policy so ordinary initialization,
  recovery, settings, acquisition and diagnostics never write `0x04` or an
  EEPROM data word (`0x05`, `0x06`, `0x08`, and `0x07` on TMP116/N), never
  emit an unlock or program frame and never address `0x00` or `0x0C`. They
  may read `0x04`, select it as a pointer and use the read-only shadow API.
  Managed OFFSET at `0x07` on TMP117/M/N and TMP119 stays the only volatile
  write in that range. State every check as a forbidden-write or forbidden-
  address assertion, not "no EEPROM traffic".
- **Programming session.** Per model: exclusive ownership, completed startup,
  passing `0x04` guard, then locked shutdown entry: write canonical CONFIG
  with MOD=01, read it back as MOD=01 (not 11) while still locked and reread
  `0x04` immediately before the unlock under the same ownership. Unlock by
  writing `0x8000` to `0x04` and reading it back. Program one location per
  write, wait at least 7 ms (typical, no maximum) and poll `0x04`, never
  CONFIG, under an owner deadline. No write while busy and no conversion
  while unlocked. Never issue a one-shot or Soft_Reset bit while unlocked.
- **Session states.** Define and persist across cancellation and result
  consumption: (1) *possibly unlocked or programming* from the unlock attempt
  until a complete `0x04` read shows BUSY=0 at least 7 ms after the last
  possibly issued write; (2) *idle awaiting reload*, which refuses every write
  except a stage 59 general-call reset or an application power cycle; (3)
  *reloaded and locked*, only after new startup proof independent of BUSY, a
  complete `0x04` read with EUN=0 and BUSY=0, and per-word readback. A
  bus-silent cancel, result consumption, MCU restart or ACK never advances
  the state; a new owner rebuilds it with `invalidateDeviceState()` and
  `0x04` reads. A deadline expiry is uncertainty, not completion: the device
  stays in state 1, every data write and the general-call finish are refused,
  and only read-only `0x04` polling or an application power cycle (recorded as
  an unknown programming outcome) may follow. Never retry an ambiguous write.
- **What may be programmed.** Only the requested fields: CONFIG bits 10:2
  (mask `0x07FC`), THIGH and TLOW on every model; OFFSET at `0x07` on
  TMP117/M/N and TMP119 only for an engaged managed target; the mapped data
  words only with the traceability acknowledgement below. Unmanaged
  calibration is never selected or programmed. TI directs applications to
  avoid conversions while unlocked (TMP116 p.17, TMP117 p.18, TMP119 p.20).
  Library policy forbids conversions while EUN=1. The live effect of an
  unlocked CONFIG write is unknown, so program only a shutdown start
  (stored MOD=01) and refuse a continuous-start request before unlock.
  A continuous start needs model-scoped evidence (TI
  or a recorded stage 64 fixture observation) that an unlocked CONFIG write
  leaves the live mode in shutdown through BUSY=0 and the reload; with it,
  program CONFIG last.
- **Compare before writing.** Skip a requested word only when it matches a
  same-target power-on image read after a documented reload with no write
  since, under uninterrupted ownership. Compare before the session's locked
  shutdown write; if every requested word matches, finish with no write and
  no unlock. Without such an image, program each requested word; an absent
  image never adds OFFSET or data words. After the reload, read back and
  compare every programmed word individually; adoption verifies only profile
  fields.
- **Endurance.** TI states 1,000 writes minimum and 50,000 typical without
  per-location or per-device scope (TMP116 p.6, TMP117 p.7, TMP119 p.8).
  Per-location accounting is owner policy. Never program implicitly or on
  every boot.
- **Traceability.** TI places a factory unique ID in the general-purpose
  EEPROM without documenting which words or bits hold it, and its warnings
  differ between overview, prose and tables (TMP116 pp.17, 29; TMP117 pp.18,
  30–32; TMP119 pp.20, 37–39). Protect every mapped data word with a
  conservative per-model protection mask (TMP116/N `0x05`–`0x08`; TMP117/M/N
  and TMP119 `0x05`, `0x06`, `0x08`), which is not an ID layout. Persistent
  writes need an explicit traceability-loss acknowledgement and a prior read
  of the original words. Reuse `readEepromWord` and `readEepromSnapshot` for
  the raw words; do not decode them.
- **Scratch writes.** A locked scratch write to a data word is a separate
  typed write outside the session. It takes its own operation-local `0x04`
  guard (EUN=0, BUSY=0) immediately before the write, changes only the live
  shadow until the next reload, has no NVM cost and still needs the
  traceability acknowledgement because it hides the original word.
- **Power-on image.** Readback after a reload the caller asserts (general-call
  reset or power cycle) with no write since: read `0x04`, `0x01`–`0x03` and
  `0x05`–`0x08` once each, interpreting `0x07` by the model map. It never
  emits bus-wide traffic itself.
- **Verify-only adoption.** Admit a bound, free instance that is not
  initialized and has trust UNKNOWN (fresh bind or after
  `invalidateDeviceState()`), with a clock, valid settings and no
  EEPROM-unsafe latch. Refuse a DIRTY instance (recover stays the repair) and
  an initialized one without I²C; freeze their status codes. Sequence:
  identity, startup proof, operation-local `0x04` guard, then CONFIG, THIGH,
  TLOW and, when managed, OFFSET. Compare with `compareExpectedRegister`
  (MOD=11 is checked before the `0x07FC` mask; MOD=10 compares as continuous;
  observed MOD=11 is a mismatch) without latching dirty or affected fields
  on the bound target. A CONFIG with BUSY=1 keeps its read effects and voids
  the guard; renew `0x04` within the deadline and compare only a BUSY=0
  CONFIG. Commit the candidate as target, initialized, VERIFIED, a new
  generation and the adoption CONFIG time as the acquisition boundary only
  when every read completed in time and matched. On mismatch, transport
  failure, cancellation, expiry or a late callback, keep the prior target,
  trust, initialization and generation and report per-field observations,
  validity and the first failed pointer. Decide whether unmanaged OFFSET is
  read once as calibration provenance or stays unknown. A match proves the
  live registers; a statement about stored defaults needs a known reload of
  this target and continuous ownership since. Amend
  [api-contracts](../api-contracts.md) where adoption may follow
  invalidation.
- **Trigger-only one-shot.** Verified trust with desired shutdown, one `0x04`
  guard per trigger, the verified stable word with MOD=11. The result records
  issuance only (ACKed trigger, time, generation), never a sample. DATA_READY
  persists until a CONFIG or TEMP read and ALERT routing and polarity are
  selectable (TMP116 pp.14–16, 26; TMP117 pp.14–17, 27–28; TMP119 pp.16–19,
  34–35), so READY=1 or an asserted, possibly shared, ALERT line can predate
  the trigger. A later fresh claim needs a clear boundary with no shot
  outstanding (the previous shot's READY observed in a CONFIG read, or the
  adoption or apply CONFIG read with MOD=01), no outside access since and
  READY observed in this device's CONFIG after the trigger. A pin event only
  schedules that read. A trigger before the previous completion was observed,
  or an ambiguous trigger write, leaves no attributable shot until a new
  boundary. Specify the interlocks against admission, rebind, recover,
  invalidate and end that API-10 required. The managed one-shot keeps its
  shutdown write and baseline read.
- **Addressed reset from an unverified device.** TMP117/M/N and TMP119 only,
  in one operation: compatible ID, startup wait, passing `0x04` (EUN=1
  refuses), a BUSY=0 CONFIG read, then the command `(observed CONFIG &
  0x07FC) | 0x0002` with MOD1, bits 15:12 and bit 0 zero, so it carries no
  unverified desired field. Trust stays UNKNOWN afterwards. TMP116/N refuses
  with zero transfers. Never while EUN=1.
- **Limit ordering.** TI describes therm hysteresis but states no ordering or
  write-rejection rule (TMP116 pp.16, 28; TMP117 pp.17, 29; TMP119 pp.19,
  36). Record the therm low≤high check, enforced before I²C, and ordered
  writes as library policy, and decide whether it becomes optional. If it
  does, document crossed limits as the caller's risk.
- **General-call reset.** A free bus-level function that takes the transport
  and the caller's complete list of instances reachable on the physical
  segment under the current route, including aliases. The library cannot
  detect omissions or other general-call responders. It refuses without bus
  traffic unless every listed instance is idle, has no pending result and is
  not in session state 1. It sends address `0x00` with byte `0x06` and
  reports an aggregate ACK that never attributes a reload to a device. After
  an attempted transfer, including a NACK or failure, invalidate every listed
  instance: startup proof, guard, trust, freshness, live alert evidence and
  retained pointer. A refusal before dispatch changes nothing. Each instance
  then needs new startup proof independent of BUSY and a complete `0x04` read
  before any reload or relock claim. Facts: registers reset to power-up
  values and reload from EEPROM in about 1.5 ms typical with no maximum
  (TMP116 pp.17, 21, 35; TMP117 pp.18, 22, 34; TMP119 pp.20, 24, 29); writes
  are ignored during reload for all registers on TMP116 (p.17) and are
  documented only for CONFIG and limits on TMP117 and TMP119 (pp.18, 20);
  TEMP reads `0x8000` until the first conversion; EUN is cleared on a device
  that received the command; conversions start in sync only where the
  reloaded MOD is continuous. The pointer and flags reset to 0 on a device
  that reset, but a broadcast gives no per-device pointer or flag state.
- **SMBus alert response.** A one-byte receive at `0x0C`. Only a device with
  an active ALERT acknowledges; it returns its address and a direction bit,
  and the lowest address wins arbitration. Stop on an adapter-identified
  address NACK (`I2C_NACK_ADDR`, empty), on a repeated responder, at the work
  cap or at the deadline. Any other failure, including a zero-byte short
  receive, ends the scan as indeterminate. The pinned Arduino Wire 3.3.11 and
  ESP-IDF 5.5.5 backends cannot identify an address NACK on a receive and the
  example adapters retire the bus on every post-dispatch failure, so decide
  how an empty scan avoids retiring the bus. Never refuse based on one
  instance's mode: ARA cannot clear the pin in therm mode (TMP116 p.16,
  TMP117 p.17, TMP119 p.19) and behavior under DATA_READY routing is
  unspecified, so report such responders as pin not cleared or unspecified.
  Keep each raw byte, report unlisted responders as unknown and keep possible
  pin deassertion separate from CONFIG flag state.
- **Retained TEMP reads.** An opt-in two-byte receive at the bound address,
  valid only after a fully successful transfer by this instance selected
  pointer `0x00`. Pointer knowledge is lost on any failed or partial
  transfer, any write, an other-pointer, diagnostic or snapshot read, any
  addressed, general-call or power reset, a route or mux change, a rebind or
  declared foreign access; never assume the reset value after a broadcast.
  Each retained read goes through the existing TEMP evidence path. Retention
  is documented on all three models (TMP116 pp.19–20; TMP117 pp.20–21;
  TMP119 pp.22–23); TMP117 and TMP119 also reset their interface state on
  STOP, so stage 64 confirms retention on its fixture.
- **Transport callbacks.** Optional, null by default: a one-byte write to
  `0x00` and a receive-only read used for one byte at `0x0C` and two bytes at
  the bound address. An operation that needs a missing callback refuses
  without bus traffic. Each frame class gets its own adapter enable, off by
  default. Adapter write allowlists follow the bound model's map (on TMP116/N
  `0x07` is EEPROM3).
- **Owner-loop items.** Freeze the stage 58 shapes from the FieldCore-node
  review: the wait hint, the not-started write status, passive state fields,
  first-readiness scheduling and route caching.
- **Capabilities.** Per-model flags for the storable CONFIG mask, programming
  and the traceability protection mask. General call and ARA are bus-level.
- **Ledger and validator.** Keep each register's `policy` as the
  ordinary-route policy (EEPROM_UL and data words `deny-write`, CONFIG
  `mixed`, THIGH/TLOW/OFFSET `guarded`). Add separate per-model,
  per-operation records with status `planned`: session unlock of EEPROM_UL
  (`0x8000` only, no relock write); session programming of CONFIG (NVM masks,
  MOD 01, MOD 00 only with recorded evidence), THIGH and TLOW on every model,
  OFFSET at `0x07` on TMP117/M/N and TMP119 for a managed target only, and the
  mapped data words with traceability acknowledgement; locked scratch writes
  for those data words. Extend the validator to require exactly this set per
  model and to reject masks outside `nvm_mask`, entries on TEMP or DEVICE_ID,
  offset semantics at TMP116 `0x07` and a relock value. Add a
  `fixture_observations` record (unit, fixture, firmware, method, transcript
  SHA-256, result, scope) that needs no TI page and never resolves a conflict
  or removes an `unknown_effects` entry. Keep
  `test_release_denies_writable_shadows_and_unlock` and add one regression
  per new rejection.
- **Ledger conflicts.** Record the ARA winner-clears-alert-status wording
  versus the timing figures on all three models; the TMP117 and TMP119 NIST
  wording (pp.18 versus 30–32; pp.20 versus 37–39). Record the addressed
  reset duration (2 ms, TMP117 p.28, TMP119 p.35) separately from POR and
  general-call reload timing; they are different operations, not a
  conflict. Put the EVM-guide items (TMP119 ID `0x0117` in SNOU199 p.9; the
  nonexistent `CONVERT TEMP (0x44)` in SNOU199 p.8) in SILICON.md or as text
  on the existing `tmp119-id-default` conflict.
- **Coverage and documents.** Rewrite the dispositions of FULL_COVERAGE R11,
  R13–R16, F03, F05, F06, F09, F12, F14, F21 and X01–X04 and the matching
  [feature-coverage](../feature-coverage.md) rows, then update
  [api-contracts](../api-contracts.md), [variants](../variants.md),
  [architecture](../architecture.md), [device-behavior](../device-behavior.md),
  [ENGINEERING](ENGINEERING.md), SILICON, CLI_CONTRACT, COVERAGE and the
  other places listed in the intake.

### Recommended decisions (proposed 2026-12-07)

Adopt these for the open decisions above unless the owner decides otherwise,
and record each in the contract with its reason.

- **Empty ARA scan.** On a backend that cannot identify an address NACK on a
  receive, report the scan as indeterminate, never as "no alert pending".
  The example adapters do not retire the bus when an ARA receive fails with
  no distinguishing error code; a real bus fault then appears on the next
  addressed transfer. Backend codes that identify a timeout or busy bus
  still retire it. Document
  per-device CONFIG reads as the deterministic way to find the alerting
  sensor; ARA stays an opt-in shortcut.
- **Unmanaged OFFSET in adoption.** On TMP117/M/N and TMP119 read it once
  and report it as calibration provenance. Never compare, write or manage
  it. TMP116/N has no OFFSET; its `0x07` is EEPROM3.
- **Limit ordering.** Keep the therm-mode low ≤ high check mandatory with
  no option. Alert mode gets no new ordering rule.
- **Programming waits.** First BUSY poll no earlier than 7 ms after the
  write, polls at least 1 ms apart. Examples use a 100 ms per-word deadline;
  the caller's deadline governs. Readiness after a reload uses the existing
  startup proof with the same example deadline. A per-word BUSY expiry
  leaves session state 1; a readiness expiry after a reload leaves state 2.
- **Endurance.** The core keeps no persistent counter; each result reports
  the writes issued. TI gives no scope for its 1,000 minimum, so treat it as
  device-wide: recommend at most 100 program writes per device over its
  life, and per commissioning visit at most one program and one restore
  write per location, each in its own session. The stage 61 runner ledger
  enforces the grant's budget.
- **Intended use.** Program power-on defaults once at commissioning with a
  shutdown start. At each boot run verify-only adoption, then one volatile
  CONFIG write to start conversions, or one-shots. Never program at boot.
- **Traceability.** Leave the general-purpose words unwritten by default.
  Read and log them at commissioning as the unit's identity and keep
  application data elsewhere, for example in a board EEPROM.

## Verification and exit criteria

Run `python scripts/check_promptset.py`, `python scripts/test_check_promptset.py`,
`python tools/check_register_ledger.py`, `python tools/test_check_register_ledger.py`
and `python scripts/check_references.py`. Every new contract statement cites
an exact page or is marked unknown with a named evidence owner. No
implementation or test of the new operations is claimed here.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [EVIDENCE.md](EVIDENCE.md),
[VERIFICATION.md](VERIFICATION.md), [DELEGATION.md](DELEGATION.md) and
[SOURCE_MAP.md](SOURCE_MAP.md). Delegate per-datasheet confirmation to
read-only reviewers; the lead owns the contract and all Git changes.

## Checkpoint and report

Extend the intake in `docs/reports/prompt_56.md` with the confirmed facts and
pages, the unknowns that need fixture evidence and their owners, the contract
decisions and the checks run. Update `docs/prompts/PROGRESS.md`, commit and
sync on the existing branch, and verify synchronization.
