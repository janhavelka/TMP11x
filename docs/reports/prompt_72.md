# Stage 72 — Device operations and fault coverage

**COMPLETE · 22 December 2026.** The [four native gaps](../feature-coverage.md#ordered-gaps)
from stage 71 now have executable checks. The existing public operations
satisfied them. There is no change to driver behavior, declarations, ABI,
CLI grammar, runner or image admission. Qualification remains **PARTIAL**.
[Stage 73](../prompts/73_chip-test-routes.md) owns the next five gaps.

## Input and evidence

Clean `main` matched `origin/main` at
`b5f6839ee0f9c237ef203722c43d19552b62bb2f` after fetching from
`https://github.com/janhavelka/TMP11x.git`. The test and documentation
checkpoint `d564309957717b74f83219102b7cef32b438e5ff` was pushed and matched upstream.
The retirement entry records the subsequent report revision.

| Artifact | Source and verification |
|---|---|
| `chip-test-map` | Read the [prompt](https://github.com/janhavelka/TMP11x/blob/ccaa39c41259f5e4effa11ee4afdb8d9b09e0a00/docs/prompts/71_chip-test-map.md), [report](https://github.com/janhavelka/TMP11x/blob/ccaa39c41259f5e4effa11ee4afdb8d9b09e0a00/docs/reports/prompt_71.md) and [input cases](https://github.com/janhavelka/TMP11x/blob/ccaa39c41259f5e4effa11ee4afdb8d9b09e0a00/docs/feature-coverage.md#ordered-gaps). Compared the 47 live rows with the headers, masks and CTest names. |
| `api-contract`, `variant-fixtures` | [API](../api-contracts.md), [public types and calls](../../include/TMP11x/TMP11x.h), [transport](../../src/RegisterTransport.cpp), [registers](../registers/tmp11x.json), [vectors](../registers/behavior-vectors.json) and [independent fake](../../test/support/FakeTmp11xDevice.cpp). Used the fake's explicit load images, partial replies and post-write outcomes. |
| `adopt-api`, `consumer-integration` | [Owner contract](../owner-operations.md), `src/Apply.cpp`, `Acquisition.cpp`, `DeviceEvidence.cpp`, `Operations.cpp`, `OperationBudget.cpp` and `Reset.cpp`. Traced startup, retained results, pre-START refusal and floor-clock waits into the synchronous and job suites. |
| `bus-commands`, `eeprom-programming` | [Safety policy](../eeprom-and-reset-policy.md), `src/GeneralCall.cpp`, `AlertResponse.cpp`, `Scratch.cpp`, `Diagnostics.cpp`, `PowerOnImage.cpp` and `Programming.cpp`. Checked opt-in admission and destructive paths with simulated participants only. |
| `chip-operation-tests` produced | Ten existing registered [native test sources](../../test/), [coverage and timing cases](../feature-coverage.md#independent-vectors-and-unresolved-facts), [test commands](../testing.md), public Doxygen, [behavior](../device-behavior.md#polling-and-deadlines), EEPROM policy and [changelog](../../CHANGELOG.md). No new registration or installed primitive needed. |

All 14 [pinned references](../reference/manifest.json) matched. For TMP116
and TMP116N checked SBOS740A pp.5, 13–17, 20, 24–31. For TMP117, TMP117M
and TMP117N checked SNOSD82D pp.6–7, 12–18, 21, 25–32. For TMP119 checked
SNIS236 pp.7, 14–20, 23, 32–39. These pages cover accuracy conditions,
conversion and alert behavior, addresses, ID, stored fields, guard and
reset. SNIS214E pp.24,29 and SNIS237A pp.23,26,29 support the foreign
device distinction. The omitted-CRC response remains unknown. Tests
inject zero, NACK, all ones and coincidental compatible responses.

Read-only sibling checks used `rev-parse --short HEAD`,
`--no-optional-locks status --porcelain`, `ls-remote origin HEAD` and
README/header inspection. All trees were clean. TMP1x2 `0d5b1ab`,
ADS1115 `56179c5`, LDC1614 `a875dcb` and MachineCore `7c8ecff` matched.
MotorControl-CAN `3144ae71`, MotorControl-RS `973801e` and FieldCore-node
`09a85c96` differed from upstream `772e7b8`, `f78ce01` and `0bc7b9e`.
Used the local sensor headers for callback ownership and retained job
conventions. Rejected product scheduling, storage and motion procedures
as chip requirements. No sibling changes or imports.

## Reproduction and independent review

The initial 23 focused Release tests passed. Their model loops and
literal traces left the following cases untested. Three disjoint reviews
covered identity, apply and measurement. A second reader challenged
the GPIO and EEPROM sequence. The lead checked the integrated assertions,
source pages and outcomes.

1. **Identity and address.** Temporary objects accepting TMP116N `0xFFFF`
   or shifted address `0x90` passed the original targeted tests. All
   five challenged runs rejected those faults after extension.
   [Binding](../../test/test_binding.cpp) and [transport](../../test/test_register_transport.cpp)
   each sweep 256 address bytes on all six models. Each layer admits
   24 combinations and rejects 1,512 before I/O. Eight ID words on each
   legal combination exercise both `readIdentity` and `probe`. The
   [identity](../../test/test_identity.cpp) and [diagnostic](../../test/test_diagnostics.cpp)
   tests preserve raw mismatches and stop after one 0F. The +37 °C
   example retains all six declared grades under the specified conditions.
2. **Apply.** Substituting TMP116N into the original TMP117-only sweep
   exposed an unconditional 07 trace and 2117 ID assumption.
   [Configuration jobs](../../test/test_configuration_jobs.cpp) now
   cover 424 callback positions across both transition directions and
   both CONFIGURE and RECOVER. There are 308 reads and 116 writes.
   A same-word ignored write cannot be detected by equality. Those
   12 redundant injections are skipped after cancellation. The other
   3,304 interruptions verify target ownership, dirty fields, sample
   history, counters and explicit replay. `lostWordAck` exercises
   TLOW 0780 after THIGH 0A00 on all six and OFFSET 0080 on the four
   capable parts through blocking and cooperative routes. A partial
   0700 or a completed 0080 is a scripted outcome of a lost ACK.
3. **Measurements and time.** GCC coverage on isolated before/after
   [measurement test](../../test/test_measurement_jobs.cpp) objects
   showed `interruptRead` increasing from 96 to 828 calls. The new
   sweep includes 108 short reads. It crosses wrap, renews the guard
   after BUSY, preserves HIGH/LOW and possible loss, checks stale
   tokens and keeps the prior sample. `continuousDrift` checks synchronous
   and job observations of A240 and B240. The [acquisition](../../test/test_acquisition.cpp)
   and [reset](../../test/test_reset.cpp) tests use the [five schedules
   and three timing origins](../feature-coverage.md#independent-vectors-and-unresolved-facts).
   After reset at 50 and ID at 53, expiry at 57 blocks the guard.
   One more tick permits a single 04 read and detects EUN. A late
   A220 read completing at 201 against a deadline of 200 counts as a
   physical success, retains flags and publishes no sample.
4. **Pin and shadows.** The original [GPIO](../../test/test_alert_comparator.cpp)
   and [partial EUN](../../test/test_eeprom.cpp) paths selected TMP117.
   All six now preserve caller output and chip flags across missing, failed
   and nonterminal GPIO hooks. A complete C000 observation survives a
   failed shadow read and a later locked scan. A lone high byte supplies
   no complete lock evidence. Review identified that fresh timestamps
   alone could miss a stale comparison image. `shadowsAcrossPowerLoss`
   now requires `RESULT_NOT_AVAILABLE` after each invalidation, a fresh
   ID and startup wait, then nine reads under an independent reload
   witness. Three boots return 0000/BEEF twice and then 4321/0000.
   No data writes or factory inference. Two isolated faults that leaked
   failed GPIO output on TMP117M or retained the old comparison image on
   TMP119 passed the original suite and failed the new assertions.

## Reused coverage

The [six evidence columns](../feature-coverage.md#registers) retain
separate scopes. The following existing cases passed in this run.

| Area | Registered tests and representative assertions |
|---|---|
| Encoding and validity | `configuration_cpp` / `allSteadySettings` and `rejectSelector`, `temperature_cpp` / `signedRegisterVectors`, `limits_cpp` / `signedLimitsAndRouting`, `timing_cpp` / `timingTable`, `averaging_blocks_cpp` and `acquisition_cpp` / `allContinuousProfiles` cover 512 steady combinations, aliases and reserved fields, signed words, all 32 period cells per model and incomplete first blocks. |
| Ownership and observations | `adoption_cpp` / `interruptedJobs`, `power_on_image_cpp` / `continuity`, `sync_api_cpp` / `retainedInvalidation`, `alert_comparator_cpp` / `eightPinRoutes` and `trigger_cpp` / `ownership` cover read-only adoption, passive comparison, route loss, alert/therm polarity and the distinct trigger-only path. |
| EEPROM and reset | `scratch_cpp` / `writeOutcomes`, `eeprom_fixture_cpp`, `programming_cpp` / `plans`, `interruptedUnlock`, `reloadWords`, `ambiguousReload`, `missingHistory`, `reset_outcomes_cpp` and `unverified_reset_cpp` cover scratch, programmed defaults, interruption, witness and both addressed reset gates. |
| Bus and allocation | `register_transport_cpp` / `forbiddenFixtureTransfers`, `general_call_cpp` / `attempted`, `twoTargets`, `foreignUnlock`, `alert_response_cpp` / `arbitration`, `rawEvidence`, `uncertainAlias` and `job_lifecycle_cpp` / `allocationFreePublicOperations` check forbidden frames, independent participants, alias invalidation, uncertain responses and ordinary allocation counts. |

## Local verification

Windows, GCC 15.1.0, CMake/CTest 4.0.1, Python 3.12.10 and Doxygen
1.13.2. The [workflow](../../.github/workflows/ci.yml) uses separate
Linux compilers. Build logs, injected objects and counters are local and
reproducible under `build/72/`. Fault injections only changed temporary
objects built from standard input or isolated sources.

| Command | Result |
|---|---|
| `python -B scripts/check_references.py` and `python -B scripts/test_check_references.py` | PASS, 14 pinned PDFs and 9 archive tests. |
| `cmake -S . -B build/host -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release` and `cmake --build build/host --config Release --parallel 4` | PASS with existing MinGW Makefiles. Public headers compiled separately. |
| `ctest --test-dir build/host -C Release -N` and `ctest --test-dir build/host -C Release --output-on-failure --no-tests=error` | PASS, 83 discovered and 83 passed in 545.52 s, including compiled CLI, runner doubles, package consumers and Doxygen. |
| `ctest --test-dir build/host -C Release -I 1,34 --output-on-failure --no-tests=error` and the [focused command](../testing.md) | PASS. Rebuilt and reran the first 34 native suites after the final test-only refinements to the two interruption suites and the shadow sequence. The first 27-case selection included public Doxygen. |
| `cmake -S . -B build/72/debug -G Ninja -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS=-D_GLIBCXX_ASSERTIONS` | PASS. Built the 11 focused targets with `cmake --build build/72/debug --parallel 3 --target` and their `tmp11x_NAME_test` names. Same selection with `ctest --test-dir build/72/debug -C Debug` passed 11/11. |
| `python tools/check_register_ledger.py` and `python tools/test_check_register_ledger.py` | PASS, six models and 35 regressions. |
| `python -B scripts/check_promptset.py` and `git diff --check` | PASS, 79 stages and clean whitespace. Rechecked 47 row IDs, all 83 suite names and the 16 gap dispositions against discovery and the live matrix. |

## Handoff to stage 73

Use the [public path index](../feature-coverage.md#public-operations-and-dispatch)
and [runner key](../feature-coverage.md#runner-and-image-key). Keep a
single binding while following an operation. The callbacks are synchronous. The application supplies transport, time and serialization.

- `readIdentity(IdentityInfo&)` and `readRegisterSnapshot(RegisterSnapshot&)`
  must stop on mismatch. Preserve raw ID and never infer grade or try a neighbor.
  `readAlertPinLevel(bool&) const` needs an installed hook, performs zero
  I²C and leaves output unchanged on error.
- `startConfigure(const Config&, uint32_t, uint32_t, OperationToken&)`,
  `startRecover(uint32_t, uint32_t, OperationToken&)` and
  `startRead(ReadKind, uint32_t, uint32_t, OperationToken&)` admit without
  transfers. Use `poll(uint32_t, uint8_t)`, `cancel()` and
  `takeResult(OperationToken, OperationResult&)`. Keep attempts distinct
  from callbacks, retain write uncertainty after cancellation and expose
  both possible and observed flag consumption. Only a timely read publishes
  a sample.
- `readEepromSnapshot(EepromSnapshot&)` reads 05/06/07/08 on TMP116/N
  and 05/06/08 on TMP117/M/N and TMP119. The former refuse OFFSET and
  addressed reset before I/O. Only use
  `readPowerOnImage(ReloadEvidence, RegisterSnapshot&)` after a witnessed
  reload under exclusive ownership. A capture does not authenticate a unit.

[Items 5–9](../feature-coverage.md#ordered-gaps) remain open for 73,
including zero-length dry-run validation, v2 sessions, diagnostic access,
the THIGH marker and image admission. Stage 74 owns installed consumers.
MCU links, deliberate remote CI and physical tests were **NOT RUN**.
Stage 75 owns the CI checkpoint for changed tests. The 39 ledger conflicts,
controller bounds, actual partial writes, simultaneous READY clearing,
MOD readback, pin wiring, continuous TEMP coherence, COM18 hold and
inconclusive IDF timing remain separate. No image was admitted, no
hardware was accessed and no later stage was executed.
