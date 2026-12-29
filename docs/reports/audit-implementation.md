# Implementation and fixture findings

Reviewed at [892a93e](https://github.com/janhavelka/TMP11x/tree/892a93e6860fd40fea9ed7df681dae932b791717).
[Current conclusions](audit-triage.md) · [Design findings](audit-design.md)

Stage numbers refer to the [archived reports](../development-history.md#retired-stages)
or the three linked reports still in this checkout. The row names identify
individual claims within the original phases. Repeated claims share one
disposition. Test names refer to CTest or to functions in the corresponding
`test/test_*.cpp` or `test/test_hil_*.py`. Runner module names omit
`tools/hil_tmp11x_`.

- **Closed** means the cited change or test covers a valid concern. Some
  reviewers checked a risk and found the existing behavior already correct.
- **Narrow** retains only the supported part of the claim.
- **Drop** rejects a specific unsupported assertion in the reviewed material.
- **Open** identifies a specific missing observation or unresolved result.

## Stages 45–49

Archived reports [45](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_45.md#L72) · [46](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_46.md#L88) · [47](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_47.md#L177) · [48](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_48.md#L93) · [49](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_49.md#L55)

| Stage and finding | Verdict | Deciding evidence |
|---|---|---|
| 45b · TMP1x2 read and probe attribution | Closed | [Peer comparison](../library-comparison.md) locates tracked reads in helpers and the probe in variants at `afd5088`. |
| 45b · ADS1115 helper name | Closed | Same comparison names `_markHardwareConfigDirtyIfClean` at `e07622a`. |
| 45b · SAIL source availability | Narrow | [Catalog](../reference/public-code-catalog.md) has API documentation only. No source license was established. |
| 45b · TI forum availability | Narrow | [Intake](../reference/extracted/intake-notes.md) separates the later TMP117 capture from the unresolved TMP116 discussion. Neither proves cause on this fixture. |
| 45b · TMP119 minimum supply | Closed | [Ledger](../registers/tmp11x.json) retains the temperature condition. See SNIS236 pp. 6–7. |
| 45b · Missing requirement owners | Closed | [Coverage](../prompts/FULL_COVERAGE.md) maps R12, R16, F04, F05, F11 and F18. |
| 45b · Substituted conversion limits | Closed | `test_check_register_ledger.py` rejects a different model's limits. |
| 45b · Wrong averaging page | Closed | The same regression suite changes the source page and expects rejection. |
| 45b · Missing timing condition | Closed | The checker rejects removal of the conversion condition. |
| 45b · ARA winner and LOW latch | Narrow | [Behavior](../device-behavior.md) and `behavior-vectors.json` separate pin release from CONFIG acknowledgement. The illustrated case does not settle every routing combination. |
| 45b · Lifecycle traffic | Closed | `TMP11x::bind`, `end` and `unbind` do no bus work. `begin` is separate. |
| 45c · Incorrect attribution of rejected rebind | Closed | The peer unbinds before validation. `TMP11x::bind` validates first and preserves the previous binding on rejection. |
| 45c · Incorrect health comparison | Closed | The peer counts selected faults. `callbackResult` records tracked outcomes independently of initialization, with a pre-START write exception. |
| 45c · Unsupported zero readback guarantee | Closed | [Reset policy](../eeprom-and-reset-policy.md) distinguishes reset encoding from arbitrary later readback. |
| 45c · Missing or reversed reset encoding | Closed | Ledger regression checks field reset encodings, including mutations. |
| 46 · Snapshot at expiry | Closed | `passiveSnapshotAtExpiry` leaves expiry to the operation owner. |
| 46 · Entering THERM with an inverted pair | Closed | `ApplySteps::readLimit` and `comparatorTransitions` require safe ordering and verification before enabling THERM. |
| 46 · Unmanaged offset drift | Closed | `DeviceEvidence::observeRegister` invalidates live state while retaining the changed word. See `test_trust.cpp`. |
| 46 · Late TEMP evidence | Closed | `Operations::recordRead` preserves the raw word. `test_measurement_jobs.cpp` checks the timeout without publication. |
| 46 · Stored read in dirty shutdown | Closed | `validateProfile` permits initialized LATEST. `dirtyLatestDeadlines` checks the trust and timing limits. |
| 47 · CTest working directory | Narrow | Four guide commands and three matrix examples still used [the CTest 3.20 option](https://cmake.org/cmake/help/v3.20/release/3.20.html#ctest). Updated to `cmake -E chdir`. The pinned CI version supports both. |
| 48b · EUN at deadline | Closed | `unlockedGuardAtDeadline` checks the physical observation separately from timeout. |
| 48b · Signed limit ordering | Closed | `signedThermLimitOrderAcrossZero` covers the sign boundary. |
| 48b · Partial apply | Closed | `test_apply.cpp` checks first-attempt commitment and dirty fields. |
| 48b · Partial verification | Closed | `partialVerificationRetainsEvidence` checks the verified prefix. |
| 48b · TEMP consuming pending READY | Closed | `tempConsumesRetainedReadiness` checks consumption. |
| 48b · Reset wait renewal | Closed | `recoveryAfterReportedReset` checks a new startup wait. |
| 48c · Event test changed source and generation together | Closed | `test_apply.cpp` now isolates the generation change. The defect was in coverage. |
| 49b · Ambiguous shutdown during a block | Closed | `ambiguousShutdownDuringBlock` checks the next block boundary. |
| 49b · Unlock on guard renewal | Closed | `unlockedDuringOneShotGuardRenewal` checks refusal. |
| 49b · Late trigger ownership | Closed | `residualOwnedOneShot` checks subsequent readback. |
| 49c · Polling guidance needed a therm exception | Closed | [Usage](../usage.md) distinguishes latched alert-mode flags from therm HIGH. |

## Stages 50, 51, 53 and 55

Archived reports [50](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_50.md#L33) · [51](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_51.md#L47) · [53](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_53.md#L42) · [55](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_55.md#L5)

| Stage and finding | Verdict | Deciding evidence |
|---|---|---|
| 50 · One-shot output and cache indistinguishable in test | Closed | `test_acquisition.cpp` uses separate sentinel and cache values and consumes HIGH once. |
| 50 · Fresh sample replaced before reset test | Closed | `test_sync_api.cpp` checks fresh offset provenance across reset separately from LATEST. |
| 51 · TEMP dispatch after a long clock gap | Closed | `LatestRead::read` advances the budget immediately before transport. `expiryBeforeTempCallback` covers the former stale grant. The owner still must service the clock within its contract. |
| 51 · Fake hides illegal pointers as transport errors | Closed | `FakeTmp11xDevice.cpp` rejects illegal operations before an absent route. `test_register_transport.cpp` exercises 0B/0C. |
| 53b · Extra writes between commands | Closed | `Trial.direct_counters`, `guard` and `snapshot` compare successive adapter counts. |
| 53b · Identity change during failed mutation | Closed | `Trial.mutate` and the `failed_new_id` case stop replay. |
| 53b · Late complete frame | Closed | `runner.py` checks time after receive. |
| 53b · Partial line completed after expiry | Closed | `serial.py` checks the deadline while accumulating bytes. |
| 53b · Interrupted evidence disappears | Closed | `serial.py` publishes interrupted run evidence. See `test_hil_serial.py`. |
| 53b · Premature suite PASS | Closed | `record_mutation` preserves the terminal disposition separately from cleanup. |
| 53b · Manual setup flake | Closed | `test_hil_trial.py` uses synchronous setup. |
| 53c · S2 drops malformed suffix during TX | Narrow | `examples/arduino/main.cpp` uses the TinyUSB FIFO. `stalledConsoleKeepsMalformedSuffix` covers the modeled stall. Physical overload remains open. |
| 53c · Lone TEMP accepted as fresh | Closed | `Operations::admit` and `runner.py` require guarded fresh-job evidence. |
| 53c · Extra write inside a guarded command | Closed | `CliOperations.cpp` and `Trial.mutate` reconcile command-local writes. This checks instrumentation only. |
| 55 · Injected import masks broken consumer discovery | Closed | `tools/check_package.py` separates the relocated consumer and `examples/native_consumer/CMakeLists.txt` lookup. |
| 55 · Package, CLI and P4 records treated as current | Narrow | [Coverage](../feature-coverage.md#current-evidence) identifies the builds. The local TMP116N recipe now uses 1.1.0 and Windows path separators. Historical receipts keep their versions. |
| 55 · Bare console commands | Closed | [Troubleshooting](../troubleshooting.md) gives framed requests with checksums. |
| 55 · Local WinError 10013 | Narrow | That run failed acquisition. The workflow tests acquisition and the relocated installation separately. |

## Adapters and physical evidence

Archived reports [52](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_52.md#L42) · [54](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_54.md#L15)

The [Arduino report](prompt_34.md), [IDF report](prompt_35.md) and
[read-only report](prompt_40.md) cover different dates and builds.
The rows below include the related findings from audits 52 and 54.

| Stage and finding | Verdict | Deciding evidence |
|---|---|---|
| 34 · S2 divider truncation | Closed | `WireTransport.h` and Arduino `main.cpp` use 39,063 Hz as the lower configured limit. |
| 34 · Slow-clock setup and hold | Closed | `test_arduino_wire.cpp` checks S3 write/read budgets of 49/62 ticks. |
| 34 · Saola UART assumed to be native USB | Closed | [Board guide](../board-integration.md) distinguishes the ports. `test_arduino_adapter.cpp` checks partial writes. |
| 34 · Recursive negative build filter | Closed | `platformio.ini` selects sources directly. The former cost affected builds. |
| 34 · Inherited Wire master | Closed | `beginOwnedWire` and `exclusiveStartup` reject a pre-existing master. Actual SCL still needs measurement. |
| 34 · Fractional staging time | Closed | `WireTransport` debits elapsed microseconds before admission. `fractionalBudget` covers the boundary. |
| 34 · USB pin collision | Closed | Arduino `main.cpp` rejects USB pads at compile time. |
| 34 · PROGRAM uses wrong session | Closed | `sessionFrames` and `test/cli/s3_console.cpp` check the selected boot session. |
| 34 · Flash pin collision | Closed | Board-specific compile-time checks exclude the flash pads. |
| 34 · Zero nonce spin | Closed | Arduino setup returns on zero. |
| 34 · Failed observation loses flag information | Closed | `Observation.h` reports a possible clear mask. A failed transfer cannot establish that an event was actually cleared. |
| 34 · Unsafe bus before dispatch | Closed | `checkBusBeforeDispatch` checks refusal before register traffic. |
| 34 · Unsafe bus after dispatch | Narrow | `checkBusAfterDispatch` covers observed BUS_BUSY and pin levels. One idle sample cannot exclude later activity. |
| 34 · Synchronous logging overrun | Narrow | Current Arduino build flags and startup checks constrain logging. A hard aggregate bound remains open. |
| 35 · S2 console uninitialized | Closed | IDF basic component declares VFS and checks the console configuration before use. |
| 35 · S3 missing VFS header | Closed | The same dependency supplies the header. Firmware link evidence is build-specific. |
| 35 · S2 backpressure loses a packet | Narrow | Native `main.cpp` checks FIFO space before copying. `consolePackets` checks cursor progress. Attached S2 behavior remains unmeasured. |
| 35 · Route consumes dispatch budget | Closed | `IdfTransport.h` rechecks after route work. `dispatchAndBudget` covers adjacent microsecond values. |
| 35 · Fault logging exceeds reserve | Narrow | IDF startup silences and checks `i2c.master` before opening the bus. No aggregate latency guarantee follows. |
| 35/52 · Each S2/S3 clear waits up to 51 ticks | Drop | [Target check](prompt_35.md#target-check) shows a constant-false loop predicate. Admission retains two conservative reserves. P4 uses a different predicate. |
| 35/52 · Every post-dispatch error retires both handles identically | Narrow | `BusFrames.h::retireAfterTransfer` treats ambiguous ARA specially. A retired register write reports `I2C_NOT_STARTED`, a read `I2C_BUS`. `failureLifetime` checks isolation of caller memory. |
| 52 · GPIO 264/265 narrowed before validation | Closed | Arduino `main.cpp` checks the original pin values before conversion. |
| 52 · Fractional GPIO 8.5 aliases a pin | Closed | The pin mask and distinct-pin checks use the original types. |
| 52 · Wire reused after register failure | Closed | `WireTransport` retires the shared controller. `test_arduino_wire.cpp` exercises the following transfer. |
| 52 · IDF fractional or overflowing SCL | Closed | Brace initialization in native `main.cpp` rejects narrowing. |
| 52 · P4 default wiring and collisions | Closed | P4 `main.cpp` validates the selected pins before opening the bus. |
| 52 · Selector work omitted from timeout | Closed | `SharedBus.h` accounts for selection separately. `test_shared_bus.cpp` exercises budget exhaustion. |
| 34/35/52 · Terminal hardware state and latency | Open | Neither host tests nor linked images bound all waits, first-use work, scheduling and final wire activity. P4 first-clear waveform is also missing. |
| 40 · Bootstrap session and correlation | Closed | `serial.py` and `runner.py` bootstrap on session zero and check the matching request. |
| 40 · Recipe deadline boundaries | Closed | Connect, bus inspection and observation have separate deadlines. |
| 40 · Final counter request miscounted | Closed | `runner.py` uses the sixth command's trailing transfer snapshot. |
| 40 · First bench failure | Closed | [154542](../hil/2026-12-05-likal-coils-u2-com3/README.md) stopped on a script name collision before exchanging bytes. |
| 40 · Incorrect cache expectation | Closed | Run 154556 expected OK with no cache. The corrected 154646 recipe expects `MEASUREMENT_NOT_READY`. |
| 40 · Managed queries require writes | Drop | `settings` and `latest` are passive. Continuous fresh reads require managed state. V2 can adopt it without writing. |
| 40 · Exact 125 ms polling | Drop | 154646 recorded 65 intervals of 135–168 ms. The script requested a 125 ms sleep. |
| 40 · Arduino boot loop | Closed | [115205 and 115308](prompt_40.md#stock-runner-rerun-2026-12-07) separate an 8 MiB partition error from the same application's 4 MiB pass. |
| 40 · Predicted TMP112 register value | Drop | The [original comparison](https://github.com/janhavelka/TMP11x/blob/892a93e6860fd40fea9ed7df681dae932b791717/docs/reports/prompt_40.md#results) assumed another device's pointer response and limit setting. This run observed neither. The comparison cannot identify the fitted part. |
| 40/54 · Identity inference from `0x0117` | Narrow | `Config.h` groups TMP117/M/N and TMP119. Owner and BOM identify COM3. COM18 remains compatible only. |
| 54 · Count and freshness of TEMP | Narrow | 154646 contains 11 individual reads and one dump word, all 3206 counts. No freshness claim or accuracy reference. |
| 54 · TEMP read-to-clear evidence | Narrow | CONFIG showed 1 then 0. No pre-TEMP assertion was observed. A later conversion can also set READY again. See [R03](../feature-coverage.md#registers). |
| 54 · Inferred missing READY indications | Narrow | The [fit](../hil/2026-12-07-likal-coils-u2-com3/analysis/ready_race.json) found overlap for 21/21 ordinary gaps. At higher densities only 7 of 8 and 26 of 33 gaps had predicted windows, with 6 and 23 overlaps. Runs 170418 and 170540 infer 32 and 35 missed indications. There was no independent conversion count. |
| 54 · Full restoration | Narrow | The early 53 campaign/cycle pairs and four one-shot pairs match stable fields, owner state and shadows. This says nothing about restoring transient flags. |
| 54 · Reload inferred from addressed reset | Narrow | [134901 and 135133](../hil/2026-12-08-likal-coils-u2-com3/README.md) showed routing returning to the observed profile. No distinct THIGH marker or proof of reload mechanism. |
| 54 · One-shot soaks | Narrow | The reported 8,400 earlier samples and later 28,800 apply to their own windows and unit. No reliability guarantee. |
| 54 · Inconclusive averaging results | Narrow | IDF 123540 failed and 131409 was inconclusive. Keep the 20/140 COM3 and 1/140 COM18 inconclusive endurance trials. Earlier iterations lack complete reasons. |
| 54 · Empty-address attribution | Narrow | Old runs had aggregate counters. The newer per-command physical check remains unrun. |
| 54 · Post-flash boot identity | Narrow | The December 8/9 flash checks preceded serial errors. A later boot needs independent evidence. |
| 54 · Two firmware mismatches | Narrow | Both stopped before sensor requests. Neither demonstrates a sensor failure. |
| COM18 · Reboot left CYCLE changed | Closed | [093250 and 093338](../hil/2026-12-10-likal-coils-com18/README.md#reset-command-defect) show a real interruption and a blocked follow-up. `79b3a7f` made the new boot decisive. |
| COM18 · Duration of the changed state | Narrow | Helper readback and subsequent passes establish recovery at that time. They cannot establish the present state. |
| COM18 · Release original hold | Open | `outstanding` returns 093250. `verify_witness` accepts both 093856 and 093959. A matching authorized live readback on a quiet boot is still required. |

## Stages 62 and 63

Archived reports [62](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_62.md#L37) · [63](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/reports/prompt_63.md#L41)

| Stage and finding | Verdict | Deciding evidence |
|---|---|---|
| 62 · ID citations and adoption confused with image capture | Closed | `ApplySteps::readAdoptionWord` compares live state. `readPowerOnImage` has separate admission. |
| 62 · Trigger-only freshness check | Closed | `trigger_cpp` distinguishes issuance and subsequent READY from a managed fresh sample. |
| 62 · Direct refusal after a failed shot | Closed | `campaigns.py` checks `I2C_NOT_STARTED` before replay. |
| 62 · Timeout masks write refusal | Closed | `test_hil_campaigns.py` checks the underlying transfer detail. |
| 62 · Timeout masks bus fault | Closed | The corresponding fault case blocks replay on an unsafe transport. |
| 62 · Unissued shots inflate write allowance | Closed | One-shot accounting uses completed windows and actual progress. See `a037ad5`. |
| 62 · Extra shutdown fits a two-write allowance | Closed | Direct-route reconciliation checks callbacks against reads plus writes. |
| 62 · Extra job identity read | Closed | The standalone job checks the same equality. See `86770a6`. |
| 63 · Complete mismatch drops postimage | Closed | `program.py` and `program_serial.py` retain read-only evidence and paired charges. Partial readback still stops. |
| 63 · Unlock after three shutdown reads | Closed | `program_serial.py` rejects the impossible prefix. |
| 63 · Missing reads after BUSY | Closed | `test_shutdown_guard_renewal` requires the renewed check. |
| 63 · Ordinary image exposes scratch | Closed | `images.py` rejects scratch grammar in ordinary v1/v2 ELF or BIN. |
| 63 · PROGRAM reset capability on segment path | Closed | `segment.py` checks capabilities before either command. |
| 63 · Nonzero generation after bind | Closed | Segment `test_bad_evidence` rejects an inconsistent generation. |
| 63 · Startup proof after bind | Closed | Same test rejects an already-proven startup. |
| 63 · Partial target inverts THERM | Closed | `partialThermDefaults` checks the merge against a qualified image. |
| 63 · BUSY on final guard | Closed | `ProgramSteps::dispatch` renews the shutdown check. |
| 63 · Impossible unlock result on restart | Closed | `validHistory` rejects it and preserves the veto. |
| 63 · Fully selected inverted history | Closed | `validHistory` rejects the contradictory THERM pair. |
| 63 · FREE with stale job fields | Closed | V2 `runner.py` checks kind, read kind and operation status. |
| 63 · Scratch mixed with retained TEMP, PROGRAM or segment routes | Closed | `scratch.py` rejects mixed capabilities. See `test_scratch_replay`. |
| 63 · Local image test timeout | Narrow | The historical run hit its execution limit. A timeout alone gives no failing assertion. |
| 63/75 · No PROGRAM image in inventory | Drop | [Inventory](../accepted-images.json) has four v2 S3 receipts at `b62529f`. `program_serial._image` checks the archive and profile. Ordinary serial admission still refuses both profiles. |

## Stages 75, 78 and 44

Archived reports [75](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/reports/prompt_75.md#L30) · [78](https://github.com/janhavelka/TMP11x/blob/a266b610c42d6cb2be67439881156d24816379ea/docs/reports/prompt_78.md#L36) · [44](https://github.com/janhavelka/TMP11x/blob/c14965d6b41fed4253e732ba46c0980a2e19604a/docs/reports/prompt_44.md#L44)

Audit 78 challenged twelve existing responsibilities. It recommended
keeping them. The numbered decisions below check those conclusions and
identify the documentation corrections.

| Stage and finding | Verdict | Deciding evidence |
|---|---|---|
| 75 · Compatible revision change passes apply/adoption | Closed | `Identity.h` and `ApplySteps::readIdentityStep` require the same observed ID. `changedRevision` checks the change. Equal words still cannot prove the same unit. |
| 75 · Revision change after reset command | Closed | `Reset::identifyAndGuard` and `changedRevisionAfterCommand` retain the mismatch and uncertainty. |
| 75 · Missing destructive ARA coverage | Closed | `test/cli/segment.cpp` takes events twice and checks aliases without extra callbacks. |
| 75 · Late first READY accepted | Closed | `test_hil_runner.py` checks elapsed time on the first observation. |
| 75 · Wrap creates a huge sleep | Closed | `read_delay` uses wrap-safe elapsed time. |
| 75 · Snapshot interval overflows | Closed | `validate_run` and `test_hil_serial.py` reject the huge value before conversion. |
| 75 · Moved unit escapes hold | Narrow | `restoration.overlaps` checks a supplied physical label as well as fixture or port. Legacy records without a label cannot establish unit continuity across arbitrary moves. |
| 75 · Different witness accepted | Closed | `verify_witness` requires matching unit, later publication, baseline and shadows. |
| 75 · PROGRAM reaches opener despite hold | Closed | `test_hil_program_serial.py` exercises refusal before port open. |
| 75 · Clang ambiguity | Closed | `test/consumer/public_routes.cpp` uses global qualification. This was a consumer compile issue. |
| 75 · All v2 physical work unrun | Narrow | True at that checkpoint. [December 22](../hil/2026-12-22-likal-coils-u2-com3/README.md) and [December 23](../hil/2026-12-23-likal-coils-u2-com3/timing.md) add evidence on one COM3 unit. |
| 78.1 · Keep programming checks | Closed | `ProgramSteps::allows` ties a write to its token, phase, pointer and value. |
| 78.2 · Separate journal state and data match | Closed | A locked reload can end a pending journal entry with mismatched data and a failed operation. See `ProgramJournal.cpp`. |
| 78.3 · Keep S3 boot checks | Closed | `S3ProgramStorage.cpp` checks all 4096 slots. `S3ProgramExchange.h` enforces a finite opening window. |
| 78.4 · Keep paired reservation | Closed | `program_serial.py` reserves both charges before dispatch. Restart cannot repeat the write. |
| 78.5 · Witness requirement overstated | Closed | `restoration.restore` distinguishes attributable same-boot repair from a witnessed repair requiring fresh readback. |
| 78.6 · Synchronous and cooperative state conflated | Closed | [Owner table](../owner-operations.md#clock-and-work-by-api) distinguishes local Apply state, callback allowance, 32 dispatches per poll and 256 total. It also covers scalar, capture, comparison, scratch, session and idle operations. |
| 78.7 · Health counting rule misstated | Closed | `failedReadRouteAccounting` records a tracked failure with zero sensor frames. `refusedTargetWrite` covers the write exception. |
| 78.8 · Retain flag and offset history | Closed | `alert_comparator_cpp` separates the pin, therm level and retained events. `trust_cpp` exercises calibration drift. |
| 78.9 · Keep soak ceiling in the experiment | Closed | 7808 counts represent 61 °C. Only the default watch criterion rejects that value. |
| 78.10 · Adapter needs separate admission checks | Closed | `selectorNackDuringScan` leaves ARA indeterminate before a sensor receive. The adapter owns the selector and SDK limits. |
| 78.11 · Retain distinct runner checks | Closed | `_power_on_image`, `_checked_adoption` and `_run_job` check different counter, scope and token evidence. |
| 78.12 · Test access and conversion helpers have callers | Closed | `OperationTestAccess` has test-local definitions. `sync_api_cpp` and the installed consumer use the conversion helpers. |
| 44 · Stale image enables PROGRAM skip | Closed | `DeviceEvidence::captureConfig` invalidates on MOD=11 before mask comparison. `oneShotImage` covers 0620→0E20. |
| 44 · One-shot readback releases reload hold | Closed | `ProgramSteps::verifyReload` and `oneShotReload` reject contradictory CONFIG for an issued CONFIG word. |
| 44 · Shadow change passes restoration | Closed | `Trial.snapshot` checks complete and partial scans against the saved shadows. |
| 44 · BUSY hides transient drift | Closed | `test_hil_trial.py` checks drift in the failed prefix before any retry of the observation. |
| 44 · Reboot AVG drift treated as lost CYCLE | Closed | `RebootRecoveryTests` checks unrelated fields separately. |
| 44 · Cleanup replays after lost continuity | Closed | `campaigns.py` blocks further setters after continuity loss. |
| 44 · Full S3 RX queue accepts a truncated command | Narrow | The old doubles reproduced writes. `checkedUsbRead` and `saturatedUsbQueueRetiresStream` cover 448/449 bytes. Actual overload remains unmeasured. |
| 44/78 · Infinite IDF zero-session retry | Closed | `startSession` rejects a zero draw before opening the bus on S2, S3 and P4. See `bootSession`. |
| 44 · PROGRAM absent from job lists | Closed | [API contracts](../api-contracts.md) and [conventions](../prompts/CONVENTIONS.md) include it. |
| 44 · TMP117M accuracy range | Narrow | [Board limits](../board-integration.md) follow SNOSD82D p. 6. The ±0.10 °C row applies at 25–50 °C under its specified conditions. |
| 44 · Marker rerun reports a different error | Closed | Common MOD validation now runs before marker admission. This was a stale error-path expectation. |
| 44 · Prior writes on the 214723 boot | Narrow | The first snapshot already showed 20 data writes. Refusing that boot preserves the zero-write requirement. |
| 70 · Primary schedule failed admission | Narrow | [214717](../hil/2026-12-21-likal-coils-u2-com3/README.md) failed admission at 799 µs against 500 µs. Zero repetitions were admitted. The later v2 runs used different firmware. |

## Failed and blocked physical runs

Of the 210 published manifests, 18 record FAIL and one records BLOCKED. They are supporting records for the findings above. A rejected
precondition, test criterion or boot can fail the run without demonstrating
a fault in the sensor. The original verdicts remain unchanged.

| December run | Recorded result | What the record establishes |
|---|---|---|
| [05 · 154542](../hil/2026-12-05-likal-coils-u2-com3/154542-73049c4f9ee6/summary.json) | FAIL | Script name collision before exchange. |
| [05 · 154556](../hil/2026-12-05-likal-coils-u2-com3/154556-7737f03b8f2b/summary.json) | FAIL | Incorrect expectation for an empty sample cache. |
| [07 · 115205](../hil/2026-12-07-likal-coils-u2-com3/115205-196461388600/summary.json) | FAIL | Boot loop with the 8 MiB partition table. No sensor request. |
| [07 · 135922](../hil/2026-12-07-likal-coils-u2-com3/135922-d490c7e566b4/summary.json) | FAIL | A 2051 ms interval failed the original criterion. One missed indication is inferred. |
| [07 · 142758](../hil/2026-12-07-likal-coils-u2-com3/142758-d590d4b77188/summary.json) | FAIL | The polling subtest was inconclusive after READY reappeared. The soak never started. |
| [07 · 235906](../hil/2026-12-07-likal-coils-u2-com3/235906-6e419693e55b/summary.json) | FAIL | Dense polling exceeded the 1% criterion with 33 inferred missing indications. |
| [08 · 123104](../hil/2026-12-08-likal-coils-u2-com3/123104-57bace6c76f3/summary.json) | FAIL | Earlier writes on that boot prevented admission. |
| [08 · 134953](../hil/2026-12-08-likal-coils-u2-com3/134953-405f3b6f5d8e/summary.json) | FAIL | Invalid console checksum during bootstrap. No sensor request. |
| [08 · 135013](../hil/2026-12-08-likal-coils-u2-com3/135013-010d4ae9a3ed/summary.json) | FAIL | Serial write timed out before sensor requests. |
| [09 · 123540](../hil/2026-12-09-likal-coils-u2-com3/123540-ababa3e2f647/summary.json) | FAIL | Median rounding miscounted blocks under coarse polls. [Revised fit](../hil/2026-12-09-likal-coils-u2-com3/README.md) uses READY brackets. |
| [09 · 131902](../hil/2026-12-09-likal-coils-u2-com3/131902-4e899590dfeb/summary.json) | FAIL | Empty-address test expected another dispatch after the adapter had retired. |
| [09 · 170328](../hil/2026-12-09-likal-coils-u2-com3/170328-ba692ebe6489/summary.json) | FAIL | COM3 firmware mismatch refused before traffic. |
| [09 · 170353](../hil/2026-12-09-likal-coils-com18/170353-e69e628ce69e/summary.json) | FAIL | COM18 firmware mismatch refused before traffic. |
| [10 · 093250](../hil/2026-12-10-likal-coils-com18/093250-bef95f806322/summary.json) | FAIL | Runner stopped at reset-command exit 1 with altered CYCLE. Hold remains. |
| [10 · 093338](../hil/2026-12-10-likal-coils-com18/093338-faa39826b481/summary.json) | BLOCKED | Changed baseline prevented any new write. |
| [21 · 214723](../hil/2026-12-21-likal-coils-u2-com3/214723-21fa0415d498/summary.json) | FAIL | Prior writes on the same boot prevented admission. |
| [22 · 132923](../hil/2026-12-22-likal-coils-u2-com3/132923-bf9861cdff64/summary.json) | FAIL | Previous adoption yielded LATEST where the recipe required REGISTER. No READY test started. |
| [22 · 170803](../hil/2026-12-22-likal-coils-u2-com3/170803-24fd71c4ef0c/summary.json) | FAIL | Bind lacked a fresh matching boot. No sensor traffic. |
| [22 · 172930](../hil/2026-12-22-likal-coils-u2-com3/172930-e2add7db91f4/summary.json) | FAIL | A 98 ms window boundary failed the 99 ms floor. The [later watch](../hil/2026-12-23-likal-coils-u2-com3/README.md) passed separately. |
