# Stage 59 — Bus commands and retained TEMP

**PARTIAL, phase b, 2026-12-14.** The first part of `bus-commands` covers
the retained TEMP core, transport and register fixture on all six models.
General-call reset, SMBus alert response (ARA) and example adapters remain
open. No fixture commands, firmware links or deliberate remote CI this turn.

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

## Remaining phase b and acceptance

1. Implement free segment reset and its gated fake. Cover the complete
   participant and alias list, busy slots, foreign EUN and restored
   exclusivity, timed idle evidence, session lockouts, aggregate outcomes
   and invalidation including retained TEMP. Verify independent startup
   proof on all six models. Update F12 and X02. Stage 60 owns production
   programming sessions.
2. Implement bounded ARA with raw byte evidence, arbitration and all
   [stage 59 termination cases](../prompts/59_bus-level-commands.md#verification-and-exit-criteria).
   Keep pin effects separate from flag history. Update F09 and X03.
3. Extend `examples/arduino/WireTransport.h`, native `IdfTransport.h`,
   `examples/shared_bus/SharedBus.h` and P4 hardware. Current adapters
   use TMP117 write policy. Bind permissions to the selected model,
   including CLI rebinding in `examples/common/CliOperations.cpp`. Test
   every enable off/on, route changes and TMP116/N 07 denial. Finish F03
   and X04. The adapter tests above cover the existing paths only.
4. After review, require the wrapper's clean Release acceptance receipt.
   Build the full trap tree with
   `cmake --build build/p59/trap --config Release --parallel 6` and run
   `ctest --test-dir build/p59/trap -C Release -j 3 --output-on-failure --no-tests=error`.
   Require all registered tests, [11 IDF links](prompt_58.md#esp-idf-links)
   and [seven managed Arduino links](prompt_58.md#arduino-links) with
   current image checks on the reviewed revision. Stage 61 owns CLI and
   runner commands. COMMON batches deliberate CI. Physical verification
   stays with stage 64 under action-specific grants.
