# 56 — Extend the silicon policy and API contract to every chip feature

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [5](5_register-ledger.md), [7](7_eeprom-reset-policy.md), [8](8_api-architecture.md), [9](9_owner-deadline-contract.md), [43](43_ci-checkpoint.md).
Produces: `full-feature-contract`.
Consumes: `register-ledger`, `register-validator`, `safety-policy`, `api-contract`, `owner-contract`, `ci-record`.

## Objective and boundaries

The owner directed on 2026-12-05 that the library be general purpose and that
every documented chip feature be usable through the public API, while the
application decides what to use. Replace the first-release exclusions with a
precise contract for explicit opt-in operations: verify-only adoption, EEPROM
programming and power-on defaults, general-purpose EEPROM word writes,
general-call reset, SMBus alert response and pointer-retained reads. This
stage changes policy, ledger and contracts only. Stages 57–61 implement them.
Keep the core compatible with FieldCore-node without tailoring it to one
product, board or fixture.

## Source audit

Reread the EEPROM, reset, alert-response, pointer and power-up sections of
every pinned datasheet: TMP116 SBOS740A pp.5–6, 15–18, 20–31; TMP117
SNOSD82D pp.6–7, 15–32; TMP119 SNIS236 pp.7–8, 17–26, 32–39. These cover
endurance, storable CONFIG bits, alert and therm modes, ARA figures, general
call, pointer retention and the EEPROM registers. Use the
2026-12-05 read-only datasheet audits summarized in
[prompt_56 inputs](../reports/prompt_56.md) as leads, not as evidence; confirm
every fact on the cited page. Read [eeprom-and-reset-policy](../eeprom-and-reset-policy.md),
[api-contracts](../api-contracts.md), [owner-operations](../owner-operations.md),
the register ledger and FULL_COVERAGE rows R11, R13–R15, F12, F13 and X01–X04.

## Complete implementation work

- Rewrite the safety policy so ordinary routes still never unlock, program,
  write EEPROM words or emit bus-wide traffic, and each opt-in operation has
  named preconditions, deadline, evidence, failure state and invalidation.
- Specify the EEPROM programming session per model: exclusive ownership,
  completed startup, EUN=0/busy=0, volatile shutdown entered while locked,
  unlock by writing `0x8000` to `0x04` with readback, one location per write,
  the documented 7 ms wait (typical, no maximum) then 0x04 busy polling under
  an owner deadline, no write while busy, no conversion while unlocked and a
  documented reload. Storable fields: CONFIG bits 10:2 with MOD only 00/01 and
  status/reserved/reset bits zero, THIGH, TLOW, OFFSET on TMP117/TMP119 and
  the general-purpose words. Record which reload paths are documented
  (general-call reset, power cycle) and which are unknown (TMP117/TMP119
  addressed reset reloading EEPROM or clearing EUN, EUN=0 relock writes,
  whether an unlocked write also updates the live register, power loss
  during programming). Unknown paths need fixture evidence before use.
- Define endurance policy: 1,000 writes minimum, 50,000 typical, per-location
  scope unknown. Never program implicitly or on every boot. Skip a word only
  when it matches a power-on image read after a documented reload with no
  write since; live registers can differ from the stored image. Without such
  an image, program every storable word. Program CONFIG last and reload
  immediately, because whether an unlocked write also updates the live
  register is unknown.
- End a session in a "programmed, awaiting reload" state that refuses every
  write until the application asserts a reload (general-call reset or power
  cycle). Power-on image readback never emits bus-wide traffic itself; it
  requires a caller-asserted reload with no write since.
- Define general-purpose word writes: volatile scratch writes while locked
  and persistent writes inside a session. TMP116 EEPROM1–4 and the documented
  TMP117/TMP119 words carry the factory unique ID for NIST traceability.
  Require an explicit traceability-loss acknowledgement and a prior read of
  the original words. Reuse `readEepromWord` and `readEepromSnapshot` for the
  raw unique-ID words and add a per-model traceability word mask; do not
  decode the undocumented layout. Scratch writes are a separate typed write
  outside the session.
- Define verify-only adoption: identity, startup wait, operation-local 0x04
  guard, then CONFIG (stable mask), THIGH, TLOW and managed OFFSET compared
  with the desired profile, with zero writes. A match marks the device
  initialized and verified; a mismatch reports the differing fields. State
  that a match proves the live registers, and proves EEPROM content only when
  no volatile write occurred since the last reload. Decide the acquisition
  baseline after adoption, since there is no known mode-entry time.
- Define the trigger-only one-shot: verified trust with desired shutdown, one
  `0x04` guard read per trigger, the verified stable word written with
  MOD=11, and freshness only from a CONFIG read or an application-reported
  DATA_READY pin event.
- Define general-call reset as a free bus-level function that takes the
  transport and an application-supplied list of the instances on that
  segment; the core keeps no registry. It refuses without bus traffic unless
  every listed instance is idle with no pending result, and it invalidates
  all of them even after a NACK or transfer failure. Frame: address `0x00`,
  byte `0x06`. Every responding device reloads, about 1.5 ms with no maximum,
  writes are ignored during reload, TEMP reads `0x8000` until the first
  conversion and EUN is cleared.
- Define SMBus alert response: one-byte read from `0x0C`, ACK only from an
  active ALERT, lowest address wins, returned address and direction bit and
  no CONFIG flag clearing. The datasheets say only that ARA cannot clear the
  pin in therm mode, not that the device ignores it, so never refuse based on
  one instance's mode: stop on NACK, on a repeated responder or at the work
  cap, and report therm-mode or DATA_READY-routed responders as pin not
  cleared or unspecified. Record the conflict on whether the winner clears
  its alert status for all three models (TMP116 p.21, TMP117 p.22, TMP119
  p.24 versus the timing figures) and the unspecified cases.
- Define pointer-retained reads: an opt-in read of the current pointer for
  fast repeated TEMP polling, valid only while the driver knows the pointer
  and no other master or reset intervened. Documented retention governs all
  three models; TMP117/TMP119 also say their state machine resets on STOP,
  so stage 64 confirms retention on hardware. Public raw register writes stay
  out of scope because every writable field has a typed operation.
- Extend the transport contract with the minimal new callbacks: a one-byte
  write to an arbitrary seven-bit address for general call and a
  receive-only read for ARA. Keep existing callbacks and adapters valid.
- Decide per-model capability flags (storable CONFIG mask, programming,
  traceability word mask; general call and ARA are bus-level), the guarded
  addressed reset from a bound but unverified TMP117/TMP119 including which
  CONFIG word it writes and its refusal while EUN=1, and whether the therm
  limit ordering check becomes optional (the datasheets state no ordering
  rule).
- Add ledger conflicts in the form `tools/check_register_ledger.py` accepts:
  ARA clear wording on all three models, TMP117 NIST warnings (p.18 versus
  pp.30–32) and Soft_Reset 2 ms versus tRESET 1.5 ms. Record the EVM-guide
  items (TMP119 ID `0x0117` in SNOU199 p.9, the nonexistent `CONVERT TEMP
  (0x44)` in SNOU199 p.8) in SILICON.md or as extra text on the existing
  `tmp119-id-default` conflict. Mark the ledger write policies for 0x04–0x08
  as planned opt-in; stage 60 switches them when the code allows the writes,
  with checker regressions.
- Rewrite the dispositions of FULL_COVERAGE X01–X04, R11, R13–R15, F03,
  F05, F06, F09, F12, F14 and F21 and the matching
  [feature-coverage](../feature-coverage.md) rows, then
  update [api-contracts](../api-contracts.md), [variants](../variants.md),
  [architecture](../architecture.md), [device-behavior](../device-behavior.md),
  [ENGINEERING](ENGINEERING.md), SILICON, CLI_CONTRACT, COVERAGE and the
  other places listed in the intake. Owners were assigned on 2026-12-05.
- Include the owner-loop items from the FieldCore-node review in the API
  contract so stage 58 implements a frozen shape.

## Verification and exit criteria

Run `python scripts/check_promptset.py`, `python scripts/test_check_promptset.py`,
`python tools/check_register_ledger.py`, `python tools/test_check_register_ledger.py`
and `python scripts/check_references.py`. Every new contract statement cites
an exact page or is marked unknown. No implementation or test of the new
operations is claimed here.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [EVIDENCE.md](EVIDENCE.md),
[VERIFICATION.md](VERIFICATION.md), [DELEGATION.md](DELEGATION.md) and
[SOURCE_MAP.md](SOURCE_MAP.md). Delegate per-datasheet confirmation to
read-only reviewers; the lead owns the contract and all Git changes.

## Checkpoint and report

Extend the intake in `docs/reports/prompt_56.md` with the confirmed facts and pages, the
unknowns that need fixture evidence, the contract decisions and the checks
run. Update `docs/prompts/PROGRESS.md`, commit and sync on the existing
branch, and verify synchronization.
