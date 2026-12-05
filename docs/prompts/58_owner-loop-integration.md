# 58 — Improve owner-loop integration for shared-bus consumers

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [57](57_verify-only-adoption.md), [28](28_cooperative-admission.md), [31](31_failure-recovery.md), [42](42_package-docs.md).
Produces: `consumer-integration`.
Consumes: `adopt-api`, `job-lifecycle`, `fault-closure`, `package-qualification`, `register-fake`.

## Objective and boundaries

Make TMP11x easy to host in a cooperative bus owner such as FieldCore-node's
I2C task, without adding product, mux or framework knowledge to the core.
Each change must help any consumer that serializes one device callback per
owner turn. FieldCore-specific glue stays in FieldCore.

## Source audit

Read the 2026-12-05 FieldCore-node review in [prompt_56](../reports/prompt_56.md)
and confirm each item in the current TMP11x code: `OperationSnapshot`,
`detail/OperationBudget.h`, `src/DeviceEvidence.cpp`, `src/Operations.cpp`,
`src/RegisterTransport.cpp`, `src/Acquisition.cpp` and the route guidance in
[owner-operations](../owner-operations.md) and [architecture](../architecture.md).
Compare the wait-hint shape of the sibling TMP1x2 and 24Cxx libraries read-only.

## Complete implementation work

- Add a bus-silent wait hint to the operation snapshot: whether the active
  job is waiting and the wrapping millisecond time of its next useful poll,
  taken at the last service. An owner can then park the device instead of
  holding the bus through startup, busy, readiness or one-shot waits.
- Let an adapter report that a write callback emitted no START or address
  byte (a route refusal or an owner deadline that expired before dispatch)
  with a defined status. Only that report may avoid the ambiguous-write dirty
  state; any failure after the address byte stays ambiguous.
- Expose passive state that consumers currently learn only from refusals:
  the sticky EEPROM-unsafe observation, retained startup proof and pending
  readiness evidence.
- Schedule the first continuous-fresh readiness check after a known mode
  entry from the active-conversion estimate plus slack instead of a full
  cycle, or document the latency if the evidence does not support it. After
  adoption there is no mode-entry time; use the stage 56 baseline decision.
  Keep later checks paced by the cycle.
- Add `operationActive()` and `resultPending()` convenience getters if they
  stay consistent with the slot snapshot.
- Correct the route guidance: an owner may cache a verified mux route across
  callbacks if any failure or foreign selection invalidates it. Keep the
  per-callback selection pattern as one valid option.
- Document 32-bit tick wrap for sample age and health times, and how a
  consumer with 64-bit time stamps samples.

## Verification and exit criteria

Add focused tests for the wait hint across every waiting phase and model,
the not-committed status preserving trust only where specified, the passive
state fields and the first readiness schedule. Run the full native suite,
the UBSan trap build, the package checks and the affected firmware links.
Update the shared-bus example to use the wait hint.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md). Keep FieldCore-node read-only.

## Checkpoint and report

Write `docs/reports/prompt_58.md` with the changes, test names, commands and
results. Update `docs/prompts/PROGRESS.md` and the report index, commit and
sync on the existing branch, and verify synchronization.
