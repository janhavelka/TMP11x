# Stage 38 — Device operations and firmware CLI

## Phase a intake

**PARTIAL, 2026-12-01.** The stage 37 closure is synchronized. Intake inspected the clean tracked tree on `main` at `883582b02c3b96c628e2447de97cb258b1b5746c`, tracking `origin/main`. Its sole parent is the accepted source `4c70432e7abe8ba283a954a97bfac8cf4a801436`. The actual diff and subject match `commit_20261201-202713.json`. The four changed paths are `docs/feature-coverage.md`, `docs/prompts/PROGRESS.md`, `docs/reports/index.md` and `docs/reports/prompt_37.md`. The wrapper recorded documentation checks at 20:40:20 Prague time, commit at 20:40:22 and upstream equality at 20:40:29. The local Claude settings file was present and left untouched.

The clean-source wrapper receipt `local-checks/20261201-202714-acceptance-35360/receipt.json` covers the parent, including all 35 registered tests. The closure checks are in `local-checks/20261201-204003-docs-34512/receipt.json`. No stage 38 test or CLI firmware image has been accepted yet. [Stage 37 acceptance](prompt_37.md#phase-d-acceptance)

### Verified inputs at the baseline

| Consumed artifact | Implementation and evidence inspected | What stage 38 inherits |
| --- | --- | --- |
| `cli-baseline`, `cli-protocol` (37) | `examples/common/{Tmp11xCli.h,Tmp11xCli.cpp,CliObservations.cpp}`, `test/cli/{fixture.cpp,parser.cpp,test_golden.py}`, literal transcripts, [protocol v1](../cli-protocol.md) and [observation fields](../cli-observations.md) | The route table already validates the reserved forms. Extend the same parser, formatter and compiled fixture. Preserve boot/session checks, request watermark, byte bounds and short-write handling. |
| `limits-alert` (22), `offset-feature` (23) | `include/TMP11x/TMP11x.h`, `src/{TMP11x,Apply}.cpp`, `test/test_{limits,alert_comparator,apply,trust}.cpp` | Typed setters validate the entire desired profile. The apply engine orders limit writes and guards managed offset. Disengaging offset management preserves the hardware value. |
| `readonly-eeprom` (24), `device-reset` (25), `diagnostics` (26) | `src/{CommandTable,Diagnostics,Reset}.cpp`, `test/test_{eeprom,reset,diagnostics}.cpp` | Model-specific shadow maps, identity-first snapshots with partial observations and possible flag loss, and guarded addressed reset are available through public APIs. |
| `configuration-jobs` (29), `measurement-jobs` (30), `fault-closure` (31) | `src/{Operations,Apply,Acquisition}.cpp`, `test/test_{configuration_jobs,measurement_jobs,job_lifecycle}.cpp` | Stage 28's active/pending slot, six connected job kinds, finite admission deadline, matching take and last physical observation cover the required operations. The fault tests exercise interrupted transfers and explicit recovery after power loss. |
| `host-test-entrypoint` (10) | Root `CMakeLists.txt`, [testing guide](../testing.md) and `test/support/FakeTmp11xDevice.{h,cpp}` | The tests-on CMake profile registers the compiled parser and golden fixture. Extend those checks and register every new suite there. |

Both backend sources are available. Arduino `setup()` calls the fixed observation routine and `loop()` drains its report. IDF `app_main()` binds fixed sensor instances, polls their observations and writes its boot report. Both supply a bounded console, adapter counters, clock, source revision, ELF digest and boot nonce. The root `platformio.ini` source filter and `examples/esp_idf/basic/main/CMakeLists.txt` currently omit the shared CLI. The two-device IDF image owns handles for its configured addresses only. Preserve the board's route ownership on bind and discovery. [Arduino entry point](../../examples/arduino/main.cpp) · [Native IDF entry point](../../examples/esp_idf/basic/main/main.cpp)

### Source and review decisions

The exact-part register maps, TEMP, CONFIG and address 0x07 were checked in SBOS740A pp. 24–26, 30, SNOSD82D pp. 25–28, 31 and SNIS236 pp. 32–35, 38. TMP116/N uses 0x07 for EEPROM3 and lacks addressed reset. TMP117/M/N and TMP119 use 0x07 for signed offset. Preserve selected BOM model, identity compatibility, observation timestamp, destructive-read mask and configuration trust as distinct fields. [Pinned sources](../reference/manifest.json) · [Register ledger](../registers/tmp11x.json)

The read-only sibling checkouts were clean at their local tracking refs. TMP1x2 `0791429f8fce1170e2082f1b011456fc461318b8`, `examples/common/Tmp1x2Cli{,Diagnostics,Output}.cpp`, demonstrates bounded one-shot polling, timeout reporting and an owner auto/manual control. Its watch implicitly triggers in shutdown. TMP11x requires the explicit `--oneshot` option. OPT4001 `f17d4944640145773d3331e155a5bc728fcc4c66`, `examples/01_basic_bringup_cli/main.cpp`, warns that a FLAGS read clears latched flags. Apply that disclosure to the actual TMP11x TEMP and CONFIG effects. Its clear commands have no place in this grammar.

Two independent read-only intake reviews covered mutation safety and owner scheduling. The lead checked the findings against the route table, reply storage, public setters, model gates, diagnostics and poll/result paths. The current help formatter has a 192-byte token buffer, the reply holds ten rows, and pending output stalls input. Simply enabling every route would break multiword help and cannot implement an interruptible 65,535-sample watch. These are phase-b implementation and regression-test requirements.

### Deliverables and acceptance cases

| Scope | Required behavior and evidence |
| --- | --- |
| Lifecycle and volatile settings | Implement the frozen v1 forms for bind, unbind, end, begin, invalidate, recover, mode, cycle, avg, limits, alert, offset, reset and oneshot over the public API. `shutdown` calls the same typed setter as `mode shutdown`. Pass both limits in low/high order and signed counts in units of 1/128 °C. For `offset unmanaged`, clear the optional counts on a copy of the current profile and configure with the existing binding. Check capability for both standalone offset forms. End/begin retains binding and renews startup proof. External power loss requires explicit invalidation and recovery. |
| Safety, precision and negative cases | Exercise each grammar form with valid and invalid input across applicable models. Check actual callback addresses, pointers and data frames. Malformed/raw requests, startup seeds, foreign sessions, incompatible models and excluded TMP114/TMP118 UID, ARA 0x0C, general call 0x00, EEPROM_UL writes and shadow writes must offer no path to a forbidden transfer. Exercise busy/unlocked guards, both limits, all alert settings, shadow maps and offset ownership. Report old cache age, complete and ambiguous destructive reads, one-shot evidence, dirty/trusted profile and unknowns. One-shot under desired continuous mode refuses before I/O, including watch. |
| Jobs, output and scheduling | Support all six starts, default auto, manual step, cancel and matching result. The driver owns token, deadline and terminal status. Poll at most one transfer per owner turn, including an explicit step. Test deadlines through host delay and stalled output, BUSY isolation, wrong token, cancellation after a possible write and take exactly once. Emit admission, indexed `type=operation` with physical outcome/evidence, then the counted retrieval terminal in their v1 roles. |
| Watch, stop and help | Exercise finite counts 1–65535 and positive intervals, default TEMP observation, explicitly timed guarded one-shots, quiet framing and stop between samples. Specify sample correlation and terminal accounting, keep bounded storage under backpressure, and preserve partial effects on bus-silent stop. Persistent setters retain their desired values. Any temporary restoration uses guarded stable fields and preserves unmanaged calibration. Fit complete shared help in valid bounded records. Test maximum-width tokens, output loss and recovery at the wire boundary. |
| Firmware and handoff | Attach the same grammar, help and bounded feed/drain/service loop to the Arduino and native IDF basic apps. Keep boot bind-only and bus-silent, discovery explicit, unconsumed input and output suffixes intact, and session nonzero. Verify app metadata and adapter counters are passive. Keep the CLI out of the portable library. Record protocol, target/profile, toolchain, source/build ID, ELF/BIN hashes and full-link result or precise gate per backend in `docs/firmware-cli-handoff.md`. |

`cli-complete` includes the shared routes, help, executable host cases and updated protocol, testing, example and R/F/X coverage documentation. `firmware-cli-handoff` identifies the linked runner images. Stage 39 consumes both and the compiled fixture. Stage 40 needs one matching image and authorized fixture. Stages 42/43 refresh links affected by later changes. [Stage requirements](../prompts/38_cli-device-operations.md) · [Handoffs](../prompts/HANDOFFS.md)

### Verification commands

The wrapper owns the MinGW Release build and complete registered suite for each code checkpoint. At phase d require a clean receipt for the resulting source SHA. For focused CLI, job and backend evidence, run the last command after the relevant tests are registered. Inspect its test names and require each new suite to execute.

```powershell
cmake -S . -B build/agent-loop/local-verification/host -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON
cmake --build build/agent-loop/local-verification/host --config Release --parallel 4
ctest --test-dir build/agent-loop/local-verification/host -C Release -j 4 --output-on-failure --no-tests=error
ctest --test-dir build/agent-loop/local-verification/host -C Release -R '^(cli_.*|(job_lifecycle|configuration_jobs|measurement_jobs|arduino_adapter|idf_adapter)_cpp)$' --output-on-failure --no-tests=error
```

For fresh links, use the edited project source selections. Under `build/p38/` prepare `default.ini` and `edges.ini` from the **current** root `platformio.ini` using separate workspace directories `build/p38/default` and `build/p38/edges`. Apply the installed compiler location override from `build/p52d/default.ini`. For the edges profile retain the audit's S2 39,063 Hz and S3 1,000 Hz/two-device flags. Use the existing managed package cache. Repeat on the accepted source SHA in a fresh output directory (use `p38d` for `p38` throughout).

```powershell
$cache = (Resolve-Path build/p34-cache).Path
$env:PLATFORMIO_PLATFORMS_DIR = "$cache/platforms"
$env:PLATFORMIO_PACKAGES_DIR = "$cache/packages"
$env:PLATFORMIO_CACHE_DIR = "$cache/cache"
$env:PYTHONPATH = "$cache/packages/tool-esptoolpy"
scripts/pio.cmd run -j 4 -c build/p38/default.ini -e esp32s2dev -e esp32s3dev
scripts/pio.cmd run -j 4 -c build/p38/edges.ini -e esp32s2dev -e esp32s3dev
```

In a separate PowerShell session, build the affected native IDF basic profiles with the installed SDK. The stage 36 P4 consumer and the minimal example have separate entry points. Recheck them if their inputs change.

```powershell
. C:/esp/activate.ps1 5.5.5
$idfPython = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts/python.exe'
$env:IDF_PY_BUILD_JOBS = '4'
foreach ($chip in 'esp32s2','esp32s3') {
    foreach ($second in $(if ($chip -eq 'esp32s3') { 0,1 } else { 0 })) {
        & $idfPython "$env:IDF_PATH/tools/idf.py" --ccache -C examples/esp_idf/basic -B "build/p38/basic-$chip-$second" -D "IDF_TARGET=$chip" -D "TMP11X_SECOND_SENSOR=$second" build
        if ($LASTEXITCODE) { throw "IDF link failed for $chip, second sensor $second" }
    }
}
```

Check each full link's map/compile inputs for the common processor and final routes. Check the IDF image uses its native console and drivers. Record SHA-256 for the application ELF and BIN, compare the BIN's embedded ELF digest (32 bytes at 0xB0), and verify the target and embedded source revision. Preserve `build/p52d/` as historical evidence. Its twelve pre-CLI links were qualified on `c7fdcae`. Stage 34/35 retain hard transfer wall-time and post-fault quiescence. Stage 36 retains first busy-bus clear and electrical margins.

**Intake checks.** Python 3.12.10 passed `python -B scripts/check_references.py` (14 pinned PDFs), `python -B tools/check_register_ledger.py` (six BOM models), `python -B tools/test_check_register_ledger.py` (31 cases) and `python -B tools/check_version_sync.py`. `scripts/pio.cmd --version` selected `C:/pio/penv/Scripts/pio.exe`, Core 6.2.0. The installed IDF 5.5.5 activation script and entry point are present. `python -B scripts/check_promptset.py` passed for all 55 stages. `git diff --check` passed and the new report was checked separately for whitespace. Native and target builds are deferred to the implementation and acceptance checkpoints. Physical work is BLOCKED without a directly verified fixture grant. Stage 43 owns deliberate remote CI.

## Phase b implementation

**PARTIAL, 2026-12-01.** The working base was `0af7a355d534d032cff39b1e81d65cac68682b87`, the sole child of the intake revision. The subject and the three paths in its diff match `commit_20261201-204216.json`. The wrapper committed at 20:56:27 Prague time and confirmed upstream equality at 20:56:47.

| Delivered behavior | Implementation and checked evidence |
| --- | --- |
| Typed lifecycle and settings | The shared route table now dispatches every v1 form. Bind uses the board template, default settings and permitted address mask. Settings use typed setters or configure with the existing binding. Releasing offset ownership preserves calibration. End, unbind, invalidate, begin, recover and addressed reset retain driver semantics. The six-model tests check signed counts, all alert options, capability refusals, protected pointers, startup renewal and unlocked/busy guards. |
| Owner jobs | Admission returns a token, auto and manual service share a one-transfer poll budget, and a matching take emits an operation record followed by the request terminal. The driver snapshot now exposes its accumulated `writePossible` flag so cancellation can report a prior possible write without consuming the result. Physical callback status, last complete word, flag effects and timely sample remain distinguishable on the wire. |
| Finite watch | Default watch reads TEMP. Explicit one-shot watch admits the typed shutdown-only operation with a deadline per sample. Each event identifies the original request and sample index. Stop cancels only the watch's schedule and reports partial effects. Output backpressure retains one complete record and leaves the driver slot authoritative. |
| Firmware | Both basic apps start with a bus-silent binding, then use the same processor, owner service and bounded console pump. The firmware handoff identifies each linked profile, boot/session metadata and library-independent image identity. A failed board setup leaves live routes unavailable. |
| Host test registration | `cli_operations_cpp` joins `cli_parser_cpp` and `cli_golden` in the standard CTest entrypoint. The subprocess fixture services active work while stdin stays open. Three literal transcripts cover observation, a fault and job admission/cancellation/retrieval. A separate pipe exchange verifies two asynchronous watch samples. |

The focused tests checked foreign sessions and malformed commands before I/O, forbidden addresses and registers, all six job kinds, manual deadline expiry, auto polling while output stalls, matching-once retrieval, short destructive reads, stale cache provenance, explicit one-shot freshness, and bus-silent stop after an attempted write. An independent read-only safety review found that synchronous settings replies initially omitted possible CONFIG flag acknowledgement. The lead confirmed the CONFIG reads in `src/Apply.cpp` and `src/Reset.cpp`, added a route-level clear mask, and checked a repeated setting with a newly asserted DATA_READY on all six models. Exact per-job clear and possible-clear masks remain separate from this route-level warning.

The working-tree focused build used MinGW GCC 15.1.0, C++17 and warnings as errors. After the disclosure fix, `python -B build/p38/tests/build.py` compiled the current core, shared CLI, fake, fixture and two C++ suites. `build/p38/tests/operations.exe`, `build/p38/tests/parser.exe` and `python -B test/cli/test_golden.py build/p38/tests/fixture.exe` all exited zero. An earlier compile caught a duplicate Windows `NOMINMAX` definition in the new pipe fixture. The corrected fixture compiled under the same warning policy. The reference verifier passed all 14 pinned PDFs. The six-model register validator and its 31 regressions passed.

The image hashes, target profiles and full-link results are recorded in the [firmware CLI handoff](../firmware-cli-handoff.md). After the final source correction, four managed Arduino profiles and three native IDF basic profiles linked. The lead independently matched all seven ELF/BIN SHA-256 pairs and each embedded ELF digest against the handoff. The added passive snapshot field also affects the core used by the minimal S2/S3 and three P4 profiles. All five compatibility links passed. The seven CLI images carry the working base plus the dirty source stamp. `python -B scripts/check_promptset.py`, `python -B tools/check_version_sync.py` and `git diff --check` passed. Phase c reviews the checked revision. Phase d requires a clean-source wrapper receipt and linked images on the accepted source. A source change after acceptance requires a fresh receipt. Stages 34/35 retain wall-time and controller-quiescence qualification. Stage 36 retains the electrical gate. Physical activity and deliberate remote CI were not run.

## Phase c review

**PARTIAL, 2026-12-01.** The implementation commit `a58701faab0ecc376113ddcb09bfece7f12723bd` has the sole parent `0af7a355d534d032cff39b1e81d65cac68682b87`. Its subject and all 33 changed paths match `commit_20261201-205706.json`. The wrapper recorded a native PASS at 21:34:33 Prague time, committed at 21:34:34 and verified upstream equality at 21:34:39. The receipt at `local-checks/20261201-213345-native-45740/receipt.json` identifies the edited parent tree and all 36 passing tests, including the three registered CLI suites.

Two fresh read-only reviewers examined the implementation diff against the v1 protocol, driver, tests and firmware. The lead traced both sets of findings to the following changes.

| Finding | Correction and regression evidence |
| --- | --- |
| The default bind mask authorized four addresses when a board supplied only a binding template. | The mask now defaults to zero. A test grants discovery at 0x48, omits bind authorization and verifies that binds to both 0x48 and 0x49 refuse before I/O. Both firmware backends supply explicit masks. |
| Unmanaged-offset refusals skipped the common evidence formatter. The repeated-setting test also issued data writes after its CONFIG read. | Both offset forms report trust and write evidence when unbound or unsupported. On all six models the drift test asserts DATA_READY and changes the fake device's low-limit register. A setter reads CONFIG, then detects limit drift. The reply reports CONFIG_MISMATCH, DIRTY trust, the possible clear mask and zero data writes. The trace counters and cleared latch agree. |
| A blocking stdout flush in the subprocess fixture prevented automatic polling during backpressure. | The fixture retains the unsent suffix, uses nonblocking pipe writes and services the owner during a stall. The regression fills the actual OS pipe before sending a one-second init job and holds it full for 1.2 seconds. With the phase-b executable the retained result timed out after one ID callback and zero writes. With the corrected executable the same exchange returned the complete OK operation followed by its retrieval terminal. |

The lifecycle test now freezes the clock after end. Begin reaches the ID read and returns WORK_LIMIT before its first guard. Advancing the clock permits the retained shutdown profile to initialize. The tests also check the zero and maximum watch counts, maximum interval, both records returned by stopping an interrupted one-shot, and release of the driver slot. Existing tests and the source trace cover forbidden addresses and pointers, signed limits, stale samples, bus-silent invalidate, manual/auto one-transfer pacing and cancellation after a possible write. Both firmware entry points perform a bind-only startup. The shared pump smoke test again delivered the queued suffix across short writes and serviced the driver while TX stalled.

**Focused verification on the edited tree.** MinGW GCC 15.1.0 compiled the core, common processor and host fixtures with C++17 and warnings as errors using `python -B build/p38c/tests/build.py`. The operations and parser executables, `python -B test/cli/test_golden.py build/p38c/tests/fixture.exe`, and the separately linked `build/p38c/console-smoke.exe` passed. The retained failure for the prior fixture is in `build/p38c/tests/prior-golden.log`. The runtime pipe regression ran on Windows. The POSIX pipe path awaits a POSIX host run. WSL is unavailable on this machine.

All four Arduino and three native IDF basic profiles linked under `build/p38c/` using the phase-a commands with that output directory. `python -B build/p38c/verify.py` checked common CLI objects, linked symbols, target, embedded source stamp and ELF/BIN identities. The earlier seven CLI and five compatibility image pairs also matched their stored hashes and embedded ELF digests. Phase c changed no shared-core or compatibility-app source. The edited-tree identities are preserved in `build/p38c/images.json`.

Python 3.12.10 passed the 14-PDF reference verifier, six-model ledger, 31 ledger regressions, version sync and 55-stage promptset checks. The review rechecked the pinned sibling owner/flag-disclosure examples and the local diffs. The wrapper owns the full native rerun for this edit checkpoint. Phase d requires an acceptance receipt for the resulting clean revision and seven matching clean-source CLI images. The fixture and stage 43 CI gates remain open.

## Phase d acceptance

**COMPLETE, 2026-12-01.** The accepted source is `13cc373406bae709e18f16f945184f205ccf53ef`, the direct child of `a58701faab0ecc376113ddcb09bfece7f12723bd`. The subject and all 12 changed paths match `commit_20261201-214205.json`. The wrapper committed at 22:09:23 Prague time and recorded equality with `origin/main` at 22:09:28. The clean-source wrapper receipt `local-checks/20261201-221203-acceptance-24948/receipt.json` covers the accepted revision. Phase d updates evidence and handoff documentation only.

| Layer | Command and result |
| --- | --- |
| Native Release | **PASS.** The wrapper ran the MinGW configure, build and registered CTest commands listed above. All 36 tests passed, including `cli_parser_cpp`, `cli_operations_cpp` and `cli_golden`. The run log is `04.log` beside the receipt. |
| Managed Arduino | **PASS.** `scripts/pio.cmd --version` selected Core 6.2.0 at `C:/pio/penv/Scripts/pio.exe`. `build/p38d/arduino.ps1` ran the two managed `pio.cmd run` commands above with the phase-d configs and existing cache. The configs match tracked build inputs with the local compiler override and reviewed edge-profile flags. Both S2 and S3 linked in each config. |
| Native ESP-IDF | **PASS.** `build/p38d/idf.ps1` activated 5.5.5 and ran the documented `idf.py` build for `esp32s2 0`, `esp32s3 0` and `esp32s3 1`. All three linked with the target-specific USB console, synchronous I2C driver and shared CLI sources. |
| Firmware identities | **PASS.** `python -B build/p38d/verify.py` checked the seven targets, profile inputs, maps, shared CLI objects and linked symbols, backend entry points, ELF/BIN SHA-256 pairs and each embedded ELF digest. Every application BIN contains the exact accepted SHA followed by NUL. The check rejects a dirty stamp. Results are in `build/p38d/images.json`. [Accepted firmware builds](../firmware-cli-handoff.md#accepted-firmware-builds) |
| Repository checks | **PASS.** `python -B scripts/check_promptset.py` checked all 55 stages. `python -B tools/check_version_sync.py` and `git diff --check` passed. |

`cli-complete` consists of the common CLI, protocol guide and registered compiled-fixture tests. `firmware-cli-handoff` records the seven accepted images for the stage 39 runner and the later stage 40 fixture gate. The five non-CLI compatibility links retain their prior evidence because their inputs are unchanged since the phase-b builds. The phase-b and phase-c build records and the stage 52 historical evidence were preserved.

Physical tests were **NOT RUN**. Stages 34 and 35 retain callback wall-time and controller-quiescence gates, and stage 36 retains electrical qualification. Stage 40 requires a directly verified fixture grant and matching stage 39 runner. The POSIX pipe path still awaits a POSIX host. Deliberate remote CI was **NOT RUN** under the stage 43 checkpoint policy.
