# 58 — Improve owner-loop integration for shared-bus consumers

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [57](57_verify-only-adoption.md), [28](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/28_cooperative-admission.md), [31](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/31_failure-recovery.md), [42](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/42_package-docs.md).
Produces: `consumer-integration`.
Consumes: `adopt-api`, `job-lifecycle`, `fault-closure`, `package-qualification`, `register-fake`.

## Objective and boundaries

Make TMP11x easy to host in a cooperative bus owner such as FieldCore-node's
I2C task, without adding product, mux or framework knowledge to the core.
Each change must help any consumer that serializes one device callback per
owner turn. FieldCore-specific glue stays in FieldCore.

## Source audit

Read the FieldCore-node review in [prompt_56](../reports/prompt_56.md) and
the stage 56 shapes, then confirm each item in the current code:
`OperationSnapshot` in `include/TMP11x/TMP11x.h`,
`include/TMP11x/detail/OperationBudget.h`, `src/OperationBudget.cpp`,
`writeFrame`, `commitTarget` and `callbackResult` in
`src/RegisterTransport.cpp`, `recordWrite` in `src/Operations.cpp`,
`observeWrite` in `src/DeviceEvidence.cpp`, `src/Reset.cpp`,
`src/Acquisition.cpp` and `examples/shared_bus/SharedBus.h`. Compare the
wait-hint shape of the sibling TMP1x2 and 24Cxx libraries read-only.

## Complete implementation work

- Wait hint in the operation snapshot, computed from the last service
  without reading the clock: FREE and RESULT_PENDING carry no wake time;
  ACTIVE runnable reports poll-now; ACTIVE waiting reports
  `previousMs + waitMs` modulo 2^32 in an engaged optional, where 0 is a
  valid time. A wait that reaches the deadline ends the job with
  OPERATION_TIMEOUT, so the hint never exceeds the deadline.
- Not-started write status: a defined adapter status meaning that no
  transaction addressed to the target started (route refusal, or the adapter
  budget exhausted before the target START). A completed mux selection is
  allowed and counted by the board. Only for that status: the previous
  target and trust survive the first apply write, `writePossible` and the
  ambiguous-dirty mark are not set, health records no physical failure, and
  reset keeps its pre-dispatch invalidation but records no pending wait.
  Earlier writes of the same operation keep it dirty. Any failure after the
  target START stays ambiguous. Account owner turns and callbacks, physical
  target attempts and earlier writes separately.
- Expose passive state that consumers currently learn only from refusals:
  the sticky EEPROM-unsafe observation, retained startup proof and pending
  readiness evidence.
- First continuous-fresh readiness check after a known mode entry from the
  active-conversion estimate plus slack instead of a full cycle. Adoption
  gives only a boundary, per stage 56. A timer only schedules a CONFIG READY
  check; only observed DATA_READY satisfies it. Keep later checks paced by
  the cycle.
- `operationActive()` and `resultPending()` convenience getters if they stay
  consistent with the slot snapshot.
- Route caching: invalidate the cached mux route on failed selection, a
  target transfer failure, loss of route continuity or a foreign selection.
  Update the shared-bus example and exercise each case in its tests.
- Document 32-bit tick wrap for sample age and health times, and how a
  consumer with 64-bit time stamps samples.

## Verification and exit criteria

Focused tests for: the wait hint in every state and waiting phase on all six
models, wrap of the wake time to 0, a clock resolution above 1 ms and a
deadline earlier than the wake; the not-started status on the first and on a
later apply write, reset, a post-START error and an elapsed deadline; the
passive state fields; the first readiness schedule; the route
invalidations. Run the full native suite, the UBSan trap build, the package
checks and the affected firmware links. Update the shared-bus example to use
the wait hint.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md). Keep FieldCore-node read-only.

## Checkpoint and report

Write `docs/reports/prompt_58.md` with the changes, test names, commands and
results. Update `docs/prompts/PROGRESS.md` and the report index, commit and
sync on the existing branch, and verify synchronization.
