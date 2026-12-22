# 76 — Responsibility and scope inventory

22 December 2026 · Evidence-only review COMPLETE · No runtime changes.

**Decision for 77 — no cuts.** The installed library supplies device
operations and evidence for the owner. The bench chooses stimuli, stop
conditions and acceptance criteria. No product procedure or redundant
implementation with a safe, measurable reduction was demonstrated.
Preserve the current public, wire, package and restart contracts. No
migration or owner decision is needed for this disposition. One separate
[adapter availability finding](#adapter-availability) remains open.

## Baseline and ownership

Input `332ee9d75d4aab7c0468326f6aaa341ace0d716b` was clean on `main`,
equal to fetched `origin/main`. Re-read the archived prompts and reports,
[boundary](../prompts/CHIP_SCOPE.md), [owner guide](../owner-operations.md),
[usage](../usage.md), [API](../api-contracts.md) and [commissioning policy](../eeprom-and-reset-policy.md).
Checked the following producer artifacts against their current callers.

| Input | Evidence retained or refreshed |
|---|---|
| `chip-test-map` · [71](https://github.com/janhavelka/TMP11x/blob/ccaa39c41259f5e4effa11ee4afdb8d9b09e0a00/docs/reports/prompt_71.md) | [Register and behavior ledgers](../registers/), [matrix](../feature-coverage.md#chip-test-map) and [operation index](../feature-coverage.md#public-operations-and-dispatch). All 47 R/F/X IDs and six selections, 282 dispositions, 60 words, 140 fields, 68 opt-in entries. Matched 11 literal traces, three timing origins, five schedules and 39 unresolved conflicts. |
| `firmware-consumer-proof` · [74](https://github.com/janhavelka/TMP11x/blob/d53594fab672f879976bb0db12a18c3f7fbe2a37/docs/reports/prompt_74.md) | [Export list and original sizes](../testing.md#consumer-build-baseline), [firmware builds](../firmware-cli-handoff.md#consumer-link-baseline). Stage 75 changed revision checks, the Clang client and runner safety. Rebuilt external clients and measured the current inputs below. |
| `chip-feature-audit` · [75](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/reports/prompt_75.md) | Rechecked the [frozen comparison](../feature-coverage.md#stage-75-comparison), source `675d8cb`, reviewed receipts at `c18980b` and [final input run](https://github.com/janhavelka/TMP11x/actions/runs/51047682764). Recomputed all seven recorded hashes and checked the two compiler logs against local discovery. |

`git diff --name-status 675d8cb..332ee9d` shows receipt selection,
its regression in `tools/test_check_firmware_image.py`, documentation and
stage retirement. The `src`, `include`, `examples`, `test`, register and
workflow trees and package build inputs match the reviewed firmware source.
The delta from `c18980b` is retirement only. The later evidence is the
comparison point for behavior. Keep the 74 figures for historical context.

Three parallel read-only reviews examined the installed core, example
and firmware owners, and Python runners and fixtures. All recommended
retention. The lead checked the paths and measurements, repeated the
temperature experiment and investigated the boot loop reported by the
example reviewer. The output `scope-inventory` consists of this report
and [item 11](../feature-coverage.md#ordered-gaps). Stages 77 and 78
consume the decision and checks. No change to a driver, example, runner,
package, fixture, sibling or authorization record is part of this inventory.

## Installed responsibilities

Use the [public dispatch index](../feature-coverage.md#public-operations-and-dispatch)
for every overload, helper, CLI spelling and refusal, and the [runner key](../feature-coverage.md#runner-and-image-key)
for image gates. The categories below cover all nine [headers](../../include/TMP11x/)
and 33 [implementation files](../../src/). A stem includes the matching
private header where present. `public_routes` refers to the [external client](../../test/consumer/public_routes.cpp).
Its guarded calls prove admission and denial. Successful dangerous transfers
are covered separately with simulated devices.

| Responsibility and existing owner | Consumer and diagnostic paths | Retained evidence and failure boundary |
|---|---|---|
| Chip · `Config`, `ModelDescriptor.h`, `CommandTable`, `Identity`, `Diagnostics`. Model gates, ID, pointer, signed fields and non-atomic snapshots. R01, R13–R18, F01/F02/F13/F15/F19, X06–X08. | `helpers` and `observeAndAdopt` in `public_routes`, `bind`, `caps`, `identity`, `dump`, `eeprom`, `unique-id`. The application supplies the BOM. | `binding_cpp`, `identity_cpp`, `diagnostics_cpp`, `eeprom_cpp`, `register_transport_cpp`. Preserve partial prefixes and loss on destructive reads. A family match proves neither grade nor factory provenance. |
| Chip · `Configuration`, `Apply`, `DeviceEvidence`, `PowerOnImage`. Settings, masks, defaults, alias decoding, verification, ownership and adoption. R02–R12/R16, F05/F07–F13/F21. | `observeAndAdopt` and `beforeAdoption`, `adopt`, `verify`, `power-on-image`, `compare-defaults` and settings commands. `shared_owner` changes a live profile. | `configuration_cpp`, `configuration_jobs_cpp`, `apply_cpp`, `adoption_cpp`, `trust_cpp`, `power_on_image_cpp`. Changed revision, partial writes or interrupted comparison cannot manufacture trust. |
| Chip · `Temperature`, `Timing`, `Acquisition`, `LatestRead` and `Reset`. Counts, conversion state, freshness, explicit trigger, retained pointer and addressed reset. R01–R12/R16, F03/F05/F06/F09/F10/F12/F17, X04. | [Native example](../../examples/native_consumer/main.cpp), `public_routes` sample and reset denials, `read`, `read-retained`, `forget-pointer`, `trigger-only`, `reset-unverified` and measurement jobs. | `temperature_cpp`, `latest_cpp`, `timing_cpp`, `acquisition_cpp`, `measurement_jobs_cpp`, `trigger_cpp`, `reset_outcomes_cpp`, `sync_api_cpp`. Preserve invalid startup, no implicit freshness, single issue and pointer loss. |
| Chip with caller consent · `Scratch`, `Programming`, `GeneralCall`, `AlertResponse` and `RegisterTransport`. Separate command classes and state transitions. R13–R16, F03/F04/F09/F12/F21, X01–X04. | `protectedRoutes` installs denying hooks, checks vetoes and zero forbidden callbacks. Dedicated `scratch-write`, PROGRAM, `general-call-reset` and `alert-response` images use separate frame permissions. | `scratch_cpp`, `programming_cpp`, `general_call_cpp`, `alert_response_cpp`, `cli_segment_cpp`. Keep startup and immediate lock guards, bounded response capacity, aliases, indeterminate outcomes and segment-wide vetoes. |
| Required owner interface · `TMP11x`, `Status.h`, `Config.h`, `Operations`, both `OperationBudget` headers and its implementation. Binding, callbacks, status, tokens, counters, cancellation and result access. F03/F04/F11/F14/F18/F20, X05. | [Shared external owner](../../test/consumer/shared_owner.cpp), `Cli::job` and `Cli::service`, `jobs`, `wait-hint`, `health` and `xfer`. The owner chooses each step and recovery. | `value_types_cpp`, `job_lifecycle_cpp`, `health_cpp`, `shared_bus_cpp`, `cli_operations_cpp`. Preserve silent admission and teardown, bounded transfers, token identity, one result and the caller's option to stop. |
| Required owner interface · `Version.h` and `Version.cpp`. F20. | `version()`, native and IDF minimal clients, Arduino package sketch, CLI `version`. | `version_cpp`, `version_generator_check`, `version_sync`. Keep header and linked values synchronized. Firmware identity is independent. |

The parts remain distinct. TMP116 and TMP116N require `1116`, have EEPROM3
and EEPROM4 at `07/08` and deny offset and addressed reset. TMP117,
TMP117M, TMP117N and TMP119 use DID `117` under mask `0FFF` and retain
the revision. They have signed offset at `07` and EEPROM3 at `08`.
The [pinned pages](../feature-coverage.md#field-and-operation-lookup)
are SBOS740A pp. 5–6 and 12–31, SNOSD82D pp. 6–7 and 12–32, and
SNIS236 pp. 7–8, 14–25 and 32–39. Preserve the TMP116 startup and
TMP119 revision conflicts. F16 and the accuracy portion of F17 stay
with the board and measurement owner.

## Ordered decisions for 77

Each row names the specific choice or apparent overlap, caller, retained
mechanism, regression if removed and test that would expose it. The
disposition throughout is **keep at the existing owner**. No replacement
API, replacement test or migration is warranted. A later proposal must
reproduce a concrete failure or duplication and retain at least these
checks before changing ownership.

| Priority and path | Decision and reason | Falsifiable check |
|---|---|---|
| 1 · `src/Programming.cpp` and `include/TMP11x/TMP11x.h` | `startProgram` and `programPowerOnDefaults` share `ProgramSteps`. `ProgramRequest`, `ProgramPlan`, `ProgramHistory`, `ProgramReload`, `ProgramVerification`, `_session`, `_needsIdle` and `_confirmedIdle` bind issued words, possible unlock, timing and reload evidence. `restoreProgrammingSession` accepts supplied history. Removing state would let missing history or a possible write appear idle. | `programming_cpp` interrupted unlock, restart and missing history, `general_call_cpp` foreign unlock and `protectedRoutes`. No automatic retry, relock or rollback. |
| 2 · `examples/common/ProgramJournal.{h,cpp}`, `CliOperations.cpp` and `CliObservations.cpp` | `Cli::job` calls `confirm` before a confirmed manual PROGRAM poll. `retrieved` saves PENDING on possible unlock. `finishProgram` calls `verified` only after locked readback of all issued words. `Tmp11xCli.cpp` restores a pending plan without fresh idle proof. The 208-byte envelope survives MCU loss through `ProgramStorage`. Dropping the dispatch marker could replay an unknown write. | `cli_direct_program_cpp`, `cli_program_reset_cpp`, both PROGRAM goldens and `hil_runner_program_restart`. Preserve DISPATCH refusal on reboot. CLEAN can coexist with mismatched data and cannot release an independent host obligation. |
| 3 · `examples/esp32/S3Program*`, both partition CSVs | `runProgram` → `S3ProgramConsole::start` → `S3ProgramExchange::turn` → `S3ProgramBoot::accept`. One B2/A2 exchange with a 5 s deadline and 64-byte turns. `S3ProgramStorage` checks assignment, first-use proof, latest generation, transitions and erased suffix over 4096 append-only 256-byte slots. Keep storage and USB outside the driver. Combining layouts or trusting the latest readable page risks rollback. | `test/cli/s3_storage.cpp`, `s3_console.cpp` and `s3_usb.cpp` in `cli_direct_program_cpp`. Cut enrollment and append, corrupt the suffix or lose a packet. Reject before controller admission. Preserve matching flash sets. |
| 4 · `tools/hil_tmp11x_budget.py`, `_owner.py`, `_program_cli.py`, `_program_serial.py` | `program_and_restore` → `_reservation` → `reserve` charges two possible cycles per selected location before unlock, keyed to an enrolled physical unit and BOM. `_pending` rebuilds spend, `begin_restore` and `reconcile` keep paired restoration and skip credit distinct. `Owner.authorize`, `boot` and `_save` bind independent generation and controller evidence. `_witness` correlates a separate reload observation per job. `finish_pending` cannot resume writing. Removing either record permits reuse of a stale grant or lost debit. | `hil_runner_budget`, `hil_runner_owner`, `hil_runner_boot` and PROGRAM dispatch, restore, reload and reset suites. Retain `test_moved_unit_and_mutable_words`, `test_reservation_split`, `test_skip_credit_only_after_closure` and `test_witness_cannot_cross_jobs`. The owner protects both records against joint rollback. |
| 5 · `tools/hil_tmp11x_trial.py`, `_serial.py`, `_restoration.py` and `_program_serial.py` | `Trial.capture/guard/restore` and `Disposition.begin/checkpoint/finish` preserve the preimage independently of the sensor log. `execute` and `_admitted` check `outstanding`. A shared fixture, port **or** supplied stable label can hold a moved unit. Restore needs the exact saved selection. Preserve legacy unlabelled evidence, witness matching and live readback. A common reduced identity key could release the wrong unit. | `hil_runner_marker`, `hil_runner_serial`, `hil_runner_program_serial`. Reject wrong labels, an interrupted repeat without a published manifest and a PROGRAM attempt after moving a held unit. Leave COM18 `093250` held. |
| 6 · `src/Operations.cpp`, `OperationBudget.cpp`, `Timing.cpp`, `Acquisition.cpp` | `Operations::admit` and `poll` enforce remaining time and transfer allowance. At most 32 dispatches per turn, 256 per timed operation, with a work limit after 1,000,000 same-tick wait checks. Caller defaults of 50 ms per callback and 1000 ms per operation are configurable. Keep clock rounding, 3 ms startup guard, 5 ms shot repoll and timing estimates including 10 ms slack and continuous 25% margin. These bound waits and admit transfers. The owner chooses cadence via `nextPollAtMs`. | `job_lifecycle_cpp`, `timing_cpp`, `measurement_jobs_cpp` and `shared_owner`. Park one sensor, advance time and run the other. No progress on the parked instance without an owner call. Check stalled clocks, late callbacks, wrap and cancel. These figures confer no SDK or silicon maximum. |
| 7 · `src/RegisterTransport.cpp` and `TMP11x.cpp` | `callbackResult` records tracked physical attempts. `Config::offlineThreshold` defaults to five consecutive failures. `healthSnapshot` and `isOnline` report state. `recover` replays a profile only when called. `CliObservations.cpp` displays counters. Deleting the threshold breaks passive health consumers. Turning it into retry policy adds traffic. | `health_cpp`, `configuration_jobs_cpp` and `shared_owner`. Refusal before START adds no physical failure. Preserve a possible write on failure and allow the caller to do nothing. |
| 8 · `src/DeviceEvidence.cpp`, `LatestRead.cpp`, `Apply.cpp` and `Configuration.cpp` | `getAlertStatus`, `takeAlertEvents` and `readAlertPinLevel` expose evidence. `managedOffsetCounts` and `OffsetProvenance` distinguish owned calibration from observations. `Cli::serviceWatch` samples, `take-events` consumes once. Dropping provenance can hide flag loss or overwrite factory calibration. | `alert_comparator_cpp`, `cli_segment_cpp`, `trust_cpp` and `latest_cpp` protect destructive reads, ambiguous ARA effects, unmanaged preservation and managed replay. No alarm reaction or calibration workflow. |
| 9 · `tools/hil_tmp11x_soak.py` and `_campaigns.py` | `CRITERIA` is shared by `run_ready_soak` and `run_watch_soak`, including the managed `run_oneshot_soak` branch. Retain the 0–60 °C band and 1 °C step as campaign checks. READY timing windows and watch counter windows have different failure evidence and cleanup. Moving the band to the driver would reject legal words. Deleting it would weaken these finite runs. | [Boundary experiment](#temperature-boundary), `hil_runner_fixture` / `soak_trial`, `hil_runner_unit` / `SoakTests` and `hil_runner_campaigns` / `test_finite_watch_and_oneshot_soaks`. Retain late READY, wrap and attempted-write checks. |
| 10 · `examples/common/{RegisterPolicy,BusFrames,ObservationProfile}.h`, Arduino `WireTransport.h` and native `IdfTransport.h` | `bindRegisters`, `writable` and `bindFrames` select model/address and frame permissions at the callback boundary. The driver also enforces state and purpose. The two `timeoutFor` functions handle different SDK argument widths, setup time, selector and buffer ownership. `sessionOnly` expresses a direct-profile test. Removing either boundary weakens an independent denial. | `arduino_adapter_cpp`, `idf_adapter_cpp`, `shared_bus_cpp`, `cli_broadcast_cpp` and `cli_ara_cpp`. Exercise a selector failure, illegal frame and refused address before dispatch. Preserve separate counts for mux and sensor traffic. |
| 11 · `tools/hil_tmp11x_runner.py`, `_polling.py`, `_campaigns.py`, `_serial.py` and `_restoration.py` | `_power_on_image` and `_checked_adoption` share a four-line xfer/ID preamble. Fresh capture must check untouched counters before CONFIG. Adoption checks its own scope and token. `elapsed_ms` validates wire records while `_ticks` consumes decoded ticks. `FIXTURE_FIELDS` and `UNIT_FIELDS` govern grant and saved-record compatibility separately. Sharing these small fragments would couple distinct validation contracts. | `hil_runner_unit`, `hil_runner_fixture`, `hil_runner_serial`, `hil_runner_marker`. Reject a touched boot, malformed timestamp, missing grant or wrong-unit witness. Among the 28 runner modules, no two functions of four or more lines had identical syntax trees after normalizing their names. |
| 12 · `src/Apply.h`, `src/Operations.h`, `include/TMP11x/detail/OperationBudget.h` and `Temperature.h` | Keep private inspection methods such as `baselineMs`, `readyPending` and `staged` for isolated fault assertions. The installed detail budget is stored by value. Fahrenheit conversions are pure public helpers. Removing a test seam displaces assertions, omitting the detail header breaks isolated compilation and removing a public conversion breaks source compatibility. | `apply_cpp`, `job_lifecycle_cpp`, `temperature_cpp`, standalone header builds and `package_consumers`. No demonstrated link-size reduction would justify these losses. |

In the table, abbreviated Python names beginning with `_` share the
`tools/hil_tmp11x` prefix. The retained checks are the minimum regression
cases for each risk. They supplement the complete comparison set.

## Optional adapters and test support

The following groups are repository support. Only the three native
consumer files also travel in the source archives. They remain outside
the installed library target.

| Component | Actual use and ownership | Protected check |
|---|---|---|
| [Common CLI](../../examples/common/) · `Tmp11xCli`, `CliOperations`, `CliObservations`, `CliTrace`, `CliFrame` and `CliConsole` | F14/F15/F18. Shared grammar, framing, backpressure and bounded commands. `service` drives one ordinary poll at a time. PROGRAM requires manual confirmation. Watch stops on exhaustion, error or stop. Trace stores pages until release. | `cli_parser_cpp`, `cli_operations_cpp`, `cli_trace_cpp`, 24 golden files and six `hil_runner_exercise_*` suites. Protect interrupted requests and incomplete output. |
| [Arduino](../../examples/arduino/), [native IDF basic](../../examples/esp_idf/basic/), [minimal](../../examples/esp_idf/minimal/) and [ESP32](../../examples/esp32/) | F03/F04/F14/F20. Board pins, clocks, direct controller, USB glue, optional boot and layout live here. Ordinary CLI binds without an initializing write. The two `Observation.h` fixtures exercise synchronous versus one-step ID, CONFIG and TEMP access. Minimal links version only. | Adapter suites, `test/cli/esp` doubles, S2/S3 jobs and [receipt classes](../firmware-cli-handoff.md#reviewed-v2-applications). Preserve separate framework builds and bind-only behavior. |
| [Shared bus](../../examples/shared_bus/), [P4](../../examples/esp_idf/p4/), [Arduino package](../../examples/arduino_package/) and [external clients](../../test/consumer/) | F18/F20/X04/X05. `SharedBus.h` routes, `Consumer.h` services finite jobs, `HostChannels.h` simulates them. `Board.cpp` and Kconfig select hardware. `Peer.cmake` fetches TMP1x2 only on explicit selection. `shared_owner` covers two TMP117 routes sharing callbacks with different contexts. | `shared_bus_cpp`, optional `shared_bus_peer_cpp` in its own build, `package_consumers`, P4 default/direct/paired links and S3 sketch. Preserve cancellation, route invalidation, distinct limits and idle behavior after a failed transfer. |
| [Native tests](../../test/), `test/support` and `test/cli` | Synthetic registers, participant and SDK doubles, transport counters, header isolation, independent literals, parser harnesses, wire inputs, goldens and interrupted program/boot fixtures. These check the production implementation and refusal paths. | [Vectors](../registers/behavior-vectors.json), `eeprom_fixture_cpp`, `register_transport_cpp` and allocation checks in `job_lifecycle_cpp`. Preserve independent expectations when changing a decoder. |
| [Runner modules](../../tools/) · suffixes of `hil_tmp11x_*.py` | `runner`, `protocol`, `images`, `serial`, `exercise`, `checks` and `observations` handle correlation, counters, admission and offline fixtures. `adoption`, `power_on`, `reset`, `trigger`, `scratch` and `segment` validate particular operations. `polling`, `soak`, `campaigns`, `trial` and `restoration` run finite experiments. `trace_plan`, `trace_sweep`, `trace_capture`, `trace_pages` and `trace` separate schedules, raw data and inference. `program` drives fakes. `program_cli`, `program_serial`, `owner` and `budget` enforce direct commissioning. | 28 modules, 19 top-level `test_hil*.py` files and 29 registered runner tests. `ObservationSession._run_job` uses manual steps under `_bounded` with timeout and byte limits. `open_port` imports pyserial only for serial use. Preserve dry-run refusal, counter bounds, trace limits, negative transcripts and restoration. |
| [Verification tools](../../scripts/), `tools/check_*`, their regressions and [CI](../../.github/workflows/ci.yml) | Host-only version generation, prompt and PDF integrity, register checks, package and Doxygen validation, IDF builds, image and flash verification. `pio.cmd` selects the managed Core. [Reference manifest](../reference/manifest.json), ledgers, guides, HIL evidence, reports and workflow inputs remain development records. | Keep version, reference, ledger, promptset, firmware, package and Doxygen checks. CI runs seven named tests plus 83 complementary cases per compiler, current archive host checks, a separate pinned sketch and full target links. No default job operates a board. |

### Temperature boundary

Reproduced [item 11](../feature-coverage.md#ordered-gaps) in two independent
experiments. There was no repository source change.

1. Fed the native consumer source to `g++` on stdin against the freshly
   moved installation, substituting `0x1E80` for the simulated fresh word
   `0x0C80` and 61.0 for the 25.0 expectation. Kept the original limits,
   clear checks, write counts and teardown. All six selections passed
   `tryReadFresh` including the HIGH event.
2. Connected `compiled_fixture` to the v2 host TMP117 executable.
   Substituted raw and counts 7808 at `WatchReply.accept_sample` **after**
   framing. `_check_ordinary_read` accepted the signed word. Two one-sample
   `run_watch_soak` runs at a requested 1000 ms interval each made one
   read and zero data writes. Default criteria failed the range check.
   Passing a criteria copy with `max_c=61` succeeded. The independent
   reviewer also checked −1, 0, 7680 and 7681 counts at the band edges
   and steps of 128 and 129 counts across windows. This tests software
   policy, with no assertion about physical temperature.

### Adapter availability

Retain and report separately under [35](../prompts/deferred/35_idf-examples.md)
and [item 12](../feature-coverage.md#ordered-gaps). Ordinary
[IDF basic boot](../../examples/esp_idf/basic/main/main.cpp#L171-L173)
repeats `esp_fill_random` until the session is nonzero. Compiled that
exact loop with a host stub returning zero and a trap on call 1025.
The trap fired after 1024 zero completions, before transport construction.
This establishes an unbounded retry under that stimulus. It does not
establish an actual SDK failure. Arduino and direct S3 PROGRAM return
on zero. A nonzero session remains essential for request correlation.

Changing boot failure behavior would alter adapter availability. This is
a reliability question outside the reduction list. For the adapter review,
test persistent zero and zero followed by a valid value. Require bounded
termination or valid nonzero admission, no transport before success and
unchanged PROGRAM and protocol gates. Recheck S2/S3 links and receipts
after any fix. The general controller timing and quiescence obligations
of 34 and 35 remain open.

## Application boundary and reference check

Used `git -C … status --porcelain`, `rev-parse`, `ls-remote origin HEAD`,
`show` and `grep` read-only. All seven local pins were clean. Six matched
upstream. The FieldCore pin is intentionally distinguished below. No
sibling was fetched, edited, built or used as a runtime dependency.

| Pinned source | Accepted distinction |
|---|---|
| TMP1x2 `0d5b1ab`, `src/TMP1x2Operations.cpp:192`. ADS1115 `56179c5`, `src/ADS1115.cpp:537`. LDC1614 `a875dcb`, `src/LDC161x.cpp:575`. | Caller-driven `poll`, bounded service and separate outcome state. Each chip retains its own protocol and timing. The optional paired program pins TMP1x2 `0791429f` independently. |
| FieldCore-node `09a85c96`, upstream `0bc7b9e584`. `src/devices/coil_head/CoilHeadModule.cpp:97,427,486`. | The pinned code selects TMP112 via TMP1x2, supplies callbacks, starts a read and polls with a one-transfer allowance. This is a scheduling precedent. No TMP11x call was found in its include, src, lib or platformio.ini inputs. |
| MachineCore `7c8ecff`, `docs/examples/force-ramp-hold.design.json`. MotorControl-CAN `3144ae71` and MotorControl-RS `973801e`, respective `MoveOperation.h` headers. | The machine plan is a non-executable design. Native position and speed requests illustrate motion-specific targets. Neither motion profiles nor coordinated procedures imply sensor APIs. |

Keep board inventory, discovery permission and bus serialization with
the owner of `Config`. Jobs and wake hints leave priorities, periodic
schedules and watchdogs external. `HealthSnapshot` and explicit `recover`
leave retry, reset escalation and power switching external. Samples,
flags, limits and optional offset leave filtering, fusion, calibration
workflows, notifications and machine interlocks external. Programming
evidence and explicit consent leave storage technology, manufacturing
records and fleet enrollment external. No client requires product
telemetry, networking, credentials, UI or a settings database. X05–X08
remain owner or exclusion rows. No stubs or replacement services.

## Exports, dependencies and measurements

`library.json` owns 1.0.0. `scripts/generate_version.py` produces
`include/TMP11x/Version.h`, used by `src/Version.cpp` and CMake project
version selection. `tools/check_version_sync.py` checks metadata.
`library.json` export and `idf_component.yml` file selection each contain
six root files, nine headers, 22 translation units, 11 private headers
and the three native example files listed in the [package guide](../testing.md#consumer-build-baseline).
Verified 51 entries per archive, 331640 and 331606 uncompressed file bytes
respectively. The only serialization difference is equivalent IDF YAML.
No CLI, runner, SDK glue, tests, TI material or analysis ships there.

[CMake](../../CMakeLists.txt) selects exactly those 22 translation units
for the static target or native IDF component. The MinGW Release install
contains 14 files, comprising nine headers, the archive, three generated
CMake import/version files and the license. The exact-version
`TMP11x::TMP11x` import supplies the include path and C++17 with no
interface link libraries. `TMP11X_BUILD_TESTS` defaults off. Python
is a verification dependency. The public headers use only array,
cstddef, cstdint and optional from the standard library. The source also
uses algorithm, bitset, cmath and limits.

The [Arduino stamper](../../examples/arduino/firmware_revision.py) and
[IDF generator](../../examples/esp_idf/FirmwareRevision.cmake) write
`FirmwareRevision.h` in the application build tree. `tools/check_firmware_image.py`
and `tools/check_fixture_flash.py` qualify receipts and layouts. Keep these, the
[reviewed inventory](../accepted-images.json), Doxygen output, maps,
generated build trees and HIL evidence outside the driver. Package
version alone cannot select an image.

- Compiled `external/test/consumer/public_routes.cpp` against the relocated
  include tree with `g++ -std=c++17 -O0 -fno-inline -Wall -Wextra -Wpedantic -Werror -c`.
  Matched `nm -C` to 71 device signatures over 66 names (62 undefined,
  nine inline definitions). The Release object had the same 80 external
  TMP11x references as stage 75, including the 18 [helpers](../testing.md#consumer-build-baseline).
  The corresponding CLI inventory is 73 entries and 61 spellings.
- `nm -C -g --defined-only` on `libTMP11x.a` reported 195 text entries,
  comprising 104 in `detail`, 73 device methods including 11 private and
  18 other functions. Linker visibility includes implementation details.
  `nm -C -u` found only `round` outside TMP11x. `objdump -p` showed
  Kernel32/UCRT throughout, libstdc++ on the minimal, shared and diagnostic
  executables, and libgcc_s_seh on the latter two.

| Windows x64 executable | GNU size text | data | bss | Change from 75 |
|---|---:|---:|---:|---:|
| `tmp11x_native_consumer` | 115988 | 308 | 464 | 0 |
| `public_routes` | 163856 | 372 | 3008 | 0 |
| `shared_owner` | 187812 | 372 | 3008 | 0 |
| `tmp11x_cli_fixture` | 237680 | 372 | 3008 | 0 |

Compare whole executables with the same MinGW GCC 15.1.0, GNU size
2.44, C++17 and `-O3 -DNDEBUG`. The diagnostic includes its simulator.
The 74 pre-example native text size of 114772 bytes covered only a
missing-hook path. Removing the working client to recover 1216 bytes
would invalidate the comparison.

Examined defined ELF32 function symbols in all 30 applications in
`../_archive/TMP11x-75-675d8cb/`, rehashed all 25 CLI BIN/ELF pairs
against the inventory and the 16 S3 manifests against the handoff.
Only 25 have `tmp11x_cli::Cli`. Only the four S3 PROGRAM variants contain
`ProgramJournal`, `S3ProgramStorage` and `S3ProgramBoot`. The two IDF
minimal images omit the CLI. All three P4 images have `tmp11x_shared`,
only paired has TMP1x2. The current-archive S3 sketch from 75 remains
284016 BIN bytes. Hosted IDF 5.5.5 minimal/basic BIN lengths were
131824/285632 on S2 and 161360/322224 on S3. P4 default/direct/paired
were 249024/249024/261632. Compare like jobs with like jobs. The older
local 74 core and build location differ from the hosted 75 baseline.

## Verification and handoff

Used CMake 4.0.1, MinGW Makefiles and Python 3.12.10 on Windows.
The full local commands below reproduce the combined registered set.
For this audit `ctest` ran first with a focused `-R` selector and then
with the same `-E` exclusion. Confirmed the disjoint union by name.

```sh
cmake -S . -B build/host -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --config Release --parallel 4
ctest --test-dir build/host -C Release -N
ctest --test-dir build/host -C Release --no-tests=error --output-on-failure -j 3
python -B tools/check_package.py --archive ../_archive/TMP11x-75-eb51a8e/TMP11x.tar.gz --work-dir ../_archive/TMP11x-76-332ee9d
python -B scripts/generate_version.py check
python -B scripts/check_references.py
python -B tools/check_register_ledger.py
python -B scripts/check_promptset.py
git diff --check
git diff --cached --check
```

PASS 70 focused (111.62 s) and 20 complementary cases (223.62 s), including Doxygen, ledger
and image regressions. All seven external runs passed on the actual
archive and source through extraction and relocation. The package checker
requires a fresh work directory on replay. Preserve the external builds,
symbols, probes and logs at `../_archive/TMP11x-76-332ee9d/`.
Run `python -B ../_archive/TMP11x-76-332ee9d/probes.py` from this
checkout with the host build and archives available to repeat the
temperature, zero-session and ELF inspections.
All 14 pinned PDFs and the 79-stage manifest passed validation.
The installed shared-bus example built and ran with `TMP11X_USE_INSTALLED=ON`
and `TMP11X_WITH_TMP1X2` both OFF and ON. For ON, `BUILD_TESTING=ON`
and `FETCHCONTENT_SOURCE_DIR_TMP1X2` selected the verified build cache.
All 111 files matched `build/p58/peer.tar`, SHA-256
`f2aab648004e5954980a8a56ed84d2f852632ac49674ac941c65f24fe52aaf7a`.
Only line endings in `scripts/pio.cmd` differed from the pinned Git
blobs. `ctest --test-dir build/76/paired-host -C Release -R "^shared_bus_peer_cpp$" --no-tests=error`
passed 1/1 separately. CMake emitted CMP0135 and CMP0169 developer
warnings about extraction timestamps and `FetchContent_Populate`.
These concern the optional example build.

The [workflow](../../.github/workflows/ci.yml) and CI logs were inspected
offline. No new target links, remote dispatch, polling or hardware work.
[COMMON](../prompts/COMMON.md) batches CI for changed inputs at 78.

The expected reduction is **zero** files, symbols, dependencies and bytes
on identical inputs. The change list for 77 is empty. Verify the no-change
outcome against the frozen set. Recheck callers, denial traces, seven
consumer runs, both archive lists, installed files, signatures, imports,
same-toolchain sizes, CLI transcripts and firmware gates if inputs drift.
Any lost command, changed disposition, missing refusal or weakened
interruption evidence invalidates parity even if binaries shrink.

[Items 12–16](../feature-coverage.md#ordered-gaps) remain with 34/35,
40, 64, 70 and 79. Only the confirmed TMP117 DRV at 4B has 29 PARTIAL
and 18 NOT RUN rows. TMP116, TMP116N, TMP117M, TMP117N and TMP119
each have 47 NOT RUN. All v2 hardware paths remain unqualified. Keep
the four stage 69 v1 timing images and the prior 799 µs reading against
the 500 µs limit. Preserve the [physical retest rule](../prompts/HANDOFFS.md#physical-retests).
The report checkpoint and synchronization are recorded by its Git
permalink and the subsequent retirement. Stop before executing 77.
