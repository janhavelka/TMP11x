# 57 — Implement verify-only adoption of an already configured sensor

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [56](56_full-feature-contract.md), [19](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/19_config-trust.md), [25](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/25_per-device-reset.md), [27](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/27_sync-helpers-cache.md), [29](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/29_cooperative-config.md), [32](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/32_variant-model-fixtures.md).
Produces: `adopt-api`.
Consumes: `full-feature-contract`, `config-trust`, `device-reset`, `sync-api`, `configuration-jobs`, `variant-fixtures`, `register-fake`.

## Objective and boundaries

Let an application trust a sensor whose registers already hold the desired
profile without writing to it. This serves warm MCU restarts, sensors whose
power-on defaults were programmed, observation-first firmware and re-trust
after invalidation. Adoption never writes and never interrupts a running
conversion. It is a separate operation; `begin()` and `recover()` keep their
guarded write behavior and stay the only repair for a dirty profile. The
same stage adds the trigger-only one-shot, the addressed reset from an
unverified TMP117/TMP119 and the limit-ordering decision, exactly as the
stage 56 contract freezes them.

## Source audit

Use the stage 56 contract and its page citations. Read the stable CONFIG
mask, MOD normalization, startup and `0x04` guard rules in
[ENGINEERING](ENGINEERING.md), the trust and generation model in
[api-contracts](../api-contracts.md), the job lifecycle in
[owner-operations](../owner-operations.md) and the current code paths:
`compareExpectedRegister` in `src/Configuration.cpp`, the apply phases and
`commitTarget` in `src/Apply.cpp`, `observeRegister` and flag capture in
`src/DeviceEvidence.cpp`, the managed one-shot in `src/Acquisition.cpp` and
`src/Reset.cpp`.

## Complete implementation work

- Add a synchronous `adopt(const SensorSettings&)` and a cooperative adopt
  job kind with the stage 56 admission rules and sequence. Zero data writes
  on every path. Compare without latching dirty or affected fields on the
  bound target. Commit target, initialized state, VERIFIED trust, a new
  generation and the adoption CONFIG time as the acquisition boundary only
  after a complete, timely match. On mismatch, failure, cancellation, expiry
  or a late callback keep the prior state and report per-field observations,
  validity and the first failed pointer. Retain consumed flags as historical
  evidence with mixed or unknown provenance and possible loss after a failed
  CONFIG read.
- Report what a match proves: the live registers. Expose stored-default
  claims only as an explicit evidence field that requires a known reload of
  this target and continuous ownership since.
- Trigger-only one-shot: record issuance only and make fresh claims only
  from the stage 56 boundary rules, with the interlocks against admission,
  rebind, recover, invalidate and end. Keep the managed one-shot unchanged.
- Addressed reset from a bound, unverified TMP117/M/N or TMP119 with the
  stage 56 command word, guards and invalidation. Trust stays UNKNOWN.
- Apply the stage 56 limit-ordering decision and document it as library
  policy.
- Update Doxygen, [api-contracts](../api-contracts.md),
  [owner-operations](../owner-operations.md), README and the troubleshooting
  guide. Record CLI routes for stage 61.

## Verification and exit criteria

Add focused suites and register them in the host entrypoint, with literal
traces on all six models:

- Adoption: match with zero writes; a mismatch in each field leaving the
  prior target and trust unchanged; MOD=10 compared as continuous and
  MOD=11 as a mismatch; managed and unmanaged offset; EUN=1 and busy guards;
  CONFIG BUSY=1 after a passing guard; startup wait; a failure at every read
  position; refusal of a dirty and of an initialized instance with zero I²C;
  cancellation, expiry and late completion of the job.
- Trigger-only one-shot: prelatched READY, a late previous shot, consecutive
  triggers, DR/Alert routing or polarity mismatch with an asserted shared
  line, an ambiguous trigger write.
- Unverified reset: TMP117 family and TMP119, TMP116/N zero transfers,
  mismatched ID, foreign EUN, BUSY, expiry and an ambiguous command.
- Limits: adoption and mode changes with pre-existing crossed limits in
  alert and therm modes.

Run the full native suite in Release and the UBSan trap build. Prove that
ordinary routes write nothing to `0x04` or an EEPROM data word and never
address `0x00` or `0x0C`: traces pass with `0x04` guard and shadow reads and
fail on an injected unlock, program frame or bus-wide command.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md). The lead owns the public API and state
machine; delegate only disjoint test writing under a frozen interface.

## Checkpoint and report

Write `docs/reports/prompt_57.md` with the API, test names, commands and
results. Update `docs/prompts/PROGRESS.md`, the report index and coverage
rows F06 and F21, commit and sync on the existing branch, and verify
synchronization.
