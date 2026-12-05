# 57 — Implement verify-only adoption of an already configured sensor

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [56](56_full-feature-contract.md), [19](19_config-trust.md), [25](25_per-device-reset.md), [27](27_sync-helpers-cache.md), [29](29_cooperative-config.md), [32](32_variant-model-fixtures.md).
Produces: `adopt-api`.
Consumes: `full-feature-contract`, `config-trust`, `device-reset`, `sync-api`, `configuration-jobs`, `variant-fixtures`, `register-fake`.

## Objective and boundaries

Let an application trust a sensor whose registers already hold the desired
profile without writing to it. This serves warm MCU restarts, sensors whose
power-on defaults were programmed, observation-first firmware and re-trust
after bus recovery. Adoption never writes and never interrupts a running
conversion. It is a separate operation; `begin()` and `recover()` keep their
guarded write behavior.

## Source audit

Use the stage 56 contract and its page citations. Read the stable CONFIG
mask, MOD normalization, startup and `0x04` guard rules in
[ENGINEERING](ENGINEERING.md), the trust and generation model in
[api-contracts](../api-contracts.md) and the job lifecycle in
[owner-operations](../owner-operations.md). Reuse `compareExpectedRegister`
and the existing verification readers rather than duplicating comparisons.

## Complete implementation work

- Add a synchronous `adopt(const SensorSettings&)` and a cooperative adopt
  job kind with the same phases: identity, startup proof, operation-local
  `0x04` guard, then CONFIG, THIGH, TLOW and, when offset is managed on
  TMP117/TMP119, OFFSET. Zero data writes on every path.
- On a full match, commit initialized state with VERIFIED trust, a new
  profile generation and that CONFIG as the observed baseline. Retain the
  observed alert flags and DATA_READY that the CONFIG read consumed.
- On a mismatch, write nothing, leave the device uninitialized and report a
  per-field mismatch mask with the observed words. On a transport failure,
  keep the completed reads and the possible flag loss.
- Report what the match proves: the live registers match. It proves stored
  power-on defaults only when no volatile write occurred since the last
  reload, which the driver cannot know across an MCU restart. Expose that as
  an explicit evidence field, not as a claim.
- Allow the guarded addressed reset on TMP117/TMP119 from a bound but
  unverified device, as the stage 56 contract specifies, including which
  CONFIG word it writes, with the same startup and `0x04` guards and full
  invalidation. Never while EUN=1.
- Apply the stage 56 decision on the therm limit ordering check.
- Add the trigger-only one-shot from the stage 56 contract for applications
  that track readiness themselves, for example through a DATA_READY pin. It
  requires verified trust with desired shutdown, keeps one `0x04` guard read
  per trigger and writes the verified stable word with MOD=11. It makes no
  freshness claim until a CONFIG read or an application-reported pin event
  shows DATA_READY. The managed one-shot keeps its guarded baseline.
- Update Doxygen, [api-contracts](../api-contracts.md),
  [owner-operations](../owner-operations.md), README and the troubleshooting
  guide. Record CLI routes for stage 61.

## Verification and exit criteria

Add focused suites and register them in the host entrypoint. Use literal
traces on all six models: match with zero writes, a mismatch in each field,
MOD `10` normalization, managed and unmanaged offset, EUN=1 and busy guards,
startup wait, a failure at every read position, cancellation and deadline
expiry of the job. Run the full native suite in Release and the UBSan trap
build. Prove ordinary routes still emit no EEPROM or bus-wide traffic.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md). The lead owns the public API and state
machine; delegate only disjoint test writing under a frozen interface.

## Checkpoint and report

Write `docs/reports/prompt_57.md` with the API, test names, commands and
results. Update `docs/prompts/PROGRESS.md`, the report index and coverage
row F21, commit and sync on the existing branch, and verify synchronization.
