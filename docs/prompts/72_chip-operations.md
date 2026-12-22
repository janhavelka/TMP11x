# 72 — Close device operation and fault coverage gaps

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Chip feature qualification**. Type: **software**.
Prerequisites: [71](https://github.com/janhavelka/TMP11x/blob/ccaa39c41259f5e4effa11ee4afdb8d9b09e0a00/docs/prompts/71_chip-test-map.md).
Produces: `chip-operation-tests`.
Consumes: `chip-test-map`, `api-contract`, `variant-fixtures`, `adopt-api`, `consumer-integration`, `bus-commands`, `eeprom-programming`.

## Objective and boundaries

Implement only missing chip behavior and tests identified in 71. Keep
the installed surface usable by a caller that supplies transport and time.
Reuse existing typed calls, cooperative jobs and bounded synchronous helpers.

## Source audit

Read [API contracts](../api-contracts.md), [owner operations](../owner-operations.md),
[EEPROM policy](../eeprom-and-reset-policy.md), their actual headers,
the register transport, job implementations, fake and independent vectors.
Compare with the exact-part sources before changing any expectation.

## Complete implementation work

- Exercise identity and address selection, full CONFIG encodings, aliases,
  reserved bits, signed TEMP and limits, each CONV × AVG combination,
  startup and invalid first data. Test continuous, shutdown, trigger-only
  and managed one-shot, read-to-clear effects, cached versus fresh evidence,
  alert and therm behavior, polarity, pin selection and managed offset.
- Cover read-only binding, adoption, comparison, state invalidation, recovery,
  retained pointer loss, addressed reset and all EEPROM word maps. Include
  TMP116/N refusals before I/O. Exercise the opt-in scratch, defaults,
  program, reload, general-call and ARA paths with simulated devices only.
  Include independent participants, ambiguous broadcast effects and alias
  invalidation. Do not invent raw operations for unsupported behavior.
- For each missing path use independent expected bytes and checked status,
  effects, counters, cache and trust. Inject short, failed, ambiguous and
  late transfers at distinct transitions, including cancellation after a
  possible write, busy refusal, interrupted programming and timer wrap.
  Check applicable sync/job equivalence and passive operations with no I/O.
- Fix defects at the existing owner with tests. Keep flags and profile
  certainty separate. Add a public primitive only for a demonstrated chip
  operation a consumer cannot express safely. Integrate affected CLI,
  runner, docs and compatibility in this change. Preserve unresolved silicon
  limits and explicit refusals until justified by primary evidence.

## Verification and exit criteria

Reproduce the gap before each fix. Run affected registered native suites
and the complete host suite, including fake transport traces, independent
literal vectors and no-allocation checks. For forbidden operations assert
zero forbidden frames and zero transfers where admission fails. Record
the remaining physical question when a simulation depends on an assumption.

## Documentation and delegation

Refresh the matrix, public Doxygen and affected guides. Hand 73 the real
call signatures, model gates, new tests and failure semantics. An already
covered row needs a passing test citation and no duplicate implementation.

Follow [CHIP_SCOPE](CHIP_SCOPE.md), [VERIFICATION](VERIFICATION.md)
and [DELEGATION](DELEGATION.md). Keep this stage offline with respect to
hardware. Assign disjoint reviews and keep integration and Git with the lead.

## Checkpoint and report

Write `docs/reports/prompt_72.md` using [COMMON](COMMON.md). Record the
input revision, artifacts, tests, verdicts and unresolved gates. Update
PROGRESS and the report index, commit verified work, push and check sync.
Stop at this handoff unless the request explicitly includes later stages.
