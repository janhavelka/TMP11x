# Stage 60 — EEPROM programming and power-on defaults

**COMPLETE, 2026-12-14.** Read-only image capture, selected-field
comparison, the host EEPROM fixture, guarded scratch writes, cooperative
and blocking programming and session recovery are checked on all
six models, including simulated MCU restart and subsequent adoption without writes.
No physical commands or deliberate CI dispatch.

## Inputs

Started from `4d97348dc518406221d3ac493459e1ad5ad677be` on main. The
stage 59 closure subject and five documentation paths matched the request
over `d65e88327057b97f46f3d6d056c196c99a3eaab8`. The wrapper recorded
the documentation pass and commit at 04:03:14 and equality with origin/main
at 04:03:17 Prague time. No deferred changes. The wrapper owns the new
commit, native checks and synchronization.

| Consumed artifact | Verified sources |
| --- | --- |
| `bus-commands` | [Stage 59 acceptance](prompt_59.md#clean-source-acceptance), `src/GeneralCall.cpp`, `src/DeviceEvidence.cpp`, `test/test_general_call.cpp`. Foreign unlock and programming vetoes apply independently. |
| `readonly-eeprom` | [Archived stage 24](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_24.md), `src/Diagnostics.cpp`, `src/CommandTable.cpp`, `src/RegisterTransport.cpp` and `test/test_eeprom.cpp`. Preserve the one-based shadow map and ordinary write denials. |
| `device-reset` | [Archived stage 25](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_25.md), `src/Reset.cpp`, `test/test_reset.cpp` and reset outcome tests. Keep the 2 ms addressed wait separate from startup. |
| `adopt-api` | `src/Apply.cpp`, `src/Operations.cpp`, `src/TMP11x.cpp`, `test/test_adoption.cpp`. Reuse owner reload evidence. Image capture leaves the desired profile and initialization unchanged. |
| `full-feature-contract` | [Stage 56](prompt_56.md), [commissioning policy](../eeprom-and-reset-policy.md#commissioning-and-power-on-defaults), `docs/registers/tmp11x.json`, `include/TMP11x/Config.h` and `src/Acquisition.cpp`. Preserve ordinary EUN refusals. At entry all ledger write records were planned. |
| `variant-fixtures`, `register-fake` | `test/support/FakeTmp11xDevice.{h,cpp}`, `test/test_register_transport.cpp` and `test/test_value_types.cpp`. The existing fake rejects unlock and data writes and can model an externally supplied reload. |

Read-only peers matched their local tracking references with no reported
changes. TMP1x2 `0d5b1ab0858db48cb7ce5210097498e2b95461ca`
(`include/TMP1x2/Config.h`) supports the bounded callback convention.
24Cxx `104dd7e3cd680a298f1118130307446060bab8ff`
(`docs/integration.md`) separates pointer reads and write-cycle policy.
Its chunked writes and current-address reads do not fit this protocol.
No peer code copied. Network Git belongs to the wrapper.

## Pinned TI audit

Checked the [manifest](../reference/manifest.json) originals with PyMuPDF.
The page columns cover TMP116/N, TMP117/M/N and TMP119 respectively.

| Finding | SBOS740A | SNOSD82D | SNIS236 |
| --- | --- | --- | --- |
| Programming takes 7 ms typical with no stated maximum. Retention is 10 years minimum. Endurance is 1,000 writes minimum, 50,000 typical, with scope unspecified. Keep whole-device accounting. | 6 | 7 | 8 |
| Reads can succeed during reload. TMP116 contradicts itself on BUSY and ignores all writes during load. The others name CONFIG and limits. Require independent FIRST_ACK timing. Unlock only in shutdown, wait after each program, check BUSY, then reload and verify. No evidence permits a continuous-start CONFIG write while unlocked. | 17–18, 26, 29 | 18–19, 27, 30 | 20–21, 34, 37 |
| CONFIG bits 10 through 2 persist. Protect every mapped data word despite inconsistent reset and ID prose. The maps put EEPROM3 at 07 on TMP116/N, OFFSET at 07 on the others, despite their four-word overview. TEMP and addressed reset do not prove reload. | 24–31 | 25–32 | 32–39 |

## Image implementation

[PowerOnImage.cpp](../../src/PowerOnImage.cpp) requires a clock and
`SAME_TARGET_UNCHANGED` on an uninitialized binding. The owner witnesses
the reload and excludes alias writes and replacement. The tracked sequence
is ID, missing startup wait, then hex pointers 04, 01, 02, 03, 05, 06,
07 and 08. Each gets one read. EUN, BUSY or a late or incomplete scan
prevents qualification. CONFIG effects survive failure.

The binding owns its qualified copy independently of the caller's
`RegisterSnapshot`. [Comparison](../api-contracts.md#power-on-image)
uses a `SettingsField` mask and returns the matching subset without a
clock or bus callback. Supported OFFSET requires an engaged value.
`src/ModelDescriptor.h` supplies the stored mask 0x07FC and traceability
masks 0x01E0 and 0x0160. Hardware capability does not enable writes.

An independent read-only review found that reset preflight could see a
changed compatible revision and fail before reset, leaving a stale image.
Reproduced after two reads (3117 to 1117, then guard failure) with OK
instead of RESULT_NOT_AVAILABLE in `build/p60/image-before.log`.
Tracked ID checks now share `DeviceEvidence::identify` and revoke the image
even on late completion. The [regression](../../test/test_power_on_image.cpp)
also checks unchanged IDs. This review covered capture and eligibility only.

## Image checks

Edited tree over the input SHA. MinGW GCC 15.1.0, CMake 4.0.1, Python
3.12.10 and Doxygen 1.13.2. The managed launcher selected PlatformIO 6.2.0
at `C:\pio\penv\Scripts\pio.exe`.

```powershell
New-Item -ItemType Directory -Force build/p60 | Out-Null
cmake -S . -B build/p60/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error" *> build/p60/image-configure.log
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_power_on_image_test tmp11x_value_types_test tmp11x_header_checks tmp11x_eeprom_test tmp11x_diagnostics_test tmp11x_general_call_test tmp11x_reset_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_apply_test tmp11x_adoption_test tmp11x_register_transport_test tmp11x_trigger_test tmp11x_acquisition_test tmp11x_job_lifecycle_test tmp11x_trust_test *> build/p60/image-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(power_on_image|value_types|eeprom|diagnostics|general_call|reset|unverified_reset|reset_outcomes|apply|adoption|register_transport|trigger|acquisition|job_lifecycle|trust)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error *> build/p60/image-tests.log
python scripts/check_references.py
python -B scripts/check_promptset.py
git diff --check HEAD
.\scripts\pio.cmd --version
```

**PASS.** Header isolation built with warnings as errors. All 18 focused
Release UBSan trap tests passed, including public Doxygen, ledger checks,
the ordinary protected-frame denials and the new six-model suite. The suite
checks the startup interval across wrap, all nine positions for short and
late callbacks, both CONFIG clear masks, sticky EUN, busy refusal, partial
field matches, loss of eligibility on attempted writes (including a cancelled
job), pre-START refusal and the revision regression. All 14 pinned hashes,
the 70-stage promptset and whitespace checks passed. Full native and firmware
acceptance on these changes remain pending.

## EEPROM fixture checkpoint

The image commit `4077bd4f4ba45b53da28a8838141e9675607f226` matched
the requested subject and 27 paths over the input SHA. The wrapper's
`local-checks/20261214-042411-native-60728/receipt.json` passed 54/54
native tests on those edits before commit. The run log records the commit
at 04:25:50 and main equal to origin/main at 04:25:53 Prague time.
No deferred changes. This commit is the fixture baseline.

[FakeTmp11xDevice](../../test/support/FakeTmp11xDevice.cpp) now shares
one seeded cell bank between physical aliases, power-on and general-call
reload. Separate opt-in gates check a single locked shadow write or
programming of a selected set of locations. The latter requires a guarded
shutdown, BUSY-clear MOD=01 verification, fresh guard, exact unlock and
unlocked idle readback. A lost EUN or failed transfer stops further writes.
The [fixture controls](../testing.md) distinguish the simulated chip's
accepted programs from the owner's conservative budget for possible writes.

The [six-model suite](../../test/test_eeprom_fixture.cpp) drives literal
frames without a production write API. It programs all seven locations and
a subset, rejects unselected and repeated writes, varies BUSY and startup,
checks ignored writes and shows that scratch disappears on reload. It
injects pre-START refusal and lost acknowledgements with and without
physical effects. For each model and location, interruption covers old,
new and unknown cells with EUN clear or set. A supplied unknown readback
remains marked across power-on. Another case cuts power after unlock.
An alias uses the driver's reset veto during BUSY and reads the image
after a simulated broadcast. Driver deadlines, outcome reporting and
session ownership still need production tests.

An independent read-only fixture review found that a later BUSY CONFIG
could leave earlier shutdown verification valid and that an unseeded
scratch scenario lacked the original cells for reload. Reproduced both in
`interruptedVerification` before fixing them (`build/p60/fixture-review-before.log`
and `build/p60/fixture-scratch-before.log`). BUSY now requires a renewed
guard and fresh CONFIG verification. Both gates require seeded cells.
Independent review of the production session state machine remains open.

## Fixture checks

Edited tree over `4077bd4`, same MinGW profile as the image checks.

```powershell
cmake -S . -B build/p60/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error" *> build/p60/fixture-configure.log
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_eeprom_fixture_test tmp11x_power_on_image_test tmp11x_register_transport_test tmp11x_general_call_test tmp11x_alert_response_test tmp11x_reset_test tmp11x_reset_outcomes_test tmp11x_unverified_reset_test tmp11x_eeprom_test tmp11x_diagnostics_test tmp11x_sync_api_test tmp11x_acquisition_test tmp11x_trigger_test tmp11x_apply_test tmp11x_adoption_test tmp11x_configuration_jobs_test tmp11x_job_lifecycle_test tmp11x_measurement_jobs_test tmp11x_trust_test tmp11x_alert_comparator_test tmp11x_shared_bus_test tmp11x_cli_operations_test *> build/p60/nvm-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(eeprom_fixture|power_on_image|register_transport|general_call|alert_response|reset|reset_outcomes|unverified_reset|eeprom|diagnostics|sync_api|acquisition|trigger|apply|adoption|configuration_jobs|job_lifecycle|measurement_jobs|trust|alert_comparator|shared_bus|cli_operations)_cpp$|^(register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error *> build/p60/nvm-tests.log
python -B scripts/check_references.py
.\scripts\pio.cmd --version
python -B scripts/check_promptset.py
git diff --check HEAD
```

**PASS.** Reconfigured for the new CTest target. All 24 focused Release
UBSan trap tests passed with C++17 and warnings as errors. They include
the unchanged ordinary-route denials and injected protected frames, image
and reset checks, shared bus, CLI operations and both ledger suites.
All 14 pinned hashes, the promptset and whitespace checks passed.
Managed PlatformIO reported 6.2.0. The next checkpoint records the
wrapper's native result on these edits.

## Locked scratch checkpoint

The fixture commit `57ae880c0c357ea80802ed28f85e3c6c01dfec89` matched
the requested subject and nine paths over `4077bd4`. Wrapper receipt
`local-checks/20261214-043649-native-25448/receipt.json` passed 55/55
native tests before commit. The run log records the commit at 04:38:25
and main equal to origin/main at 04:38:28 Prague time. No deferred changes.
The read-only peers still matched the revisions above. Rechecked the
locked-write, scratch and unique-ID prose on SBOS740A pp.17,29–31,
SNOSD82D pp.18,30–32 and SNIS236 pp.20,37–39 against the pinned PDFs.

[`writeEepromScratch`](../../src/Scratch.cpp) uses one tracked budget
under continuous exclusive ownership. A free binding needs the dedicated
callback, clock, mapped one-based index and explicit traceability-loss
acknowledgement. After compatible ID and startup, the shared shadow reader
in `src/Diagnostics.cpp` captures the raw prefix for the caller. The final
guard must be timely, locked and idle. Scratch stops on BUSY. No retries,
automatic reload, CONFIG or TEMP reads. A possible write invalidates image
comparison. Even an ambiguous TMP116/N EEPROM3 write leaves the managed
profile alone. A proven pre-START refusal costs no target attempt.

The private `LOCKED_SCRATCH` purpose in `src/RegisterTransport.cpp` uses
only `Config::i2cScratchWrite`. The [adapter permission](../board-integration.md#optional-bus-frames)
defaults off. Wire, native IDF and shared bus check the controller enable,
bound address, frame and model. All ten `locked-scratch` entries across
the three [ledger profiles](../registers/tmp11x.json) are enforced.
Session entries stay planned and ordinary policy is unchanged.

An independent read-only scratch review identified stale startup proof
when `probe()` observed a new compatible revision before scratch. Reproduced
with a TMP117 image at `2117` followed by a probe at `3117` in
`build/p60/scratch-revision-before.log`. Diagnostic and tracked identity
reads now share `DeviceEvidence::observeIdentity` and discard live evidence
on revision changes, including late arrivals. The [regression](../../test/test_scratch.cpp)
checks both paths and renewed startup before the first original word.
Scratch itself stops if its ID read detects the change. Matching bits cannot
prove physical continuity. Production session review remains outstanding.

## Scratch checks

Edited tree over `57ae880`, same Release MinGW UBSan trap profile.

```powershell
cmake -S . -B build/p60/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error" *> build/p60/scratch-configure.log
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_header_checks tmp11x_scratch_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_register_transport_test tmp11x_eeprom_fixture_test tmp11x_eeprom_test tmp11x_power_on_image_test tmp11x_diagnostics_test tmp11x_binding_test tmp11x_value_types_test tmp11x_sync_api_test tmp11x_job_lifecycle_test tmp11x_general_call_test tmp11x_reset_test tmp11x_apply_test tmp11x_trust_test tmp11x_adoption_test tmp11x_cli_operations_test tmp11x_configuration_jobs_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_acquisition_test tmp11x_measurement_jobs_test tmp11x_health_test tmp11x_cli_parser_test tmp11x_alert_response_test *> build/p60/scratch-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(scratch|arduino_adapter|idf_adapter|shared_bus|register_transport|eeprom_fixture|eeprom|power_on_image|diagnostics|binding|value_types|sync_api|job_lifecycle|general_call|reset|apply|trust|adoption|cli_operations|configuration_jobs|unverified_reset|reset_outcomes|acquisition|measurement_jobs|health|cli_parser|alert_response)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error *> build/p60/scratch-tests.log
python -B scripts/check_references.py
.\scripts\pio.cmd --version
python -B tools/check_register_ledger.py
python -B tools/test_check_register_ledger.py *> build/p60/scratch-ledger.log
python -B scripts/test_check_promptset.py *> build/p60/scratch-promptset.log
python -B scripts/check_promptset.py
git diff --check HEAD
```

**PASS.** Header isolation and 30/30 focused CTests including public Doxygen,
ordinary protected-frame denials, diagnostic and tracked identity, reset,
job, shared-bus and CLI regressions. All six models cover every mapped word,
startup across wrap, mismatch, short and late reads, expiry after the guard,
late ACK, ambiguous transfer, refusal, zero simulated program cycles and
reload. The adapter suites check all 16 enable combinations, every pointer
and the routed public call. During test development, full initialization
exceeded the scratch test's 30 ms synthetic budget at tick 31. The managed
profile case now uses the normal 1000 ms budget for replay. Separate tests
retain short deadlines. Ledger validation and 35 regressions, promptset
validation and 40 regressions, 14 pinned hashes and whitespace passed.
Managed PlatformIO reported 6.2.0. The wrapper owns native checks, commit
and synchronization for these edits.

## Locked programming preparation

Verified the 39 paths and subject of `commit_20261214-043830.json` against
`a9b78cc75fb5307ecc657e3a133857e77ca67901` over `57ae880`. The wrapper
passed 56/56 native tests on the scratch edits before committing them
(`local-checks/20261214-045359-native-32068/receipt.json`). The run log
records the commit at 04:55:40 and equality with origin/main at 04:55:43
Prague time. No deferred changes. Both read-only peers stayed at the
revisions above. Rechecked shutdown, programming, map and guard evidence
on SBOS740A pp.6,13,17–18,24,26,29, SNOSD82D pp.7,14,18–19,25,27,30
and SNIS236 pp.8,17,20–21,32,34,37.

[ProgramSteps](../../src/Programming.cpp) admits a private cooperative
preparation job. The free slot takes a copy of the encoded selection,
including explicit zero data words. The public image comparison shares
the settings mapping and stored masks. Data selection uses the model's
ordered shadows and requires explicit traceability-loss acknowledgement.
OFFSET needs an engaged target and supporting model. CONFIG selection
requires shutdown start. Admission, cancellation and result consumption
use the existing bus-silent lifecycle.

After any pending addressed-reset delay the job checks ID, establishes
missing startup proof and captures all original shadows for data requests.
It requires a fresh locked, idle guard before comparison. Equal selections
finish without a write. Missing evidence leaves the whole selection due.
Otherwise the only write is volatile shutdown. It uses the bound profile
with ALERT because the live limit pair may be unknown. It preserves desired
settings. Possible dispatch dirties CONFIG and invalidates live readiness,
shot and pin evidence. A proven refusal before START preserves trust.
A BUSY CONFIG requires a paced guard and another CONFIG observation.
Verification requires BUSY clear, MOD=01 and stable fields matching the
shutdown word. A final timely locked and idle guard ends preparation.

The private job has no public start or CLI command. Its success covers
preparation only. A returned plan grants no access to unlock. The next
implementation must keep the slot and exclusive ownership across the
final guard and unlock. The transport and adapters still refuse session
writes. Their ledger records remain planned.

### Independent preflight review

A fresh read-only review found that an original shadow contradicting
a qualified image could revoke the image while leaving startup proof
intact. Reproduced on both paths with unchanged DEVICE_ID. The job
completed after nine callbacks and scratch also failed the refusal test
(`build/p60/preflight-red-tests.log`). The shared
[original reader](../../src/DeviceEvidence.cpp) now retains the raw prefix
and conflicting pointer, clears live evidence and stops before either
write. Expiry still wins on a late observation. Both regressions passed
(`build/p60/preflight-fixed-tests.log`). This review covered locked
preparation. The complete production session needs independent review.

## Preparation checks

Edited tree over `a9b78cc`, same Release MinGW profile as the image checks.

```powershell
cmake -S . -B build/p60/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error" *> build/p60/preflight-configure.log
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_header_checks tmp11x_cli_fixture tmp11x_programming_test tmp11x_power_on_image_test tmp11x_scratch_test tmp11x_eeprom_fixture_test tmp11x_eeprom_test tmp11x_register_transport_test tmp11x_diagnostics_test tmp11x_binding_test tmp11x_value_types_test tmp11x_sync_api_test tmp11x_job_lifecycle_test tmp11x_configuration_jobs_test tmp11x_measurement_jobs_test tmp11x_adoption_test tmp11x_apply_test tmp11x_trust_test tmp11x_acquisition_test tmp11x_trigger_test tmp11x_health_test tmp11x_reset_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_general_call_test tmp11x_alert_response_test tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test tmp11x_shared_bus_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test *> build/p60/preflight-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(programming|power_on_image|scratch|eeprom_fixture|eeprom|register_transport|diagnostics|binding|value_types|sync_api|job_lifecycle|configuration_jobs|measurement_jobs|adoption|apply|trust|acquisition|trigger|health|reset|unverified_reset|reset_outcomes|general_call|alert_response|cli_parser|cli_operations|cli_trace|shared_bus|arduino_adapter|idf_adapter)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions|cli_golden)$' --output-on-failure --no-tests=error *> build/p60/preflight-tests.log
python -B scripts/check_references.py; if($LASTEXITCODE){exit 1}
.\scripts\pio.cmd --version; if($LASTEXITCODE){exit 1}
python -B tools/check_register_ledger.py; if($LASTEXITCODE){exit 1}
python -B scripts/check_promptset.py; if($LASTEXITCODE){exit 1}
git diff --check HEAD; if($LASTEXITCODE){exit 1}
foreach($file in 'src/Programming.h','src/Programming.cpp','test/test_programming.cpp') {
  git diff --no-index --check -- /dev/null $file
  if ($LASTEXITCODE -ne 1) {throw "Unexpected whitespace result for $file, exit $LASTEXITCODE"}
}
```

**PASS.** Header isolation and 34/34 focused UBSan trap checks passed,
including public Doxygen, ordinary transport refusal, ledger regressions,
the adapter suites and CLI golden output. The first focused target list
omitted the executable needed by `cli_golden`. The log
`build/p60/preflight-missing-fixture.log` records WinError 2.
Adding `tmp11x_cli_fixture` to the build above fixed the invocation.
Reference hashes, managed PlatformIO 6.2.0, ledger, promptset and whitespace
checks passed. The wrapper owns the new native receipt, commit and sync.

[Six-model literal traces](../../test/test_programming.cpp) check full,
partial and equal plans, image loss after volatile writes, startup across
clock wrap, addressed-reset delay on supported models, replacement, sticky
EUN, short reads, BUSY renewal, expiry at each shutdown boundary and
cancellation. From verified continuous operation a THIGH-only request
checks successful, ambiguous and refused shutdown dispatch. Every trace
keeps the NVM cycle counters at zero.

## Private programming through idle

Verified the subject and 24 paths of `commit_20261214-045545.json`
against `268aa52d2a0d85e94732c78a37e88d7d99c17c4c` over `a9b78cc`.
The wrapper passed 57/57 native tests on the preparation edits before
commit (`local-checks/20261214-051001-native-66648/receipt.json`).
The run log records the commit at 05:11:36 and main equal to origin/main
at 05:11:39 Prague time. No deferred changes. Both read-only peers
matched their original revisions and local tracking references. Rechecked
the callback and independent write-cycle ownership conventions and the
pinned programming flows, timings and maps on SBOS740A pp.6,17-18,24-31,
SNOSD82D pp.7,18-19,25-32 and SNIS236 pp.8,20-21,32-39.

[ProgramSteps](../../src/Programming.cpp) now retains the original slot
from admission through the last idle read. Only an active dispatch with
the matching token and selected frame can invoke `i2cSessionWrite`.
A locked shutdown and renewed guard precede `04 80 00`. The job reads
`04` for unlocked idle before the first location and after each program.
Every possible location write costs one cycle. The first check waits
7 ms plus tick rounding. Further BUSY polls wait 1 ms plus rounding.
Lost EUN stops the sequence. No retries, relock or implicit broadcast.

[Session evidence](../api-contracts.md#commissioning-job-evidence) survives
the job slot, invalidation and rebind. A possible unlock without a
location write still supplies a completion tick. A proven pre-START
refusal preserves any previous possible-write tick. The private timed
idle check uses the stage 59 alias helper and waits from entry to handle
clock replacement. A BUSY deadline or ambiguous location write keeps the
general-call veto after later idle proof. A successful broadcast leaves
individual verification outstanding. Alias enumeration, physical target
continuity and excluding competing writers remain owner responsibilities.

The [adapter gates](../board-integration.md#optional-bus-frames) default
off. Wire, native IDF and shared bus check the controller permission,
address, model, length and payload. The [ledger](../registers/tmp11x.json)
enforces three unlock and 21 location records alongside the ten scratch
records. Ordinary policies are unchanged. Stage 61 owns CLI exposure.

### Review and regressions

Two fresh read-only reviews challenged the state machine and write
permissions over `268aa52`. Reproduced all four findings before fixing
them. The logs below are under `build/p60/`.

| Reproduction | Correction and regression |
| --- | --- |
| `session-review-alias-tests.log` qualified interrupted TMP117 ID 2117 using an alias that probed 3117. | `DeviceEvidence::checkSessionTarget` checks the original binding and known alias IDs before idle qualification or segment reset. `aliasConflict` exercises both paths. |
| `session-review-clock-tests.log` charged a BUSY timeout when the final idle read finished at tick 12 and publication expired at 13. | `latePublication` preserves logical expiry and timely completion separately. Only an outstanding wait for idle creates the timeout veto. |
| The same log shows direct Wire unlock on an unselected model. | `RegisterPolicy.h` requires the model's protected register class on unlock. Each adapter exercises the invalid template selection before controller or mux access. |
| `session-review-purpose-tests.log` reached the ordinary callback with a LIMIT purpose inside the unlocked window. | A tracked transport now keeps the owner beyond active polls. It rejects ordinary and scratch purposes throughout a session. `tokenBoundary` also rejects stale tokens, wrong words and dispatch outside a granted step. |

Additional deadline tests showed that expiry at unlock alone caused
a permanent veto (`session-review-unlock-expiry-tests.log`). Timed idle
can now qualify that interruption. Observed BUSY that never clears before
expiry still requires a power cycle. A direct rebind also inherited a
session grant (`session-review-rebind-tests.log`). Clearing all idle grants
broke the existing two-target foreign unlock test in
`session-segment-tests.log`. Rebinding now renews the session address
only. The existing foreign-address test and new session test both pass.

### Session checks

Edited tree over `268aa52`. Reused the Release UBSan trap build and tools
from the image checks. The [literal traces](../../test/test_programming.cpp)
cover full, partial and equal selections on every model, ambiguous and
refused writes at all seven locations, wrap, cancellation, busy and lost
unlock, deadline boundaries and retained cycle charges. Adapter tests
cover all 32 permission combinations and every disallowed unlock and
session CONFIG payload.

```powershell
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_header_checks tmp11x_cli_fixture tmp11x_programming_test tmp11x_power_on_image_test tmp11x_scratch_test tmp11x_eeprom_fixture_test tmp11x_eeprom_test tmp11x_register_transport_test tmp11x_diagnostics_test tmp11x_binding_test tmp11x_value_types_test tmp11x_sync_api_test tmp11x_job_lifecycle_test tmp11x_configuration_jobs_test tmp11x_measurement_jobs_test tmp11x_adoption_test tmp11x_apply_test tmp11x_trust_test tmp11x_acquisition_test tmp11x_trigger_test tmp11x_health_test tmp11x_reset_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_general_call_test tmp11x_alert_response_test tmp11x_cli_parser_test tmp11x_cli_operations_test tmp11x_cli_trace_test tmp11x_shared_bus_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test *> build/p60/session-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(programming|power_on_image|scratch|eeprom_fixture|eeprom|register_transport|diagnostics|binding|value_types|sync_api|job_lifecycle|configuration_jobs|measurement_jobs|adoption|apply|trust|acquisition|trigger|health|reset|unverified_reset|reset_outcomes|general_call|alert_response|cli_parser|cli_operations|cli_trace|shared_bus|arduino_adapter|idf_adapter)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions|cli_golden)$' --output-on-failure --no-tests=error *> build/p60/session-tests.log
python -B scripts/check_references.py
.\scripts\pio.cmd --version
python -B tools/check_register_ledger.py
python -B tools/test_check_register_ledger.py *> build/p60/session-ledger.log
python -B scripts/test_check_promptset.py *> build/p60/session-promptset.log
python -B scripts/check_promptset.py
git diff --check HEAD
```

**PASS.** Header isolation and 34/34 focused tests including public Doxygen,
CLI golden output, ordinary transport protection, scratch and segment
operations. Ledger validation and 35 regressions, promptset validation
and 40 regressions, all 14 pinned hashes and whitespace passed.
Managed PlatformIO reported 6.2.0. The wrapper owns the new native
receipt, commit and sync.

## Private reload verification

Verified `commit_20261214-051202.json` against the subject and 43 paths
of `1804d7329550ad38e9eb2270324d7eb5f689bc80` over `268aa52`.
The wrapper passed 57/57 native tests before committing the edits
(`local-checks/20261214-052844-native-24760/receipt.json`). The run log
records the commit at 05:30:16 and synchronization at 05:30:19 Prague
time. No deferred changes. Both read-only peers stayed at the recorded
clean revisions. Rechecked the programming flows, stored fields and lock
bits in SBOS740A pp.17-18,24,26,29, SNOSD82D pp.18-19,25,27,30 and
SNIS236 pp.20-21,32,34,37.

[ProgramSteps::verifyReload](../../src/Programming.cpp) requires a free
slot, retained session and owner-witnessed reload on the original unit
with no intervening writes. Only eligible idle sessions accept a
general-call witness. The verifier issues no reset. Each attempt starts
a new ID and startup interval, checks the original raw ID and polls
locked BUSY at rounded intervals. The verifier reads each issued location
once in pointer order. Data-only requests leave CONFIG flags alone.
The comparison masks CONFIG with `07FC` and uses every bit elsewhere.

A complete scan releases the session lockout even if the resulting image
differs. The result separates the mismatch mask from dispatch history,
ambiguity and endurance charges. The profile remains uninitialized and
unresolved dirty fields survive. An incomplete scan retains the lockout.
The owner must preserve the returned history. See the [subsequent MCU
restart checks](#mcu-restart-checks) for restored or missing history.

A fresh independent review found that an idle session at address 49 could
observe foreign EUN at 48 after rebinding. Verification at 49 then cleared
the foreign latch. Reproduced the diagnostic and incorrect recovery in
`build/p60/reload-alias-red-tests.log` and `reload-foreign-red-tests.log`.
[Diagnostics](../../src/Diagnostics.cpp) now require the original model and
address while a session is idle. The six-model `reloadBinding` regression
checks refusal before traffic and sticky foreign EUN after completion.

### Reload checks

Edited tree over `1804d73`, same Release MinGW UBSan trap profile as the
image checks. [Six-model traces](../../test/test_programming.cpp) cover
startup across wrap, changed revision, EUN, BUSY, incomplete scans, late
CONFIG effects, all seven issued locations and simultaneous mismatches.
A lost ACK on data word 08 retains one charge with either matching or
different readback. The timed fixture initially allowed a third BUSY
read at tick 12 under a 13 ms budget (`build/p60/reload-timed-tests.log`).
The stuck case now expires at tick 12 before dispatch. The settling case
still checks the final data callback under the 13 ms deadline.

```powershell
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_header_checks tmp11x_programming_test tmp11x_power_on_image_test tmp11x_scratch_test tmp11x_eeprom_fixture_test tmp11x_eeprom_test tmp11x_register_transport_test tmp11x_diagnostics_test tmp11x_binding_test tmp11x_job_lifecycle_test tmp11x_adoption_test tmp11x_apply_test tmp11x_trust_test tmp11x_acquisition_test tmp11x_reset_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_general_call_test tmp11x_alert_response_test *> build/p60/reload-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(programming|power_on_image|scratch|eeprom_fixture|eeprom|register_transport|diagnostics|binding|job_lifecycle|adoption|apply|trust|acquisition|reset|unverified_reset|reset_outcomes|general_call|alert_response)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error *> build/p60/reload-tests.log
python -B scripts/check_references.py
.\scripts\pio.cmd --version
python -B tools/check_register_ledger.py
python -B tools/test_check_register_ledger.py *> build/p60/reload-ledger.log
python -B scripts/check_promptset.py
git diff --check HEAD
```

**PASS.** Header isolation and 21/21 focused tests including public Doxygen,
ledger and ordinary-route checks. All 35 ledger regressions, 14 pinned
hashes, managed PlatformIO 6.2.0, promptset and whitespace passed.
The wrapper owns the new native receipt, commit and synchronization.

## Power interruption checks

Verified the subject and 15 paths in `commit_20261214-053021.json` against
`4c33055cb878b2fb2c07b1b42ca846e7d4887fbe` over `1804d73`.
The wrapper passed 57/57 native tests on the preceding edits
(`local-checks/20261214-053612-native-13116/receipt.json`). The run log
records commit at 05:37:28 and equality with origin/main at 05:37:31
Prague time. No deferred changes. The read-only peers stayed at the
recorded revisions. Rechecked the programming flows on SBOS740A p.18,
SNOSD82D p.19 and SNIS236 p.21.

[`interruptedPower`](../../test/test_programming.cpp) runs 724 host cases.
The full seven-word job has 33 cut points on TMP116/N and 32 on the other
models, including admission and the terminal result before consumption.
Each runs with EUN clear and set. A 9 ms simulated program gives two
cuts per word before idle, after the write and after a BUSY read.
At both cuts the fake can retain the old word, store the requested word
or return a distinct value for an unknown cell. These scenarios make
no prediction about actual brownout behavior.

The owner cancels active work before another poll, consumes the result
and invalidates live evidence. Literal prefixes exclude retries and extra
writes. Invalidation removes segment reset permission even after final
idle. A timed segment check alone cannot advance state 1. After a
separate witnessed power cycle, verification reads every issued location.
Even on a match, the interrupted bit remains in `issued & failed` and
costs one cycle. The ACK keeps it out of the callback failure mask.

A fresh read-only review found no blocking fault and identified a weak
timestamp assertion. The test now compares both retained timestamps
against the fixture clock sampled at each unlock and program transfer.
It also checks each BUSY and idle response. The focused run passed again.

Edited tree over `4c33055`, same Release MinGW UBSan trap profile.

```powershell
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_programming_test tmp11x_eeprom_fixture_test tmp11x_general_call_test tmp11x_power_on_image_test tmp11x_register_transport_test tmp11x_scratch_test tmp11x_job_lifecycle_test tmp11x_diagnostics_test *> build/p60/interruption-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(programming|eeprom_fixture|general_call|power_on_image|register_transport|scratch|job_lifecycle|diagnostics)_cpp$|^(register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error *> build/p60/interruption-tests.log
python -B scripts/check_references.py
.\scripts\pio.cmd --version
python -B scripts/check_promptset.py
git diff --check HEAD
```

**PASS.** 10/10 focused tests including the ledger and its regressions,
14 pinned PDFs, managed PlatformIO 6.2.0, promptset and whitespace.
The wrapper owns the new native receipt, commit and synchronization.

## MCU restart checks

Verified the subject and seven paths of `commit_20261214-053733.json`
against `3d3875f077136447f25f9fc21a970f0db98d1df9` over `4c33055`.
The wrapper passed 57/57 native tests on the preceding edits
(`local-checks/20261214-054242-native-41596/receipt.json`). The run log
records commit at 05:43:55 and synchronization at 05:43:58 Prague time.
No deferred edits. Both read-only peers stayed at the recorded revisions.
Rechecked the programming flows on SBOS740A p.18, SNOSD82D p.19 and
SNIS236 p.21. The owner supplies evidence of physical unit continuity.

Private [restoration](../../src/Programming.cpp) invalidates live proof
and reserves the target without bus access. The owner supplies a typed
record and attests to the same unit, original requested words and complete
dispatch history. Structural checks cover the model, address, compatible
ID, original guard, mapped shadows, shutdown CONFIG, visited prefix and
outcome masks. Missing or contradictory evidence retains a veto across
invalidation and rebind. A complete record can fill that gap. It cannot
replace a known session, authorize unlock or continue programming.

The [six-model tests](../../test/test_programming.cpp) use fresh instances.
`restartedOwner` covers completion, cancellation, lost final ACK and BUSY
expiry. The first and subsequent idle reads wait from the new epoch,
including clock wrap. The latter two outcomes still veto general call.
`restartDuringWrite` destroys the active instance without taking a result.
The owner's prior reservation preserves one possible THIGH write through
a matching readback. `missingHistory` checks missing unit evidence,
malformed records and later recovery. Durable storage stays with the owner.

A fresh independent review identified an impossible saved CONFIG target
and a missing first-poll timing assertion. Reproduced acceptance of a
continuous target in `build/p60/restart-red-tests.log`. Restoration now
requires MOD=01 and rejects bits outside the stored mask. Added both
negative cases and the first BUSY poll timing check.

Edited tree over `3d3875f`, same Release MinGW UBSan trap profile.

```powershell
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_header_checks tmp11x_programming_test tmp11x_eeprom_fixture_test tmp11x_general_call_test tmp11x_power_on_image_test tmp11x_register_transport_test tmp11x_scratch_test tmp11x_job_lifecycle_test tmp11x_diagnostics_test tmp11x_binding_test tmp11x_alert_response_test tmp11x_reset_test tmp11x_apply_test tmp11x_adoption_test *> build/p60/restart-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(programming|eeprom_fixture|general_call|power_on_image|register_transport|scratch|job_lifecycle|diagnostics|binding|alert_response|reset|apply|adoption)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error *> build/p60/restart-tests.log
python -B scripts/check_references.py
.\scripts\pio.cmd --version
python -B tools/check_register_ledger.py
python -B tools/test_check_register_ledger.py *> build/p60/restart-ledger.log
python -B scripts/check_promptset.py
git diff --check HEAD
```

**PASS.** Header isolation, 16/16 focused tests including public Doxygen,
35 ledger regressions, 14 pinned hashes, managed PlatformIO 6.2.0,
promptset and whitespace. The wrapper owns the new native receipt,
commit and synchronization.

## Public session recovery

Verified the 11 paths and subject of `commit_20261214-054400.json`
against `32db4405d938607acc7df7567b74d44241e1bc46` over `3d3875f`.
The wrapper passed 57/57 native tests on the edits before commit
(`local-checks/20261214-055054-native-42868/receipt.json`). The run log
records commit at 05:52:20 and equality with origin/main at 05:52:23
Prague time. No deferred changes. The two read-only peers matched the
recorded revisions. Rechecked the wait, BUSY, reset and readback flow
on SBOS740A p.18, SNOSD82D p.19 and SNIS236 p.21.

The [public API](../../include/TMP11x/TMP11x.h) now exposes
`restoreProgrammingSession`, `verifyProgrammingIdle` and
`verifyProgrammingReload` through the [existing session implementation](../../src/Programming.cpp).
Owner evidence, the alias list and the verification result remain explicit.
These operations cannot unlock or resume programming. The [six-model
tests](../../test/test_programming.cpp) use the public operations for
all recovery paths. `restartedOwner` checks that active jobs and retained
results prevent all three calls without traffic and clear stale output.

An independent reviewer found that a skipped data word could disagree
with its saved original. Reproduced in `build/p60/finish-red-tests.log`.
`DeviceEvidence::readOriginal` rejects any drift from a qualified image
before the job decides skips. Restoration now checks both directions of
that comparison for every selected data word when any skip is present.
`restoredSkips` alters each target in turn and checks refusal. The valid
record permits a power-cycle scan of ID, lock and only the issued word
at 06. No-image programming can still charge matching words.

Edited tree over `32db440`, same Release MinGW UBSan trap profile and
tool versions as the image checks.

```powershell
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_header_checks tmp11x_programming_test tmp11x_eeprom_fixture_test tmp11x_general_call_test tmp11x_power_on_image_test tmp11x_register_transport_test tmp11x_scratch_test tmp11x_job_lifecycle_test tmp11x_diagnostics_test tmp11x_binding_test tmp11x_alert_response_test tmp11x_reset_test tmp11x_apply_test tmp11x_adoption_test *> build/p60/finish-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(programming|eeprom_fixture|general_call|power_on_image|register_transport|scratch|job_lifecycle|diagnostics|binding|alert_response|reset|apply|adoption)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error *> build/p60/finish-tests.log
python -B scripts/check_references.py
.\scripts\pio.cmd --version
python -B tools/check_register_ledger.py
python -B tools/test_check_register_ledger.py *> build/p60/finish-ledger.log
python -B scripts/check_promptset.py
git diff --check HEAD
```

**PASS.** Header isolation, 16/16 focused tests including public Doxygen,
35 ledger regressions, 14 pinned hashes, managed PlatformIO 6.2.0,
promptset and whitespace. The wrapper owns the new native receipt,
commit and synchronization.

## Public programming entry

Verified the 15 paths and subject of `commit_20261214-055703.json`
against `d218eda8f0e672c24d09f7929ed7d7386717c5a8` over `32db440`.
The wrapper passed 57/57 native tests on the edits before commit
(`local-checks/20261214-060209-native-54860/receipt.json`). The run log
records commit at 06:03:44 and equality with origin/main at 06:03:47
Prague time. No deferred changes. Both read-only peers matched the
recorded revisions. Rechecked the programming flows on SBOS740A p.18,
SNOSD82D p.19 and SNIS236 p.21. No new silicon assumptions.

[`startProgram`](../../src/Operations.cpp) accepts a public
[`ProgramRequest`](../../include/TMP11x/TMP11x.h) and copies the encoded
targets into the existing slot. Data slots follow the selected model's
shadow order and require explicit consent, including for zero.
[`programPowerOnDefaults`](../../src/Programming.cpp) accepts the same
request or just settings and a field mask. It polls under one deadline
and consumes only its own result. Both paths retain the physical veto
after a possible unlock. Reload and readback remain separate.

The [six-model traces](../../test/test_programming.cpp) and
[lifecycle tests](../../test/test_job_lifecycle.cpp) now enter through
the public API. `synchronousProgramming` covers an early deadline,
all-equal THIGH, occupied slots, omitted consent, a mixed THIGH and
EEPROM1 update, readback and ambiguous completion. Independent review
of the entry diff and session state machine found no blocking issue
and identified missing blocking BUSY timeout coverage. Added a 100 ms
simulated program under a 60 ms budget. The driver reports a failed
issued word, frees the slot and refuses reset even after timed idle.

Edited tree over `d218eda`, same Release MinGW UBSan trap profile.

```powershell
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_programming_test tmp11x_job_lifecycle_test tmp11x_header_checks tmp11x_eeprom_fixture_test tmp11x_general_call_test tmp11x_power_on_image_test tmp11x_register_transport_test tmp11x_scratch_test tmp11x_diagnostics_test tmp11x_binding_test tmp11x_alert_response_test tmp11x_reset_test tmp11x_apply_test tmp11x_adoption_test tmp11x_sync_api_test tmp11x_eeprom_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test *> build/p60/entry-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(programming|eeprom_fixture|general_call|power_on_image|register_transport|scratch|job_lifecycle|diagnostics|binding|alert_response|reset|apply|adoption|sync_api|eeprom|arduino_adapter|idf_adapter|shared_bus)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error *> build/p60/entry-tests.log
python -B scripts/check_references.py
.\scripts\pio.cmd --version
python -B tools/check_register_ledger.py
python -B tools/test_check_register_ledger.py *> build/p60/entry-ledger.log
python -B scripts/check_promptset.py
git diff --check HEAD
```

**PASS.** Header isolation and 21/21 focused tests including public
Doxygen, ordinary transport refusals, three adapter suites and ledger
checks. All 35 ledger regressions, 14 pinned hashes, managed PlatformIO
6.2.0, promptset and whitespace passed. The wrapper owns the new native
receipt, commit and synchronization.

## Commissioning traces

Verified the 19 paths and subject of `commit_20261214-060349.json`
against `91e5441fe9525aa26e47c08c545a4c35bd36d8a6` over `d218eda`.
The wrapper passed 57/57 native tests on the edits before commit
(`local-checks/20261214-060949-native-68672/receipt.json`). The run log
records commit at 06:11:25 and equality with origin/main at 06:11:28
Prague time. No deferred changes. Both read-only peers matched the
recorded revisions. Rechecked the programming flows on SBOS740A p.18,
SNOSD82D p.19 and SNIS236 p.21.

The [programming tests](../../test/test_programming.cpp) now compare the
complete wire sequence after an incomplete image, preflight short reads
and short reads at all three verification steps after BUSY in CONFIG.
Independent review found two more places where counts could hide a wrong
frame. `writeFailures` now checks every pointer and payload up to each
fault. `busyAndLoss` distinguishes the eight-frame stop after THIGH from
the nine-frame stop after its guard. Neither can reach TLOW.

`commissionThenAdopt` stores shutdown CONFIG with changed polarity and
two new limits. After power-cycle verification, two further simulated
boots use fresh bindings with commissioning, scratch and broadcast hooks
absent. Each adoption reads ID, lock, CONFIG, THIGH and TLOW. Only offset
models also read 07. The cycle counters stay unchanged. These tests and
guide corrections change no production code.

| Stage 60 requirement | Checked six-model host evidence |
| --- | --- |
| Image, startup, all equal, partial selection, no image, changed target or intervening write | [Image tests](../../test/test_power_on_image.cpp) `capturedWords`, `unsafeImage`, `interrupted` and `continuity`. Programming `plans`, `admission` and `continuity` cover actual skips and refusal of continuous startup. |
| Locked shutdown, ambiguous or refused first write, cancellation, dirty trust and readiness | `shutdownBoundary`, `busyVerification`, `interruptedGuards` and `startupAndFaults` check the retained target, renewed and final guards and expiry before unlock. |
| Last possible unlock, EUN loss, write faults, deadline and reset veto | `interruptedUnlock`, `tokenBoundary`, `writeFailures`, `busyAndLoss`, `sessionDeadlines`, `synchronousProgramming` and [segment tests](../../test/test_general_call.cpp) `foreignUnlock` and `interruptedSession`. |
| Reload, replacement, final data word, matching and differing values and possible cycle charges | `aliasConflict`, `reloadBinding`, `reloadBusy`, `reloadWords`, `ambiguousReload`, `incompleteReload` and `commissionThenAdopt`. |
| Power interruption, cancellation, result consumption and controller restart | `interruptedPower`, `restartedOwner`, `restartDuringWrite`, `restoredSkips`, `missingHistory` and [fixture tests](../../test/test_eeprom_fixture.cpp) `powerLoss`, `timedReload` and `gates`. |
| Original shadows, traceability consent, identity, startup expiry, adjacent guard and scratch reload | [Scratch tests](../../test/test_scratch.cpp) `mappedScratch`, `refusals`, `replacementBeforeScratch`, `readFaults` and `writeOutcomes`. Programming `admission` and `plans` cover persistent data. |
| Ordinary writes and injected forbidden frames | [Transport tests](../../test/test_register_transport.cpp) `publicRoutesPreserveEeprom` now fails on either optional EEPROM callback. `forbiddenFrameControls` and `forbiddenFixtureTransfers` reject injected unlock and data writes while preserving legal guard and shadow reads. |

Edited tree over `91e5441`, Release MinGW GCC 15.1.0 UBSan trap,
CMake 4.0.1 and Python 3.12.10.

```powershell
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_programming_test tmp11x_power_on_image_test tmp11x_scratch_test tmp11x_eeprom_fixture_test tmp11x_register_transport_test tmp11x_eeprom_test tmp11x_adoption_test tmp11x_general_call_test tmp11x_apply_test tmp11x_job_lifecycle_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_cli_fixture tmp11x_cli_operations_test tmp11x_cli_trace_test *> build/p60/trace-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(programming|power_on_image|scratch|eeprom_fixture|register_transport|eeprom|adoption|general_call|apply|job_lifecycle|arduino_adapter|idf_adapter|shared_bus|cli_operations|cli_trace)_cpp$|^(cli_golden|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error *> build/p60/trace-tests.log
python -B scripts/check_references.py
.\scripts\pio.cmd --version
python -B tools/check_register_ledger.py
python -B tools/test_check_register_ledger.py *> build/p60/trace-ledger.log
python -B scripts/check_promptset.py
git diff --check HEAD
```

**PASS.** 18/18 focused tests including three adapters, CLI operations,
trace and golden output, 35 ledger regressions, 14 pinned hashes, managed
PlatformIO 6.2.0, promptset and whitespace. The wrapper owns the new
native receipt, commit and synchronization.

## Stage 61 integration handoff

The [stage 61 routes](../prompts/61_cli-runner-full-features.md) remain
outside protocol v1. Use the existing [public commissioning API](../api-contracts.md#commissioning-job-evidence).

| Route | Owner action and evidence |
| --- | --- |
| Startup image, comparison and adoption | Use `readPowerOnImage` only with witnessed reload and continuous ownership. `comparePowerOnDefaults` checks the driver's qualified image without I2C. Under observation authority, `adopt` or `startAdopt` checks the live profile. |
| Original ID words and locked scratch | Capture the one-based raw words with `readEepromSnapshot` or `readEepromWord`. Preserve the preimage before `writeEepromScratch`. Require volatile, exclusive and traceability-loss permission plus explicit acknowledgement. No endurance debit. |
| Defaults and persistent data | Use `startProgram`, poll and take `OperationResult::program`. Reserve programming and restoration against the physical unit before unlock. Require exclusive, nonvolatile and reload authority. Data also needs a preimage, traceability-loss permission and explicit consent. Preserve uncertain charges. |
| Interrupted work and finish | Restore durable typed history with `restoreProgrammingSession`. Use `verifyProgrammingIdle` with all aliases when needed. A separately authorized `generalCallReset` requires all participants and no veto. Honor `powerCycleRequired`. After a witnessed reload, report `verifyProgrammingReload` masks and the original dispatch record. |

Keep destructive routes in the dedicated profile. Stage 61 owns
confirmations, permission checks, persistence, route classes and transcripts.

## Phase c independent review

Verified the ten paths and subject of `commit_20261214-061130.json` against
`17e82bb28250a477f232f3bee1e5eebb1cfac974` over `91e5441`.
Wrapper receipt `20261214-061713-native-39016` passed 57/57 on those
edits before commit. The run log records commit at 06:18:37 and equality
with origin/main at 06:18:40 Prague time. No deferred changes.

Two independent read-only reviews ran in parallel on `4d97348..17e82bb`.
One challenged session admission through shutdown, unlock, per-word
deadlines, cancellation, reset vetoes, restart and reload. The other
checked the image and scratch paths, read effects, transport, fixture,
adapter permissions and ledger against the commissioning policy. Rechecked
the diff, tests and pinned TI flows and tables listed above. Both local
peers matched the input revisions and tracking references with no reported
changes. Matching ID bits still require owner evidence of the physical unit.

| Reproduction on the review baseline | Fix and regression |
| --- | --- |
| A second capture after a compatible ID change from 3117 to 1117 continued past ID. See `build/p60/review-image-red.log`. | [Image capture](../../src/PowerOnImage.cpp) returns `INVALID_CONFIG` on a timely revision change. [Continuity tests](../../test/test_power_on_image.cpp) verify the one-read trace, retained ID, unchanged CONFIG flags and loss of startup and comparison evidence on all four revision-bearing models. |
| [Restoration](../../src/Programming.cpp) accepted a saved identity group inconsistent with its raw ID. See `build/p60/review-session-red.log`. | Compare the decoded group, revision validity and revision with the record. [Missing-history tests](../../test/test_programming.cpp) cover all six models and a change from 2117 to 3117 with the original revision retained. Malformed records preserve the veto without traffic. |
| The API guide still described session writes as disabled. | Documented the two independent default-off write permissions, identity checks and timing scope. |

Edited tree over `17e82bb`, same Release MinGW UBSan trap profile and tool
versions as the image checks.

```powershell
cmake --build build/p60/trap --config Release --parallel 6 --target tmp11x_header_checks tmp11x_programming_test tmp11x_power_on_image_test tmp11x_identity_test tmp11x_scratch_test tmp11x_eeprom_fixture_test tmp11x_register_transport_test tmp11x_eeprom_test tmp11x_adoption_test tmp11x_general_call_test tmp11x_diagnostics_test tmp11x_job_lifecycle_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test *> build/p60/review-build.log
ctest --test-dir build/p60/trap -C Release -j 3 -R '^(programming|power_on_image|identity|scratch|eeprom_fixture|register_transport|eeprom|adoption|general_call|diagnostics|job_lifecycle|arduino_adapter|idf_adapter|shared_bus)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error *> build/p60/review-tests.log
python -B scripts/check_references.py
.\scripts\pio.cmd --version
python -B scripts/check_promptset.py
git diff --check 4d97348 HEAD
git diff --check HEAD
```

**PASS.** Header isolation and 17/17 focused tests including public
Doxygen, both ledger suites, all three adapters and the two regressions.
All 14 pinned hashes, managed PlatformIO 6.2.0, promptset and whitespace
checks passed. The wrapper owns the new native receipt, commit and sync.

## Clean-source acceptance

The review commit `b703673c1b94d076f27f3975ec7de7b2fefa91e3` matched
the requested subject and all 11 paths over `17e82bb`. The wrapper passed
57/57 native tests on the edits before commit (`20261214-063145-native-39584`).
The run log records commit at 06:33:27 and equality with origin/main at
06:33:30 Prague time. No deferred edits. The closure request contains
documentation only. Its commit and synchronization await the wrapper.

### Host evidence

Receipt `20261214-063331-acceptance-31780` reports clean source and matching
fingerprints at the full review SHA. The wrapper ran whitespace checks and
the [first three host commands](prompt_58.md#host-and-shared-consumers).
Release passed 57/57 in 77.57 s. The separate Release UBSan trap suite
passed the same 57 test names in 95.76 s. All 44 C++ flag files contained
`-O3 -DNDEBUG`, `-fsanitize=undefined` and `-fsanitize-undefined-trap-on-error`.
The tests include both review regressions, the six-model commissioning
traces, adapter gates, ledger and regressions, CLI and offline runner,
package consumers and public Doxygen.

Reused the [image checks](#image-checks) trap configuration with MinGW
GCC 15.1.0, CMake 4.0.1 and Python 3.12.10.

```powershell
cmake --build build/p60/trap --config Release --parallel 6 *> build/p60/d-build.log
ctest --test-dir build/p60/trap -C Release -j 3 --output-on-failure --no-tests=error *> build/p60/d-tests.log
cmake -S examples/shared_bus -B build/p60/paired -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_WITH_TMP1X2=ON -DBUILD_TESTING=ON "-DFETCHCONTENT_SOURCE_DIR_TMP1X2=$PWD/build/p58/peer" *> build/p60/d-paired-configure.log
cmake --build build/p60/paired --config Release --parallel 6 *> build/p60/d-paired-build.log
ctest --test-dir build/p60/paired -C Release --output-on-failure --no-tests=error *> build/p60/d-paired-tests.log
.\build\p60\paired\tmp11x_shared_bus_consumer.exe *> build/p60/d-paired-run.log
python -B scripts/check_references.py
git diff --check 4d97348 HEAD
```

Both peer directories under `build/p58` matched all 111 files of
`peer.tar` at `0791429f8fce1170e2082f1b011456fc461318b8`.
`shared_bus_peer_cpp` passed 1/1. The paired consumer reported fresh
25 °C and −1 °C readings. All 14 pinned PDF hashes and the cumulative
whitespace check passed.

### Firmware evidence

Used the full review SHA for the [ESP-IDF](prompt_58.md#esp-idf-links)
and [Arduino](prompt_58.md#arduino-links) commands with the
[stage 59 cache settings](prompt_59.md#firmware-evidence). Logs are in
`build/p60/d-esp32s*.log`, `d-p4-*.log` and `d-arduino-*.log`.

- ESP-IDF 5.5.5 at `b774170ff46c393eeb5e495ea37936038d3f4f4f`
  passed 11/11. S2 and S3 linked minimal, basic and address. S3 also
  linked two-address and bench. P4 linked default, direct and paired
  with the pinned local peer and stage 58 defaults.
- Managed `scripts/pio.cmd` with PlatformIO 6.2.0, Arduino 3.3.11,
  `build/p58/local.ini` and six jobs passed 7/7 in separate
  `build/p60/$t-$variant` directories. S2 and S3 linked default,
  boundary and bench. S3 also linked address. The offline dependency
  refresh could not open the shared uv cache. Installed esptool 5.3.0
  produced the images.

The first IDF S3 address flash-set check failed. Copying the eight prior
records into `build/p60/prior-idf-records` left the originals in place.
The image checker appended the new row to each existing inventory.
The fixture checker requires a single matching row. Moved the active
records and saved the first logs under `build/p60/first-idf-attempt`,
then repeated S2 and S3 with empty receipt paths. Both passed unchanged.

`tools/check_firmware_image.py` verified all 18 images. Recomputed the
ELF and BIN hashes against all 18 log entries and the 13 single-row CLI
receipts. All matched the review SHA. `tools/check_fixture_flash.py`
passed offline for S3 address and bench on both frameworks. All 30
listed file sizes and SHA-256 digests matched.

### Integration

The `eeprom-programming` output is ready for the [stage 61 routes](#stage-61-integration-handoff).
The firmware kept all five optional permissions off. Stage 61 owns the
dedicated profile, durable per-unit accounting and the next deliberate
CI checkpoint. No upload or physical command ran. Stage 64 requires
action-specific fixture grants. Adapter timing and post-fault quiescence
remain separate open questions from stages 34 and 35.

On the closure documents, `python -B scripts/check_promptset.py` and
`git diff --check HEAD` passed.
