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
