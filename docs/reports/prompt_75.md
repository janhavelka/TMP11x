# 75 — Chip feature audit

22 December 2026 · Independent review COMPLETE · Host, installed consumers
and target links PASS · Physical qualification PARTIAL. No hardware session,
upload, grant change or scope reduction was part of this audit.

## Inputs and result

Clean `main` matched fetched `origin/main` at
`eb51a8e9c6291a7bdd056093ba3760f452b16014`. The lead and three parallel
reviewers used the original prompts and reports at the following checkpoints.

| Artifact | Producer and source checked |
|---|---|
| `chip-test-map` | [71](https://github.com/janhavelka/TMP11x/blob/ccaa39c41259f5e4effa11ee4afdb8d9b09e0a00/docs/reports/prompt_71.md) · [matrix](../feature-coverage.md#chip-test-map), [inventory](../prompts/FULL_COVERAGE.md), [registers and vectors](../registers/) |
| `chip-operation-tests` | [72](https://github.com/janhavelka/TMP11x/blob/b883632071db564214ac59a13de13f16d13b831c/docs/reports/prompt_72.md) · [public headers](../../include/TMP11x/), [job and transport code](../../src/), [native tests](../../test/) |
| `chip-test-routes` | [73](https://github.com/janhavelka/TMP11x/blob/efc2c93d7e374715e096249751cdb623d669e75d/docs/reports/prompt_73.md) · [CLI](../../examples/common/), [runner](../../tools/hil_tmp11x_runner.py), [image handoff](../firmware-cli-handoff.md#reviewed-v2-applications) |
| `firmware-consumer-proof` | [74](https://github.com/janhavelka/TMP11x/blob/d53594fab672f879976bb0db12a18c3f7fbe2a37/docs/reports/prompt_74.md) · [external clients](../../test/consumer/), [shared owner](../../examples/shared_bus/), [package checker](../../tools/check_package.py) |

`chip-feature-audit` is this report, the [comparison set](../feature-coverage.md#stage-75-comparison)
and the [reviewed receipts](../accepted-images.json). Freeze the tested code,
vectors, tests, CLI transcripts and package inputs at
[`675d8cb960abc2445f2ff257eaae22eb6badf583`](https://github.com/janhavelka/TMP11x/commit/675d8cb960abc2445f2ff257eaae22eb6badf583).
The receipt selection, its regression and this report follow that build.
Use their joint checkpoint in [history](../development-history.md#retired-stages).
The code push matched both the upstream ref and remote main with 0 ahead
and 0 behind. Check the subsequent pushes independently. Stage 76 consumes
this set. Stages 78 and 44 must retain the separate software and fixture verdicts.

## Findings and reruns

The lead reproduced the failures, integrated fixes at their owners and
verified each revised path. All code fixes in this table are in `675d8cb`.

| Review | Reproduction and disposition | Regression on corrected code |
|---|---|---|
| Silicon and denial · R17/F11/F12/F19/F21 | A compatible ID change `3117 → 2117` let adoption attest a default match. Configure and recovery each made 15 callbacks including four writes. A reset followed by `B117 → 2117` continued verification. Both new suites failed against the input source. `IdentityResult::sameTargetStatus` now stops apply and reset on the changed revision. It preserves an earlier timeout or family mismatch. The same check replaces the equivalent commissioning preflights. | `adoption_cpp` / `changedRevision` checks 32 combinations of four models, four operations and job/sync entry. One successful ID callback, raw ID retained, `INVALID_CONFIG`, no write, no new verification generation, startup lost and trust UNKNOWN. `reset_outcomes_cpp` / `changedRevisionAfterCommand` checks all four after the reset write, three callbacks and no profile reads. No claim that matching bits prove continuity. |
| CLI and faults · X03 | A successful arbitration test inspected passive state only. It would miss an incorrect destructive event reply. | `cli_segment_cpp` / `arbitration` now takes events twice for all six selections. The first preserves listed byte 145 and possible loss without inventing HIGH/LOW. The second clears it. Peer and alias evidence survive and the transfer count stays three. |
| CLI and faults · F14/F18 | The one-sample soak accepted READY at 4012 ms after a 4 ms origin with a 3500 ms bound. READY at `FFFFFFFF` and TEMP at tick 1 requested 4,294,967.774 s of sleep. Both regressions failed under a capped mock clock. A finite `--soak-snapshot-s 1e308` also overflowed during conversion to ms after dry admission. | `hil_runner_unit` / `SoakTests` checks the returned poll against the deadline, 478 ms between samples across wrap and no final sleep. All seven passed. `hil_runner_serial` rejects a nonfinite converted interval before dispatch. |
| CLI and opt-in safety · F12/F21/X01 | The volatile THIGH journal lost the supplied physical-unit label. Moving the unit to another port and fixture evaded its hold. Restore could accept a differently labelled witness, and a PROGRAM path reached the mock port. Five marker assertions failed on the old logic. | `hil_runner_marker` / `MarkerUnitTests`, `hil_runner_serial` and `hil_runner_program_serial` / `test_volatile_hold_follows_program_unit` passed. Fixture, port or stable label can block opening. Exact saved unit and witness are required for restore. Legacy unlabelled records retain fixture and port protection. Tests use temporary records and fake openers. |
| Consumer and scope · F20 | [Input CI](https://github.com/janhavelka/TMP11x/actions/runs/51042752554) passed seven jobs. [Clang 18](https://github.com/janhavelka/TMP11x/actions/runs/51042752554/job/157594782700) failed `package_consumers` with five ambiguous references to namespace/class `TMP11x` in `public_routes.cpp`. GCC accepted them. The lead qualified the namespace explicitly. | Both compilers now pass the external client. The independent reviewer also ran all seven checks on the earlier archive, matched 52 target evidence files and rejected four deliberate NDEBUG mutations involving scratch consent, program grant, pointer invalidation and limit value. No extra API or product dependency was needed. |

## Model and action coverage

Verified 14 pinned PDFs. Re-read the exact TI tables and interface figures
against the two ledgers, public types, frame checks, state transitions,
literal byte expectations and CLI dispatch. The [field lookup](../feature-coverage.md#field-and-operation-lookup)
and [six-column tables](../feature-coverage.md#registers) retain the individual
reset, access, denial and evidence splits.

| Selection | Source and discriminators checked |
|---|---|
| TMP116, TMP116N | SBOS740A pp. 5–6, 12–23, 24–31. Exact `1116`, CONFIG bits 1 and 0 reserved. `07/08` are EEPROM3/4. Hardware offset and addressed reset denied before I/O. |
| TMP117, TMP117M, TMP117N | SNOSD82D pp. 6–7, 12–24, 25–32. DID `117` under `0FFF`, revision separate. `07` signed offset and `08` EEPROM3. BOM determines grade including the M range. |
| TMP119 | SNIS236 pp. 7–8, 14–25, 32–39. Same DID and offset map. Keep both `0117` and `2117` reset descriptions unresolved. Check detailed grade limits independently. |

All 47 IDs match FULL_COVERAGE in both directions. Each model has 47
dispositions. The expanded ledger has 60 words, 140 fields and 68 opt-in
entries. The reverse pass matched 71 signatures (66 names) to the external
object, 73 dispatch entries (61 spellings) to the [operation table](../feature-coverage.md#public-operations-and-dispatch),
and all 90 CTest names to matrix citations. Matched 11 literal traces,
three timing origins, five schedules and 39 conflict IDs. No unowned
supported action was found. The conflicts remain evidence obligations.

- Preserve `binding_cpp`, `identity_cpp`, `register_transport_cpp`,
  `configuration_cpp` and `timing_cpp` for the 256 address and pointer
  inputs, protected payloads, alternate modes, reserved bits, 512 steady
  settings and 32 timing cells. Check actual denial counters.
- Retain `configuration_jobs_cpp` and `measurement_jobs_cpp` interruption
  traces, `diagnostics_cpp` partial reads, `job_lifecycle_cpp` token,
  passive and allocation checks. A late or short destructive read can
  consume flags. A possible write leaves uncertainty through cancellation.
- X01–X04 have restricted public actions. Retain the scratch guard,
  programming history, cycle charge, interrupted unlock and reload checks,
  whole-segment admission and alias invalidation, bounded ARA termination,
  and pointer loss before retained receive. Ordinary routes must emit zero
  forbidden frames. Preserve X05–X08 ownership and absence of raw writes,
  foreign probes, PEC, fault queue or an inferred conversion counter.
- Ran the [fixture recipes](../testing.md#offline-chip-recipes) with each
  BOM using protocol 2, library 1.0.0, `observe`, `exercise jobs` and
  `exercise reset-marker`. Sixteen succeeded and the two TMP116 selections
  rejected the marker before starting a fixture. Keep each compiled
  `hil_runner_exercise_*` case, failure transcripts and both protocol parsers.

## Verification and comparison inputs

On Windows, MinGW GCC 15.1.0, CMake 4.0.1 (MinGW Makefiles), Python
3.12.10 and Doxygen 1.13.2, ran the following on the corrected sources.

```sh
cmake -S . -B build/host -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --config Release --parallel 4
ctest --test-dir build/host -C Release -N
ctest --test-dir build/host -C Release -j 3 --output-on-failure --no-tests=error
python -B scripts/check_references.py
python -B scripts/test_check_references.py
python -B tools/check_register_ledger.py
python -B tools/test_check_register_ledger.py
python -B scripts/check_promptset.py
git diff --check
git diff --cached --check
```

PASS 51 focused compiled/golden checks in a separate Ninja build, 56
focused checks including the runner, then 90/90 in the rebuilt host tree
(317.49 s). Public Doxygen checked ten inputs and 140 HTML pages. Both
ledger checks, reference hashes and nine reference regressions passed.
Promptset validation covers all 79 stages. Repeat its 47 regressions with
`python -B scripts/test_check_promptset.py` on retirement.

Local evidence relative to the repository is in
`../_archive/TMP11x-75-eb51a8e/`. The directory is named for the input.
`before.log`, `marker-before.txt` and `soak-red.txt` are negative controls.
`after.log`, the 18 fixture outputs, `moved/` and both packages cover
the fixes. Use SHA-256 with UTF-8, LF and a final newline for these lists.

| Comparison input | Digest |
|---|---|
| `registered.txt` · one CTest name per line in discovery order | `4541451efa7a4e5f24f2eb65ea6bfdbb001b228495d6c32bb3846e4b7b7bd7af` |
| `golden.txt` · Git blob content SHA-256, two spaces and path in `git ls-files 'test/cli/*.golden'` order | `0c06376de2613a47e5458539da56a2afdbd734831a9a4527ad2c7078f0d17b91` |
| `package.txt` · same layout, sorted archive filenames, 51 entries | `4b136aedbf78206f1881abb11717df96ad568c6e15ab2705bdbe94a480ed8643` |
| `installed.txt` · sorted relative paths, nine headers, archive, three CMake files and license | `a4ca70e7d336a66d86083212589cf82a59c2e1270b661b9a91155fd307cbf7a1` |

### Consumers and boundaries

Follow the [protected builds](../testing.md#protected-consumers) at the
frozen source. Ran `scripts/pio.cmd pkg pack build/75/source --output build/75/TMP11x.tar.gz`
on a tracked snapshot and `python -B tools/check_package.py --archive build/75/TMP11x.tar.gz --work-dir ../_archive/TMP11x-75-eb51a8e/moved`.
All 51 payloads matched the checkout. Only LICENSE and src/Apply.h used
CRLF versus Git. The local archive digest was
`38378500c41be09f462d12da2f6b1cc9f84f08d50413ac49356345a05f1bbbc7`.
`compote component pack --name tmp11x --project-dir build/75/source --dest-dir idfpack`
under IDF 5.5.5 produced
`22c06ab8c1807338f9c1a371ae56bcdbce4480889c1f89135211158998c82191`.
The 51 paths match, with equivalent reserialized YAML in idf_component.yml.

`tmp11x_native_consumer` passed from source, extracted and relocated
packages. `public_routes` and `shared_owner` passed from extracted and
relocated builds. The ordinary and qualified clients run outside the
tree. They protect callback absence, denial, two independently configured
routes, time advancement, deferred service, pointer loss, failure with no
further action, cancellation and recovery. No product, CLI, framework,
Python or test support is required by the core. The separate shared-bus
host example passed with peer OFF and ON, including `shared_bus_peer_cpp`
(1/1). The reviewer checked 111 peer files against the pinned TMP1x2
`0791429f` archive. Keep the two P4 routes and optional TMP102 build.

Compare `size` text/data/bss with `-O3 -DNDEBUG`, C++17 and the same
MinGW toolchain. On `675d8cb` the minimal installed executable measured
115988/308/464 bytes, public routes 163856/372/3008, shared owner
187812/372/3008 and the diagnostic fixture 237680/372/3008.
`nm -C -u` on the installed library found only `round` outside TMP11x.
`objdump -p` showed Kernel32/UCRT, libstdc++ for the minimal, shared
and diagnostic binaries, and libgcc_s_seh for the latter two. Recompile
`test/consumer/public_routes.cpp` against the moved include directory
with `-O0 -fno-inline` and compare `nm -C` to `moved/symbols.txt` (62
undefined and nine emitted device signatures). The Release object has
80 TMP11x references including 18 helpers, retained in `moved/release.txt`.

The local current-archive S3 sketch linked at 21,584 RAM and 280,109
flash bytes with `scripts/pio.cmd run` on its isolated `esp32s3dev`
environment. All 51 installed payloads matched. CI's package job runs
the current host package and links the separate pinned `96634524` sketch.
It omits this current-archive sketch, optional host peer, component pack
and size comparison. Nested client compiler selection does not imply
all parent sanitizer flags propagate.

Read-only comparison used clean local TMP1x2 `0d5b1ab`, ADS1115 `56179c5`,
LDC1614 `a875dcb`, MachineCore `7c8ecff`, MotorControl-CAN `3144ae71`
and MotorControl-RS `973801e`. Their remote heads matched. Local
FieldCore-node `09a85c96` differed from upstream `0bc7b9e`. Its
`CoilHeadModule.cpp` owner ticks and the sensor peers support explicit
time, service and bus arbitration. Keep product sequencing, motion,
telemetry, persistence and recovery decisions outside this driver.
The TMP1x2 and TCA9548A workflow precedents and DP8382x checkpoint
inform version pinning and separate job evidence. No sibling was built
or changed.

### Hosted checkpoint

[Push 51045224765](https://github.com/janhavelka/TMP11x/actions/runs/51045224765)
completed successfully on `675d8cb`. All eight jobs and their selected
steps passed. Compared both logs by name to local CTest discovery.
Seven named CLI/runner tests plus the complementary 83 ran exactly once
per compiler. The [workflow](../../.github/workflows/ci.yml) keeps
read-only permissions, pinned actions, finite jobs and automatic triggers.

| Job | Verified result |
|---|---|
| [GCC 13.3](https://github.com/janhavelka/TMP11x/actions/runs/51045224765/job/157603184995) | 90/90 Release with fatal UBSan, promptset and reference checks |
| [Clang 18.1.3](https://github.com/janhavelka/TMP11x/actions/runs/51045224765/job/157603185465) | 90/90 Release including the corrected installed consumer |
| [PlatformIO package](https://github.com/janhavelka/TMP11x/actions/runs/51045224765/job/157603185507) | 51 files, seven host executions, pinned S3 link. Hosted tar SHA-256 `bf2894de79ddb555963680a1b049988821a1af02e000fcad75c6c171f4c996b3` |
| Arduino [S2](https://github.com/janhavelka/TMP11x/actions/runs/51045224765/job/157603185553) and [S3](https://github.com/janhavelka/TMP11x/actions/runs/51045224765/job/157603185435) | 3 and 10 CLI applications, eight S3 fixture layouts |
| ESP-IDF [S2](https://github.com/janhavelka/TMP11x/actions/runs/51045224765/job/157603185611) and [S3](https://github.com/janhavelka/TMP11x/actions/runs/51045224765/job/157603185595) | 3 and 11 applications including one minimal per target, eight S3 fixture layouts |
| ESP-IDF [P4](https://github.com/janhavelka/TMP11x/actions/runs/51045224765/job/157603185416) | Default, direct and paired links, no CLI admission |

Linux host jobs use Python 3.12.10, CMake 4.0.2 and Doxygen 1.13.2.
PlatformIO Core 6.2.0 matches the Windows managed version. Arduino
3.3.11 uses pioarduino 55.03.311. Native jobs use IDF 5.5.5 and GCC 14.2.

### Firmware selection and offline gate

The original 25 `d0cf6e7` v2 images passed binary checks and the earlier
runner recipes but lack the revision stop. The new
`firmware_image_regressions` selection assertion failed against that
inventory. The report checkpoint replaces those 25 v2 entries and all 16
matching S3 manifest hashes after review. All 52 v1 records are unchanged.
The earlier [inventory](https://github.com/janhavelka/TMP11x/blob/eb51a8e9c6291a7bdd056093ba3760f452b16014/docs/accepted-images.json)
is historical. Retain its originals at `../_archive/TMP11x-73-d0cf6e7/`.

- Downloaded the five ZIPs from the verified run using `gh api`. Checked
  each SHA-256 against GitHub metadata before extraction. Archive
  `../_archive/TMP11x-75-675d8cb/` contains ZIPs, `api.json`, `jobs.json`,
  `ci.log` and `BACKEND/TARGET/PROFILE` bytes. Replay
  `python -B tools/check_firmware_image.py APP --target TARGET --revision SHA`
  for every link. Use the [profile recipe](../firmware-cli-handoff.md#protocol-2-receipts)
  and `--from-receipt FILE --record TEMP_INVENTORY` for CLI images.
  Verified source, distinct ELF/BIN hashes, address masks, bus rates,
  exact route classes and presence of the seven new command strings in
  each of 25 BIN/ELF pairs. Command semantics come from the compiled tests.
  Ran `python -B tools/check_fixture_flash.py DIRECTORY BACKEND PROFILE REVISION`
  on all 16 [flash sets](../firmware-cli-handoff.md#reviewed-v2-applications).
  The resulting inventory SHA-256 is
  `e97d6a803d47df469a23e492079d04c323695fe0357a92bb6bdde52048587812`.
- Replayed the [offline plans](../testing.md#offline-chip-recipes) with
  the reviewed hashes. 29 accepted, 57 refused, including wrong protocol,
  image swap and unsupported optional routes. A separate reviewer swept
  150 TMP119 plans on the earlier set (57 accepted, 93 refused).
  Four mock PROGRAM sessions on the refreshed selections used 133
  requests each for ordinary reload and 135 with general-call reset.
  Each recorded 66 reads, eight writes and generation 7 CLEAN. These
  are simulated transfers. All 11 affected image, serial, marker, fixture,
  segment, scratch and PROGRAM tests passed after import. Retain the
  offline replay scripts and logs in the same archive under `checks/`.
- Keep command validation, firmware identity and physical authorization
  separate. No mask 4 job, routed physical segment or multiple-responder
  build is covered. No new firmware is admitted by a later green run alone.

## Open gates and handoff

The [six remaining items](../feature-coverage.md#ordered-gaps) keep their
owners. Item 11 belongs to 76. In particular, watch temperature bands are
campaign criteria. Items 12–16 remain open for the following reasons.

- **34 and 35** own hard callback timing and post-fault quiescence. Checked
  Wire.cpp lock waits using `portMAX_DELAY` and the IDF 5.5.5
  `i2c_master.c` command semaphore and event queue waits at lines 543
  and 589. A timeout passed into one SDK call gives insufficient evidence
  of an end-to-end bound. Adapter admission and post-return checks pass.
- **40, 64 and 79** own remaining read-only, guarded and reversible trials.
  TMP117AIDRVR at 4B has 29 PARTIAL rows and 18 NOT RUN. TMP116,
  TMP116N, TMP117M, TMP117N and TMP119 each have 47 NOT RUN.
  All v2 measurements remain NOT RUN. Preserve startup BUSY conflicts,
  one-shot retrigger and MOD behavior, simultaneous flag clears and TEMP
  coherence, offset/comparator ordering, ARA latch effects, EEPROM
  timing, reload and power-loss uncertainty. Never infer board accuracy.
- **70** retains the four `47de01b` v1 images. Rehashed 131 published
  and 137 external files for 23 [COM3 records](../hil/2026-12-21-likal-coils-u2-com3/README.md).
  Eleven PASS, eleven INCONCLUSIVE, one FAIL. Run `214723` failed its
  boot counter check before a new write. In `214717` the IDF 400 kHz
  trace saw 49 READY indications in 789 polls and a 799 µs maximum
  against 500 µs. The gate prevented all 20 repetitions. Restoration passed.
  Preserve the [COM18 hold](../hil/2026-12-09-likal-coils-com18/README.md)
  for `093250` until authorized live readback. Its BOM is unresolved.

Re-run affected red controls, host discovery and the complete suite after
any change to device behavior or tests. Repeat the external package,
symbols, size and optional links for export, compiler or dependency changes.
Replay golden and fault cases, denied plans and fake restoration before
accepting runner changes. Rebuild and recheck affected jobs, receipts and
layouts for firmware changes. Apply [COMMON](../prompts/COMMON.md) and
the [retest gate](../prompts/HANDOFFS.md#physical-retests) to each new
revision. Preserve unresolved measurements and original grants. Stop at
this handoff.
