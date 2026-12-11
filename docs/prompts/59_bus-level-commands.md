# 59 — Implement general-call reset, SMBus alert response and pointer-retained reads

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [56](56_full-feature-contract.md), [58](58_owner-loop-integration.md), [62](62_audit-56-58.md), [22](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/22_limits-alert.md).
Produces: `bus-commands`.
Consumes: `full-feature-contract`, `consumer-integration`, `audit-56-58`, `limits-alert`, `variant-fixtures`, `register-fake`.

## Objective and boundaries

Expose the bus-level chip features as explicit opt-in operations, exactly as
the stage 56 contract freezes them. General-call reset reaches every
responding device on the segment, so it is a bus operation, not a method of
one sensor. Ordinary routes keep addressing neither `0x00` nor `0x0C`.

## Source audit

Use the stage 56 contract and recheck the frames and effects on TMP116
SBOS740A pp.15–23, 35; TMP117 SNOSD82D pp.16–24, 34; TMP119 SNIS236
pp.18–26, 29, including the therm-mode statements and the TMP116 startup
BUSY contradiction (pp.17, 26, 29). Read the transport callback contract in
`include/TMP11x/Config.h`, `src/RegisterTransport.cpp`, `src/Diagnostics.cpp`,
`DeviceEvidence::observeTemperature`, both example adapters
(`examples/arduino/WireTransport.h`, `examples/esp_idf/basic/main/IdfTransport.h`),
`examples/shared_bus/SharedBus.h` and the register fake.

## Complete implementation work

- Optional transport callbacks from the stage 56 contract: a one-byte write
  to `0x00` and a receive-only read (one byte at `0x0C`, two bytes at the
  bound address). They default to null, existing bindings stay valid and an
  operation that needs a missing callback refuses without bus traffic.
  Implement them in the Arduino, native IDF, shared-bus and P4 adapters,
  each frame class behind its own enable that is off by default, with
  adapter tests for both settings. Bind each adapter's write allowlist to the
  bound model's map; on TMP116/N `0x07` is EEPROM3.
- General-call reset: the free function over the caller's complete list of
  instances on the physical segment, with the stage 56 admission, aggregate
  ACK, invalidation (including the retained pointer) and post-reset evidence
  rules. Refuse while any listed instance may still be programming or has a
  session that requires an application power cycle. A foreign unlock observed
  through any alias also needs the stage 56 idle evidence before broadcast.
  Document the scoped ignored-write facts and that synchronized start happens only
  where the reloaded MOD is continuous.
- SMBus alert response: the bounded scan with the stage 56 termination rules
  (identified address NACK, indeterminate failure, repeated responder, work
  cap, deadline) and the decided adapter behavior for an empty scan. Route
  each raw byte to the matching listed instance as uncertain alert evidence,
  report unlisted responders as unknown and keep possible pin deassertion
  separate from CONFIG flags.
- Retained TEMP reads: the two-byte receive with stage 56 pointer ownership
  and invalidation, through the existing TEMP evidence path, so a success
  acknowledges DATA_READY and a failed or possibly completed read loses
  readiness.
- Extend the register fake with general-call reload, ARA arbitration and
  pointer retention, each behind a test-enabled gate, so
  `forbiddenFixtureTransfers` still fails ordinary-route `0x00`/`0x0C`
  traffic and the new operations have literal traces.

## Verification and exit criteria

Literal traces on all six models:

- General call: invalidation of several listed instances after ACK, NACK and
  failure; refusal before dispatch changing nothing; refusal while a listed
  instance may be programming or requires a power cycle even after a later
  idle observation; new startup proof independent of BUSY. With no local
  session, inject a diagnostic `04=C000` through an alias and require zero
  broadcast callbacks. An early BUSY-clear read cannot replace the complete
  idle observation after the wait under restored exclusive ownership.
- ARA: zero, one and several responders in both directions; therm-mode and
  DATA_READY-routed responders reported as pin not cleared or unspecified
  without refusal; repeated, unlisted and out-of-range responders with the
  raw byte kept; termination by identified address NACK with zero bytes,
  indeterminate address NACK reported with data, other indeterminate
  failure, work cap and deadline.
- Retained reads: every invalidation path, including diagnostic and snapshot
  reads, route changes and each reset; DATA_READY consumption.
- Adapter enables off and on; the TMP116/N allowlist refusing `0x07`.

Ordinary routes still produce zero `0x00` and `0x0C` callbacks. Run the full
native suite, the UBSan trap build and the affected firmware links.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md).

## Checkpoint and report

Write `docs/reports/prompt_59.md`. Update `docs/prompts/PROGRESS.md`, the
report index and coverage rows F03, F09, F12 and X02–X04, commit and sync on
the existing branch, and verify synchronization.
