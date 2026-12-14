# Stage 60 — EEPROM programming and power-on defaults

**PARTIAL, phase b, 2026-12-14.** Read-only image capture, selected-field
comparison and the host EEPROM fixture are checked. Production session and
scratch writes remain disabled. No physical commands or deliberate CI dispatch.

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
| `full-feature-contract` | [Stage 56](prompt_56.md), [commissioning policy](../eeprom-and-reset-policy.md#commissioning-and-power-on-defaults), `docs/registers/tmp11x.json`, `include/TMP11x/Config.h` and `src/Acquisition.cpp`. Preserve ordinary EUN refusals. All ledger write records stay planned. |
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
Managed PlatformIO reported 6.2.0. Wrapper native checks on the fixture
changes are pending.

## Remaining work

Continue phase b on `eeprom-programming`. Implement guarded scratch with
explicit traceability-loss acknowledgement and original-word capture, then the programming
job and persistent states. Connect those states to the stage 59 segment
vetoes. Keep ordinary no-program tests active. Enforce only admitted paths
in the adapters and ledger. Complete the fault matrix, user guidance and
independent state-machine review before closure. Stage 61 owns image,
comparison, commissioning and scratch CLI routes and durable runner budgets.

Final acceptance needs the wrapper's full Release receipt, full UBSan
trap build and CTest under `build/p60/trap`, paired consumer and affected
firmware links and image checks following [stage 59](prompt_59.md#firmware-evidence).
Archive prior receipts before reusing outputs. COMMON batches deliberate
CI until stage 61. Hardware remains a separate stage 64 grant and evidence gate.
