# Prompt 33 — Native correctness and source-consumer qualification

## Phase a — Requirements and baseline

**PARTIAL, 2026-12-01.** All six inputs and the fifteen prerequisite stage acceptance reports are present. Stage 33 owns `native-qualification`. It must show that the registered Release suite exercises the six BOM selections, that the core stays within its resource and bus contracts, and that an isolated C++17 application can build and run with tests off. Phase a inspected the sources and receipts. Implementation starts in phase b. [Prompt 33](../prompts/33_native-suite.md), [handoff inventory](../prompts/HANDOFFS.md), [verification layers](../prompts/VERIFICATION.md).

**Baseline.** HEAD, `main` and `origin/main` agreed on `1ce08fda5da36699ef84867cd0e54fff4258b734` with a clean tracked tree. The sandbox also lists the owner's untracked `.claude/settings.local.json`. The subject “Close six-model variant fixture acceptance” and parent `8486f91b47e47a45bad85206b7b2a8c870856178` match `commit_20261201-094203.json`. Its complete diff updates X03 in `docs/feature-coverage.md`, the stage 32 completion row in `docs/prompts/PROGRESS.md`, its entry in `docs/reports/index.md` and the acceptance section in `docs/reports/prompt_32.md`. The wrapper logged docs PASS at 09:46:09 Prague, committed at 09:46:10 and verified upstream equality at 09:46:14. The docs receipt is `local-checks/20261201-094608-docs-43656/receipt.json`. The separate clean-source acceptance receipt at `local-checks/20261201-094203-acceptance-89140/receipt.json` identifies the parent. Its `04.log` records 30/30 tests, exit 0 in 0.96 s. [Stage 32 acceptance](prompt_32.md#phase-d-acceptance).

### Verified inputs

| Artifact | Actual source and accepted evidence |
| --- | --- |
| `host-test-entrypoint` (10) | The [root CMake file](../../CMakeLists.txt) registers the tests documented in the [host inventory](../testing.md). Stage 10 accepted six suites on `a3994f4`. Discovery now lists 25 C++ and five Python tests. All 26 `test/test_*.cpp` files belong to targets, including the command-table cases called by the transport executable. [Stage 10](prompt_10.md) |
| `sync-api` (27) | [Public device](../../include/TMP11x/TMP11x.h), [implementation](../../src/TMP11x.cpp), [six-model consumer integration](../../test/test_sync_api.cpp). On `f526449`, the extracted example printed `0.1.0` with tests off and the callback fixture ran against the archive-built library. The current [consumer](../../examples/native_consumer/CMakeLists.txt) uses `add_subdirectory` and links the library's public include path and C++17 requirement. [Stage 27 acceptance](prompt_27.md#phase-d-acceptance) |
| `variant-fixtures` (32) | On all six selections, `publicRoutesPreserveEeprom` compares frames at address `0x4B`, including low-limit bytes `03 FB 00` and high-limit bytes `02 12 80`. `bomGradeAcrossRoutes` preserves BOM selection when two routes return `0x2117`. `reportedOutsideInterference` checks historical alerts and sample provenance after invalidation. The stage 32 receipt above covers these cases. [Transport](../../test/test_register_transport.cpp), [binding](../../test/test_binding.cpp), [alerts](../../test/test_alert_comparator.cpp) |
| `fault-closure` (31) | On `7d41d0e`, 30 Release and 30 GCC UBSan-trap suites passed. `interruptEveryApplyPhase` covers 73 CONFIGURE/RECOVER callback positions on TMP117 across both limit orders, with explicit recovery and checks of CONFIG, both limits, offset, trust and generation. `interruptEveryReadPhase` covers 16 READ positions. Six-model replay also has its own parity tests. Clean-source receipt `local-checks/20261201-084204-acceptance-19284/receipt.json` and `build/p31b/acceptance-ubsan-tests.log`. [Configuration jobs](../../test/test_configuration_jobs.cpp), [measurement jobs](../../test/test_measurement_jobs.cpp), [stage 31 acceptance](prompt_31.md#phase-d-acceptance) |
| `feature-ledger` (5) | The [feature ledger](../feature-coverage.md) and [coverage requirements](../prompts/FULL_COVERAGE.md) each contain 46 distinct rows (R01–R18, F01–F20, X01–X08). Stage 5 accepted its ledger on `a331cf5`. The [machine-readable facts](../registers/tmp11x.json), validator and 31 current regression cases passed in phase a. Each row still needs a stage 33 disposition against the current suite. [Stage 5](prompt_5.md) |
| `register-fake` (12, extended through 32) | [Fixture interface](../../test/support/FakeTmp11xDevice.h) and [implementation](../../test/support/FakeTmp11xDevice.cpp) retain bytes, counts and outcomes separately. Stage 12 accepted the initial fake on `624db94` with 8/8 suites. The stage 32 build exercises programmed startup cells, separate addressed-reset outcomes, failed writes that may take effect, and failed CONFIG/TEMP reads that may consume flags. [Reset cases](../../test/test_reset_outcomes.cpp), [fixture limits](../testing.md#limits-of-the-register-fixture), [stage 12](prompt_12.md) |

### Source audit

The three sibling checkouts reported clean status and matching local HEAD and tracking refs. TMP1x2 registers separate CTest jobs with finite timeouts and checks framework includes and forbidden calls in core sources. ADS1115 counts callbacks before and after bind. OPT4001 compares the error code, signed detail and message. Use these verification patterns with TMP11x's own command table, typed errors and literal wire vectors. The sibling register models and framework stubs do not supply TMP11x expectations. [TMP1x2 registration at 0791429](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/CMakeLists.txt#L38-L63), [contract checker](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/tools/check_contracts.py), [ADS1115 tests at 1aab07b](https://github.com/janhavelka/ADS1115/blob/1aab07bb84d7494422632eda500913ebf3bee660/test/test_basic.cpp#L312-L315), [OPT4001 tests at f17d494](https://github.com/janhavelka/OPT4001/blob/f17d4944640145773d3331e155a5bc728fcc4c66/test/test_basic.cpp#L305-L309).

The pinned TMP116/N pp. 17, 24–31, TMP117/M/N pp. 18, 25–32 and TMP119 pp. 20, 32–39 cover startup, TEMP, CONFIG, lock/busy, shadow/offset maps and identity. In particular, `0x07` is EEPROM3 on TMP116/N and signed OFFSET on the other four selections. Preserve both TMP116 startup BUSY indications, alternate owned-shot MOD readbacks and scripted reset outcomes. Continuous TEMP byte coherence (F08), offset/comparator ordering (F10) and physical accuracy (F17) retain their fixture or metrology gates. [Reference manifest](../reference/manifest.json), [silicon notes](../prompts/SILICON.md), [behavior vectors](../registers/behavior-vectors.json).

### Phase b work

Two independent read-only reviews examined the literal vectors and bus exclusions, and the public operation and resource contracts. The lead checked the findings against the tests, callback sites and CTest registrations.

| Area | Work to qualify the current revision |
| --- | --- |
| Release test registration | CTest discovery reports 30 tests and zero explicit `TIMEOUT` properties. Add a finite timeout to every registered case, verify nonempty discovery, retain Release-active checks and confirm failures propagate to the process exit code. The current strict C++17/warnings loop omits `tmp11x_version_test`. Cover that target and the header checks. Keep registration in the existing root CMake entrypoint. |
| Public include and runtime boundary | Two dedicated header translation units cover Config and Status. Register independent compilation for all eight public headers and the shipped detail header, with only the exported include path. The current `allocationFreeLifecycle` counts ordinary allocations on a synthetic step, cancellation and identity failure. Exercise successful public initialization, configure/recover and acquisition with fixed-storage callbacks. Check exact bus and clock activity and zero allocation deltas. Inspect core sources and library dependencies for direct allocation, waits, logging and global bus init/reset. The vector-backed register fake allocates its trace in the test harness. [Lifecycle cases](../../test/test_job_lifecycle.cpp), [value types](../../test/test_value_types.cpp) |
| Literal and negative cases | Retain signed endpoints, half-count rounding, all 65,536 round trips, 3,072 steady profiles, all address bytes, ID masks/revisions, and destructive-read alternatives. The protected-word sweep tries every 16-bit payload with each of five valid purposes. Add invalid underlying write-purpose values, exact status/output preservation and zero callbacks on refusal. Verify the only two production I²C dispatch sites use the bound address and checked frames. Use a deliberately corrupted fake-bus trace to verify detection of a wrong address or prohibited data write. Cover X01–X04 and X08 across synchronous, diagnostic, cooperative and harness entry points, including reset and recovery. Trace pointer writes for normal reads separately from data writes. [Signed vectors](../../test/test_temperature.cpp), [CONFIG](../../test/test_configuration.cpp), [identity](../../test/test_identity.cpp), [checked transport](../../src/RegisterTransport.cpp) |
| Public contract and coverage ledger | Map each R/F/X row to a named registered case, a documented exclusion or an outstanding owner's evidence. Verify unmanaged and explicit zero offsets, clean/dirty read admission, prior binding after rejected rebind, guard renewal, retained alerts after generation changes, clock disagreement and late success, busy active/retained slots, exhausted token issuance, and stale conversions across reconfiguration. Reuse the interruption/replay matrices and add cases where the mapped test cannot detect the specified failure. Distinguish the TMP114/TMP118 identity traces (including coincidental compatibility) from the other documented X07 exclusions. [Acquisition](../../test/test_acquisition.cpp), [binding](../../test/test_binding.cpp), [public replay](../../test/test_sync_api.cpp), [coverage ledger](../feature-coverage.md) |
| Source consumer | The default example points two levels up to library source. It exercises missing callbacks on all six models and prints the linked version. Its callback-driven success path runs under `sync_api_cpp`. Repeat qualification from a fresh isolated source export, checking all compiler inputs, tests-off discovery, exact stdout and exit. Exercise the six-model public callback cases against that same built library. Record the archive revision or fingerprint. [Consumer main](../../examples/native_consumer/main.cpp), [shared measurement function](../../examples/native_consumer/read_temperature.h) |

### Verification plan

The wrapper owns the MinGW Makefiles Release configure/build and unfiltered CTest. Its build directory is `build/agent-loop/local-verification/host`, with `TMP11X_BUILD_TESTS=ON`, GCC 15.1.0, GNU Make 4.4.1, CMake/CTest 4.0.1, Python 3.12.10 and Release flags `-O3 -DNDEBUG`. Phase a used discovery only. This focused selection lists 12 existing cases. Extend it for each added case and check the new count.

```powershell
$native = 'build/agent-loop/local-verification/host'
$focus = '^(version|value_types|register_transport|configuration|temperature|identity|binding|apply|sync_api|job_lifecycle|configuration_jobs|measurement_jobs)_cpp$'
$targets = 'version value_types register_transport configuration temperature identity binding apply sync_api job_lifecycle configuration_jobs measurement_jobs'.Split(' ') | ForEach-Object { 'tmp11x_' + $_ + '_test' }
cmake --build $native --config Release --parallel 4 --target $targets
ctest --test-dir $native -C Release --show-only=json-v1
ctest --test-dir $native -C Release -R $focus --output-on-failure --no-tests=error
```

For the header check, compile one input per header, using the relative path beneath `include/`. Each compiler invocation must exit zero. The test target should enforce this in ordinary builds. For the separate instrumented build, run the complete suite and retain the configure/build/test logs.

```powershell
Get-ChildItem include/TMP11x -Recurse -Filter *.h | ForEach-Object {
  $header = $_.FullName.Substring((Resolve-Path include).Path.Length + 1).Replace('\','/')
  "#include <$header>" | g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude -fsyntax-only -x c++ -
  if ($LASTEXITCODE -ne 0) { throw "Header failed: $header" }
}
$san = 'build/p33-ubsan'
cmake -S . -B $san -G 'MinGW Makefiles' -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON '-DCMAKE_CXX_FLAGS=-fsanitize=undefined -fsanitize-undefined-trap-on-error'
cmake --build $san --config Release --parallel 4
ctest --test-dir $san -C Release -j 4 --output-on-failure --no-tests=error
```

The stage 31 GCC trap profile is available. ASan and reporting UBSan previously failed to link their runtime libraries. No host clang++ or cl was found on PATH or in the standard LLVM/Visual Studio installations, and WSL reports it is uninstalled. Repeat discovery at acceptance. If a compatible host clang++ is available, use `cmake -S . -B build/p33-clang -G Ninja -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON`, `cmake --build build/p33-clang --parallel 4`, then `ctest --test-dir build/p33-clang -C Release --output-on-failure --no-tests=error`. Record the actual compiler, supported sanitizers and execution results.

Use an empty export directory for each consumer run. Phase b can copy the same source paths from its working tree. For clean-revision acceptance use the following source archive. Inspect its members, and check `compile_commands.json` for the extracted source and include paths. No sibling tree, framework, test support or reference PDF is required to build the consumer.

```powershell
$export = 'build/p33d-source'
$consumer = 'build/p33d-consumer'
New-Item -ItemType Directory $export | Out-Null
git archive --format=tar --output=build/p33d-source.tar HEAD CMakeLists.txt include src examples/native_consumer library.json LICENSE
tar -tf build/p33d-source.tar
tar -xf build/p33d-source.tar -C $export
cmake -S "$export/examples/native_consumer" -B $consumer -G 'MinGW Makefiles' -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=OFF -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE -DCMAKE_DISABLE_FIND_PACKAGE_Git=TRUE -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build $consumer --config Release --parallel 4
ctest --test-dir $consumer -N
$output = & "$consumer/tmp11x_native_consumer.exe"
if ($LASTEXITCODE -ne 0 -or "$output" -cne (Get-Content "$export/library.json" -Raw | ConvertFrom-Json).version) { throw 'Consumer output or exit mismatch' }
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror "-I$export/include" "-I$export/examples/native_consumer" test/test_sync_api.cpp test/support/FakeTmp11xDevice.cpp "$consumer/tmp11x/libTMP11x.a" -o "$consumer/packaged_fixture.exe"
& "$consumer/packaged_fixture.exe"
```

Expect zero registered tests in the tests-off build, one version line (currently `0.1.0`) and exit 0 from both executables. The second command-line build links the separate test harness to the same exported library.

**Checkpoint.** Phase a verified the 14 pinned PDF hashes, six-model ledger, 31 ledger regressions, managed PlatformIO Core 6.2.0 (`scripts/pio.cmd --version`), promptset, version sync, documentation links and whitespace. Phase c reviews the implemented diff and the strength of the assertions. Phase d requires clean-source wrapper acceptance on the final source revision plus the focused tests, independent header builds, supported compiler/sanitizer runs, isolated consumer, reconciled ledger and the documentation checks. Record tool versions, test counts, durations, exits and unavailable profiles. Any acceptance fix requires a new receipt before closure.

Audit 51 follows 33 in the [sequence](../prompts/SEQUENCE.json). Stages 34–36 own full MCU links, 37–39 extend the host suite for CLI/runner coverage, 40–41 own authorized physical fixtures, 42 owns installed-package relocation, and 43 owns the first deliberate remote CI checkpoint. There is no tracked workflow at this baseline. [Verification policy](../prompts/VERIFICATION.md).
