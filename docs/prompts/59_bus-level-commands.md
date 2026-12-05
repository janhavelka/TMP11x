# 59 — Implement general-call reset, SMBus alert response and pointer-retained reads

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [56](56_full-feature-contract.md), [58](58_owner-loop-integration.md), [62](62_audit-56-58.md), [22](22_limits-alert.md).
Produces: `bus-commands`.
Consumes: `full-feature-contract`, `consumer-integration`, `audit-56-58`, `limits-alert`, `variant-fixtures`, `register-fake`.

## Objective and boundaries

Expose the three bus-level chip features as explicit opt-in operations.
General-call reset reaches every responding device on the segment, so it is
a bus operation, not a method of one sensor. Ordinary routes keep emitting
no traffic at `0x00` or `0x0C`.

## Source audit

Use the stage 56 contract and recheck the frames and effects on TMP116
SBOS740A pp.15–16, 19–23; TMP117 SNOSD82D pp.16–17, 20–24; TMP119 SNIS236
pp.18–19, 22–26, including the therm-mode statements.
Read the transport callback contract in `include/TMP11x/Config.h` and both
example adapters.

## Complete implementation work

- Add the minimal transport callbacks from the stage 56 contract: a short
  write to an arbitrary seven-bit address and a receive-only read. Existing
  bindings and adapters stay valid. Implement them in the Arduino, native
  IDF, shared-bus and P4 adapters, including an IDF handle for `0x00` and
  `0x0C` when enabled.
- General-call reset: a free function that takes the transport and the
  application's list of instances on that segment, as the stage 56 contract
  defines. It refuses without bus traffic unless every listed instance is
  idle with no pending result, sends address `0x00` with byte `0x06`,
  reports ACK evidence and invalidates every listed instance (startup proof,
  guard, trust, freshness, live alert evidence) even after a NACK or
  failure. Document the about 1.5 ms reload with no maximum, ignored writes
  during reload, TEMP `0x8000` until the first conversion, the cleared EUN
  and synchronized conversion start.
- SMBus alert response: read one byte from `0x0C`, decode address and
  direction, and stop on NACK, on a repeated responder or at the work cap or
  deadline. Route each result to the matching listed instance as alert
  evidence marked uncertain. Never refuse based on one instance's mode;
  report therm-mode or DATA_READY-routed responders as pin not cleared or
  unspecified. Do not claim CONFIG flags were cleared.
- Pointer-retained reads: an opt-in fast TEMP read without a pointer write,
  valid only while the instance knows the retained pointer. Any write,
  reset, other-pointer read, failure, rebind or declared foreign master
  invalidates that knowledge. Follow the stage 56 decision that documented
  retention governs all three models; stage 64 confirms it on hardware.
- Extend the register fake with general-call reload, ARA arbitration and
  pointer retention so the denial tests for ordinary routes still pass and
  the new operations have literal traces.

## Verification and exit criteria

Literal traces on all six models: general-call frames and invalidation of
several instances, ARA with zero, one and several responders and both
directions, therm-mode refusal, pointer-retained reads and every
invalidation path. Ordinary routes still produce zero `0x00`/`0x0C`
callbacks. Run the full native suite, the UBSan trap build and the affected
firmware links.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md).

## Checkpoint and report

Write `docs/reports/prompt_59.md`. Update `docs/prompts/PROGRESS.md`, the
report index and coverage rows X02–X04, commit and sync on the existing
branch, and verify synchronization.
