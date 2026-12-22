# 78 — Independent scope and parity audit

**Audit COMPLETE · scope PASS · software parity PASS · 2026-12-22.**
Three independent reviews support all twelve retentions. No reduction
removed a chip action or moved a product procedure. No incompatible
change, migration or residual product policy was found. The audit
corrected the descriptions of call paths, work limits, transport
accounting and restoration. Driver, CLI, firmware and bench behavior
remain unchanged. **Physical qualification stays PARTIAL.**

## Reviewed revisions

Started clean at `8beb2b1d14795e6c15266f6290beaecc3badeb46` on `main`,
equal to fetched `origin/main`. Re-read the [inventory prompt](https://github.com/janhavelka/TMP11x/blob/1089a05e606e870254d2ecd0676f3dad80596b63/docs/prompts/76_scope-inventory.md)
and [reduction prompt](https://github.com/janhavelka/TMP11x/blob/adab89e2d510238b909ab39976a57a203f871179/docs/prompts/77_reduce-library-scope.md)
and checked the delivered artifacts against source and executable evidence.

| Artifact | Comparison |
|---|---|
| [`firmware-consumer-proof`](https://github.com/janhavelka/TMP11x/blob/d53594fab672f879976bb0db12a18c3f7fbe2a37/docs/reports/prompt_74.md) | Rebuilt [protected clients](../testing.md#protected-consumers) with the stage 75 corrections. Checked actual includes, imported target, unresolved references and route decisions. |
| [`chip-feature-audit`](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/reports/prompt_75.md) | Source `675d8cb`, reviewed images and stronger inventory assertion `c18980b`, final queue `332ee9d`. Verified the seven frozen digests for test discovery, goldens, package and install lists, both archives and the image inventory. |
| [`scope-inventory`](https://github.com/janhavelka/TMP11x/blob/1089a05e606e870254d2ecd0676f3dad80596b63/docs/reports/prompt_76.md#ordered-decisions-for-77) | Challenged each decision below, including optional bench and test complexity. |
| [`scope-reduction`](https://github.com/janhavelka/TMP11x/blob/adab89e2d510238b909ab39976a57a203f871179/docs/reports/prompt_77.md) | Verified zero cuts, remeasured builds and replayed negative paths. Corrected overly broad evidence claims below. |
| `scope-audit` | This report, [matrix](../feature-coverage.md#stage-78-audit) and [owner guide](../owner-operations.md#clock-and-work-by-api) supply 44. The retirement manifest pins the report and corrections together. |

`git diff 332ee9d 8beb2b1` contains documentation and two expected
queue changes in `scripts/test_check_promptset.py`. From `675d8cb`
the only other test change rejects superseded `d0cf6e7` images.
The test, example, include, source and register trees match across
75–77 and the audit input (`078baae41`, `e75b52541`, `f62151a19`,
`b3549632c` and `3723613b4` respectively). The build lists, workflow,
runner and [command grammar](../cli-protocol.md#implemented-command-grammar)
also match. The [stage 75 comparison](../feature-coverage.md#stage-75-comparison)
still applies.

## Independent challenges and dispositions

The three reviewers worked in parallel, read-only. The lead checked
the cited implementations and assertions, executed the comparisons and
integrated the corrections. All rows retain their existing owners.

| Item | Evidence and consequence of removing the guard or moving the choice |
|---|---|
| **Runtime and consumers** | **Review PASS with documentation corrections** |
| 6 · Work and time | `job_lifecycle_cpp` / `pollBudgetAndDeadline` distinguishes callback allowance, 32 dispatches per turn, 256 per timed operation and the stalled-clock bound. The 25% continuous margin is advisory. `profileReplayParity` compares independent bytes and both entry forms on six models. Corrected the matrix to distinguish local synchronous `Apply` state from cooperative state saved between polls. |
| 7 · Passive health | `RegisterTransport::callbackResult` exempts a write refused before START from health. A failed routed read still counts. `shared_bus_cpp` / `failedReadRouteAccounting` shows one failure, one mux write and zero sensor frames. `refusedTargetWrite` checks the other branch. Corrected F18. Neither health nor a wait hint initiates recovery. |
| 8 · Flags and offset | `alert_comparator_cpp` distinguishes GPIO, consumed events and retained therm state. `trust_cpp` checks that unmanaged drift invalidates readiness. `configuration_jobs_cpp` replays a managed offset only on capable models. Removing provenance would risk overwriting calibration or hiding lost flags. |
| 12 · Test access and headers | The friend declaration for `OperationTestAccess` has test-local definitions and no installed test dependency. The detail budget is stored by value. `apply_cpp` and `job_lifecycle_cpp` use private state to distinguish interrupted phases. `sync_api_cpp` and `public_routes` explicitly use Fahrenheit helpers. Removing them breaks callers. |
| **Six-model and CLI parity** | **Review PASS with narrower interpretation of evidence** |
| 9 · Finite campaigns | The external client accepted fresh `0x1e80` on all six models. Injecting 7808 counts after framing a TMP117 watch reply passed parsing. The default 60 °C soak ceiling failed and `max_c=61` passed, each with one read and zero writes. `hil_runner_campaigns` also checks window counts and cleanup. Leave plausibility criteria in the experiment. |
| 10 · Adapter admission | `AdapterRegisters.h` challenges the hooks independently of device admission. Wire and IDF clip to different timeout widths. Their write and receive paths enforce selection. Combined reads can address an allowed discovery candidate. `selectorNackDuringScan` checks an indeterminate ARA result and zero sensor receives. Removing an adapter check would expose frames to callers outside the driver. |
| 11 · Runner checks | `_power_on_image` requires untouched counters only for `fresh=True`. Ordinary witnessed captures can follow reads. `_checked_adoption` checks live evidence and scope when supplied. `_run_job` correlates the token. Preserve the separate checks despite a common preamble. Name-normalized syntax trees for 373 functions of at least four lines in 28 modules had no exact duplicate. |
| **Destructive operations and evidence** | **Review PASS with restoration clarification** |
| 1 · Programming | `ProgramSteps` and `RegisterTransport::writeFrame` constrain issue by token, phase, pointer and value. `programming_cpp` / `missingHistory` keeps the broadcast veto even after a timed idle read. `restartDuringWrite` and `general_call_cpp` / `foreignUnlock` protect uncertainty across interruption and aliases. |
| 2 · Journal | `Cli::job` persists DISPATCH before a confirmed poll. Possible unlock needs PENDING evidence. `cli_direct_program_cpp` checks interrupted polls, incomplete verification and restart. Locked reload of all issued words can reach CLEAN with a data mismatch. Preserve the failure status and separate owner obligation. |
| 3 · S3 boot | `S3ProgramStorage` checks all 4096 slots. Storage cut tests cover 0–256 byte prefixes. The B2/A2 exchange checks the five-second boundary. Invalid envelope or DISPATCH blocks opening. A contradictory plan can instead fail driver admission before sensor I/O. Loss after admission retires the boot. Keep controller storage and stream handling outside core. |
| 4 · Unit budget | `_reservation` charges before unlock. `test_reservation_split` retains two charges at each of pointers 2 and 8 without reopening. `test_skip_credit_requires_distinct_jobs` and `test_witness_cannot_cross_jobs` prevent repeated credit or reuse. `finish_pending` cannot resume writing. The owner protects both records against joint rollback. |
| 5 · Restoration | Stock routes check holds by fixture, port or supplied stable label. Recovery requires exact saved selection. Attributable same-boot repair checks the last verified state and write count before scoped restoration. A later witnessed repair verifies a zero-write boot and matching live state and shadows, without setters. `hil_runner_marker` and `hil_runner_program_serial` reject unit substitution and moved holds. Corrected the matrix. The historical witness requirement in 77 applies specifically to the witnessed branch. |

The [work table](../owner-operations.md#clock-and-work-by-api) now
names the scalar temperature call, capture, comparison, scratch, session
restoration and both idle checks. `power_on_image_cpp` verifies at most
nine reads and callback-free comparison. `scratch_cpp` verifies seven
or six callbacks including at most one locked write. After the corrections
all 18 focused tests passed, including the cited device, shared-bus,
scratch, marker and Doxygen checks.

### Firmware choices

Firmware selects the BOM and callbacks with `bind` and chooses settings
through `adopt` or `configure`. It alone schedules `poll`, chooses
storage for `ProgramPlan` and history, manages mux selection, invalidates
pointers or device state, and chooses `recover` or no further work.
`shared_owner` parks one device while servicing another, preserves
30/40 °C limits and 25/−1 °C results, cancels and explicitly recovers one
instance. A failed receive leaves both idle for ten simulated seconds.
All sensor transfers converge on `src/RegisterTransport.cpp`. The
library exports no mutable global state. No scheduler, storage service,
alarm reaction, calibration procedure or background retry was found.

Clean read-only peers TMP1x2 `0d5b1ab`, ADS1115 `56179c5` and
LDC1614 `a875dcb` support the callback and owner-poll pattern.
MachineCore `7c8ecff` and MotorControl-CAN/RS `3144ae7`/`973801e`
illustrate orchestration and motion procedures left outside this library.
These matched remote heads. Clean FieldCore-node `09a85c96` differed
from upstream `0bc7b9e584`. Its pinned `CoilHeadModule.cpp` selects
TMP112 via TMP1x2. It supplies no TMP11x integration evidence.

## Comparison and reproduction

All 47 R/F/X rows retain six model dispositions, 39 open conflicts,
11 literal traces, three timing origins and five schedules. The
[pinned references](../reference/manifest.json) confirm the split.
SBOS740A pp. 5, 24, 26–27, 30–31 give TMP116/N full ID `1116h`,
EEPROM3 at `07h` and no hardware offset or addressed reset. SNOSD82D
pp. 6, 25, 27–28, 31–32 for TMP117/M/N and SNIS236 pp. 7, 32, 34–35,
38–39 for TMP119 give offset at `07h` and EEPROM3 at `08h`.
Keep the TMP119 `0117h`/`2117h` discrepancy and low-12-bit check.
An ID cannot establish the exact part or grade.

- All 71 device signatures (66 names) and 27 status names match.
  The CLI retains 47 common and 26 v2 entries over 61 spellings.
  Of 24 unchanged goldens, 22 use direct comparisons, one normalizes
  boot nonces and one feeds parser and serial doubles.
- The 90 registered names passed once each, including 14 CLI and
  29 runner cases. `measurement_jobs_cpp` / `interruptEveryReadPhase`
  checks ambiguous writes, cache, flags and trust. The fixture injects
  110 short prefixes across six models and checks pointers and zero
  data writes. Fifteen v2 recipes per model yield 84 executions and
  six TMP116/N prelaunch refusals for offset, reset and reset marker.
- Against the selected binaries the broader dry runs gave 29 expected
  admissions and 57 refusals. Four simulated PROGRAM pairs finished
  at generation 7 CLEAN with 66 reads and eight writes each.
  These results convey no permission for physical use.

### Local PASS

Windows x64, CMake 4.0.1, MinGW Makefiles, GCC 15.1.0, C++17
`-O3 -DNDEBUG`, binutils 2.44, Python 3.12.10 and Doxygen 1.13.2.
Packed the 862 tracked input files from a clean snapshot with managed
PlatformIO 6.2.0 and the ESP-IDF 5.5.5 environment. Use a fresh
external work directory when repeating the package check.

```text
cmake -S . -B build/host -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --config Release --parallel 4
ctest --test-dir build/host -C Release -N
ctest --test-dir build/host -C Release -j 3 --output-on-failure --no-tests=error
scripts/pio.cmd pkg pack build/78/source --output build/78/TMP11x.tar.gz
compote component pack --name tmp11x --project-dir build/78/source --dest-dir idfpack
python -B tools/check_package.py --archive build/78/TMP11x.tar.gz --work-dir ../_archive/TMP11x-78-8beb2b1
python -B scripts/generate_version.py check
python -B scripts/check_references.py
python -B scripts/test_check_references.py
python -B tools/check_register_ledger.py
python -B scripts/check_promptset.py
git diff --check
```

Seven external runs passed on source, extracted and relocated clients.
Both installed `examples/shared_bus` builds ran with
`TMP11X_USE_INSTALLED=ON` and `TMP11X_WITH_TMP1X2=OFF` then `ON`.
Set `CMAKE_PREFIX_PATH` to the moved prefix. The paired build also
requires `BUILD_TESTING=ON` to register its test. With
`FETCHCONTENT_SOURCE_DIR_TMP1X2` at the cached `0791429f` source,
`ctest --test-dir build/78/paired-host --no-tests=error` passed
`shared_bus_peer_cpp` 1/1. Existing CMP0135 and CMP0169 development
warnings remain on the optional path.

Both archives match their respective 51 payloads from 75, including
the three native example files. IDF reserializes the YAML manifest.
Compressed sizes changed 84488 → 84440 and 85005 → 84932 bytes
with archive timestamps. The relocated installation retains 14 files
and nine headers. All 24 members of the 183034-byte library matched,
apart from timestamps in 23 headers. `nm -C` matched 195 text symbols,
62 external device references and nine inline signatures in the
no-inline check, 80 TMP11x references in the Release client and only
`round` external to TMP11x in the library. CMake exports no linked
dependency. `objdump -p` found the same Windows and compiler runtimes.

| GNU `size` in bytes | Text | Data | BSS | Change since 75 |
|---|---:|---:|---:|---:|
| `tmp11x_native_consumer` | 115988 | 308 | 464 | 0 |
| `public_routes` | 163856 | 372 | 3008 | 0 |
| `shared_owner` | 187812 | 372 | 3008 | 0 |
| `tmp11x_cli_fixture` | 237680 | 372 | 3008 | 0 |

Local evidence is in `../_archive/TMP11x-78-8beb2b1/`, including the
archives, builds, symbols, logs, 25 receipt comparisons and 60 offline
plans. Run the scratch scripts `verify.py`, `dry.py`, `program.py`,
`manual.py` and `probes.py` there with `python -B` from the repository
root with `build/78` present. The original stage 75 archives remain
separate. No scratch tool ships.

### Hosted PASS on the input

[Push 51054228161](https://github.com/janhavelka/TMP11x/actions/runs/51054228161)
completed all eight jobs on `8beb2b1`. Checked the logs and job steps.
The [workflow](../../.github/workflows/ci.yml) uses Python 3.12.10,
host CMake 4.0.2, Doxygen 1.13.2 and PlatformIO 6.2.0.
Queue expectations are tested in CI. Check the separate automatic push
run on the final retirement commit and record its result at handoff.
A rebuild does not replace the reviewed image inventory.

| Jobs | Result |
|---|---|
| [GCC 13.3](https://github.com/janhavelka/TMP11x/actions/runs/51054228161/job/157633797680) and [Clang 18.1.3](https://github.com/janhavelka/TMP11x/actions/runs/51054228161/job/157633797545) | 90/90 each by name, seven explicit and 83 complementary. GCC also ran fatal UBSan, 47 promptset and nine reference regressions. |
| [Package](https://github.com/janhavelka/TMP11x/actions/runs/51054228161/job/157633796944), Arduino [S2](https://github.com/janhavelka/TMP11x/actions/runs/51054228161/job/157633797860) and [S3](https://github.com/janhavelka/TMP11x/actions/runs/51054228161/job/157633797459) | Packed and relocated clients, standalone S3 sketch, 3 + 10 firmware checks and eight flash sets. |
| ESP-IDF 5.5.5 [S2](https://github.com/janhavelka/TMP11x/actions/runs/51054228161/job/157633797554), [S3](https://github.com/janhavelka/TMP11x/actions/runs/51054228161/job/157633797473) and [P4](https://github.com/janhavelka/TMP11x/actions/runs/51054228161/job/157633797388) | 3 + 11 + 3 firmware checks and eight flash sets. P4 default, direct and paired linked. |

## Physical handoff to 44

**Hardware NOT RUN.** Before 44, use the [manual COM3 checks](../prompts/START_HERE.md#manual-com3-hil-before-stage-44)
in a separately authorized supervised session. Revalidated all 30
archived `675d8cb` binaries, 25 v2 receipts and 16 S3 manifests using
`tools/check_firmware_image.py` and `tools/check_fixture_flash.py`.
No required COM3 receipt is missing. Use these ordinary S3 choices
with [full manifest hashes and archive paths](../firmware-cli-handoff.md#reviewed-v2-applications)
and matching [inventory](../accepted-images.json). Hashes below are
application BIN prefixes for identification only.

| Direct TMP117 at `0x4B` | Arduino | Native IDF |
|---|---|---|
| `address` 100 kHz | `788a8c66141b` | `8e38cb78c85f` |
| `bench` 400 kHz | `21cb76d52116` | `bf09812186b5` |

Stock `dry-run` with `--protocol 2 --archive-raw` and external output
admitted all twelve ordinary image/row combinations. Across 20 S3 builds
and all three rows, 24 plans passed admission, including ordinary
operations on `retained` and `dedicated`. The 36 refusals split equally
among wrong address masks, segment and PROGRAM profiles. No port opened.
Check the original grant, exact target, controller backup and both
archive and output holds before use. Require the read-only gate first,
restore after reversible trials and verify the original controller.
No stock COM3 hold was found. COM18 `093250` stays held despite a
matching `093959` witness until authorized zero-write live verification.

No change in 76–78 invalidated an earlier physical result. Rehashed
[23 COM3 records](../hil/2026-12-21-likal-coils-u2-com3/README.md)
including 131 local and 137 external files. All four images were v1
`47de01b`. Keep 11 PASS, 11 INCONCLUSIVE and the `214723` zero-write
gate failure. No v2 measurements or retests were performed.
TMP117AIDRVR retains 29 PARTIAL rows and 18 NOT RUN. TMP116,
TMP116N, TMP117M, TMP117N and TMP119 each retain 47 NOT RUN.
Keep 34/35 timing and quiescence, 40, 64, 70 and 79 open. The
[35 boot issue](../feature-coverage.md#ordered-gaps) still reproduces
a 1025th session request after 1024 simulated zero values. No further
stage was started.
