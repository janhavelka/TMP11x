# Stage 73 — Shared chip commands and offline qualification

**COMPLETE · 22 December 2026.** [Items 5–9](../feature-coverage.md#ordered-gaps)
have executable routes, negative checks and reviewed v2 images. No port
was opened and no board was accessed. Tests used simulated grants and devices. All new
physical cases remain **NOT RUN**. Start with the
[compiled fixture](../testing.md#offline-chip-recipes).

## Inputs and scope

Started with clean `main` at `b62bc57bf155d3901bac0f986871b93c647a0e76`
after fetching and confirming zero divergence from `origin/main` in
`janhavelka/TMP11x`.
The shared CLI and initial regression tests were committed, pushed and
checked at `d0cf6e7843fd06c7e351ece95bdab032089ac12c`. That is the
firmware revision throughout this review. The later host and inventory
checkpoint `2b8c6fb1b589332e7cfb06833d84b16a50684b4d` was also pushed with matching upstream
and zero divergence. Only host registrations changed in the root build
file after linking. The firmware sources, SDK settings and installed
driver stayed unchanged from the firmware checkpoint.

| Input or output | Evidence checked |
|---|---|
| `chip-test-map`, `chip-operation-tests` | [71 inventory](https://github.com/janhavelka/TMP11x/blob/ccaa39c41259f5e4effa11ee4afdb8d9b09e0a00/docs/reports/prompt_71.md), [72 native work](https://github.com/janhavelka/TMP11x/blob/b883632071db564214ac59a13de13f16d13b831c/docs/reports/prompt_72.md), [matrix](../feature-coverage.md#chip-test-map), `include/TMP11x/TMP11x.h`, `src`, native and CLI assertions. The 47 R/F/X rows retain their separate evidence columns. |
| `cli-full-features`, `hil-runner-v2` | [Grammar](../cli-protocol.md#implemented-command-grammar), [shared dispatch](../../examples/common/Tmp11xCli.cpp), `CliObservations.cpp`, `CliOperations.cpp`, `test/cli` and `tools/hil_tmp11x_{runner,observations,protocol}.py`. Checked parser, effects, identity, terminal and counter correlation. |
| `hil-runner-images`, `firmware-cli-handoff` | [Inventory](../accepted-images.json), [build selections](../firmware-cli-handoff.md#reviewed-v2-applications), `tools/hil_tmp11x_images.py`, both checkers, `platformio.ini`, `examples/esp32`, `examples/esp_idf/basic`, `scripts/ci_idf.py` and `.github/workflows/ci.yml`. |
| `hil-runner-campaigns`, `ready-trace` | `CliTrace.cpp`, `tools/hil_tmp11x_{serial,trial,campaigns,trace_plan,trace_capture,restoration}.py`, registered pipe and serial doubles and [December COM3 evidence](../hil/2026-12-21-likal-coils-u2-com3/README.md). |
| `chip-test-routes` produced | [Runner key](../feature-coverage.md#runner-and-image-key), [finite commands](../testing.md#offline-chip-recipes), [physical handoff](../testing.md#physical-case-handoff), [CLI contract](../prompts/CLI_CONTRACT.md), linked images, accepted receipts and flash-set hashes. `test/test_hil_exercise.py` and `test/test_hil_marker.py` supplement existing goldens and suites. |

Checked the [pinned TI sources](../reference/manifest.json) against the
[register and behavior vectors](../registers/). Used SBOS740A pp.14–17,
20–22, 24–31 for TMP116/N, SNOSD82D pp.15–19, 21–23, 25–32 for
TMP117/M/N and SNIS236 pp.17–21, 23–25, 32–39 for TMP119. CONFIG
and TEMP may consume indications. The ID cannot select an exact grade.
Pointer 07 is EEPROM3 on 116/N and offset on 117/M/N and 119.
Neither addressed reset nor hardware offset is available on 116/N.
The fake's reload, clock, ALERT and conversion stimuli are assumptions.
The uncertainty around EUN, busy timing, reset effects and concurrent
samples remains in the [matrix](../feature-coverage.md#independent-vectors-and-unresolved-facts).

Read-only sibling HEAD, status, remote HEAD and selected interface checks
found clean local sources. TMP1x2 `0d5b1ab`, ADS1115 `56179c5`, LDC1614
`a875dcb` and MachineCore `7c8ecff` matched. MotorControl-CAN `3144ae71`,
MotorControl-RS `973801e` and FieldCore-node `09a85c96` differed from
remote `772e7b8`, `f78ce01` and `0bc7b9e` respectively. Kept explicit
transport callbacks and owner polling. Left product scheduling, storage
and routing policy outside the chip driver. No sibling imports or changes.

## Reproduction and review

- Before dispatch existed, `verify` on a bound-only fixture returned
  `INVALID_PARAM` instead of `NOT_INITIALIZED`. V2 now reaches typed
  `probe`, `verify`, `read-limits`, `read-offset`, `take-events`,
  `forget-pointer` and `wait-hint`. The [reverse index](../feature-coverage.md#public-operations-and-dispatch)
  covers 71 signatures, 66 method names, 73 route declarations and 61
  command names. It explains native-only wrappers and owner evidence.
  Goldens check literal wire replies, including passive waits and loss.
- The previous dry run accepted `--soak-watch 0` and implied v1 before
  choosing a protocol. The shared validator bounds counts, repetitions,
  rates and finite times. An unspecified wire version stays unresolved.
  A selected image must match the command scope. A fresh `--bind` needs
  explicit exclusive authority, the board default, empty counters and
  an idle slot. Mask 3 covers a checked 48 to 49 hex selection.
- Parallel reviews split the guarded reset trial, serial admission and
  fixture recipes. Reproduced a conflicting repeated `--campaign` that
  replaced the THIGH trial with comparator reset and an accepted
  `mode,offset` plan on TMP116N. Both now stop before grant or port
  access. Seven existing serial assertions initially hit duplicate
  selection instead of their intended error. Updated their inputs to
  replace values, preserving the original negative checks. All 59 serial
  tests passed on rerun.
- [THIGH](../testing.md#witnessed-thigh-marker) requires a fresh,
  same-target stored witness, exclusive named scope, known unit, zero
  preceding sensor traffic and unchanged baseline. It persists both
  preimages before adoption. From persistence the default simulated
  path uses 83 requests, 153 replies including rows, 124 reads without
  extra busy polls and 13 writes. Preflight allows five operations of
  up to 256 steps. The expected reset mismatch must be at 02 with
  DIRTY trust. Only a verified original image permits explicit marker
  replay, original THIGH restoration and `end`. A failed check keeps
  the hold. Review removed a generic second diagnostic sweep on marker
  restoration failure because another CONFIG or TEMP read can clear
  evidence. Comparator reset and issuance-only remain separate.
- Checked all six BOM selections. TMP116 and TMP116N each passed 12
  exercises and refused offset and both verified reset exercises before
  fixture launch. TMP117, TMP117M, TMP117N and TMP119 each passed 15.
  The 110 interrupted observation positions are two maps of 19 reads
  and four of 18. Stale token, failed read, saturation, wrong image,
  interrupted restoration, changed grant, unsupported model and
  ambiguous dispatch remain visible to the caller.

## Verification

Windows, Python 3.12.10, CMake 4.0.1, MinGW GCC 15.1.0, Doxygen
1.13.2 (also pinned in CI). Used `build/host` and ignored `build/73`.
Reviewed CI compiler and SDK jobs without dispatch or polling. Stage 75
owns the next hosted checkpoint. The [stage 63 run](https://github.com/janhavelka/TMP11x/actions/runs/50745157038)
predates these changes.

```sh
cmake -S . -B build/host -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --config Release --parallel 4
ctest --test-dir build/host -C Release -N
ctest --test-dir build/host -C Release -R '^(cli_|hil_runner_(owner|boot|budget|program.*|segment|serial_segment|scratch)$|scratch_cpp|programming_cpp|general_call_cpp|alert_response_cpp)' --no-tests=error --output-on-failure
ctest --test-dir build/host -C Release -j 3 --output-on-failure --no-tests=error
python -B scripts/check_references.py
python -B scripts/check_promptset.py
python -B tools/check_register_ledger.py
python -B tools/test_check_register_ledger.py
python -B tools/check_version_sync.py
git diff --check
```

- **PASS** 34 focused tests and all 90 registered Release tests in 313.24 s. The
  full run includes CLI parser, operations, trace, golden files, PROGRAM,
  segment, serial, campaign, marker, fixture, six-model exercises, image,
  package, Doxygen, version and native tests. Verified the matrix's
  citations against discovery. Ran all 20 self-contained `--fixture`
  and `dry-run` examples from [testing](../testing.md).
- **PASS** promptset, both register checks, 35 ledger regressions,
  all 14 pinned references and whitespace. The retirement
  checkpoint also runs all 47 cases of
  `python -B scripts/test_check_promptset.py`.
- **PASS** fresh CLI links. PlatformIO Core 6.2.0 (same as CI),
  pioarduino 55.03.311, Arduino 3.3.11, Xtensa GCC 14.2.0+20260121.
  Used `scripts/pio.cmd run -c build/y34/check.ini --disable-auto-clean -e ENV -j 8`
  for 13 jobs in separate directories. Compared the INI with
  `platformio.ini`. The only difference was the local symlink to the
  managed Xtensa package. Used the cached platform and framework.
- **PASS** 12 independent native ESP-IDF 5.5.5 links
  (`b774170ff46c393eeb5e495ea37936038d3f4f4f`), Xtensa GCC 14.2.0,
  SDK CMake 3.30.2 and Ninja. Used `idf_tools.py export --format key-value`
  to load the SDK environment because PowerShell blocked the activation
  script. Configured `cmake -G Ninja -S examples/esp_idf/basic -B OUT`
  with SDK Python, `ESP_PLATFORM=1`, `PYTHON_DEPS_CHECKED=1`, target,
  ccache and profile definitions, then `cmake --build OUT --parallel 12`.
  Both backends used the [documented job flags and receipt commands](../firmware-cli-handoff.md#protocol-2-receipts).
  Per-job invocations are in `build/73/A*.log` and `build/73/I*.log`.

## Image decision

- Rechecked the earlier archived `bd5d16c` artifacts with the checker.
  There were 30 linked images, 25 CLI receipts and 16 S3 manifests.
  These applications predate the added commands and stay outside
  admission. No version string alone qualifies an application.
- Reviewed the 25 fresh links against the independent job definitions.
  Checked both BIN and ELF for all seven commands. Rechecked actual
  backend, source revision, target, mask, rate, classes, layout and hashes
  with `tools/check_firmware_image.py` and `tools/check_fixture_flash.py`.
  Preserved unique artifacts under `../_archive/TMP11x-73-d0cf6e7/`
  relative to the checkout, organized as `BACKEND/TARGET/PROFILE`.
  The [16 manifest digests](../firmware-cli-handoff.md#reviewed-v2-applications)
  identify the S3 sets including all protected files. The other nine
  directories retain application, ELF, map and receipt.
- The new inventory regression failed against the original v1-only
  inventory. Imported reviewed records first into an isolated file and
  then with `--from-receipt FILE --record docs/accepted-images.json`
  against the archived binaries. Verified exact equality with the 52
  retained v1 records followed by the 25 new records.
  Inventory SHA-256 at this checkpoint is
  `f8f37da1e56770f54bed8ffde36b36d7147061c66ff4bdda9b5516e2fba0205d`.
- Exercised the stock dry run with every actual BIN and ELF identity.
  29 valid plans passed and 57 invalid selections were refused, including
  protocol, route and swapped BIN cases. PROGRAM always refused ordinary
  access. Rehearsed the protected pair using each backend's actual `program` and `program-reset`
  application and flash manifest with compiled fixture traffic and
  the in-memory serial double. Power-cycle and general-call reloads
  required distinct witnesses. The runs used 133 and 135 Q2 requests
  respectively, each with 66 reads, eight writes, two charges each at
  02 and 08, restored words and CLEAN generation 7. These are simulated
  device results. No synthetic image or grant was admitted.

## Handoff

Stage 74 can consume the verified routes and installed driver independently
of hardware. Stage 75 must review this set and run CI before the physical
retests. See [the individual trials and controls](../testing.md#physical-case-handoff)
for stages 40, 64 and 79. There is no 4A image, routed serial profile
or multiple-responder board path. Relock with 0000, unlocked CONFIG
effects and continuous-start defaults remain unresolved. Keep fault
timing and quiescence open for 34/35 and the COM18 hold intact.

Stage 70 retains the frozen `47de01b` v1 images. On COM3 the IDF 400 kHz
qualification `214717` reached 799 µs against the 500 µs limit. The gate
prevented all 20 repetitions. The separate 28,801-sample watch and
verified reversible trials do not resolve timing. Keep v2 evidence
separate. No later stage executed.
