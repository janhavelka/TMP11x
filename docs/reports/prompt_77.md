# 77 — Verified library scope

**COMPLETE · 2026-12-22 · software PASS.** All twelve candidates retain
their existing owners. No product decision reached the driver, and no
duplicate implementation could be removed without losing a check or
coupling independent contracts. The accepted change list is empty.
There is no replacement, migration, new regression or owner decision
for a cut. This checkpoint changes evidence and queue records only.
Physical qualification remains PARTIAL.

## Inputs and comparison

Started clean on `main` at `13a7a8440001daaa0298bef757329b37c38e9695`,
in sync with `origin/main` after fetch. Compared with the stage 75 source
[`675d8cb`](https://github.com/janhavelka/TMP11x/commit/675d8cb960abc2445f2ff257eaae22eb6badf583).
The intervening firmware selection and its regression are in `c18980b`.
Since the final stage 75 checkpoint `332ee9d` only documentation and
prompt queue expectations changed. Checked the actual trees, archived
payloads, receipts and test results. The retirement manifest records
the published report revision.

| Artifact | Evidence used |
|---|---|
| `scope-inventory` · [76](https://github.com/janhavelka/TMP11x/blob/1089a05e606e870254d2ecd0676f3dad80596b63/docs/reports/prompt_76.md#ordered-decisions-for-77) | Revisited the twelve decisions below in source and at their callers. |
| `chip-feature-audit` · [75](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/reports/prompt_75.md) | Recomputed the seven frozen digests for discovery, goldens, package and install lists, both archives and the image inventory. Both compiler logs archived for `332ee9d` matched local discovery. |
| `chip-test-routes` · [73](https://github.com/janhavelka/TMP11x/blob/efc2c93d7e374715e096249751cdb623d669e75d/docs/reports/prompt_73.md) | Traced `examples/common/Tmp11xCli.cpp` through the handlers, `test/cli` and `tools/hil_tmp11x_runner.py`. Replayed against the [reviewed selection](../firmware-cli-handoff.md#reviewed-v2-applications). |
| `firmware-consumer-proof` · [74](https://github.com/janhavelka/TMP11x/blob/d53594fab672f879976bb0db12a18c3f7fbe2a37/docs/reports/prompt_74.md) | Rebuilt [protected clients](../testing.md#protected-consumers) from `examples/native_consumer`, `test/consumer` and `examples/shared_bus` with the stage 75 fixes. |
| `scope-reduction` · 77 | This report and the [matrix](../feature-coverage.md#stage-77-verification) give 78 the unchanged comparison set and remaining gates. |

The [pinned sources](../reference/manifest.json) still require BOM
selection. SBOS740A pp. 5–6, 12–31 give TMP116 and TMP116N ID `0x1116`,
EEPROM3 at `0x07` and no addressed reset or hardware offset. SNOSD82D
pp. 6–7, 12–32 for TMP117, TMP117M and TMP117N and SNIS236 pp. 7–8,
14–25, 32–39 for TMP119 give compatible `0x117` under mask `0x0fff`
and signed offset at `0x07`. Keep the denials and all 39 conflicts.

Read-only peer checks found clean TMP1x2 `0d5b1ab`, ADS1115 `56179c5`,
LDC1614 `a875dcb`, MachineCore `7c8ecff`, MotorControl-CAN `3144ae71`
and MotorControl-RS `973801e` at their upstream heads. FieldCore-node
was clean at `09a85c96` with upstream `0bc7b9e584`. Its pinned
`CoilHeadModule.cpp` lines 427 and 486 use TMP1x2 for TMP112. Retain
the owner-supplied callbacks and transfer allowance as a pattern.
Leave orchestration, motion, scheduling, recovery escalation, alarm
response, calibration and persistence choices to the consumer.

## Decisions checked in both trees

Three parallel read-only reviews covered programming and adapters
(1–3, 10), host safety and campaigns (4–5, 9, 11), and device and
consumer contracts (6–8, 12). The lead checked the findings against
callers and ran the tests. Each row describes the existing behavior
before and after this checkpoint and the regression that protects it.

| 76 item and owner | Retained behavior and reason | Passing evidence |
|---|---|---|
| 1 · `Programming.cpp` | `startProgram` and `programPowerOnDefaults` share `ProgramSteps`. `restoreProgrammingSession` needs issued words and history. Possible unlock or missing history cannot silently become idle. Storage stays external. | `programming_cpp` interruptions and restart, `general_call_cpp` foreign unlock |
| 2 · `examples/common/ProgramJournal` | `Cli::job` persists DISPATCH before the confirmed poll. Retrieval saves possible unlock before acknowledgement. `finishProgram` requires locked reload of every issued word. CLEAN can still accompany data mismatch. Keep the 208-byte envelope and independent host obligation. | `cli_direct_program_cpp`, `cli_program_reset_cpp`, `hil_runner_program_restart` |
| 3 · `examples/esp32/S3Program*` | `S3ProgramConsole::start` refuses invalid evidence or unresolved DISPATCH. Stream loss during `turn` retires an already admitted boot. Keep the finite B2/A2 exchange, 4096 append-only slots, erased suffix checks and both partition layouts. | Storage, console and USB interruption cases in `cli_direct_program_cpp` |
| 4 · Runner budget and owner | `program_and_restore` reserves two possible cycles per selected location before unlock. Separate grant, generation, per-job reload witness and reconciliation prevent lost debit or reuse. The owner must protect both records against joint rollback. | `hil_runner_budget`, `hil_runner_owner`, `hil_runner_boot`, `test_reservation_split`, `test_skip_credit_only_after_closure`, `test_witness_cannot_cross_jobs` |
| 5 · Trial and restoration | `outstanding` follows fixture, port **or** stable label across moves. `Trial.restore` needs the saved identity, matching witness and live evidence. Combining these predicates could clear another unit's hold. Preserve legacy records. | `hil_runner_marker`, `hil_runner_serial`, `hil_runner_program_serial` including `test_volatile_hold_follows_program_unit` |
| 6 · Operations and timing | `poll` honors owner time and transfer allowance, 32 dispatches per turn, 256 per timed operation and the million-check stalled-clock bound. The 25% continuous margin is advisory. Only the owner schedules from `nextPollAtMs`. | `job_lifecycle_cpp`, `timing_cpp`, `measurement_jobs_cpp`, `shared_owner` |
| 7 · Transport and health | `callbackResult` charges a callback slot for a write refused before START without counting a physical failure. Preserve receive errors and possible writes. `healthSnapshot` never triggers `recover`. The caller can stop. | `health_cpp`, `configuration_jobs_cpp`, `shared_owner` |
| 8 · Evidence and configuration | `LatestRead` and `DeviceEvidence` distinguish value, flag loss and profile trust. `take-events` consumes once. `managedOffsetCounts` and provenance protect unmanaged calibration during replay. | `alert_comparator_cpp`, `cli_segment_cpp`, `trust_cpp`, `latest_cpp` |
| 9 · Soak criteria | `run_watch_soak` and READY campaigns share the bench limits but need separate cleanup and timing evidence. The 61 °C experiment below locates the decision in the campaign. | `hil_runner_fixture`, `hil_runner_unit`, `hil_runner_campaigns` |
| 10 · Frame policy and adapters | `bindRegisters` and `bindFrames` independently deny illegal models, addresses and frame purposes. Wire and IDF `timeoutFor` handle different widths, setup and selection. Preserve separate mux and sensor counts. | `arduino_adapter_cpp`, `idf_adapter_cpp`, `shared_bus_cpp`, `cli_broadcast_cpp`, `cli_ara_cpp` |
| 11 · Runner validation | After their common ID preamble, `_power_on_image` checks untouched counters before CONFIG and `_checked_adoption` checks scope and token. Keep wire timestamp validation separate from decoded ticks and grant fields separate from saved identity. | `power-on-image.golden`, `adopt.golden`, `hil_runner_unit`, `hil_runner_marker` |
| 12 · Headers and helpers | `Apply` and `Operations` inspection methods support fault assertions. `TMP11x.h` holds the installed detail budget by value. Fahrenheit helpers have public callers. Removal loses checks or breaks compilation. | `apply_cpp`, `job_lifecycle_cpp`, `temperature_cpp`, `sync_api_cpp`, `public_routes` and standalone headers |

## Local verification and deltas

PASS on Windows x64 with CMake 4.0.1, MinGW Makefiles, GCC 15.1.0,
C++17 Release `-O3 -DNDEBUG`, GNU binutils 2.44, Python 3.12.10 and
Doxygen 1.13.2. The commands below use all 863 tracked files from the input in
`build/77/source`, the managed PlatformIO 6.2.0 and the IDF 5.5.5
environment for `compote`. Use an empty external directory on replay.

```text
cmake -S . -B build/host -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --config Release --parallel 4
ctest --test-dir build/host -C Release -N
ctest --test-dir build/host -C Release -j 3 --output-on-failure --no-tests=error
scripts/pio.cmd pkg pack build/77/source --output build/77/TMP11x.tar.gz
compote component pack --name tmp11x --project-dir build/77/source --dest-dir idfpack
python -B tools/check_package.py --archive build/77/TMP11x.tar.gz --work-dir ../_archive/TMP11x-77-13a7a84
python -B build/75/ci/dry.py
python -B build/75/ci/program.py
python -B build/77/probes.py
python -B scripts/generate_version.py check
python -B scripts/check_references.py
python tools/check_register_ledger.py
python -B scripts/check_promptset.py
git diff --check
```

- **Host PASS.** All 90 discovered names passed once, including ledger
  regressions, negative safety, adapters, CLI, serial fakes, no-allocation,
  package and Doxygen checks. No change in 47 R/F/X rows across six
  models, 11 traces, three timing origins, five schedules, 73 dispatch
  entries (61 spellings) or the hashes of 24 goldens. No new I/O path.
- **Consumers PASS.** Seven runs covered the source, extracted and
  relocated minimal consumer plus extracted and relocated `public_routes`
  and `shared_owner`. Built `examples/shared_bus` separately with
  `CMAKE_PREFIX_PATH` set to the external `moved prefix` directory,
  `TMP11X_USE_INSTALLED=ON` and `TMP11X_WITH_TMP1X2=OFF` then `ON`.
  The paired build used `FETCHCONTENT_SOURCE_DIR_TMP1X2` pointing to
  `build/p58/TMP1x2` (111 files checked against the cached `0791429f`
  archive, SHA-256
  `f2aab648004e5954980a8a56ed84d2f852632ac49674ac941c65f24fe52aaf7a`).
  `ctest --test-dir build/77/paired-host --output-on-failure`
  passed `shared_bus_peer_cpp` 1/1 outside the 90. CMake gave existing
  CMP0135 and CMP0169 development warnings on the optional path.
- **Runner PASS.** The 25 selected application records gave all 29
  expected dry-run admissions and 57 refusals. In paired fakes both
  frameworks reached generation 7 CLEAN for `program` and `program-reset`,
  each with 66 reads and eight writes, 133 and 135 Q2 records respectively.
  The installed native consumer accepted fresh `0x1e80` (61 °C) on all
  six models. Substituting 7808 counts after framing in the TMP117
  protocol 2 fixture gave a valid watch reply. Only the campaign failed
  the default 60 °C ceiling. With `max_c=61` it passed. Both cases
  recorded one read and zero data writes.
- **Symbols PASS.** `nm -C` on the `-O0 -fno-inline` consumer and the
  Release object matched 75. All 71 device signatures (66 names) remain,
  62 out of line and nine inline. Release uses 80 TMP11x references
  including 18 helpers. The library still defines 195 text symbols
  including private implementation. Its sole external undefined symbol
  outside TMP11x is `round`. No CMake link dependency was added.
  `objdump -p` found Kernel32/UCRT throughout, libstdc++ on minimal,
  shared and CLI executables and libgcc_s_seh on shared and CLI.

| GNU `size`, bytes | Text | Data | BSS | Delta from 75 |
|---|---:|---:|---:|---:|
| `tmp11x_native_consumer` | 115988 | 308 | 464 | 0 |
| `public_routes` | 163856 | 372 | 3008 | 0 |
| `shared_owner` | 187812 | 372 | 3008 | 0 |
| `tmp11x_cli_fixture` | 237680 | 372 | 3008 | 0 |

**Packages PASS.** Version 1.0.0 remains owned by `library.json`.
Each source pack contains six root files, nine installed headers,
22 implementation units, 11 private headers and three native example
files. Each of the 51 payloads matched its respective stage 75 bytes.
IDF reserializes the YAML manifest. The 14 installed files exclude
examples, adapters, test support, Python, CLI and framework glue.
No product dependency appeared. Only tar timestamps and corresponding
header checksums differed in the unpacked records. The installed
`libTMP11x.a` stayed 183034 bytes. All 24 member payloads matched,
with timestamps differing in 23 headers. Container hashes can change.

| Package | Payload bytes | Compressed bytes, 75 → 77 | New SHA-256 |
|---|---:|---:|---|
| PlatformIO | 331640 | 84488 → 85237 (+749) | `93a55d2bf3b5622c4a603a032f28d690e6c7c51d51359a780794fa8c68a646f7` |
| IDF | 331606 | 85005 → 85716 (+711) | `173775989306cec8b4a5081d3103bb00b8c81f52804e47a8518f5a67393cd996` |

Local archives, builds, symbols, logs and the three scratch scripts
are in `../_archive/TMP11x-77-13a7a84/`. Comparators are in
`../_archive/TMP11x-75-eb51a8e/` and `../_archive/TMP11x-75-675d8cb/`.
No measurement tooling ships.

## Remaining gates and handoff

- **Historical links checked.** Rechecked archived `675d8cb` ELF symbols
  and receipts for 13 Arduino and 17 IDF links, including three P4 builds.
  Only the paired P4 used TMP1x2. The CLI appeared in 25 applications.
  Journal, storage and boot guards appeared together only in four S3
  programming builds. Preserve 16 S3 flash sets and all 52 v1 records,
  including the four frozen timing images. Fresh MCU links and remote
  CI for 77 were **NOT RUN** under the local checkpoint policy.
- **35 remains open.** Compiling the ordinary IDF example's session loop
  with a zero-only stub reproduced a 1025th request after 1024 completions
  before transport. This is a boot availability problem with no approved
  change in 76. Preserve [item 12](../feature-coverage.md#ordered-gaps).
- **Hardware NOT RUN.** No port, flash, bus or physical grant used.
  The confirmed TMP117AIDRVR at `0x4B` retains 29 PARTIAL rows and
  18 NOT RUN. TMP116, TMP116N, TMP117M, TMP117N and TMP119 each retain
  47 NOT RUN. No protocol 2 physical credit. Keep [COM18 run 093250](../hil/2026-12-10-likal-coils-com18/093250-bef95f806322/summary.json)
  held. Witness `093959` still needs authorized live readback on a boot
  with zero writes. Later trials
  do not clear it. Retain the [physical gates](../prompts/HANDOFFS.md#physical-retests)
  for 34/35, 40, 64, 70 and 79.
- **78 owns independent comparison.** Check the unchanged stage 75 cases,
  package boundaries and denials against the published checkpoint.
  Repeat affected builds and transcripts if their inputs move and apply
  COMMON to any CI-covered changes. No further stage was executed.
