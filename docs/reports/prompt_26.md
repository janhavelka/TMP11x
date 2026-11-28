# Prompt 26 — Read-only register diagnostics

## Phase a — Requirements and baseline, 2026-11-28

Stage 26 is open and ready for implementation. Its deliverable is one checked
single-register read and an ordered full dump usable immediately after binding.
On entry, clean `main` and its tracking ref `origin/main` both pointed to
`65dcacdbefb7d92f7a7ddf0cc82759af9b397e2e`. The stage 25 closure commit
matched the subject and four paths in `commit_20261128-004203.json`, with
parent `7d77d2af3d08e246a16ad6cbb5201e268d49293f`. The wrapper recorded
upstream equality at 00:45:32 Prague time. The manifest places 26 between 25
and 27. All nine direct prerequisite reports have completion evidence.
[Stage requirements](../prompts/26_diagnostic-access.md), [progress](../prompts/PROGRESS.md).

### Inputs verified at the baseline

| Producer reports and inputs | Existing behavior to use |
| --- | --- |
| [5](prompt_5.md) `register-ledger`, [7](prompt_7.md) `safety-policy` | The [ledger](../registers/tmp11x.json) identifies each model's mapped pointers and read effects. The [safety policy](../eeprom-and-reset-policy.md) defines identity admission, EUN retention and write denials. |
| [12](prompt_12.md) `register-fake` and checked transport | [RegisterTransport](../../src/RegisterTransport.cpp) checks the complete pointer byte, reads one MSB-first word and preserves caller data on a short read. The [fake](../../test/support/FakeTmp11xDevice.cpp) records frames and can inject partial transfers. |
| [13](prompt_13.md) identity engine, [14](prompt_14.md) `binding-api` | [Identity](../../src/Identity.cpp) retains a complete incompatible word. Public `probe` invalidates live state on mismatch. [Binding and EEPROM entry points](../../src/TMP11x.cpp) already distinguish local refusals from attempted transfers. |
| [19](prompt_19.md) `config-trust`, [21](prompt_21.md) `sync-acquisition`, [22](prompt_22.md) `limits-alert` | [DeviceEvidence](../../src/DeviceEvidence.cpp) owns CONFIG and TEMP read effects, limit comparison, sticky alerts and uncertain history. [Acquisition](../../src/Acquisition.cpp) consumes eligible readiness once. |
| [23](prompt_23.md) `offset-feature`, [24](prompt_24.md) `readonly-eeprom` | The [offset drift regression](../../test/test_trust.cpp) preserves the newly observed word and invalidates live calibration continuity. [EEPROM tests](../../test/test_eeprom.cpp) exercise ID-first partial scans, the sparse pointer map, sticky EUN and neutral health. |

`readRegister`, `RegisterObservation`, `readRegisterSnapshot` and
`RegisterSnapshot` are specified in the [API contract](../api-contracts.md)
and still absent from the [public header](../../include/TMP11x/TMP11x.h).
The existing private `readDiagnosticWord` returns a scalar. Its neutral
transport supplies no completion tick, and the EEPROM snapshot obtains a
tick separately. Phase b must carry one optional completion time through each
published observation and its evidence bookkeeping. Preserve tick zero and
clockless operation.

### Silicon and source decisions

| Selected model | ID, word map and read effects |
| --- | --- |
| TMP116, TMP116N | Require the full ID word `0x1116`. Revision is unavailable. Pointers `05/06/07/08` are EEPROM1/2/3/4. CONFIG bits 1:0 are unused. [SBOS740A pp. 13–16](../reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=13), [register map and fields pp. 24–31](../reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=24). |
| TMP117, TMP117M, TMP117N | Require DID `0x117` in bits 11:0 and retain the upper revision nibble. Pointers `05/06/08` are EEPROM1/2/3. Pointer `07` is signed OFFSET. [SNOSD82D pp. 14–17](../reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=14), [register map and fields pp. 25–32](../reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=25). |
| TMP119 | Same ID rule and sparse EEPROM map as TMP117. The map gives `0x0117` and the ID table gives `0x2117`. Both pass the family check. The BOM supplies the exact part and grade. [SNIS236 pp. 16–19](../reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=16), [register map p. 32](../reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=32), [ID table p. 39](../reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=39). |

The clean TMP1x2 checkout at `0791429f8fce1170e2082f1b011456fc461318b8`
provides neutral scalar reads, formatted hex and CLI callback-count tests.
Its snapshot requires initialization and reads CONFIG twice. TMP11x needs
one explicit read per pointer. Its private write policy also excludes the
sibling's raw write and bus-wide operations. Reviewed
[raw read](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/src/TMP1x2.cpp#L230),
[snapshot](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/src/TMP1x2Configuration.cpp#L384),
[BusOperations](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/src/BusOperations.cpp),
[CLI dump](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/examples/common/Tmp1x2Cli.cpp#L444)
and [CLI tests](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/test/cli/test_cli.cpp#L347).

The clean OPT4001 checkout at `f17d4944640145773d3331e155a5bc728fcc4c66`
provides a repeated-read test for destructive FLAGS. Use a second read to
expose consumption, with the mode-specific TMP11x masks below. Both sibling
HEADs matched their local tracking refs. Live sibling remote refs were not
queried in this wrapper-managed run.
[FLAGS read](https://github.com/janhavelka/OPT4001/blob/f17d4944640145773d3331e155a5bc728fcc4c66/src/OPT4001.cpp#L1140),
[regression](https://github.com/janhavelka/OPT4001/blob/f17d4944640145773d3331e155a5bc728fcc4c66/test/test_basic.cpp#L2301).

### Phase-b implementation and acceptance cases

1. **Single word and identity.** Implement the contracted
   `readRegister(uint8_t, RegisterObservation&)` using the bound address and
   [command table](../../src/CommandTable.cpp). Across six BOM selections,
   exercise all 256 pointer bytes. A mapped word costs one neutral combined
   read. Holes `09–0E` and nonzero upper nibbles cost zero callbacks. An
   unknown identity permits a labelled scalar observation. A known mismatch
   blocks non-ID reads until an explicit ID check establishes compatibility.
   Preserve caller output on refusal or failed scalar transfer. For a complete
   incompatible ID publish the raw word with `IDENTITY_MISMATCH` and invalidate
   live state. Preserve the previous transport counters and last fault.
2. **Ordered snapshots and early stop.** Full dump order in hex is
   `0F 00 01 02 03 04 05 06 07 08`, ten separate reads. Recheck ID on each
   invocation, even after earlier success. The EEPROM snapshot retains its
   `0F 04 05 06 07 08` or `0F 04 05 06 08` order. Exercise precondition
   rejection with a seeded output and inject a short read at every position.
   An admitted failure returns its completed prefix, first failed pointer
   and possible read effects. Preserve completed state even if a later
   word fails. Reuse the stage 13 `sharedBusNeighbors` fixtures at the public
   dump boundary. A CRC-disabled TMP114 or a TMP118 can yield the inferred
   unmapped word zero at `0F`. Exercise CRC-enabled TMP114 with a transport
   error and, separately, a complete `0xFFFF`. Each trace ends at the first
   ID read, before TMP114 ALERT_STATUS or TMP118 TLOW at `02`. TI documents
   a NACK for bad CRC and FF bytes with continued clocks. The response to
   an omitted CRC byte remains unknown.
   [TMP114 pp. 24–29](../reference/source/TMP114-Digital-Temperature-Sensor-Datasheet-SNIS214E.pdf#page=24),
   [TMP118 pp. 23–26](../reference/source/TMP118-Digital-Temperature-Sensor-Datasheet-SNIS237A.pdf#page=23).
3. **Destructive reads and trust.** Capture every complete CONFIG immediately
   with its diagnostic source, generation and optional tick. In alert mode
   the acknowledgement mask is `0xE000`. Retain HIGH/LOW until consumed by
   the owner. In therm mode it is `0x2000`, HIGH is a level and LOW is zero.
   TEMP acknowledges DATA_READY alone. In the prescribed dump, TEMP precedes
   CONFIG and can explain a later zero ready bit. Test repeated reads,
   same-generation single-use readiness, failure after a successful CONFIG
   and ambiguous CONFIG/TEMP attempts. A failed CONFIG can lose both alert
   and readiness history. A failed TEMP can lose readiness. A diagnostic
   supplies no fresh sample. A fresh bind with nondefault register contents
   stays uninitialized with unknown profile trust. On an owned profile,
   observed CONFIG, limits and managed offset drift must preserve the target
   and dirty reason. A later matching diagnostic cannot clear dirty.
4. **Calibration, EEPROM and protection.** Exercise stage 23's unmanaged
   `0x0000` to `0x0040` change through both scalar and full dump. Retain
   +64 counts (+0.5 °C), invalidate prior readiness and live initialization,
   and preserve historical sample provenance. On TMP116/N the identical word
   is EEPROM3 only. An EEPROM_UL observation records BUSY and latches EUN
   immediately, even if a later pointer fails. A later zero cannot remove
   that safety latch. With `bind` alone trace ID, CONFIG, TEMP and shadows
   with zero data writes, retries or fallback probes. Keep protected-write
   and ordinary CONFIG negative tests at the [private transport seam](../../test/test_register_transport.cpp).
5. **Dump format and consumers.** Supply an ordered, bounded representation
   and document a concise rendered example. Include selected model/address,
   family evidence, pointer, register name, four-digit unsigned hex word,
   signed units where defined and read effects. Mark unavailable values and
   partial or uncertain status explicitly. For example, a TMP117 TEMP word
   `0xFF80` decodes to −1 °C and acknowledges DATA_READY even when startup
   validity is unknown. EEPROM shadows carry raw words without a decoded
   temperature or guaranteed factory provenance. Cover the remaining CONFIG
   fields with the existing [R01–R18 definitions](../feature-coverage.md).
   Register the diagnostic cases in [CMake](../../CMakeLists.txt) and update
   public Doxygen, README, CHANGELOG, API/architecture, testing and feature
   coverage alongside the implementation. Stage 27 and audit 50 consume the
   public API. Stage 28 adds zero-I/O `BUSY` for active and retained-result
   slots. Stages 37/38 own CLI framing and command integration.

### Baseline checks and next slice

| Command | Result on the phase-a baseline |
| --- | --- |
| `python scripts/check_references.py` | PASS, 14 pinned PDF sizes and hashes. Python 3.12.10. |
| `python tools/check_register_ledger.py` and `python tools/test_check_register_ledger.py` | PASS, six models and 31 regression cases. |
| `cmake --build build/host --config Release --parallel` | PASS, existing Release host build. CMake 4.0.1. |
| `cmake -E chdir build/host ctest -C Release -R '^(register_transport\|identity\|binding\|eeprom\|health\|trust\|apply\|latest\|limits\|alert_comparator\|acquisition)_cpp$' --output-on-failure` | PASS, all 11 prerequisite suites. CTest 4.0.1. |

Phase b starts with the public single-word result and checked neutral path,
including identity admission, timestamps and read effects. The ordered full
dump and its acceptance cases follow on that path. Stage 26 has no software
prerequisite blocker. Stage 40 owns physical observation. Exact flag-clear
timing and TEMP coherence across a concurrent conversion remain open.
Stage 43 owns the first remote CI checkpoint.

## Phase b implementation

On 2026-11-28 the implementation started on clean `main` at
`9c40e73484c4c8f5809c5c3ff614d604a660634d`. The phase-a request matched
that commit's subject and single report path. Its parent was `65dcacdb`.
The wrapper recorded equality with `origin/main` at 01:01:02 Prague time.
Both sibling source revisions above still matched their clean local checkouts.
The selected map, CONFIG and ID tables were rechecked in the three pinned PDFs.

The `diagnostics` artifact now exposes `readRegister` and
`readRegisterSnapshot`. The scalar path uses the bound target, register
policy and family decoder. CONFIG, TEMP, limits, OFFSET and EEPROM_UL feed
the existing device evidence at transfer completion. A complete word can
reveal drift or an unsafe EEPROM lock while remaining available to the caller.
The full dump retains the words in wire order, the first unsuccessful pointer,
and the flags that its failed read could have consumed. The EEPROM snapshot
uses the same path with its existing sparse order and output contract.
[Public types and methods](../../include/TMP11x/TMP11x.h),
[implementation](../../src/Diagnostics.cpp), [family decoding](../../src/Identity.cpp),
[full and partial dump examples](../../README.md#inspect-registers-after-binding).

| Public native case | Observed result |
| --- | --- |
| `scalarMap`, `bindOnlyTranscript` | Across 1,536 model/pointer combinations, every mapped selector used one combined read and every hole or alias used zero. A clockless bound instance read ID, CONFIG, TEMP and an EEPROM shadow in four reads with unknown startup/profile trust. |
| `snapshotPrefixes`, `sharedBusNeighbors`, `changedIdentityAndTrackedFault` | All six models completed ten ordered reads. Sixty injected short reads retained exactly the completed prefix and failed pointer. A new ID error after earlier success exposed no stale ID in the dump. The foreign-device zero, NACK and `0xFFFF` cases stopped at ID. Neutral reads preserved a prior tracked timeout. |
| `repeatedConfigAndFreshness`, `ambiguousDestructiveScalars` | A repeated CONFIG read retained both alert events and a single usable ready indication. THERM HIGH remained a level. A short CONFIG or TEMP read invalidated readiness. The CONFIG attempt also marked possible alert loss. |
| `driftDoesNotRetarget`, `calibrationContinuity`, `guardObservations` | Managed register drift preserved desired settings. The scalar and dump paths retained changed unmanaged calibration and the original sample's provenance. On TMP116/N the same word was EEPROM3. A later failure and a subsequent locked read preserved the earlier EUN latch. |

[Diagnostics tests](../../test/test_diagnostics.cpp), [EEPROM regression suite](../../test/test_eeprom.cpp)
and [private register write denials](../../test/test_register_transport.cpp).

| Local check on the phase-b working tree | Result |
| --- | --- |
| `cmake -S . -B build/host -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release`, `cmake --build build/host --config Release --parallel 6`, `cmake -E chdir build/host ctest -C Release --output-on-failure` | PASS, 26/26 suites on the final implementation and tests. GCC 15.1.0 and CMake/CTest 4.0.1. |
| [Tests-off MinGW Release consumer](../testing.md#source-consumer) in `build/p26b-consumer`, then `cmake --build build/p26b-consumer --config Release --parallel 4` and `build/p26b-consumer/tmp11x_native_consumer.exe` | PASS, linked and printed `0.1.0`. |
| Compile the public device header with `g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude -fsyntax-only -x c++ -`. Generate XML from `include/TMP11x` using `doxygen -`, `GENERATE_XML=YES`, `WARN_AS_ERROR=YES`. | PASS. Doxygen 1.13.2 generated both diagnostic entry points and documented observation and snapshot fields in `build/p26b-docs/xml`. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B scripts/check_promptset.py`, `git diff --check` | PASS, 14 pinned PDFs, six model rows, 31 ledger regressions and 55 stages. Python 3.12.10. |

Phase c reviews the wrapper's resulting implementation commit. Phase d owns
acceptance, the progress row and report index. Stage 28 owns the cooperative
slot gate and stages 37/38 own CLI rendering. MCU, physical and remote CI
checks were not run in this phase.

## Phase c review of diagnostic identity admission, 2026-11-28

The review baseline was clean `main` at `c6e96f6a1c24144594a02a82c0b6b40e19fd41b9`.
Its parent, subject and 14 changed paths matched the phase-b run and commit
request. The wrapper verified upstream equality at 01:19:25 Prague time.

The shared decoder accepts the complete word `0x1116` for TMP116/N and
the low 12 bits `0x117` for TMP117/M/N and TMP119. Both TMP119 defaults
in the source tables qualify. The full and EEPROM dumps read a new ID for
each scan. A partial ID leaves that scan without identity evidence. A complete
mismatch publishes the observed ID and stops before a second transfer.
The foreign-device fixtures exercise zero, a CRC-related NACK and a complete
`0xFFFF`. The exact response to an omitted CRC byte remains unknown.
[ID tables and page references](../variants.md#identity-decision),
[decoder](../../src/Identity.cpp), [diagnostic paths](../../src/Diagnostics.cpp).

A read-only reviewer identified a missing scalar regression. In
`changedIdentityAndTrackedFault`, the cached TMP117 ID is `0xD117` and the
next ID transfer receives only `0x11`. The test now checks the terminal
short-transfer status and detail, exactly one callback, preservation of
the caller's complete CONFIG observation, and retention of the cached ID
and initialization. The subsequent complete `0x1116` revokes initialization.
The production implementation already handled both outcomes.
[Diagnostics test](../../test/test_diagnostics.cpp).

The Release build passed with GCC 15.1.0 and CMake 4.0.1
(`cmake --build build/host --config Release --parallel 6`).
All six focused suites passed with
`cmake -E chdir build/host ctest -C Release -R '^(diagnostics|identity|binding|health|register_transport|eeprom)_cpp$' --output-on-failure`.
`python -B scripts/check_references.py` verified all 14 pinned PDFs.
The remaining phase-c review covers destructive-read masks and ticks,
configuration and offset continuity, EEPROM behavior beyond ID admission,
and the documented dump.

## Phase c review of CONFIG and TEMP observations, 2026-11-28

The previous slice's subject, parent and two paths matched commit
`5908704ee697dfdf1d9909319ae2fff1285821fb`. The wrapper recorded upstream
equality at 01:29:34 Prague time. This slice started on that clean revision.

TEMP acknowledges DATA_READY. CONFIG acknowledges DATA_READY and, in alert
mode, HIGH and LOW. In therm mode HIGH is a level. The diagnostic route
uses the same completion tick for the returned CONFIG word and its retained
event. A failed CONFIG read has no complete mode field, so the dump reports
possible loss across all three flags. The existing prefix and scalar tests
cover these masks, tick zero, clockless reads and ambiguous transfers.
[TMP116 p. 26](../reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=26),
[TMP117 p. 27](../reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=27),
[TMP119 p. 34](../reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=34),
[diagnostic route](../../src/Diagnostics.cpp), [evidence handling](../../src/DeviceEvidence.cpp).

The read-only review found a missing case for a conversion completing between
TEMP and CONFIG on an initialized sensor. In `conversionDuringPartialSnapshot`,
TEMP returns 99 counts, the fixture completes a conversion at 101 counts
against a high limit of 100, and CONFIG captures HIGH and DATA_READY. A short
THIGH read ends the dump after three complete words. The test verifies the
retained alert's generation and timestamp, unchanged health and an empty
sample cache. The next fresh read retrieves 101 counts with one guard read and
one TEMP read. A second attempt reports not ready. The existing driver passed
this case. [Diagnostic tests](../../test/test_diagnostics.cpp).

The Release build passed with GCC 15.1.0 and CMake 4.0.1 using
`cmake --build build/host --config Release --parallel 6`. All seven suites
passed with `cmake -E chdir build/host ctest -C Release -R '^(diagnostics|acquisition|latest|trust|alert_comparator|health|configuration)_cpp$' --output-on-failure`.
`python -B scripts/check_references.py` verified 14 PDFs,
`python -B tools/check_register_ledger.py` passed for all six models, and
`python -B scripts/check_promptset.py` and `git diff --check` passed.
The next phase-c slice covers dirty settings and unmanaged offset continuity.
EEPROM protection and the documented dump also remain open for review.

## Phase c review of settings drift and calibration continuity, 2026-11-28

The slice started on clean `main` at
`eaf0633d6f1a69cd5459fa1bf7436fc69f0f5edf`. Its parent, subject and two
paths matched the previous slice and its commit request. The wrapper recorded
upstream equality at 01:45:02 Prague time.

`driftDoesNotRetarget` now checks trust on each row. ID and TEMP retain
VERIFIED. The first mismatching CONFIG reports DIRTY, as do all later rows.
The existing assertions check that both limit mismatches and managed OFFSET
join the affected fields, the desired settings survive, and a second dump
with matching words retains the original dirty reason.
[Diagnostic route](../../src/Diagnostics.cpp), [settings evidence](../../src/DeviceEvidence.cpp).

The independent read-only review found a missing case in `calibrationContinuity`.
A short final read at `0x08` leaves nine complete rows. On TMP117/M/N and
TMP119, the row preceding OFFSET retains startup proof and VERIFIED trust.
The OFFSET row records the newly observed +64 counts (+0.5 °C) and its
completion tick, with startup proof cleared and trust UNKNOWN. Fresh reads
require recovery, and the historical sample retains its zero-offset attribution.
On TMP116/N, the same completed word is EEPROM3 and the device remains
initialized with VERIFIED trust. The existing driver passed the added cases.
[Diagnostic tests](../../test/test_diagnostics.cpp),
[TMP116 p. 30](../reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=30),
[TMP117 p. 31](../reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=31),
[TMP119 p. 38](../reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=38).

The Release build passed with GCC 15.1.0 and CMake 4.0.1 using
`cmake --build build/host --config Release --parallel 6`. All seven suites passed with
`cmake -E chdir build/host ctest -C Release -R '^(diagnostics|trust|apply|configuration|limits|latest|acquisition)_cpp$' --output-on-failure`.
With Python 3.12.10, `python -B scripts/check_references.py` verified 14 PDFs,
`python -B tools/check_register_ledger.py` verified six models and
`python -B tools/test_check_register_ledger.py` passed 31 tests.
The next phase-c slice covers EEPROM safety, protected write denials and the README dump.

## Phase c review results, 2026-11-29

The review started on clean `main` at `69c3571d07d3cde7eef9f1728cda5a84d1af83ed`.
Its parent, subject and two paths matched the preceding slice and commit
request. The wrapper recorded equality with `origin/main` at 01:59:32 Prague
time on November 28. Two independent read-only reviews covered EEPROM safety
and diagnostic behavior. Both finished.

**Dirty evidence after a calibration change.** A dump detected changed CONFIG
and THIGH, then a changed unmanaged OFFSET. The latter correctly invalidated
live settings, but also erased the first dirty reason and affected fields.
`dirtyEvidenceAcrossCalibrationChange` failed on the missing
`READBACK_MISMATCH` before the fix. The shared observation code now preserves
the earlier fault and field mask. Startup and initialization expire, live
trust becomes `UNKNOWN`, and the new offset remains observable. Both an
earlier ambiguous CONFIG write and a mismatch first seen in the dump survive
a short final EEPROM read. Verified recovery clears the fault and keeps
the unmanaged calibration. The interrupted-replay case also preserves
`INCOMPLETE_APPLY` and the three registers already written, including when
OFFSET completes at the deadline. [Evidence handling](../../src/DeviceEvidence.cpp),
[diagnostic regressions](../../test/test_diagnostics.cpp), [apply regression](../../test/test_apply.cpp),
[public contract](../api-contracts.md#register-diagnostics).

**EEPROM safety.** After a complete `0xC000` EEPROM_UL observation, a
one-byte `0x00` response at the same pointer preserves the caller's previous
word and timestamp. The extended `guardObservations` case verifies that
recovery returns `EEPROM_UNSAFE` with zero callbacks after both the short
read and a subsequent complete locked word. The six model maps agree with
the pinned tables. The private transport tests deny all 65,536 payloads for
each write purpose at EEPROM_UL and every mapped shadow. [TMP116 pp. 29–31](../reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=29),
[TMP117 pp. 30–32](../reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=30),
[TMP119 pp. 37–39](../reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=37),
[private write denials](../../test/test_register_transport.cpp).

**README dump.** The illustrative TMP117 words decode to −1 °C for TEMP,
+25 °C and −5 °C for the limits, and +0.5 °C for OFFSET. The ten pointers,
TEMP acknowledgement before CONFIG, and two completed rows on a short CONFIG
match `snapshotPrefixes`. The separate `bindOnlyTranscript` checks four
clockless scalar reads with unknown startup and profile trust and zero writes.
[Full and partial examples](../../README.md#inspect-registers-after-binding).

| Local check on the reviewed changes | Result |
| --- | --- |
| `cmake --build build/host --config Release --parallel 6` and `cmake -E chdir build/host ctest -C Release --output-on-failure` | PASS, all 26 suites. GCC 15.1.0 and CMake/CTest 4.0.1. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py` | PASS, 14 pinned PDFs, six model maps and 31 validator regressions. Python 3.12.10. |
| `python -B scripts/check_promptset.py` and `git diff --check` | PASS. |

Phase c is finished. Phase d owns final acceptance on the wrapper commit,
including the tests-off consumer and public Doxygen, then the report index,
progress row and completion marker. Physical flag-clear timing and TEMP byte
coherence still require fixture evidence. Stage 43 owns the remote CI checkpoint.

## Phase d acceptance

**COMPLETE, 2026-11-29.** Acceptance ran on clean `main` at
`f167229fe1949aa8f80a14a2083da1f1a5f2b65d`. The parent was
`69c3571d07d3cde7eef9f1728cda5a84d1af83ed`. The subject and eight changed
paths matched the phase-c request. The wrapper recorded equality with
`origin/main` at 00:19:52 Prague time.

| Exit criterion | Evidence on the accepted revision |
| --- | --- |
| Bound-only access and family admission | `scalarMap` exercised all 256 pointer bytes on each of six BOM selections. Invalid selectors cost zero callbacks. `bindOnlyTranscript` read ID, CONFIG, TEMP and a shadow in four combined transfers with zero data writes, unknown profile trust and an empty sample cache. The TMP114/TMP118 fixtures stopped at ID, including the TMP114 NACK and complete `0xFFFF` cases. [Diagnostic tests](../../test/test_diagnostics.cpp) |
| Read order, partial output and side effects | Six complete dumps and 60 short reads checked the ten-pointer order, completed prefix and possible flag loss. A conversion injected between TEMP and CONFIG survived a later short read as a single usable ready indication. Diagnostic reads preserved tracked transport health. [Diagnostic tests](../../test/test_diagnostics.cpp), [dump format](../../README.md#inspect-registers-after-binding) |
| Calibration, dirty state and protected writes | A change at `0x07` invalidated prior readiness on the four offset-capable selections. TMP116/N retained verified settings and exposed EEPROM3. A later calibration change preserved the first owned-register fault and affected fields. A short lock read preserved a previously observed unlock. Protected-write refusals ran at the private transport boundary. [Diagnostic tests](../../test/test_diagnostics.cpp), [apply tests](../../test/test_apply.cpp), [write-policy tests](../../test/test_register_transport.cpp) |

| Acceptance check | Result |
| --- | --- |
| `cmake -S . -B build/host -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release`, `cmake --build build/host --config Release --clean-first --parallel 6`, `cmake -E chdir build/host ctest -C Release --output-on-failure` | PASS, 26/26 suites with GCC 15.1.0 and CMake/CTest 4.0.1. |
| `cmake -S examples/native_consumer -B build/p26d-consumer -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE -DCMAKE_DISABLE_FIND_PACKAGE_Git=TRUE`, `cmake --build build/p26d-consumer --config Release --parallel 4`, `build/p26d-consumer/tmp11x_native_consumer.exe` | PASS, fresh tests-off source consumer linked and printed `0.1.0`. |
| One public header per translation unit with `g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude -fsyntax-only -x c++ -`. Public headers through `doxygen -` with `GENERATE_XML=YES` and `WARN_AS_ERROR=YES`. | PASS, 8/8 headers. Doxygen 1.13.2 generated warning-free XML in `build/p26d-docs/xml`. The XML contained both diagnostic methods and the observation and partial-snapshot contracts. |
| `python -B scripts/check_references.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B scripts/check_promptset.py`, `git diff --check` | PASS, 14 pinned PDFs, six model maps, 31 ledger regressions, 55 stages and clean whitespace. Python 3.12.10. |

Stage 27 consumes the [public diagnostics](../../include/TMP11x/TMP11x.h)
and [implementation](../../src/Diagnostics.cpp). Stage 28 owns the busy gate
for active jobs and retained results. Stages 37/38 own CLI rendering and
integration. MCU links, remote CI and physical checks were NOT RUN at this
software checkpoint. Stage 43 owns the first remote CI run. The exact
flag-clear edge and TEMP byte coherence during a conversion remain open.
