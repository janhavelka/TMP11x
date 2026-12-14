# Stage 59 — Bus commands and retained TEMP

**PARTIAL, phase b, 2026-12-14.** The core, transport and register fixture
cover retained TEMP, general-call reset and SMBus alert response (ARA)
on all six models. Example adapters, full review and acceptance remain
open. No physical commands, firmware links or deliberate remote CI this turn.

## Inputs

Started from `f2f9665ed9531780022ce20c07b20a66b72746d5` on main.
The subject and four documentation paths match the stage 62 closure
request over `86770a69c024602f9a8189f73a9a6cb21eae8bff`. The wrapper
recorded the commit at 02:17:23 and equality with origin/main at 02:17:26
Prague time. No deferred changes. The wrapper owns this checkpoint's commit
and synchronization.

| Consumed | Checked artifacts |
| --- | --- |
| `full-feature-contract` | [Stage 56](prompt_56.md), [API gates](../api-contracts.md#stage-59-bus-operations), [commissioning states](../eeprom-and-reset-policy.md#commissioning-and-power-on-defaults) and `docs/registers/tmp11x.json`. |
| `consumer-integration` | [Stage 58](prompt_58.md), `src/Operations.cpp`, `src/RegisterTransport.cpp`, `examples/shared_bus/SharedBus.h`. Job publication follows the final deadline check. Route ownership stays with the caller. |
| `audit-56-58` | [Stage 62 acceptance](prompt_62.md#clean-source-acceptance), `test/test_register_transport.cpp` and `test/test_measurement_jobs.cpp`. Retain the forbidden-frame tests and separate callback and physical outcomes. |
| `limits-alert` | [Archived prompt](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/22_limits-alert.md) and [report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_22.md), `src/TMP11x.cpp`, `src/DeviceEvidence.cpp` and `test/test_alert_comparator.cpp`. CONFIG alert history survives TEMP. |
| `variant-fixtures`, `register-fake` | `test/support/FakeTmp11xDevice.{h,cpp}`, six-model literal traces in `test/test_register_transport.cpp`, `test/test_sync_api.cpp` and the comparator suite. |

Read-only TMP1x2 HEAD `0d5b1ab0858db48cb7ce5210097498e2b95461ca`
was clean and matched its local tracking ref. Its `include/TMP1x2/Config.h`
and `src/TMP1x2Measurement.cpp` use borrowed callbacks and cache successful
samples. Kept those conventions. Its extended-format checks and pointer
assumptions do not apply. No code copied. Network Git belongs to the wrapper.

## Pinned TI evidence

Checked the [manifest](../reference/manifest.json) originals. Page numbers
below apply to TMP116/N, TMP117/M/N and TMP119 respectively.

| Evidence and limits | SBOS740A | SNOSD82D | SNIS236 |
| --- | --- | --- | --- |
| Pointer retained until changed. Read MSB then LSB. TEMP clears DATA_READY without acknowledging threshold flags. TMP117 and TMP119 separately describe interface state reset on STOP. Stage 64 owns physical retention evidence. | 19–22, 26 | 20–23, 27 | 22–25, 34 |
| ARA reads one byte at seven-bit 0C. Lowest address wins. Direction is bit 0. Threshold-routed therm assertion survives ARA. Alert-mode pin release and CONFIG flags need separate evidence. Preserve the [figure/prose conflict](../prompts/SILICON.md#stage-56-source-qualifications) and unknown DATA_READY routing effects. | 15–16, 21–23 | 16–17, 21–23 | 18–19, 24–26 |
| General call writes 06 to 00. An actual reset reloads defaults in about 1.5 ms, with no specified maximum. Ignored writes cover all registers on TMP116 and only CONFIG and limits in the TMP117/119 descriptions. Synchronized start requires reloaded continuous mode. TMP116 startup BUSY contradicts the tables. No per-device proof from aggregate ACK. | 17–18, 21–23, 26, 29, 35 | 18–19, 22–24, 34 | 20–21, 24–26, 29 |

## Retained TEMP implementation

- `include/TMP11x/Config.h` appends a null-default `i2cReceive` hook with a
  received count. `validateSameBinding` rejects changing it during settings
  operations. `readRetainedTemperature` requires the ordinary latest gates,
  the hook and this instance's uninterrupted selection. No automatic fallback.
- `src/RegisterTransport.cpp` drops previous selection on tracked callback
  return. `src/Diagnostics.cpp` drops it for neutral reads, even TEMP.
  Only `publishSample` establishes it. An expired job with a complete word
  still exposes the observation but cannot authorize a receive.
  `invalidateRetainedPointer` reports a route switch without clearing profile
  trust. Foreign access and power loss require full invalidation.
- `src/LatestRead.cpp` shares decoding, cache and TEMP evidence. One
  successful receive consumes READY and reports LATEST. A failed receive,
  even with both bytes, loses readiness and preserves output and cache.
- `FakeTmp11xBus::receive` requires its own test enable. Gates on writes and
  combined reads stay intact. The fixture discards uncertain pointer state
  after failure. The six-model `sync_api_cpp` cases check `0x49` with pointer
  `00` then no TX, RX `FF80` and `FF81`, 37 ms grants, readiness and alerts,
  missing support, dirty trust, failures with 0–2 bytes, malformed success,
  diagnostic and snapshot reads, writes, slot ownership, expiry, route
  loss, alias access, teardown, rebind, power loss and addressed reset gates.
  `forbiddenFixtureTransfers` rejects unapproved receives and bus addresses.
  `writeRevokesSelection` isolates the write callback from the guard read
  for success, timeout and pre-START refusal.

## Focused checks on the edited tree

CMake/CTest 4.0.1, MinGW GCC 15.1.0, Python 3.12.10, Doxygen 1.13.2.
The managed `scripts/pio.cmd --version` reported PlatformIO 6.2.0.

```powershell
New-Item -ItemType Directory -Force build/p59 | Out-Null
cmake -S . -B build/p59/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error" *> build/p59/configure.log
cmake --build build/p59/trap --config Release --parallel 6 --target tmp11x_sync_api_test tmp11x_register_transport_test tmp11x_latest_test tmp11x_job_lifecycle_test tmp11x_measurement_jobs_test tmp11x_diagnostics_test tmp11x_acquisition_test tmp11x_reset_test tmp11x_alert_comparator_test tmp11x_trigger_test tmp11x_binding_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test *> build/p59/build.log
ctest --test-dir build/p59/trap -C Release -R '^(sync_api|register_transport|latest|job_lifecycle|measurement_jobs|diagnostics|acquisition|reset|alert_comparator|trigger|binding|arduino_adapter|idf_adapter|shared_bus)_cpp$' --output-on-failure --no-tests=error
cmake --build build/p59/trap --config Release --parallel 6 --target tmp11x_header_checks *> build/p59/headers.log
ctest --test-dir build/p59/trap -C Release -R '^(doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error
python scripts/check_references.py
python -B scripts/check_promptset.py
git diff --check HEAD
```

Release UBSan trap passed 14/14 focused suites and 3/3 documentation and
ledger checks. Public header isolation passed. The initial `sync_api_cpp`
failure expected a matching reset readback after a trigger. The fixture
kept MOD=11 after reset, when trigger ownership was already gone. The
test now checks CONFIG_MISMATCH, recovery and a separate matching reset.
Initial log at `build/p59/initial-failure.log`. All 14 PDF hashes passed.
Promptset validation passed for 70 stages. Git whitespace passed.

## Segment reset checkpoint

Input `cc616357bcc70e580b4908d2e5abe97de46edf1e` matches the retained
TEMP request's 26 paths and subject over the stage input. The wrapper
passed 51/51 native tests on the edited parent tree at 02:40:19, committed
at 02:40:20 and confirmed main equal to origin/main at 02:40:23 Prague time.
No deferred edits. The stage inputs and pinned TI evidence above still
apply. The managed launcher reported PlatformIO 6.2.0.

- `src/GeneralCall.cpp` accepts a bus transport and the complete segment
  list. Only the optional `i2cGeneralCall` hook sends `00 06`. Missing
  support, invalid participants, occupied slots and programming hazards
  refuse before traffic. A proven pre-START refusal preserves all evidence.
  The result distinguishes an aggregate ACK from deadline success.
- `src/DeviceEvidence.cpp` retains EUN or BUSY by address independently of
  the ordinary unlock latch and the job slot. `verifyGeneralCallIdle` waits
  at least 7 ms under restored exclusive ownership. A complete timely
  `04` with BUSY clear qualifies the listed aliases. EUN still set leaves
  ordinary work blocked and requires another check after invalidation.
  The interval alone gives no completion proof. The first alias owns the
  tracked read. The caller owns list completeness and physical route identity.
- [Six-model traces](../../test/test_general_call.cpp) cover a reloaded
  part and a second part that missed the command, aggregate ACK, NACK,
  fault, malformed result and late completion. Every attempt drops live
  evidence, including retained TEMP, across the list. History and pending
  addressed reset waits survive. Recovery needs an independent ID-based
  startup wait and a new guard even when BUSY is clear.
- Diagnostic `04=C000` through an alias blocks the entire segment. Tests
  include early clear, wrong address, two unresolved targets, teardown,
  cancellation, pending results, wrap, expiry and a one-byte read.
  The test access helper injects the possibly-programming and required
  power-cycle states. Both block broadcast despite a later idle read.
  Stage 60 must connect the production session state machine to those
  vetoes and test its transitions. No programming API or EEPROM writes
  were added here.

Focused checks on this edited tree used the same tools as above.

```powershell
cmake -S . -B build/p59/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error" *> build/p59/general-configure.log
cmake --build build/p59/trap --config Release --parallel 6 --target tmp11x_general_call_test tmp11x_reset_test tmp11x_unverified_reset_test tmp11x_reset_outcomes_test tmp11x_register_transport_test tmp11x_sync_api_test tmp11x_apply_test tmp11x_job_lifecycle_test tmp11x_diagnostics_test tmp11x_adoption_test tmp11x_eeprom_test tmp11x_trigger_test tmp11x_header_checks *> build/p59/general-build.log
ctest --test-dir build/p59/trap -C Release -R '^(general_call|reset|unverified_reset|reset_outcomes|register_transport|sync_api|apply|job_lifecycle|diagnostics|adoption|eeprom|trigger)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error
python -B scripts/check_references.py
python -B scripts/check_promptset.py
git diff --check HEAD
```

Release UBSan trap passed 15/15 focused checks including the register
ledger and public Doxygen, plus header isolation. Initially Doxygen linked
the two free friend declarations to missing class anchors. The existing
device evidence owner now handles private state, eliminating those friend
declarations. The initial log is `build/p59/general-doxygen-failure.log`.
All 14 pinned hashes, promptset and whitespace checks passed. The wrapper
owns native checks, commit and sync of this checkpoint.

## Alert response checkpoint

Input `d720fc3becd876f8f59a5f354d931adf0d2e6940` matches the segment
reset request's subject and 29 paths over
`cc616357bcc70e580b4908d2e5abe97de46edf1e`. The wrapper passed 52/52
native tests on the edited parent tree and committed at 02:55:34. It
confirmed main equal to origin/main at 02:55:37 Prague time. No deferred edits.

Rechecked the pinned ARA pages in the table above. SNIS236 p.24 also
warns of a low-address continuous responder blocking higher addresses.
The scan stops on a repeat without changing anyone's mode. TMP1x2 at
the clean revision above separates its bus operations in `src/BusOperations.cpp`.
Kept the free-function convention. Its reserved-address rejection and
model-dependent direction decoding would lose evidence here. No code copied.

- `src/AlertResponse.cpp` uses caller storage to cap dispatches and retain
  all delivered bytes. It checks repeats by seven-bit address across the
  full response range. `src/RegisterTransport.cpp` clips each receive at
  `0C` to the remaining budget. Only a timely identified address NACK with
  zero bytes finishes normally. A byte supplied with an error remains
  uncertain. A late reply cannot turn expiry into success.
- `src/DeviceEvidence.cpp` and `AlertStatus::lastResponse` separate pin
  effects and possible history loss from actual CONFIG flags. Matches
  reach all aliases. Indeterminate failures affect the entire list.
  `takeAlertEvents` drains response evidence along with the event record.
  [Six-model traces](../../test/test_alert_response.cpp) check both
  directions, arbitration, all stop reasons, unexpected addresses,
  aliases, deadlines across wrap and independent CONFIG history. The
  fixture models the timing diagrams for threshold pins and scripts
  DATA_READY replies. Ordinary fixture paths still reject `00` and `0C`.

### Focused read-effect review

An independent read-only review of the edited scan over `d720fc3` found
that a verified threshold instance could preserve READY after an
indeterminate receive despite an unverified alias. Reproduced in
`uncertainAlias` with a zero-byte failure before the fix. The log is
`build/p59/ara-alias-failure.log`. Routing now combines alias evidence
per physical address before dispatch. The zero-byte and one-byte failure
cases pass on all six models. Both aliases record possible loss, the
CONFIG history survives and the first subsequent READY establishes a
baseline. Phase c still owns the full independent review.

### Alert response checks

Used the same Release UBSan trap toolchain as above and confirmed managed
PlatformIO 6.2.0. The final focused run passed 17/17 checks, including
the ledger suites and public Doxygen. Header isolation, 14 pinned PDF
hashes, promptset and whitespace checks passed. The wrapper owns the
native suite, commit and sync for this checkpoint.

```powershell
cmake -S . -B build/p59/trap -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error" *> build/p59/ara-configure.log
cmake --build build/p59/trap --config Release --parallel 6 --target tmp11x_alert_response_test tmp11x_alert_comparator_test tmp11x_general_call_test tmp11x_register_transport_test tmp11x_sync_api_test tmp11x_diagnostics_test tmp11x_job_lifecycle_test tmp11x_acquisition_test tmp11x_measurement_jobs_test tmp11x_trigger_test tmp11x_apply_test tmp11x_reset_test tmp11x_health_test tmp11x_trust_test tmp11x_header_checks *> build/p59/ara-build.log
ctest --test-dir build/p59/trap -C Release -R '^(alert_response|alert_comparator|general_call|register_transport|sync_api|diagnostics|job_lifecycle|acquisition|measurement_jobs|trigger|apply|reset|health|trust)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error
python -B scripts/check_references.py
python -B scripts/check_promptset.py
git diff --check HEAD
```

## Remaining phase b and acceptance

1. Extend `examples/arduino/WireTransport.h`, native `IdfTransport.h`,
   `examples/shared_bus/SharedBus.h` and P4 hardware. Current adapters
   use TMP117 write policy. Bind permissions to the selected model,
   including CLI rebinding in `examples/common/CliOperations.cpp`. Test
   every enable off/on, route changes and TMP116/N 07 denial. Keep an
   unidentified ARA receive failure indeterminate without retiring the
   adapter. Explicit timeout, busy bus or bus fault still retires it.
   Update F03, F09, F12 and X02–X04 for actual adapter evidence.
2. After review, require the wrapper's clean Release acceptance receipt.
   Build the full trap tree with
   `cmake --build build/p59/trap --config Release --parallel 6` and run
   `ctest --test-dir build/p59/trap -C Release -j 3 --output-on-failure --no-tests=error`.
   Require all registered tests, [11 IDF links](prompt_58.md#esp-idf-links)
   and [seven managed Arduino links](prompt_58.md#arduino-links) with
   current image checks on the reviewed revision. Stage 61 owns CLI and
   runner commands. COMMON batches deliberate CI. Physical verification
   stays with stage 64 under action-specific grants.
