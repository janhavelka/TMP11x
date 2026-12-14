# Stage 59 — Bus commands and retained TEMP

**COMPLETE, 2026-12-14.** All six models support retained TEMP,
general-call reset and SMBus alert response (ARA). Wire, native IDF,
shared-bus and P4 adapters gate each frame independently and default
to off. After [independent review](#independent-review) and fixes,
[clean-source acceptance](#clean-source-acceptance) passed 53 tests
in each host build and 18 firmware links at `d65e883`.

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

## Adapter checkpoint

Input `cbcbb887596e6ef36acaccbeacc5ba100814acca` matches all 28 requested
paths and the alert response subject over
`d720fc3becd876f8f59a5f354d931adf0d2e6940`. The wrapper recorded 53/53
native passes on that edited parent tree, committed at 03:09:41 and
verified main equal to origin/main at 03:09:44 Prague time. No deferred
edits. The wrapper owns native checks, commit and sync of this adapter edit.

- [Register policy](../../examples/common/RegisterPolicy.h) selects
  callbacks from the BOM model for each binding and restricts writes to
  its address. No shared mutable model. [CLI candidates](../../examples/common/CliOperations.cpp)
  rebuild callbacks for bind and settings. The core retains operation,
  startup and lock guards. TMP116/N allow reading EEPROM3 at `07` but
  refuse writes and the reserved CONFIG reset bit before selection.
  The four offset models still accept guarded managed `07` writes.
- [Frame permissions](../../examples/common/BusFrames.h) default off.
  [Wire](../../examples/arduino/WireTransport.h) and
  [IDF](../../examples/esp_idf/basic/main/IdfTransport.h) use the existing
  clipped word budgets for the shorter frames. Each receive counts one
  read and no pointer write. The controller sees persistent adapter buffers
  with dedicated ARA storage. A failed or late dispatched reset or TEMP
  retires the bus. An unclassified ARA failure leaves it available.
  Identified timeout, busy bus or controller fault retires it.
- The [shared bus](../../examples/shared_bus/SharedBus.h) routes the
  optional handles through the binding's selector, with separate mux
  accounting. It remembers which binding selected TEMP at each address
  on the current route. Lost mux continuity, switching away and back,
  alias access and attempted reset cannot restore that permission.
  The core still requires successful sample publication. The owner must
  signal foreign access and provide the complete reachable segment list.
  [P4](../../examples/esp_idf/p4/main/main.cpp) shares the synchronous IDF
  transfers. TMP102 keeps its separate word policy.

### SDK evidence

Rechecked Arduino 3.3.11 `libraries/Wire/src/Wire.cpp` lines 412–547
and 604–609. The cancelled staging mismatch releases the lock but
leaves `nonStop` set. A subsequent `requestFrom` can take the combined
path and hides the SDK error. The exclusive I2C0 owner therefore uses
the same HAL's `i2cRead` for receive-only frames. Verified those sources,
`cores/esp32/esp32-hal-i2c.h` and `esp32-hal-i2c-ng.c` (214–338) match
between the managed installation and the project build cache.

ESP-IDF 5.5.5 `components/esp_driver_i2c/i2c_master.c` lines 430–451,
727–729, 1007–1040, 1177–1190 and 1340–1361 use the configured address
and final NACK. The address omission sentinel is `FFFF`, distinct from
general call. Neither SDK supplies partial bytes on receive failure or
identifies an empty ARA by NACK phase. Count only supplied bytes, including
a complete result that reached the callback deadline. No controller-idle,
physical timing, STOP retention or fixture claim follows from these checks.

### Focused independent reviews

Two fresh read-only reviews challenged the register policy and the frame
paths respectively. The first found no blocking EEPROM issue. The lead
also restricted direct write callbacks to the bound address and tested
cross-address denial. The second identified that a single enabled receive
class could cause the disabled operation to charge health or lose evidence
through their shared hook. Reproduced the disabled scan in
[`independentReceives`](../../test/test_shared_bus.cpp) before the fix.
See `build/p59/receive-gate-failure.log`. Added `Config::receiveScope` to
express the existing independent permissions at admission. A null hook
still disables both. A supplied hook defaults to both for compatibility.
The regression now passes in both directions. The operation returns
`UNSUPPORTED` before dispatch, preserving health and TEMP selection.

### Adapter checks

PASS on the edited tree over `cbcbb88`. The existing Release UBSan trap
build passed 15/15 focused checks plus header isolation. Wire, IDF and
shared host tests cover all eight permission combinations, literal
frames, the six register maps, indeterminate ARA and failure boundaries.
The paired Release build passed 1/1 against the cached stage 58 peer
at `0791429f`. Both scripted samples were fresh (25 °C and −1 °C).

Three focused links passed with the default disabled permissions and
the dirty input stamp. Arduino S3 used two addresses at 1 kHz with the
[stage 58 local configuration](prompt_58.md#arduino-links) and managed
PlatformIO 6.2.0. Offline refresh warned about the shared uv cache.
The installed esptool 5.3.0 produced the image. Native IDF 5.5.5 linked
S3 with two addresses and P4 with the routed TMP102 peer. The later
[firmware checks](#firmware-evidence) used clean source. No upload or
physical action.

The 14 pinned PDF hashes, promptset and whitespace checks passed.
The three new files had no whitespace diagnostics. Git's no-index
comparison to the empty file returned 1 for the added content.

```powershell
cmake --build build/p59/trap --config Release --parallel 6 --target tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_cli_operations_test tmp11x_cli_parser_test tmp11x_cli_trace_test tmp11x_cli_fixture tmp11x_general_call_test tmp11x_alert_response_test tmp11x_sync_api_test tmp11x_register_transport_test tmp11x_binding_test tmp11x_header_checks *> build/p59/adapters-build.log
ctest --test-dir build/p59/trap -C Release -R '^(arduino_adapter|idf_adapter|shared_bus|cli_operations|cli_parser|cli_trace|general_call|alert_response|sync_api|binding|register_transport)_cpp$|^(cli_golden|doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error

cmake -S examples/shared_bus -B build/p59/paired -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_WITH_TMP1X2=ON -DBUILD_TESTING=ON "-DFETCHCONTENT_SOURCE_DIR_TMP1X2=$PWD/build/p58/peer" *> build/p59/paired-configure.log
cmake --build build/p59/paired --config Release --parallel 6 *> build/p59/paired-build.log
ctest --test-dir build/p59/paired -C Release --output-on-failure --no-tests=error
.\build\p59\paired\tmp11x_shared_bus_consumer.exe

$env:PLATFORMIO_PLATFORMS_DIR="$PWD/build/p34-cache/platforms"
$env:PLATFORMIO_PACKAGES_DIR="$PWD/build/p34-cache/packages"
$env:PLATFORMIO_CACHE_DIR="$PWD/build/p34-cache/cache"
$env:PLATFORMIO_BUILD_DIR="$PWD/build/p59/wire-s3"
$env:PLATFORMIO_BUILD_SRC_FLAGS="-DTMP11X_SCL_HZ=1000 -DTMP11X_ADDRESS=0x48 -DTMP11X_SECOND_SENSOR=1"
.\scripts\pio.cmd run -e esp32s3dev -j 6 -c build/p58/local.ini *> build/p59/wire-s3.log

$root = $PWD.Path.Replace('\','/')
$env:CCACHE_DIR="$root/build/p58/ccache"
$env:IDF_COMPONENT_CACHE_PATH="$root/build/p58/component-cache"
. C:/esp/activate.ps1 5.5.5 *> build/p59/activate.log
$py='C:/esp/v5.5.5/tools/python_env/idf5.5_py3.12_env/Scripts/python.exe'
$defaults="$root/examples/esp_idf/p4/sdkconfig.defaults;$root/build/p58/direct.defaults;$root/build/p58/peer.defaults"
& $py "$env:IDF_PATH/tools/idf.py" -C "$root/examples/esp_idf/p4" -B "$root/build/p59/p4" -D IDF_TARGET=esp32p4 -D TMP11X_WITH_TMP1X2=ON -D "FETCHCONTENT_SOURCE_DIR_TMP1X2=$root/build/p58/TMP1x2" -D "SDKCONFIG_DEFAULTS=$defaults" build *> build/p59/p4.log
& $py "$env:IDF_PATH/tools/idf.py" -C "$root/examples/esp_idf/basic" -B "$root/build/p59/idf-s3" -D IDF_TARGET=esp32s3 -D TMP11X_SECOND_SENSOR=ON build *> build/p59/idf-s3.log

python -B scripts/check_references.py
python -B scripts/check_promptset.py
git diff --check HEAD
git diff --no-index --check -- /dev/null examples/common/BusFrames.h
git diff --no-index --check -- /dev/null examples/common/RegisterPolicy.h
git diff --no-index --check -- /dev/null test/support/AdapterRegisters.h
```

## Independent review

Reviewed the cumulative `bus-commands` diff from `f2f9665` through
`ba9fd005ab6641fc1f11490e04296a85b7975b7f`. The latter matched the adapter
request's subject and 31 paths over `cbcbb88`. Wrapper receipt
`20261214-033404-native-16688` passed 53/53 on the edited parent tree.
The wrapper recorded the commit at 03:35:42 and equality with origin/main
at 03:35:45 Prague time. No deferred changes.

Two independent read-only reviewers worked in parallel on segment reset
and on ARA and retained TEMP. Both returned final findings. The lead
verified them on source, reviewed the adapters, CLI, register fixture
and six-model traces, and checked F03, F09, F12 and X02–X04. Rechecked
the [pinned pages](#pinned-ti-evidence), including LOW outlasting pin
release in figures 23, 7-5 and 7-6. Neither that conflict nor TMP116
startup BUSY is resolved by the fake. TMP1x2 was still clean at
`0d5b1ab`. Kept its free-function convention and preserved raw replies
outside the device address range.

- The reset reviewer identified lost history after a timed locked word.
  [lostIdleProof](../../test/test_general_call.cpp) injects `04=C000` through
  an alias, checks both `0000` and `8000` idle outcomes, invalidates the
  aliases and tries to broadcast. Previously `0000` erased the address
  hazard. [DeviceEvidence](../../src/DeviceEvidence.cpp) now retains it
  separately from current permission. Invalidation requires another
  timed idle read. An ordinary clear read still permits zero broadcasts.
- The read reviewer found that [the fake](../../test/support/FakeTmp11xDevice.cpp)
  could consume READY on a zero-budget retained receive. It now rejects
  that frame before reading TEMP. [forbiddenFixtureTransfers](../../test/test_register_transport.cpp)
  checks the count and untouched READY. Clarified the receive signature,
  frame lengths, operation budgets, adapter enables and TEMP ledger entries.
- The lead reproduced a false empty scan with an address NACK from the
  mux selector. [IdfTransport](../../examples/esp_idf/basic/main/IdfTransport.h)
  now distinguishes a selector failure from a NACK at `0C`. The
  [routed regression](../../test/test_shared_bus.cpp) requires an
  indeterminate result with native detail, one selector attempt and zero
  target reads. The pinned SDK still cannot classify an empty receive.

### Review checks

Reused the Release UBSan trap and paired profiles above with the same
tool versions. The first two commands reproduced all three failures on
the review input with new tests (`build/p59/review-before.log`). After
fixes, 23/23 focused checks and header isolation passed on the edited tree.

```powershell
cmake --build build/p59/trap --config Release --parallel 6 --target tmp11x_general_call_test tmp11x_register_transport_test tmp11x_shared_bus_test *> build/p59/review-before-build.log
ctest --test-dir build/p59/trap -C Release -R '^(general_call|register_transport|shared_bus)_cpp$' --output-on-failure --no-tests=error *> build/p59/review-before.log
cmake --build build/p59/trap --config Release --parallel 6 --target tmp11x_general_call_test tmp11x_register_transport_test tmp11x_alert_response_test tmp11x_sync_api_test tmp11x_reset_test tmp11x_reset_outcomes_test tmp11x_unverified_reset_test tmp11x_eeprom_test tmp11x_diagnostics_test tmp11x_apply_test tmp11x_adoption_test tmp11x_trigger_test tmp11x_acquisition_test tmp11x_measurement_jobs_test tmp11x_job_lifecycle_test tmp11x_alert_comparator_test tmp11x_arduino_adapter_test tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_cli_operations_test tmp11x_header_checks *> build/p59/review-build.log
ctest --test-dir build/p59/trap -C Release -j 3 -R '^(general_call|register_transport|alert_response|sync_api|reset|reset_outcomes|unverified_reset|eeprom|diagnostics|apply|adoption|trigger|acquisition|measurement_jobs|job_lifecycle|alert_comparator|arduino_adapter|idf_adapter|shared_bus|cli_operations)_cpp$|^(doxygen_public|register_ledger|register_ledger_regressions)$' --output-on-failure --no-tests=error *> build/p59/review-tests.log
cmake --build build/p59/paired --config Release --parallel 6 *> build/p59/review-paired-build.log
ctest --test-dir build/p59/paired -C Release --output-on-failure --no-tests=error
.\build\p59\paired\tmp11x_shared_bus_consumer.exe
python -B tools/check_register_ledger.py
python -B tools/test_check_register_ledger.py
python -B scripts/check_references.py
python -B scripts/check_promptset.py
git diff --check f2f9665 HEAD
git diff --check HEAD
```

Paired test passed 1/1 with fresh 25 °C and −1 °C results. Repeated the
[three focused links](#adapter-checks) with log names prefixed `review-`.
Native IDF 5.5.5 S3 two-address and P4 paired linked. Managed PlatformIO
6.2.0 linked Arduino S3 two-address at 1 kHz. Offline uv cache access
failed during dependency refresh. Installed esptool 5.3.0 produced the
image. These links used the edited tree with permissions off. Six-model
ledger validation, 35 regressions, 14 pinned hashes, 70-stage promptset
and whitespace checks passed. The wrapper owns native checks, commit and
sync for this review.

## Clean-source acceptance

The review commit `d65e88327057b97f46f3d6d056c196c99a3eaab8` matched
the requested subject and all 16 paths over `ba9fd00`. Receipt
`20261214-035113-native-36364` passed 53/53 on the edited parent tree.
The wrapper committed at 03:52:51 and verified main equal to origin/main
at 03:52:54 Prague time. No deferred changes. The closure request covers
documentation only. Its commit and sync are pending wrapper verification.

### Host evidence

Receipt `20261214-035257-acceptance-63200` matched the full review SHA
and clean source fingerprint. Whitespace, configure, build and Release
CTest passed using the [first three host commands](prompt_58.md#host-and-shared-consumers).
The full trap build used the same MinGW GCC 15.1.0 and CMake 4.0.1.
All 40 generated C++ flag files contained `-O3 -DNDEBUG`,
`-fsanitize=undefined` and `-fsanitize-undefined-trap-on-error`.

```powershell
cmake --build build/p59/trap --config Release --parallel 6 *> build/p59/d-build.log
ctest --test-dir build/p59/trap -C Release -j 3 --output-on-failure --no-tests=error *> build/p59/d-tests.log
python -B scripts/check_references.py
git diff --check f2f9665 HEAD
```

Both inventories matched by name and passed 53/53 (Release 77.35 s,
trap 96.39 s). The six-model traces cover reset admission, invalidation
and requalification, ARA bytes and stop reasons, retained TEMP and
ordinary-route exclusions. The adapter tests exercised enables off and
on, including the TMP116/N write refusal at `07`. All three review
regressions passed. The suites also covered the ledger and its 35
regressions, public Doxygen, packaging, CLI and offline runner. All
14 pinned reference hashes and the cumulative whitespace check passed.

Repeated the [paired build, test and executable](#review-checks).
The build passed (`build/p59/d-paired.log`), the peer test passed 1/1
and the consumer reported fresh 25 °C and −1 °C results.
Both local peer trees matched all 111
files in `build/p58/peer.tar` at `0791429f8fce1170e2082f1b011456fc461318b8`.

### Firmware evidence

Used the full review SHA for every build and image check. Preserved
eight earlier IDF records in `build/p59/prior-idf-records` before reuse.

- [ESP-IDF commands](prompt_58.md#esp-idf-links) passed 11/11 with
  5.5.5 at `b774170ff46c393eeb5e495ea37936038d3f4f4f`. Before activation,
  set `CCACHE_DIR` and `IDF_COMPONENT_CACHE_PATH` to the absolute paths
  of `build/p58/ccache` and `build/p58/component-cache`. S2 and S3 linked
  minimal, basic and address profiles. S3 also linked two-address and
  bench. P4 linked default, direct and paired with the stage 58 defaults
  and pinned local peer. Logs are `build/p59/d-esp32s*.log` and
  `build/p59/d-p4-*.log`.
- [Arduino commands](prompt_58.md#arduino-links) passed 7/7 using
  `scripts/pio.cmd`, managed PlatformIO 6.2.0, Arduino 3.3.11,
  `build/p58/local.ini` and `build/p34-cache`. Used six jobs and
  `build/p59/$t-$variant` for every profile. S2 and S3 linked default,
  boundary and bench. S3 also linked address. The dependency refresh
  could not open the uv cache. Installed esptool 5.3.0 produced the
  images. Logs are `build/p59/d-arduino-*.log`.

`tools/check_firmware_image.py` passed for all 18 images. All 13 CLI
receipts matched the source SHA and local ELF and binary hashes.
`tools/check_fixture_flash.py` passed offline for the IDF and Arduino
S3 address and bench sets. Rechecked sizes and SHA-256 for all 30
listed files. The firmware kept all three permissions off.

### Integration

Stage 60 consumes `bus-commands` and connects production session states
to the reset vetoes exercised through test access in [segment tests](../../test/test_general_call.cpp).
Stage 61 owns CLI and runner commands. COMMON batches deliberate CI.
This acceptance skipped deliberate remote CI, uploads and physical commands.
Stage 64 requires action-specific fixture grants. The adapter timing
and controller quiescence questions from stages 34 and 35 remain open.

On the closure documents, `python -B scripts/check_promptset.py` and
`git diff --check HEAD` passed.
