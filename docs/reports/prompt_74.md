# Stage 74 — Standalone firmware consumers

**COMPLETE · 2026-12-22.** [Gap 10](../feature-coverage.md#ordered-gaps)
is closed in software. Input `0e912d82a03ceb4dc644b9557b4440ec4949247f`
was clean on main after fetch, even with origin/main. The verified change
`0b69dcc5e754fbfcad75c7badee5fd009b14d18f` was pushed to the same branch. Remote HEAD
and upstream matched, ahead/behind 0/0. The report and retirement follow
in separate checkpoints.

## Inputs and ownership

| Artifact | Verified use |
| --- | --- |
| `chip-test-map`, stage 71 `ccaa39c` | Reconciled the [public reverse index](../feature-coverage.md#public-operations-and-dispatch) with headers, release objects, all 47 R/F/X rows and the 90 discovered host tests. |
| `chip-operation-tests`, stage 72 `b883632` | Reused the six-model and optional fake suites. No new chip operation, model assumption or policy was needed. |
| `chip-test-routes`, stage 73 `efc2c93` | Checked the shared CLI, [image handoff](../firmware-cli-handoff.md#reviewed-v2-applications) and existing fixture tests. No image admission changed. |
| `package-qualification`, stage 42 archived at `ba20399` | Inspected manifest exports, install rules, [checker](../../tools/check_package.py), actual package payload and CMake code models. |
| `consumer-integration`, stage 58 `d33d676` | Reused [SharedBus](../../examples/shared_bus/SharedBus.h), the host channels, owner clock, operation slot, route invalidation and write evidence. |

The output `firmware-consumer-proof` comprises the [example](../../examples/native_consumer/main.cpp),
[external clients](../../test/consumer), [usage](../usage.md#firmware-integration),
[owner choices](../owner-operations.md#firmware-owner-decisions),
[protected tests and exports](../testing.md#protected-consumers) and
[firmware comparison](../firmware-cli-handoff.md#consumer-link-baseline).
Stage 75 owns the independent comparison and hosted checkpoint.
Use the same consumers, flags and application profiles for stages 76–78.

## Source and boundary checks

Rechecked pinned TI SBOS740A pp.10,14–17,24–31, SNOSD82D pp.12,15–18,25–32
and SNIS236 pp.14,17–20,32–39 against the ledger, command table, CONFIG
and acquisition paths. The selected model determines whether 0x07 is
EEPROM3 (TMP116/N) or OFFSET (TMP117/M/N and TMP119). Compatible family
bits cannot identify a grade. CONFIG in alert mode acknowledges HIGH,
LOW and READY. TEMP acknowledges READY. A stored value alone proves no
new conversion. The scripts inject completed conversions. They establish
neither elapsed silicon time nor coherence during an update. The TMP119
identity ambiguity and all [open facts](../feature-coverage.md#independent-vectors-and-unresolved-facts)
remain unchanged.

Clean read-only sibling snapshots and remote HEAD matched for TMP1x2
`0d5b1ab`, ADS1115 `56179c5`, LDC1614 `a875dcb` and MachineCore `7c8ecff`.
Local/remote pairs were MotorControl-CAN `3144ae7/772e7b8`,
MotorControl-RS `973801e/f78ce01` and FieldCore-node `09a85c9/0bc7b9e`.
Used local sources only. FieldCore-node's `CoilHeadModule.cpp` supplies
TMP1x2 transport, admits a read, polls one transfer and checks the wake
tick. The equivalent TMP11x calls fit this owner model. Borrowed callbacks
and passive readiness are useful conventions. Motion procedures, retry
and scheduling decisions, product storage and telemetry stay with the
caller. No product dependency or SDK enters the installed core.

Parallel assignments covered public operations, shared ownership and a
read-only silicon and build review. The lead checked the resulting sources,
strengthened poll and mux bounds, verified the builds and handled Git.
The map review distinguished a version-only IDF link from a diagnostic
link. The historical PROGRAM availability text in usage was corrected.

## Consumer evidence

At entry the example printed the version after `INVALID_CONFIG` for every
model. It never supplied I²C. The revised example keeps that check, then
exercises profile writes, stored −1 °C, fresh 25 °C, a HIGH event and
detach. The ordinary client supplies no optional transport. A second
project uses only the external package and the explicitly copied example
headers needed by the shared owner.

- `public_routes` runs on all six exact selections. It checks read-only
  adoption, diagnostics, fresh and retained reads, slot refusal, cancellation,
  unsupported reset and offset on TMP116/N, consent and unknown-history
  vetoes. All protected calls stay on fakes. A write or a segment transfer
  on a denied path fails the test. The existing native suites exercise
  successful protected operations separately.
- `shared_owner` uses two TMP117s at 0x48 behind different channels. It
  checks 30/40 °C limits, token isolation, 25/−1 °C samples and a parked
  job while the other completes. It loses the route, cancels before I²C,
  explicitly recovers A and leaves B intact. A denied receive then causes
  one failure and no further transfers over ten simulated seconds or detach.
  A deliberately wrong B sample failed under `NDEBUG` during review.
- `nm -C` on a no-inline object matched the header's 71 device signatures
  under 66 names. Release `nm -Cu` found 62 device calls, three segment
  functions and 15 helpers. See [exports, dependencies and measured
  sections](../testing.md#consumer-build-baseline). The native example
  added 1216 text bytes on this host. Data and BSS stayed constant.

## Local verification

Windows x64, Python 3.12.10, MinGW GCC 15.1.0, CMake/CTest 4.0.1,
Doxygen 1.13.2. The checks below ran on the implementation tree before
commit. The core, version, CMake project and MCU sources match the input.

| Command or procedure | Result |
| --- | --- |
| `cmake -S . -B build/host -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release`, `cmake --build build/host --config Release --parallel 4`, `ctest --test-dir build/host -C Release -N` and `ctest --test-dir build/host -C Release -j 3 --output-on-failure --no-tests=error` | PASS, 90/90 in 469.19 s. Includes both package tests, shared-bus, API, job, protected fake, CLI fixture and Doxygen suites. |
| `scripts/pio.cmd pkg pack . --output build/74/TMP11x.tar.gz` and `python -B tools/check_package.py --archive build/74/TMP11x.tar.gz --work-dir ../_archive/TMP11x-74-consumers/final` | PASS. SHA-256 `b50d45d40c66f2df3bffaf679079310981ae90735e170d27335ae9ca4ffa21b3`. All 51 files byte-matched. Five Release builds, seven successful executions. After deleting both source trees, 14 installed files moved to a prefix with a space. The exact 1.0.0 import had no interface dependencies. Requesting 1.0.1 failed as expected. |
| `compote component pack --name tmp11x --project-dir build/74/idfsource --dest-dir build/74/idfdist` with ESP-IDF 5.5.5 on an isolated copy of the 866 project files | PASS. `tmp11x_1.0.0.tgz` SHA-256 `f3a23cbc5a6d44970ae9797e498d873eb1bd4d2d52b05b551dcb83e4b4e64ec7`. Same 51 regular paths. Only the manager-serialized YAML differed in bytes, with equal parsed content. |
| `g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -DNDEBUG -fsanitize=undefined -fsanitize-undefined-trap-on-error` on each external client with the relocated archive | PASS, both clients. Instrumentation here covered the client translation units. |
| `cmake -G "MinGW Makefiles" -S examples/shared_bus -B build/74/single -DCMAKE_BUILD_TYPE=Release -DTMP11X_USE_INSTALLED=ON -DTMP11X_WITH_TMP1X2=OFF` with `CMAKE_PREFIX_PATH` set to the moved prefix, then build and run. Repeat in `paired-host` with peer ON, `BUILD_TESTING=ON` and `FETCHCONTENT_SOURCE_DIR_TMP1X2` pointing at the verified `build/p58/TMP1x2`. | PASS, both applications returned fresh samples. `ctest --test-dir build/74/paired-host -C Release -R "^shared_bus_peer_cpp$" --no-tests=error --output-on-failure` passed 1/1. CMake gave developer warnings for the existing peer FetchContent policies. Peer `0791429f8fce1170e2082f1b011456fc461318b8` came from the pinned archive, independent of the sibling checkout. |
| `python -B tools/check_doxygen.py`, `python -B tools/check_version_sync.py` | PASS, 10 inputs, 140 HTML pages and synchronized version 1.0.0. |
| `python -B scripts/check_references.py`, `python tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `python -B scripts/check_promptset.py`, `git diff --check` | PASS, 14 PDFs, six selections, 35 ledger regressions, 79 stage records and clean diffs. |

The concurrent checkout pack (`--project-dir . --dest-dir build/74/idfpack`)
included 54 extra empty directory entries under `build/` corresponding to
temporary test paths. No extra regular files, links or test contents were
present. Both packs contained exactly the same files. Use the isolated
source pack above for the baseline and avoid packing a changing build tree.

## Full links and remaining gates

- **Arduino S3 PASS** for the independently downloaded GitHub `96634524`
  and current local archive. Used `scripts/pio.cmd run -d <app> -c <ini> -e esp32s3dev -j 6`
  in two isolated sketch copies. Retried an initial relative project/config
  path error with absolute paths. The local INIs used the installed matching
  toolchain via symlink. Only the second changed the dependency to the tarball.
- **Native ESP-IDF PASS** for S2 and S3, both `minimal` and `basic`.
  **P4 PASS** for unset, direct and paired profiles. Used ESP-IDF 5.5.5
  SDK environment, `cmake -G Ninja -DESP_PLATFORM=1 -DIDF_TARGET=<target>`
  with SDK Python, dependencies checked, ccache enabled and a separate
  build per profile. P4 overrides match the direct and paired defaults.
  Built each and ran `tools/check_firmware_image.py` against the input
  SHA, including v2 IDF basic receipt checks. [Per-target bytes, flags
  and map evidence](../firmware-cli-handoff.md#consumer-link-baseline).
- Local evidence under `../_archive/TMP11x-74-consumers/` includes the
  tarball and `final/` with relocated consumers, symbols, build recipes,
  maps, logs and `targets/sha256.json`. This evidence is outside Git.
- **NOT RUN** hardware, port access, upload and deliberate remote CI.
  Stage 75 owns CI per COMMON. [Items 11–16](../feature-coverage.md#ordered-gaps)
  retain scope decisions for 76, controller limits for 34/35 and physical
  gates for 40/64/70/79. Preserve the COM18 hold and the failed timing
  criterion. No product, hardware or release qualification is implied.
