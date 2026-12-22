# 44 — Independent silicon, API, safety and consumer audit

**Review COMPLETE · software PASS · library scope PASS · physical qualification PARTIAL.**
The owner also requested a separate [COM3 campaign](../hil/2026-12-22-likal-coils-u2-com3/README.md).
The audit used the resulting records offline. No other board was accessed.

## Inputs and ownership

Input `7ce814843793abc31104c5cc36e91d951fc6bce0` on `main` matched
`origin/main`. The [ordered index](../prompts/README.md) and
[manifest](../prompts/SEQUENCE.json) resolved the full 60 originals
(1–43, 56–61, 66, 67, 69 and 71–78) and their reports at the listed
revisions. Used `git show SHA:PATH` for retired text. Three parallel
readers covered 1–17/31–32, 18–30/56–61 and 33–43/71–78. The lead
covered 66/67/69, cross-checked evidence and integrated the fixes.
Reviewed 54, 55, 62 and 63 and the deferred 64/65/70/79 requirements.

| Consumed handoff | Evidence checked |
|---|---|
| `fault-closure`, `variant-fixtures`, `native-qualification` | [Register ledger](../registers/tmp11x.json), [vectors](../registers/behavior-vectors.json), [tests](../testing.md) and Release discovery. |
| `cli-complete`, `hil-runner`, `hil-runner-images`, `hil-runner-campaigns`, `ready-trace` | [Dispatch](../../examples/common/Tmp11xCli.cpp), [serial admission](../../tools/hil_tmp11x_serial.py), [firmware receipts](../firmware-cli-handoff.md), compiled replies, negative frames, physical logs and READY publications. |
| `feature-ledger`, `chip-feature-audit`, `scope-audit` | [Matrix](../feature-coverage.md#chip-test-map), [75](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/reports/prompt_75.md) and [78](https://github.com/janhavelka/TMP11x/blob/a266b610c42d6cb2be67439881156d24816379ea/docs/reports/prompt_78.md). Input matches the retired 78 checkpoint. |
| `package-qualification`, `audit-42` | [Consumer builds](../testing.md#protected-consumers), real archives, CMake install, CI and [package checker](../../tools/check_package.py). |
| `audit-56-58`, `audit-59-61` | [62](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_62.md) and [63](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/reports/prompt_63.md) against the admission, invalidation, journal, busy, debit, restart and release paths. |

This report produces `final-audit`. The [chip boundary](../prompts/CHIP_SCOPE.md)
and [owner guide](../owner-operations.md) govern future comparisons.
All [twelve retentions](https://github.com/janhavelka/TMP11x/blob/1089a05e606e870254d2ecd0676f3dad80596b63/docs/reports/prompt_76.md#ordered-decisions-for-77)
stand. The core retains tokens, pending history, transfer budgets, passive
accounting and flag/offset provenance. Journal, boot witnesses, reservation,
restoration, finite campaigns and adapter enforcement remain outside the
runtime. Retain the tested friend access, detail budgets and conversion
helpers. The caller chooses settings, route, time, storage, retry, recovery,
alarms and calibration. No product dependency or migration.

Clean read-only comparisons used TMP1x2 `0d5b1ab`, ADS1115 `56179c5`
and LDC1614 `a875dcba` for callback, status and start/poll naming.
TMP11x owns its read kinds, one result slot, masks and budgets. The local
FieldCore-node `09a85c96` caller selects TMP112 through TMP1x2. Remote
HEAD was `0bc7b9e`. No TMP11x integration inferred. MachineCore `7c8ecffef`,
MotorControl-CAN `3144ae71a` and MotorControl-RS `973801ea8` illustrate
application procedures only. No sibling suite ran.

## Findings and retests

All fixes landed in [`b62529f`](https://github.com/janhavelka/TMP11x/commit/b62529f080cd0f4656db17c29209ba3ba8eea0d5).
The lead reproduced the failures, checked source against the pinned parts
and had a second reader challenge the fixes before physical use.

| Reader and reproduction | Resolution and passing regression |
|---|---|
| Safety and silicon · A shutdown image 0620 followed by 0E20 still matched, despite dirty trust. PROGRAM skipped CONFIG. A reload with EE23 released the hold. | `DeviceEvidence`, `PowerOnImage` and `Programming` reject a contradictory one-shot before masking. `programming_cpp` / `oneShotImage`, `oneShotReload` and `reloadWords` cover six models and both reload methods, BUSY, late words, 10 alias, flags, retained history and zero recovery writes. `hil_runner_unit`, `hil_runner_marker`, `hil_runner_budget`, `hil_runner_program_pair` and `hil_runner_owner` reject a forged qualified scan or release. |
| Safety · One changed shadow during a cycle trial passed both verification and restoration. Silicon review also combined transient drift with BUSY, changed AVG across reboot and lost continuity while restoring a failed setter. | `Trial.snapshot` checks even a failed prefix before replay. `hil_runner_trial` checks 24 model/protocol/phase combinations, a missing saved word and combined drift. `hil_runner_campaigns` / `RebootRecoveryTests` separates lost cycle from unrelated drift. A failed operation stays failed, loss blocks restoration and the runner sends no further setter. |
| Consumer · A full S3 RX queue dropped the invalid suffix of a checksummed begin. A later LF led to four data writes on both adapter doubles. An all-zero session source also kept native IDF drawing indefinitely. | Pinned Arduino HWCDC and IDF Serial/JTAG can drop data at capacity. The sole reader checks the drain plus backlog against 448 of 512 bytes before feeding. `cli_parser_cpp` / `saturatedUsbQueueRetiresStream`, `arduino_adapter_cpp` and `idf_adapter_cpp` check stream retirement, zero bus work, 448/449 boundaries and one-draw refusal before bus setup. P4 uses the same session check. S2 and exclusive PROGRAM receive paths stay separate. |
| Silicon · PROGRAM missing from two job lists. SNIS236 p. 4 overstates the TMP117M range. | Corrected the [API inventory](../api-contracts.md) and [conventions](../prompts/CONVENTIONS.md). [Board limits](../board-integration.md) retain SNOSD82D p. 6. ID and traceability words confer no grade or system accuracy. |

The initial local marker rerun caught an obsolete error path after moving
the MOD check. The common validator now identifies one-shot evidence
before marker admission. The unchanged assertion and the full suite pass.

## Evidence by exact model

The [six-column map](../feature-coverage.md#chip-test-map) covers 47 IDs
per BOM selection. The [register](../feature-coverage.md#registers),
[behavior](../feature-coverage.md#behavior-and-integration) and
[exclusion](../feature-coverage.md#exclusions-and-application-responsibilities)
tables give the row-level evidence. Verified all populated columns,
11 traces, three origins, five schedules, 39 ledger conflicts, all 71
device signatures and 73 dispatch entries (61 spellings) against source,
literal assertions and test discovery. A negative case covers a refusal.
It cannot establish the positive operation on a different model.

| BOM | documented | implemented | host-tested | MCU-linked | remote-CI | physically-qualified |
|---|---|---|---|---|---|---|
| TMP116 | SBOS740A, 47 | 22 fields, 12 operations | PASS | shared S2/S3 | PASS | 47 NOT RUN |
| TMP116N | SBOS740A, 47 | 22 fields, 12 operations | PASS | shared S2/S3 | PASS | 47 NOT RUN |
| TMP117 | SNOSD82D, 47 | 24 fields, 11 operations | PASS | shared S2/S3, P4 | PASS | 31 PARTIAL, 16 NOT RUN |
| TMP117M | SNOSD82D, 47 | 24 fields, 11 operations | PASS | shared S2/S3 | PASS | 47 NOT RUN |
| TMP117N | SNOSD82D, 47 | 24 fields, 11 operations | PASS | shared S2/S3 | PASS | 47 NOT RUN |
| TMP119 | SNIS236, 47 | 24 fields, 11 operations | PASS | shared S2/S3 | PASS | 47 NOT RUN |

- **R01–R18, F01–F05 and F19.** Rechecked all 14 PDF hashes.
  Use SBOS740A pp. 4–6, 14–17, 24–31, SNOSD82D pp. 5–7, 15–19,
  25–32 and SNIS236 pp. 6–8, 17–21, 32–39. ID 1116 is exact.
  For 0117 the upper nibble is a revision. The BOM decides the grade.
  Pointer 07 is the third of four shadows on 116/N, where offset
  and addressed reset refuse before I/O. It is OFFSET on 117/M/N
  and 119, with EEPROM3 at 08. Register vectors exercise reserved
  fields, reset domains, pointer holes and excluded TMP114/TMP118.
  An independent six-model callback harness also checked every signed
  word, CONFIG mode and clear mask, all 246 invalid selectors, denied
  operations, retained loss and adopt without a write.
- **F06–F15, F18 and F21.** All 512 steady encodings and 32 timing
  combinations per selection. `configuration_jobs_cpp` /
  `interruptEveryApplyPhase`, `measurement_jobs_cpp` / `interruptedTrigger`,
  `lateOrFailedObservation` and `sharedBusShots` check possible writes,
  cancellation, consumed READY and independent devices. The independent
  probe expired a successful trigger across 32-bit wrap and checked
  dirty state, recovery, negative temperature and single-use evidence.
  `alert_comparator_cpp` and `limits_cpp` separate flags, pin and
  signed threshold order. `adoption_cpp` and `trust_cpp` distinguish
  ownership from live values. Recovery replays the full owned profile.
- **X01–X04.** `register_transport_cpp`, `programming_cpp`, `scratch_cpp`,
  `general_call_cpp` and `alert_response_cpp` test forbidden frames,
  busy/lock gates, paired charges, interrupted history, alias invalidation
  and aggregate ACK uncertainty. Zero-traffic refusal differs from a
  failed callback. The ARA diagrams (pp. 15/16/18) and prose
  (pp. 21/22/24) disagree. Preserve unknown flag effects. Keep the
  116 load/BUSY conflict, unknown EEPROM mapping details, unproven
  relock by zero, no maximum program duration, unverified unlocked
  CONFIG effects and shutdown-only defaults policy.
- **F16/F17/F20 and X05–X08.** Electrical/thermal integration, other
  device families, unsupported transports and application policy retain
  their [explicit boundaries](../feature-coverage.md#exclusions-and-application-responsibilities).
  No simulator proves byte latching, exact restart, atomic profile
  replacement, physical conversion phase, comparator/calibration
  ordering, thermal response or full-range accuracy.

## Reproduction and integration

Windows x64, CMake 4.0.1, Ninja 1.12.1, MinGW GCC 15.1.0, C++17 Release,
Python 3.12.10, Doxygen 1.13.2, managed PlatformIO 6.2.0. Use a fresh
work directory for the moved prefix. Paths below are relative to the checkout.

```powershell
cmake -S . -G Ninja -B build/44full -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/44full --config Release --parallel 7
ctest --test-dir build/44full -C Release -N
ctest --test-dir build/44full -C Release -j 5 --output-on-failure --no-tests=error
ctest --test-dir build/44full -C Release -R '^hil_runner_campaigns$' --no-tests=error --output-on-failure
python -B scripts/check_references.py
python -B tools/check_register_ledger.py
python -B tools/test_check_register_ledger.py
python -B scripts/check_promptset.py
scripts/pio.cmd pkg pack . --output build/44/TMP11x.tar.gz
python -B tools/check_package.py --archive build/44/TMP11x.tar.gz --generator Ninja --work-dir build/44/moved
git archive -o build/44/src.zip b62529f
python -B -m zipfile -e build/44/src.zip build/44/src
compote component pack --name tmp11x --project-dir build/44/src --dest-dir idfpack
git diff --check
git diff --cached --check
```

90/90 PASS locally, including golden CLI bytes, allocation, API, ledger,
Doxygen and external clients. The final restoration reporting correction
also passed the focused campaign rerun. Reference hashes 14/14 and
ledger regressions 35/35. Ran all 47 `scripts/test_check_promptset.py`
cases in three disjoint groups. Separate GCC UBSan trap run on 35 core/shared
tests and independent checks of the corrected paths passed. ASan NOT RUN.

PlatformIO archive SHA-256
`f7e81792c6dbcc987ad121121f2fe4e1f2fa920717f6330f38eea53dc5073d0c`,
51 byte-matched source files. Component pack has the same 51 paths,
equivalent generated YAML and line-ending differences in LICENSE and
Apply.h. Seven source/extracted/installed executions include the minimal
consumer, guarded public routes and two-route owner. The Release consumer
rejected a deliberately wrong temperature. GNU `nm -C -g --defined-only`
found the same 195 T symbols, 14 installed files and unchanged host DLL
set as 78. GNU `size` text for minimal, public routes and shared owner
changed from 115988/163856/187812 to 116148/164112/187988 bytes with
the additional validation. Data and BSS unchanged.

Build [the paired and unpaired example](../testing.md#protected-consumers)
with `cmake -S examples/shared_bus -G Ninja -B build/44/shared-ON
-DCMAKE_BUILD_TYPE=Release -DTMP11X_USE_INSTALLED=ON
"-DCMAKE_PREFIX_PATH=$((Resolve-Path 'build/44/moved/moved prefix').Path)"
-DTMP11X_WITH_TMP1X2=ON -DBUILD_TESTING=ON`. The paired run used
`-DFETCHCONTENT_SOURCE_DIR_TMP1X2=` with the absolute pinned copy under
`build/p58/TMP1x2`. Use `cmake --build build/44/shared-ON --parallel 4`,
`build/44/shared-ON/tmp11x_shared_bus_consumer.exe` then
`ctest --test-dir build/44/shared-ON --no-tests=error --output-on-failure`.
Repeat in `shared-OFF` with the peer disabled for the standalone executable.
Both passed and `shared_bus_peer_cpp` passed. For the local S3 link copy
`examples/arduino_package` to `build/44/sketch`, replace just the copied
dependency URL with `file://C:/.../build/44/TMP11x.tar.gz` and run
`scripts/pio.cmd run -d build/44/sketch -e esp32s3dev -j 5`. The initial
three-slash URI failed Windows resolution. The corrected archive installed
as TMP11x 1.0.0 and linked. CI separately uses the pinned Git sketch.

## Checkpoint and image chain

Rechecked terminal job counts and failed steps in the historical chains.
The stage 43 failures (47451653519 and 47454966567) preceded [208715c](https://github.com/janhavelka/TMP11x/actions/runs/47456044520).
Stage 61's Clang failure (49790224453) preceded [6f5cdda](https://github.com/janhavelka/TMP11x/actions/runs/50267059420)
and [2b07501](https://github.com/janhavelka/TMP11x/actions/runs/50268863234). Stage 63's two host failures
(50741905933, scratch capabilities) preceded [e4b5a78](https://github.com/janhavelka/TMP11x/actions/runs/50742544598).
Also checked [47de01b](https://github.com/janhavelka/TMP11x/actions/runs/48647021973) for stage 69 and the
[75 repair](https://github.com/janhavelka/TMP11x/actions/runs/51045224765) after 51042752554,
[78 input](https://github.com/janhavelka/TMP11x/actions/runs/51054228161) and [44 input](https://github.com/janhavelka/TMP11x/actions/runs/51056749216).
Each linked run finished 8/8. Earlier successes apply to those revisions only.

The code and image inventory pushes ran CI automatically. Verified the workflow HEAD, terminal
conclusions, host test names, package result and embedded firmware revisions.

| Revision | CI and logs |
|---|---|
| `b62529f080cd0f4656db17c29209ba3ba8eea0d5` | [8/8](https://github.com/janhavelka/TMP11x/actions/runs/51073050637) · [GCC 13.3](https://github.com/janhavelka/TMP11x/actions/runs/51073050637/job/157698421675) and [Clang 18.1](https://github.com/janhavelka/TMP11x/actions/runs/51073050637/job/157698420592) each 90/90, [package](https://github.com/janhavelka/TMP11x/actions/runs/51073050637/job/157698421365), Arduino [S2](https://github.com/janhavelka/TMP11x/actions/runs/51073050637/job/157698421525) / [S3](https://github.com/janhavelka/TMP11x/actions/runs/51073050637/job/157698421513), IDF [S2](https://github.com/janhavelka/TMP11x/actions/runs/51073050637/job/157698421305) / [S3](https://github.com/janhavelka/TMP11x/actions/runs/51073050637/job/157698421254) / [P4](https://github.com/janhavelka/TMP11x/actions/runs/51073050637/job/157698421704) PASS |
| `d4868aa487ae239a1f2be788764f526355000500` | [8/8](https://github.com/janhavelka/TMP11x/actions/runs/51074949389) · selected receipts and inventory regression. Same 90/90 twice, package, 30 links and 16 complete flash sets PASS. |

- Ubuntu Release used CMake 4.0.2, Python 3.12.10, Doxygen 1.13.2,
  PlatformIO 6.2.0 and fatal UBSan on GCC. Arduino linked 3 S2 and 10 S3
  images. Native ESP-IDF 5.5.5 linked 3 S2, 11 S3 and 3 P4 applications
  (default, direct and paired). All five firmware archives from the fix
  passed download hashes, ELF/BIN checks and source attribution.
  [Image selection](../firmware-cli-handoff.md#reviewed-v2-applications)
  binds 25 v2 receipts and 16 S3 flash sets to `b62529f`. Preserved
  52 legacy v1 entries. `FirmwareImageTests.test_reviewed_v2_inventory`
  first rejected stale inputs, then passed with the six focused suites.
  The second build has different embedded revision bytes and was not
  substituted. Retain the five ZIPs, images and run records under
  `../_archive/TMP11x-44-b62529f/`.
- Independent inspection checked 120 files and 64 image admission cases.
  Lead replayed `tools/check_fixture_flash.py` and
  `tools/hil_tmp11x_runner.py dry-run` with actual archived inputs.
  Of 60 ordinary combinations, 24 admitted and 36 refused. Separate
  extended selection checks yielded 29 admits and 57 refusals.
  Four fake PROGRAM and PROGRAM-reset pairs reached CLEAN generation 7,
  with 133/135 frames and 66 reads plus eight writes per restoration.
  No physical program or evidence of endurance follows.
- Local and staged diff checks, `git push origin main`,
  `git rev-list --left-right --count 'HEAD...@{u}'` (0/0) and
  `git ls-remote origin refs/heads/main` matched each software checkpoint.
  The retirement permalink identifies this report's commit.

## Physical disposition

- Rehashed three historical December 10 COM18 manifests and 23 for COM3
  in the December 21–22 capture set. The [December 5 and 7 gate](prompt_40.md#per-model-rows)
  covers a single confirmed TMP117 DRV. [41](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_41.md)
  and [54](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_54.md)
  preserve the v1 endurance and restoration limits. COM18 `093250`
  remains unverified. `093338` stopped before writing.
- The [December 21 session](../hil/2026-12-21-likal-coils-u2-com3/README.md)
  includes the failed boot-counter gate and 28,801 successful TEMP reads.
  The v1 IDF 400 kHz primary at `47de01b` reached 799 µs against
  500 µs. Zero of 20 repetitions admitted. Neither the watch nor a
  later image proves the missing timing or freshness.
- [December 22 COM3](../hil/2026-12-22-likal-coils-u2-com3/README.md)
  covers all twelve manual selections and additional authorized tests.
  53 runs yielded 37 PASS, 15 INCONCLUSIVE and one FAIL. The corrected
  firmware recorded 32 PASS and 14 INCONCLUSIVE. The earlier failed
  observation required a new MCU boot after adoption. It made no data
  write. Both frameworks
  at both rates passed the read-only and reversible functional gates.
  Warm adoption and retained TEMP add partial F21/X04 evidence.
  Stress included 903 watch reads, 93 READY samples and 122 fresh
  managed one-shots. The trace schedule gate remains open.
- Recomputed manifest and raw hashes, frame checksums and transfer
  deltas. A second reader independently checked 23 archives, including
  all 28 trial readbacks at 400 kHz. All 22 current writing
  runs verified sensor restoration. The original 4 MiB controller image
  passed separate verification after restoration. Flags and phase cannot be restored.
  No complete stage 64 or 79 record. No 65 audit. No physical
  nonvolatile, scratch, general call or ARA execution.

## Outstanding obligations in priority order

1. **COM18 hold.** Keep writes blocked. Require a separately authorized
   zero-write boot and a live comparison against the archived preimage
   before any new work on that unit.
2. **34–36 and 40.** Independently bound callbacks and observe terminal
   quiescence after faults, S3 saturation and the first busy-bus clear
   waveform. Require actual P4 and additional exact-part fixtures, straps,
   routed bus, power-up and read-only alerts. No extrapolation across grades.
3. **70 and 79.** Identify the read-duration cause before the frozen
   primary retest. Keep the 41-bracket, clock and spacing checks, loss
   analysis and abort cases. Measure pin behavior, concurrent TEMP
   coherence, offset ordering and saturation with controlled stimuli.
   Electrical margins and system accuracy need a reference and uncertainty.
4. **64 then 65.** Follow the [case dispositions](../hil/2026-12-22-likal-coils-u2-com3/README.md#unperformed-cases).
   Require witnessed power, quiescent shutdown where applicable, separate
   action grants, suitable participants, debits and restoration. Audit
   actual evidence before changing any refusal or vendor unknown.
5. **Maintenance.** Recheck affected vectors, host and installed
   consumers, images and [physical inputs](../prompts/HANDOFFS.md#physical-retests)
   after a relevant change. Stage 68, release preparation and tagging
   were outside this request. Keep the overall result PARTIAL.
