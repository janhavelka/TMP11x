# Native builds and testing

## Host suite

To inspect one synthetic reply, run `python -B tools/hil_tmp11x_runner.py --fixture <fixture-executable> --library 1.1.0 --model TMP117 eeprom` with the expected linked library version. The runner prints the ordered rows and terminal as JSON, labels the source as a compiled fixture and reports physical testing as NOT RUN. A failed command or interrupted exchange exits nonzero.

Use `job init` in place of `eeprom` to exercise admission, manual polling and result retrieval on the disposable fixture's live clock. For cancellation, use `--cancel-after-steps 1 job init`. The JSON retains the admission, final step or cancellation, operation record and retrieval terminal. The exit code is zero only for a successfully retrieved OK operation. A rejected admission leaves the operation and retrieval fields null.

From a development checkout, use CMake 3.16 or newer, a C++17 compiler,
the selected CMake generator's build tool, Python 3.10 or newer and Doxygen for the public documentation tests.
The Python checks use the standard library.
Keep generated output under the ignored `build/` directory.

```sh
cmake -S . -B build/host -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --config Release --parallel
cmake -E chdir build/host ctest -C Release --output-on-failure --no-tests=error
```

On Windows with MinGW, add `-G "MinGW Makefiles"` to the configure command.
The compiled fixture runner on Windows uses anonymous subprocess pipes
with blocking reads and writes in worker threads. `hil_runner_unit` checks
binary data, backpressure, overlong replies and unsuccessful child exit.
This path needs no serial port or fixture grant.

If PROGRAM tests report `use a single regular ledger file`, check whether
a sync service has added a hard link to the simulated ledger under
`build/`. Run those tests in a local Git checkout outside the synced
folder. Keep the single-link checks enabled.

The tests-on build compiles each header under `include/TMP11x/` in a
separate C++17 translation unit using the library's public include directory.
CTest gives the package consumer builds 600 seconds and other registered cases 120 seconds. With CTest 3.16,
omit `--no-tests=error` and check that discovery (`cmake -E chdir build/host ctest -N`) lists the suites
below before running them.

To repeat the native fault checks from the [chip test map](feature-coverage.md#ordered-gaps),
run these registered suites after building. The command needs no serial port.

```sh
cmake -E chdir build/host ctest -C Release --output-on-failure --no-tests=error -R "^(identity|binding|register_transport|diagnostics|configuration_jobs|measurement_jobs|acquisition|reset|alert_comparator|eeprom|job_lifecycle)_cpp$"
```

The tests cover all six BOM selections. `configuration_jobs_cpp` interrupts
both transition directions in CONFIGURE and RECOVER. It distinguishes a
refused START from a short write that could have changed the target.
`measurement_jobs_cpp` interrupts LATEST, continuous and managed one-shot
reads at 20 callback positions per model. The six outcomes at every
position plus a one-byte return at each of 18 reads give 138 cases per
model. A stale token must leave the correct result available.

The [timing examples](feature-coverage.md#independent-vectors-and-unresolved-facts)
use the public floor clock. `reset_cpp` moves the deadline by one tick
to check when the first guard can run. `eeprom_cpp` witnesses three
simulated boots, including an identical reload. Each invalidation must
drop the prior comparison image before the next capture. The fixture
checks read order, timestamps and the absence of data writes.

| Test | Check |
| --- | --- |
| `version_cpp` | Rebuild the version string from its numeric constants and compare it with the header string and the linked library's version. The executable checks its results in Release builds. |
| `value_types_cpp` | Compile the new public headers in separate translation units and exercise Status, all model and address values, ID and capability literals, selector bounds, settings defaults and observation evidence. Release checks stay active and guard against ordinary C++ heap allocation during the cases. |
| `register_transport_cpp` | Check the command table, address and pointer bytes, timeout grants, partial reads and ambiguous writes. Sweep every payload and typed write purpose at protected EEPROM pointers. Compare six-model initialization, recovery, latest, EEPROM, adoption, trigger and unverified reset traces with literal frames. Replace the guarded trigger with an unlock, relock, data word, general call or alert response. Require both the fake bus and the trace comparison to reject it. |
| `reset_cpp` | Trace public reset on all six models. Check command admission, separately rounded waits, guard renewal, partial and late observations, historical alerts, recovery timing and the 256-dispatch limit. |
| `reset_outcomes_cpp` | Vary addressed-reset effects independently of the command result. Trace explicit recovery with changed limits, managed and unmanaged calibration and seeded EEPROM shadows. Reload the same programmed cells twice around volatile changes. Exercise model-specific loading writes, TMP116/N BUSY alternatives and both OFFSET observations during loading. |
| `identity_cpp` | Validate all six model selections, observed groups and revision fields. Check shared-bus TMP114 and TMP118 responses, coincidental matches, transfer failures and local refusals against the callback trace and output evidence. |
| `binding_cpp` | Exercise the public device lifecycle with the register fake. Check structural validation, rejected and accepted rebinds, callback-free teardown, retained ID evidence after errors, and two independent routes to address `0x48`. Check BOM grade selection with identical ID bytes on different routes and alternate TMP119 revisions. |
| `eeprom_cpp` | Check scalar indexing and snapshot frame order across six models, short reads at each position, cached and newly observed ID mismatches, per-read timestamps, EUN retention, BUSY, alert preservation and health neutrality. |
| `power_on_image_cpp` | Trace ID, startup, lock and seven stored words on all six models. Check partial and late reads, CONFIG effects, field masks, private image lifetime, revision changes and loss of eligibility after possible writes. |
| `eeprom_fixture_cpp` | Drive literal frames on six models through the [register fake](../test/test_eeprom_fixture.cpp). Check separate scratch and programming gates, shutdown verification, BUSY, interruption outcomes, cycle counts, reload and readback through a second bus. |
| `scratch_cpp` | Trace [locked scratch](../test/test_scratch.cpp) on every mapped word. Check acknowledgement, compatible identity, replacement, startup, all original words before the final guard, short and late callbacks, sticky EUN, attempt accounting and simulated reload. |
| `programming_cpp` | Trace [cooperative and blocking programming and session recovery](../test/test_programming.cpp) on six models. Check skips, originals, ID and startup, shutdown and unlock guards, token checks, per-word waits, cancellation, refusal, ambiguity, lost EUN, alias conflicts, deadline edges, cycle charges and reset vetoes. Check every frame through a failed guard or write. Interrupt power at every transfer boundary of the full job with either EUN state. Restart with a fresh instance, missing or recovered history and a new clock epoch. Reject inconsistent skips and occupied slots. Check blocking result consumption, mixed settings and data, lost ACK and the broadcast veto after BUSY expiry. Check reload masks, interrupted write history, a missed ACK on the last shadow, two-address lockout and short or late callbacks at each readback position. Verify programmed defaults and adopt them on two later boots without writes. |
| `diagnostics_cpp` | Exercise checked register reads and the ID-first dump across all six BOM selections. Check full pointer-byte validation, model-specific labels and signed values, stopping at the first failed pointer, and CONFIG/TEMP effects on retained alerts and readiness. |
| `health_cpp` | Compare tracked outcomes with the callback trace, including mixed reads and writes, local refusals and an ordinary success from OFFLINE. Check neutral identity diagnostics, lifecycle resets, saturating counters, optional and wrapping timestamps, and the online predicate. |
| `temperature_cpp` | Check independent signed TEMP and threshold vectors, half-count ties, invalid inputs and round trips for all 65,536 register words. |
| `configuration_cpp` | Check 512 steady profiles per BOM selection against literal field encodings, invalid selectors, raw flags and read effects, a nonfactory reset word, MOD compatibility with and without trigger ownership, and both signed limit words. |
| `latest_cpp` | Exercise public admission and the one-read engine with the register fake. Check all six model selections, both desired modes, optional timing, caller and cache preservation, and physical read effects at the deadline. |
| `sync_api_cpp` | Run the callback consumer on all six models. Change each binding field separately, replay all settings after an ambiguous write, release offset ownership, and inspect cached samples across clock wrap, reconfiguration, reset and teardown. Check retained TEMP byte order, timeout grant, read effects, partial receives, diagnostics, alias and route invalidation, and job publication at expiry. |
| `job_lifecycle_cpp` | Check configuration and measurement admission, immutable binding, both occupied states, retained tokens, exactly-once take and allocation counts. Check passive slot and settings evidence on all six models, including a wake at zero and a deadline before wake. Exercise abandoned READY, dispatch limits and public LATEST at wrap with a complete, one-byte or undispatched read. Simulate loss of power during an owned one-shot, invalidate locally and recover through each public replay path. |
| `configuration_jobs_cpp` | Drive the public configuration jobs through startup and EEPROM waits, guarded writes, comparator transitions and full-profile readback. Compare six-model traces with synchronous replay. Check ignored writes during transitions between crossed alert limits and ordered therm limits. At each callback in both limit orders, inject transport faults, a malformed callback status or completion at expiry. Check cancellation, retained observations, possible writes and explicit recovery. Refuse first and later writes before START and compare health, callbacks, attempts, trust and reset waits. |
| `measurement_jobs_cpp` | Drive all three public read kinds. Check dirty LATEST at expiry, continuous baseline loss and profile changes, two sensors sharing a bus, both owned-trigger MOD readbacks, refused and ambiguous OS, guard pacing and partial averaging blocks. Compare the first continuous check after mode entry with adoption, verification that consumed READY and subsequent polls. Check single-use READY across blocking timeout, job cancellation and recovery after outside access. At each callback in three literal read traces, check errors, cancellation and a successful return at the clipped deadline. |
| `arduino_adapter_cpp` | Reject a pre-owned controller, failed startup or clock mismatch. Check tick limits, fractional lock and cleanup delays, short TX cancellation, partial RX, late returns and counter saturation. At 39,063 Hz and 1 kHz, charge the lock and bus check through the last microsecond of admission. Check both bus samples, including expiry during the final sample. Verify reuse after a short TX. An unsafe first sample must block even a staged general call with zero attempts and prevent reuse at either address. Check USB byte limits and short writes. Trace two addresses, incompatible ID and possible flag loss after short CONFIG and TEMP reads. |
| `idf_adapter_cpp` | Check the pinned tick conversion cap, per-target clock limits and cumulative SDK wait budget. Inject a route error one microsecond before and exactly at expiry. Verify native error detail and mux counts with no sensor dispatch. Inject late returns and delayed access to private staging, then attempt the next transfer. Trace bounded USB byte operations and register-write-free observation at two addresses. |
| `shared_bus_cpp` | Run the managed consumer against routed TMP117 fixtures. Check wake scheduling across wrap, route collisions, the selector grant after handle lookup, cancellation effects, invalidation after foreign selection or lost continuity and retirement after a selector or target fault. |
| `cli_parser_cpp` | Exercise the shared processor with split, corrupt, lost and overlong input, short writes and quiet bursts. Inspect the fake bus across six model selections, read-to-clear effects, failed scans, cache provenance and passive job inspection after expiry. |
| `cli_operations_cpp` | Check ordinary v2 board declarations, bootstrap, live bus settings and disabled optional transfers. Exercise typed setters, lifecycle, all job kinds and finite watches through framed commands. Inspect complete callback traces for forbidden addresses and writes, zero-I/O refusals, bounded polls, offset preservation, one-shot evidence, deadlines and retained cancellation outcomes. |
| `cli_golden` | Compare observation, failure and job-result transcripts with literal records. Receive the session header, a request terminal and two correlated watch samples over open stdin/stdout pipes. Fill stdout, hold the admission reply past the deadline and verify the owner completed initialization during the stall. |
| `hil_runner_unit` | Check [v1 and v2 framing](cli-protocol.md#runner-protocol-selection), boot identity and watermark, correlated rows and terminals, timeout, traffic budget, job evidence and cancellation. Ordinary watch cases interleave a counter reply with samples and reject inconsistent identity, indices, counts, completion or read effects. Run directly with `python -B test/test_hil_runner.py`. |
| `hil_runner_fixture` | Check six EEPROM maps, a short CONFIG read, job control and finite TEMP watches over the compiled fixture's pipes. Watch trials cover bound-only and initialized reads and early termination on a short transfer. The volatile configuration trial checks cancellation after a data write against the fixture counters. Run directly with `python -B test/test_hil_fixture.py <fixture-executable>`. |
| `hil_runner_exercise_TMP116`, `hil_runner_exercise_TMP116N`, `hil_runner_exercise_TMP117`, `hil_runner_exercise_TMP117M`, `hil_runner_exercise_TMP117N`, `hil_runner_exercise_TMP119` | Run the [15 finite selections](#offline-chip-recipes) through the v2 runner with each exact BOM. Check refusal before launch on unsupported models. |
| `hil_runner_marker` | [THIGH reload and restoration](#witnessed-thigh-marker) through the compiled fixture, including interrupted requests, changed witnesses and lost continuity. |
| `hil_runner_serial` | Check dry-run, automatic grants, original prose and review digests, selected images, bootstrap protocol mismatch, offline v2 observation replay, polling verdicts, short writes, partial RX and retrieval of archived evidence. Run with `python -B test/test_hil_serial.py`. |
| `hil_runner_trial` | Verify a cycle change and restoration through the compiled fixture, including baseline persistence, failed readback, disconnect and changed EEPROM words before replay or at closure on all six models and both protocols. Run with `python -B test/test_hil_trial.py <fixture-executable>`. |
| `hil_runner_campaigns` | Run the volatile campaigns, finite soaks, reboot recovery and polling and trace verdicts on the compiled fixture. |
| `hil_runner_trace_sweep` | Run the stock serial entry point over pipes for the READY trace sweeps. See [READY trace evidence](#ready-trace-and-restoration-evidence). |
| `cli_trace_cpp` | Exercise the firmware-timed CONFIG trace through the shared CLI on six BOM selections, including contention, `stop`, transfer faults and argument bounds. |
| `cli_scratch_cpp` | Check all 20 model and shadow combinations, guard order, consent, ownership, refusal before START, late ACK and ambiguous write effects. |
| `cli_program_cpp` | Exercise [PROGRAM](../test/cli/program.cpp) on six models, including full masks, skipped words, shutdown mismatch, ownership, cancellation, timeout, lost ACK and partial evidence. |
| `cli_direct_program_cpp` | Exercise [direct PROGRAM](../test/cli/direct_program.cpp) on six models. Check preimage and idle correlation, interruption at every poll, torn records, stale generations, external power changes, lost ACK, cancellation and partial readback. |
| `cli_program_golden` | [Replay](../test/cli/test_program.py) a mixed request, simulated cycle and reload with short reads during dispatch and verification. Check direct refusal while still unlocked. Reject all PROGRAM commands in ordinary, retained and scratch-only fixtures. |
| `cli_program_reset_cpp` | Exercise [general-call reload](../test/cli/program_reset.cpp) on six models, including lost write ACK, veto, saturation, reboot, false witness, CONFIG read and partial verification. |
| `cli_program_reset_golden` | [Replay the reset exchange](#native-program-general-call-reload) on the dedicated native target. Check launch options, route separation, counters and journal generations. |
| `hil_runner_owner` | [Rehearse direct dispatch](#direct-owner-rehearsal) on all six models. Check first enrollment, lost replies, stale history, reboot correlation, release and held charges. |
| `hil_runner_boot` | [Replace the controller](../test/test_hil_boot.py) on the same powered fake, reopen the S3 partition and verify programming and restoration on all six models. Interrupt boot, power evidence and readback. |
| `hil_runner_program_serial` | [Verify boot and reservation](#serial-program-boot) on a port double. Check the archive, grant, unit checkpoint, interrupted writes, pending history and paired closure. |
| `hil_runner_program_dispatch` | [Check manual PROGRAM polls](#serial-program-dispatch), write order, lost replies and changes in authority. |
| `hil_runner_program_reload` | [Verify witnessed reload](#serial-program-reload), readback, alert history and postimage after retrieval. |
| `hil_runner_program_restore` | [Restore on the original stream](#serial-program-restoration). Check fresh capture, separate witnesses, interruption, held charges and closure. |
| `hil_runner_program_reset` | [Rehearse paired resets](#protected-program-reset-rehearsal) on the protected port double. Check durable intent, physical attempt counters, external evidence, restart refusal and both holds. |
| `hil_runner_program_cli` | Exercise both [PROGRAM operator commands](#program-operator-commands) on a port double. Check witness files, interrupted evidence and the review archive. |
| `hil_runner_program_reset_cli` | Check [general-call dispatch](#independent-reset-evidence) on the reset fixture and a port double. Cover both jobs, skipped words, refusal before opening, stale witnesses and interrupted readback. |
| `hil_runner_program` | [Run the PROGRAM fixture](../test/test_hil_program.py) through native pipes on six models. Check grants, reservations, stale counters, step traffic and partial results. |
| `hil_runner_program_pair` | Check [write evidence](#programming-rehearsal), process loss on both sides of each location request, reloads and verified restoration. |
| `hil_runner_program_restart` | Check [controller replacement](cli-protocol.md#host-controller-restart), both clock epochs, interrupted jobs, altered boot evidence and partial reload on the same powered fake. |
| `cli_segment_cpp` | Exercise [segment admission and transfers](../test/cli/segment.cpp) across six models, including alias and EEPROM vetoes, pre-START refusal, late ACK and uncertain replies. |
| `cli_broadcast_cpp`, `cli_ara_cpp` | Compile each [direct S3 command](../test/cli/direct_segment.cpp) with the IDF adapter and a fake SDK. Check single-use identity, the sole participant, opposing command refusal, EEPROM vetoes, disjoint counts and an indeterminate ARA prefix on six models. |
| `cli_segment_golden` | [Replay both commands](../test/cli/test_segment.py) around job cancellation and retrieval. Check isolation from ordinary, retained, scratch and PROGRAM fixtures. |
| `hil_runner_segment` | [Verify grants and fixture evidence](../test/test_hil_segment.py) for each action, including incomplete scans and a changed original before dispatch. |
| `hil_runner_serial_segment` | [Replay the S3 serial protocol](../test/test_hil_serial_segment.py) with test doubles. Check model binding, image and grant changes, counter and request limits, late ACK, partial scans and refusals. |
| `hil_runner_scratch` | Compare [literal dedicated transcripts](../test/cli/scratch.golden), reject scratch in the ordinary executable and check completed and partial scans over fixture pipes. |
| `hil_runner_budget` | Run [host ledger tests](../test/test_hil_budget.py) with two competing processes, runner loss, failed storage, moved units, changed ID words, ambiguous writes, verified skips and restoration holds. Also check offline estimates against all three grant formats. |
| `acquisition_cpp` | Trace guarded fresh reads, diagnostic consumption and drift. Check offset attribution, both saturated TEMP endpoints, one trigger, both permitted MOD readbacks, BUSY guard renewal, sparse polling, wrap, work limits, timeout and abandoned shots. |
| `trigger_cpp` | Check six-model trigger-only traces, prelatched and late READY, retriggers, shared ALERT, route and polarity drift, destructive reads, ambiguous and late writes, lifecycle interlocks and managed-shot boundaries. |
| `unverified_reset_cpp` | Check six-model reset admission, live command encoding, identity and startup, guard renewal, destructive CONFIG reads, late and ambiguous callbacks and the retained wait across recovery and rebind. |
| `general_call_cpp` | Trace one `00 06` broadcast on six models, mixed reload outcomes, startup timing, retained history and live invalidation. Check pre-START refusal, owned slots, foreign EUN through aliases, timed idle reads, pending addressed reset and both injected session vetoes. |
| `alert_response_cpp` | Trace one-byte receives at `0C` on all six models. Check lowest-address arbitration in both directions, therm persistence, DATA_READY uncertainty, alias routing, retained CONFIG history, raw unknown and repeated responders, count errors, wrap, capacity and expiry. Distinguish an empty address NACK from every indeterminate receive. |
| `apply_cpp` | Exercise synchronous initialization and recovery and drive the same private steps individually. Inspect startup timing, EEPROM guards, comparator transitions, dirty intent, CONFIG and limit readback, offset ownership and drift, and public latest reads. |
| `adoption_cpp` | Compare synchronous and cooperative read-only traces on six models. Check crossed alert and therm limits, startup, guard renewal, reset waits, failed and late callbacks, offset capability, MOD normalization, consumed flags, cancellation, expiry and preservation of the prior target. |
| `trust_cpp` | Exercise public configuration observation and verification on six models. Check per-field timestamps, partial scans, ambiguous writes, retained dirty causes, and recovery after external correction of an EEPROM unlock. |
| `timing_cpp` | Check all 32 CONV × AVG settings on each selected model against literal periods, standby budgets and count-scaled active estimates. Check the nominal update rate, software windows and output preservation on invalid input. |
| `conversion_settings_cpp` | Exercise 384 public steady profiles. Trace changed and same-value settings through shutdown and final verification, including preflight drift, ambiguous writes, late readback, retained alerts and sample provenance. Read CONFIG after an outside MOD=10 write and after shutdown with independently scripted READY and alert latches. |
| `averaging_blocks_cpp` | Feed synthetic counts on six models in continuous and one-shot modes. Check TEMP and READY at block completion, acknowledgement, shutdown abort and the first full block after resuming. |
| `limits_cpp` | Trace signed limit and routing changes through guarded shutdown, ordered writes and final readback. Exercise both partial pair reads and replay after drift or an ambiguous write. |
| `alert_comparator_cpp` | Check strict threshold crossings, latch re-arm, therm hysteresis through shutdown and all eight polarity/mode/routing combinations on six models. Exercise bound GPIO sampling and callback failures. Report an outside ARA, reset or limit write, then verify invalidation, retained alert history and explicit recovery. |
| `package_consumers` | Run the native example from source, archive and moved installation. Check exports, dependencies, all public routes and the two-device owner. See [protected consumers](#protected-consumers). |
| `package_regressions` | Reject changed bytes, missing notices, duplicate names, links, escaping paths, extra reference, CLI or test files, and README links to files absent from the archive. |
| `firmware_image_regressions` | Check historical profile exceptions, [link job selection](firmware-cli-handoff.md#accepted-firmware-builds), [protocol 2 declarations](firmware-cli-handoff.md#protocol-2-receipts) in both ELF and BIN, altered first imports, mixed inventories, flash sets and image route restrictions. Check both [PROGRAM partition tables](firmware-cli-handoff.md#program-flash-layout) against SDK digests and exercise PROGRAM receipt creation and import in temporary inventories. |
| `doxygen_public` | Generate a fresh public reference with fatal documentation warnings. Verify every published member description and anchor, all local links and the input inventory. |
| `doxygen_regressions` | Reject an undocumented member in a real Doxygen build, missing HTML targets or anchors, empty API descriptions and out-of-scope inputs. |
| `version_generator_check` | Compare `Version.h`, the ESP-IDF version and the Doxygen project number with `library.json` using the generator's check command. |
| `version_sync` | Run the delegated version check through the checker script. |
| `version_generator_regressions` | Exercise manifest and Doxyfile drift, ambiguous assignments and an unwritable mirror. |
| `register_ledger` | Validate the six-model register ledger, ordinary write policy, enforced scratch and session operations and separate fixture observations. |
| `register_ledger_regressions` | Exercise the ledger validator against valid and deliberately inconsistent inputs. |

Run `python -B tools/hil_tmp11x_runner.py --fixture <fixture-executable> --library <linked-version>` to verify the default observation campaign. The runner reads the actual ID, verifies the capabilities of the selected BOM model, decodes CONFIG flags, reads TEMP, then verifies the model-specific EEPROM scan and full register dump. Each command has a following passive counter snapshot. A successful direct-route campaign makes 19 combined word reads for TMP116/N and 18 for the four other models, with zero sensor data writes since boot. A short transfer stops dependent commands and retains the final counters, complete rows and possible read-clear effects. Limits and supported offset in the dump use signed counts of 1/128 °C. All observations are sequential.

### Offline chip recipes

Start with the [host build](#host-suite). These commands talk only to
compiled fakes. Windows accepts these forward slashes in `--fixture` paths.
Drop `.exe` where appropriate.

```sh
python -B tools/hil_tmp11x_runner.py --fixture build/host/tmp11x_cli_fixture.exe --library 1.1.0 --model TMP117 --protocol 2 observe
python -B tools/hil_tmp11x_runner.py --fixture build/host/tmp11x_cli_fixture.exe --library 1.1.0 --model TMP116N --protocol 2 exercise checks
cmake -E chdir build/host ctest -C Release -R "^hil_runner_(exercise_TMP117|marker)$" --no-tests=error --output-on-failure
```

Use the second command with one exact BOM and one recipe below.
Each `exercise` runs in one process with one boot nonce. The preceding
`observe` is independent. The fixed recipes have no command passthrough
or serial mode. An exercise starts with an empty slot and a bus-silent
TMP117 binding at decimal 72 (`--boot-default 1`). It verifies the
empty history, then binds the selected BOM on that same address and
verifies zero transfers. Its v2 defaults stimulus reloads `0220`, TLOW
`8000`, THIGH `6000` and offset zero where available. It supplies
25 °C conversion inputs, normally every 15,500 µs. It tests control
flow and evidence handling. Do not derive a period or accuracy claim
from the stimulus.

The [matrix keys](feature-coverage.md#runner-and-image-key) select the
recipes. Serial sessions and exercises check `bus` during preflight.
The ordinary `observe` sequence checks version, counters, ID,
capabilities, CONFIG, TEMP, mapped shadows and a dump with ID first.
CONFIG can acknowledge alert and ready flags. TEMP can acknowledge ready.
`discover` ends after its explicit ID probe, without an observation
campaign or adoption. All other exercises except `trace-bind` and
`reset-marker` then adopt
`continuous 4 8 -32768 24576 alert low threshold unmanaged` with zero
writes. The marker trial takes its witness first and adopts inside its
own guard. Never reuse a token or a verified profile across processes.

| Selection after `exercise` | Checks and terminal evidence |
|---|---|
| `discover` | Explicitly probe only authorized address 72 and check the single candidate against the selected BOM and raw compatible ID. No data writes. |
| `cycle` | Change cycle 4 to 2 with `run_cycle_trial`, read back and restore 4. Require the original desired and live profile. |
| `checks` | Probe, compare health, verify, read TLOW/THIGH and supported offset, take events twice and compare counters. Prime TEMP, forget its pointer and require a refused receive with zero attempts. Invalidate and require NOT_INITIALIZED from verification. Zero data writes throughout. |
| `jobs` | Read latest, start continuous fresh, step to a wait and inspect `wait-hint`. Cancel, try a stale token, take the cancelled result and reject a duplicate. Then run the [jobs trial](#stage-41-volatile-campaigns-and-finite-soaks), including a managed one-shot and stop after two TEMP samples. |
| `watch`, `soak-oneshot` | Three samples at 10 ms requested spacing, two windows of 2 and 1. Require three TEMP reads with zero writes or six shot writes plus separate setup and restore. Keep the 0–60 °C and 1 °C step limits. |
| `mode`, `avg`, `limits`, `offset`, `recover`, `reset` | Run the corresponding [single campaign](#stage-41-volatile-campaigns-and-finite-soaks) once. Include four AVG settings and the abort check for `avg`. Require independent PASS for the requested effect and verified restoration. |
| `trace-bind`, `trace` | One schedule qualification and one independent capture each. Bind-only uses the unchanged 1 s profile and 125,000 µs inputs. Guarded uses the volatile profile and restores it. Check the captured poll count against the adapter. Keep stage 70 separate. |
| `reset-marker` | Run the [witnessed marker sequence](#witnessed-thigh-marker) once. The fake supplies the reload and keeps its preimage in the JSON reply. |

TMP116 and TMP116N refuse `offset`, `reset` and `reset-marker` before
launch. The other four selections exercise each path. The six
`hil_runner_exercise_` tests use the exact model suffix. Each mutating
trial saves its baseline before writing, checks counters and reads back
the restored stable fields and software ownership. A broken or
unattributed exchange stops the exercise. The fixture is disposable.
Serial dispositions and per-unit PROGRAM reservations remain persistent.

### Witnessed THIGH marker

First use `exercise reset-marker`. For a separate, offline plan use

```sh
python -B tools/hil_tmp11x_runner.py dry-run --protocol 2 --model TMP117 --campaign reset-marker --power-on-image witnessed-reload same-target stable-power exclusive no-writes
```

This is a distinct v2 trial for TMP117/M/N and TMP119. Use an ordinary
image with `observe`, `volatile-cycle` and `addressed-reset`. Serial
selection additionally requires a named `--physical-unit`, exclusive
`observe`, `volatile` and `addressed-reset` authority for that unit and
the marker and replay writes. A structured grant must include
`volatile-reset-marker`. Reviewed prose must bind `campaign` to
`["reset-marker"]`, the physical unit and the five literal witness
arguments. Run once, alone. Any actual reload before capture needs
independent authorization and evidence.

1. On a fresh boot with zero transfers, capture ID, lock, CONFIG, THIGH,
   TLOW and 05–08 before ordinary observations. Check the unchanged
   bound-only desired and live profile, unmanaged calibration, compatible
   ID, counters, boot and shadow words. Refuse an ambiguous mode,
   unlocked or busy EEPROM or a different preimage. Persist the original
   image, live fields and proposed marker before changing ownership.
2. Adopt without writing. Set `limits LOW MARKER` with THIGH one count
   higher, or one lower at 32767 if ordered. Require four attributed
   writes and full stable readback. Issue one verified addressed reset.
   Check for one reset write and 7–255 reads within its 256 dispatches.
   Expect `CONFIG_MISMATCH` at 02, affected mask 4, DIRTY and
   uninitialized with the marker still desired. Require the original
   witnessed profile including THIGH on readback.
3. Check startup proof, identity, generation and DIRTY trust through the
   last guard before recovery. Both dumps and each settings and health
   reply must agree with the retained target. `recover` deliberately replays
   the marker once (four writes). Verify it, set `limits LOW ORIGINAL`
   (four writes), verify, then `end` without writing and recheck hardware,
   ownership, shadows, ID and counters. The fixture sees 13 data writes
   total. Keep primary and restoration outcomes separate.

Stop on a lost reply, uncertain reset, missing reload or unexpected
state. Keep the hold open without retry or speculative restoration.
The saved disposition includes the granted `physical_unit`. Another
fixture or port for that label still encounters the hold, including
before PROGRAM. A restore selection and its published witness must
match the saved label and route. An omitted or different label cannot
clear it. Earlier unlabelled records retain their fixture and port checks.
`hil_runner_marker` checks both successful closure and interrupted
transitions. `--campaign reset` still tests comparator routing.
`--reset-unverified` ends at issuance and skips restoration.

### Physical case handoff

The original software checkpoint ran these cases offline. Later COM3
sessions exercised [warm adoption and retained TEMP](hil/2026-12-22-likal-coils-u2-com3/README.md#results)
and [both addressed reset routes](hil/2026-12-22-likal-coils-u2-com3/stress.md#addressed-resets).
Cold adoption, stored defaults and the other [untested cases](hil/2026-12-22-likal-coils-u2-com3/stress.md#unperformed-cases)
still need separate evidence.
Start with the [offline recipes](#offline-chip-recipes). The
[physical retest gate](prompts/HANDOFFS.md#physical-retests) and the
owner's original grant apply independently of image admission. Record
the exact unit, package, wiring, participants, power and boot evidence,
qualified direct route and hash pair for every trial. Stop on lost
continuity, mismatch or ambiguous dispatch. Keep transcript, counters,
preimages, charges and open holds. Never retry a possible write.

| Stage 64 case | Separate selection, evidence and stopping point |
|---|---|
| Stored baseline | After a separately authorized reload, run `--power-on-image witnessed-reload same-target stable-power exclusive no-writes` before any volatile change. Save ID, lock, CONFIG, THIGH, TLOW and 05–08. CONFIG can consume flags. No TEMP in that capture. |
| Cold and warm adoption | In separate fresh sessions after sensor power cycle and after MCU-only restart, use `--adopt` with the exact observed [live profile](cli-protocol.md#verify-only-adoption). Check unchanged identity, matching stable fields and zero writes. Record the ordinary CONFIG and TEMP read order in each. |
| Quiescent trigger | Require exclusive observation and volatile permission, independently established quiescence and matching shutdown adoption. Append `--trigger-only quiescent`. After timely ACK check CONFIG once. No completion polling or restoration. |
| Issuance-only reset | `--reset-unverified` alone requires explicit permission to lose live settings. Check the guard, attempt and passive state. Stop for independent resolution. |
| Comparator reset | On a qualified baseline, `--campaign reset` tests comparator routing, readback after reset and verified restoration. |
| THIGH reset | Use [the dedicated marker trial](#witnessed-thigh-marker). All three resets require exclusive observation, volatile and addressed-reset authority on 117/M/N or 119. |
| Retained TEMP | On `retained` add `--retained-temp` to matching adoption. Compare one ordinary read with one retained receive and check counters. The fixture repeats the pair. No claim of freshness from equality. Stop if pointer ownership is lost. |
| Locked general-purpose word | Use [locked scratch](#locked-scratch-campaign) alone. Back up all words, authorize the unit, index, value and traceability loss. Index 3 uses 07 on 116/N and 08 elsewhere. Verify lock and shadow, then separately authorize and observe reload. |
| Durable defaults or word and restoration | [Rehearse](#programming-rehearsal) before [protected dispatch and finish](#program-operator-commands). Require nonvolatile, traceability and named reload grants. Back up original words. Reserve both per-location debits first. Require two independently witnessed reloads, power-on readbacks and zero-write profile checks for the programmed and restored images. The protected stream cannot adopt. Record a separate zero-write adoption on the same state only if continuity permits it. Otherwise leave adoption NOT RUN. Never interrupt a protected pair for this check. Retain the last BUSY and first clear times and resolution. A clear first poll after 7 ms gives only an upper bound. |
| `0x0000` relock | No reviewed stock trial with a reserved test write, readback, cleanup reload and admitted image. Preserve the refusal. |
| Live CONFIG while unlocked | Same missing controls. Do not infer the live effect or enable continuous-start defaults. |
| General call | [Broadcast](#direct-serial-segment) requires the named reset grant for every participant. Check all alias invalidations even on an ambiguous outcome. An aggregate ACK cannot prove per-device reload. |
| ARA with zero, one or several responders | [ARA](#direct-serial-segment) requires separate alert-response authority, participant list, bounded capacity and physical pin evidence. Obtain volatile permission for setup. Record read order. Distinguish an empty scan from an uncertain NACK. Only zero or one responder fits the direct board. Use [segment fakes](#segment-rehearsal) for multiple responders. |

Stage 40 owns read-only fixture observations. Stages 34/35 retain
transport fault timing. Preserve the [stage 69 images](firmware-cli-handoff.md#stage-69-trace-images)
for 70. Report v2 traces separately. Stage 79 needs instrumentation
for pin, electrical and thermal effects. No CLI command supplies those
measurements.

### Serial acquisition and dry-run

For an offline plan, specify `--protocol 1` or `--protocol 2` to select
`eeprom` or `unique-id` respectively. An operation specific to v2 implies
protocol 2. A generic plan with neither a protocol nor an image lists
both alternatives. To verify actual image scope offline pass `--image`
with `--firmware`, `--build`, `--target`, `--bus-hz`, `--address` and
`--route direct`. A missing file, wrong profile or protocol disagreement
blocks the plan. A dry run neither validates a grant nor opens a port.
Both modes reject repeated flags, incompatible trials, nonfinite
deadlines, zero sample counts, more than 1,000,000 samples or more than 1,000 repetitions.

The default serial route checks the already selected target. To change
it on a fresh ordinary v2 boot, explicitly add `--bind` with the exact
model and address. Require exclusive observation and explicit binding
scope. A structured grant names `bind` and a reviewed interpretation
sets `bind` to true. Require the board default, zero request watermark,
no cached ID, a free slot, matching bus declaration and empty transfer
history. Check counters again after binding. Any discrepancy stops the
run before an ID read. Segment and PROGRAM have separate admission.
Reboot recovery and restoration may not use this fresh-boot route.

For offline image checks run `python -B tools/test_check_firmware_image.py`
and `python -B test/test_hil_serial.py`. Synthetic v2 tests keep the shared
command table visible while narrowing the image classes. Missing classes
must stop the selection before port open. A passing test does not qualify
a board image. Historical applications use v1. New Arduino
and native ESP-IDF CLI links must pass the [v2 receipt checks](firmware-cli-handoff.md#protocol-2-receipts)
on clean source before admission.

Keep the original grant and any reviewed interpretation available through
the last observation. In a mutating serial session, the runner also compares
the inventory and BIN hashes before continuing a short write. Test withdrawal
between fragments. The runner must stop before sending the terminating LF.
Treat a partial frame as lost continuity and retain its transcript.

Start a separate ordinary observation on a bound-only boot. After adoption,
an initialized read can return `LATEST` and fail the diagnostic-source check.
For volatile trials the runner compares each complete register snapshot
with the saved EEPROM words and lock register, including after a controller
restart and at final readback. A change blocks further replay or closure,
even with a matching ID. Matching words alone cannot establish identity.

For scratch, unverified addressed reset and trigger-only, test a session one
request ID, reply sequence number or aggregate read short of the full
operation. The preflight must stop before the mutation. Include the retained
TEMP count in the read total and reserve room for all follow-up records.

Run `python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --address 0x4B --poll-ready` to print the observation and polling plan offline. Use `serial --help` for the physical arguments. Dry runs and fixture commands do not need pyserial. Select the application BIN and use its inventory row for the firmware SHA, target, ELF digest, allowed addresses, rate and campaign classes. Ordinary campaigns require the selected BOM model and address already bound unless `--bind` passes the fresh-boot checks above. The [direct segment campaign](#direct-serial-segment) binds the BOM model itself. Before the first sensor request, the runner checks the BIN and its embedded identity, the live bootstrap and the bus rate and address mask. [Accepted images](accepted-images.json) · [Firmware handoff](firmware-cli-handoff.md#matching-an-image)

```text
python -B tools/hil_tmp11x_runner.py serial --grant <original-grant-path> --fixture <board> --port <port> --baud <baud> --route direct --peers <bus-participants> --model <BOM-model> --address <address> --package <package> --supply <voltage> --add0 <wiring> --alert <wiring> --bus-hz <Hz> --library <version> --firmware <source-sha> --target <chip> --build <ELF-sha256> --image <BIN> --timeout <seconds> --output <archive-dir>
```

Pass the original user-written grant at its declared path, or supply the original visible message verbatim on standard input with `--grant -`. For automatic validation the runner reads flat JSON or one `key=value` per line. The fields are `fixture`, `port`, `model`, `address`, `route`, `peers` and `campaigns`, with optional `exclusive` and the [scratch](#locked-scratch-campaign) or [segment](#direct-serial-segment) fields when applicable. The campaign classes include `observe`, `traceability-loss`, `addressed-reset`, `volatile-cycle`, `volatile`, `volatile-<campaign>`, `volatile-soak`, `upload` and `power-cycle`. Observation, read-only polling and the read-only soaks require `observe`. Volatile campaigns also require `exclusive=yes` and either `volatile` or their own class such as `volatile-offset` or `volatile-soak`. All three addressed reset paths require `observe`, `volatile`, `addressed-reset` and exclusive scope together. For [the marker](#witnessed-thigh-marker) include the additional unit, witness and campaign permission. The legacy `volatile-reset` token cannot replace either required mutation class. Check that the entire planned command sequence fits the grant, including the flag-consuming reads. Port opening requests DTR and RTS deasserted. Electrical reset-on-open behavior requires a fixture measurement.

For prose, read the original grant directly and review the dry-run against every restriction. Supply the original with `--grant` and the interpretation with `--grant-interpretation <review.json>`. Keep the interpretation separate from the owner's authorization record. The JSON object has these fields.

| Field | Value |
| --- | --- |
| `grant_sha256` | Lowercase SHA-256 of the exact original bytes passed to the runner, including line endings. |
| `scope` | Object with the same fixture, port, model, address, direct route, peers, campaigns and optional exclusivity fields as an automatic grant. Include only directly authorized scope. |
| `bus_hz`, `poll_ready`, `trial_cycle` | Integer bus rate, JSON boolean for polling, and the authorized cycle code or `null` for observations alone. Each must match the invocation. |
| `soak_ready`, `soak_watch`, `soak_oneshot` | Optional. The authorized sample count of each soak. Required with the matching option and must match it. |
| `campaign` | Optional. The authorized list of volatile campaigns in run order, for example `["mode", "offset"]`. Required with `--campaign` and must match it. |
| `bind` | Top-level JSON true only with explicit `--bind`. Require exclusive observation and an untouched direct v2 boot. For a structured grant without a prose interpretation add `bind` to `campaigns`. |
| `reset_unverified` | JSON true only with standalone `--reset-unverified`. Include `observe`, `volatile`, `addressed-reset` and exclusive access in `scope`. |
| `scratch_write` | Only for [locked scratch](#locked-scratch-campaign). The top-level list contains the three exact CLI strings. The separate `scope.scratch_write` names the index and raw value. |
| `segment_action`, `participants`, `capacity` | For a [direct segment](#direct-serial-segment), name the action and repeat the participant string and any ARA capacity from `scope`. |
| `physical_unit` | Required for serial scratch, [THIGH marker](#witnessed-thigh-marker) and [programming budget](#programming-budget) checks. Use the same exact owner label in the selection and scope. |
| `program_words`, `restore_words`, `cycle_budget`, `reload` | For a programming budget check, bind all four strings at the top level and in `scope`. For general-call reload, also bind `participants` as the string `"75"` in both places. |
| `soak_interval_ms`, `soak_window` | Required with a watch or one-shot soak: the authorized interval and samples per counter window. |
| `note` | Explain how the selected fixture and actions satisfy the original restrictions. If the planned sequence exceeds them, stop. |

Structured originals use automatic validation. An original that mixes prose with `key=value` lines for grant fields fails closed on both paths: automatic validation rejects the prose line, and a reviewed interpretation cannot override structured fields. Other `=` text in prose, such as a rate restriction, stays prose for the reviewer. The runner records the original digest, interpretation method and scope in the summary, rereads file-based grants before opening the port, and rechecks authorization before polling and each possible trial mutation. A message-only grant applies while the original message is visible. An archived interpretation cannot authorize a later session.

Add `--poll-ready` to the serial command for a bound-only fixture in continuous mode. Allow eight nominal cycles plus serial overhead in `--timeout` (for example, 150 seconds for the 16-second profile). The runner reads MOD, CONV and AVG, waits longer than one nominal cycle for each read-to-clear experiment, then polls CONFIG up to 40 times and reads TEMP on each READY until it has three indications. It compares two device-timestamp intervals with the nominal cycle. The runner's observation window allows 35% plus one tick for sampling uncertainty. This window is a campaign criterion. The TI tables specify nominal cadence.

The summary retains the read order, device timestamps and transfer counters. CONFIG and TEMP timestamps must advance or stay equal in acquisition order, allowing for 32-bit clock wrap. The runner reports the largest gap between CONFIG polls from the first READY to the last. A poll gap or a READY-to-TEMP delay of a nominal cycle or longer leaves the timing inconclusive. Each read-to-clear experiment must wait at least 1.25 nominal cycles in device ticks. The polling campaign reports PASS, INCONCLUSIVE or NOT RUN (observed shutdown), with separate `config_clear`, `temp_clear` and `ready_spacing` verdicts; only a protocol or evidence violation fails it. The READY soak needs a PASS; independent later suites still run. The session verdict is FAIL if any suite failed, BLOCKED if a scope or prerequisite check stopped one, INCONCLUSIVE (exit code 3) if a requested suite stayed unresolved or NOT RUN, and PASS otherwise. Passive `latest` must report `MEASUREMENT_NOT_READY`. Equal temperatures and counted indications cannot establish a count of missed conversions. Run the same campaign offline with `python -B tools/hil_tmp11x_runner.py --fixture <fixture-executable> --library <linked-version> poll-ready`. The test fixture supplies one continuous conversion per `--stimulus-period-us` (default 250 000) and starts CONFIG at the matching CONV code; `hil_runner_campaigns` covers a 15.5 ms cycle and a conversion between two consecutive CONFIG reads. [Archived read-only campaign](hil/2026-12-05-likal-coils-u2-com3/README.md)

For a finite read-only soak add `--soak-ready <N>` after `--poll-ready`. After a passing polling campaign, the runner reads TEMP after each of N DATA_READY indications in the unchanged continuous profile. Each request has its own `--timeout` deadline. Between samples the host subtracts the wrap-safe CONFIG-to-TEMP delay from its planned wait. It sleeps until shortly before the next expected READY, then polls CONFIG with a host sleep of 1/64 of the nominal cycle (at least 5 ms) between polls, or the `--soak-poll-ms` value (0 polls back to back). The request round trip adds to that spacing. On Windows the serial runner requests 1 ms timer resolution for the session and records it as `host_timer_resolution_ms`. Under the default 15.6 ms tick, the 2026-12-07 runs polled about every 46 ms with a 16 ms round trip. Every `--soak-snapshot-s` seconds (default 600) it closes a window. The interval must remain finite in milliseconds. The window records the sample count, polls, temperature minimum, maximum and mean, the READY interval range, the largest step and poll gap, and how often READY was already set at the first poll. The runner then takes a counter snapshot, and the read increase must equal the requested words with zero data writes. DATA_READY is one bit that every CONFIG or TEMP read clears. TI does not specify a read that coincides with the end of a conversion; the 2026-12-07 fixture showed a correlation between long READY intervals, CONFIG poll density and SCL period ([timing analysis](hil/2026-12-07-likal-coils-u2-com3/README.md#cause-a-config-read-coinciding-with-the-end-of-conversion)). The runner counts a READY interval within the window of two or three cycles as one or two inferred missing indications. It labels a gap host-side if the first poll after a planned wait already showed READY or a poll gap reached 65% of a cycle. Other gaps are labeled sensor-side. These labels describe the polling pattern. They cannot establish a cause. The soak fails when inferred misses exceed 1% of the sum of collected samples and inferred misses, or any interval falls outside the accepted windows. It also fails on a sensor status, when the returned CONFIG tick exceeds 3.5 cycles since the initial poll or previous READY (even if READY is now set), when consecutive samples differ by more than 1 °C, or when a value falls outside 0–60 °C. A host link or protocol error ends the run as a host-side loss. The summary keeps the completed windows and the open one. Per-sample rows go to `soak.jsonl`. The serial byte budget grows by 32 KiB per sample with `--soak-poll-ms` below 5 and by 8 KiB per sample otherwise. The summary counts all inferred misses. It lists the first 1,000 affected intervals with their sample, poll gaps and number of inferred misses.

For a long run add `--archive-raw` with an `--output` outside the repository. The transcript and `soak.jsonl` stay there. The committed review copy then holds only the summary, any baseline and a manifest with the external files' SHA-256, sizes and acquisition directory. Run `python -B tools/hil_tmp11x_runner.py dry-run --poll-ready --soak-ready <N>` to print the soak plan.

For a finite volatile cycle trial add `--trial-cycle <0-7>`. The original scope must also include `volatile-cycle` and `exclusive=yes` (or JSON true), covering the trial and restoration with stable power, continuous owner control and no target replacement. Select a different cycle from the baseline. The trial requires agreement between desired and observed settings before any guarded initialization. A cycle-only grant cannot repair drift in other settings. The runner persists the observed profile, limits, offset and ownership before the first possible write, compares each successful command's write evidence with the firmware transfer counters, verifies trial and restoration independently, and stops on lost continuity. Restoration covers stable settings and prior initialization state. Flags consumed by reads and elapsed conversion phase cannot be restored.

Before each trial command that can change the device, two counter snapshots bracket the identity read. The runner requires one additional combined read and checks for unexplained data-write attempts between its own mutations. It also compares the command-local write count with the full increase between guards, including on a correlated refusal. It checks counters again after the baseline, trial and restoration readbacks. An unexplained write or a changed identity, even in a failed command's reply, ends the trial. A volatile suite passes only when the primary change and restoration both pass.

### Locked scratch campaign

The [dedicated v2 route](cli-protocol.md#locked-scratch-write) can hide a
factory traceability word until reload. Rehearse on the disposable host
fixture or inspect the plan offline. The dedicated executable takes `--protocol 2 --scratch-word INDEX` directly. Its fake arms one selected word and refuses all other data writes.

```text
python -B tools/hil_tmp11x_runner.py --fixture <tmp11x_cli_dedicated_fixture> --library 1.1.0 --protocol 2 scratch-write 3 42330 acknowledge-traceability-loss
python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --scratch-write 3 42330 acknowledge-traceability-loss
```

In serial mode this selection runs alone. Pass `--physical-unit <label>`
matching the grant's `physical_unit`. For this example the original
scope must include `observe`, `volatile`, `traceability-loss`, exclusive
access and `scratch_write=3 42330` (JSON string `"3 42330"`). Reviewed
prose also binds `["3","42330","acknowledge-traceability-loss"]` at the
top level. Use canonical decimal strings. The [image](firmware-cli-handoff.md#protocol-2-receipts)
must independently admit observation, scratch and traceability loss.
No accepted v1 image qualifies.

Before scanning, the runner requires scratch support, retained TEMP off
and no PROGRAM or bus-wide capability fields. It checks the bus, ownership,
the idle job slot and a complete compatible ID, lock and data scan.
It flushes `scratch-preimage.json`
before rechecking holds, the image, the original and any review.
After a possible write it checks the counter changes and reads the
shadows again while scope and session continuity hold. All other words
must match the preimage. A failed transfer remains a failure even on
matching readback. Keep the transcript and any partial result if the
session breaks. Do not retry or infer unit continuity from the words.
The selection requests no restoration or programming cycles.

### Segment rehearsal

Build `tmp11x_cli_segment_fixture` and use the [host commands](cli-protocol.md#host-segment-commands)
on a fresh two-chip simulation. The runner opens pipes only. This example
uses synthetic input on stdin and grants no physical authority.

```text
fixture=host-fixture
port=pipe
model=TMP117
address=72
route=direct
peers=73
exclusive=yes
participants=72,72,73
campaigns=observe,alert-response
capacity=3
```

```text
python -B tools/hil_tmp11x_runner.py segment-fixture --executable <tmp11x_cli_segment_fixture> --library 1.1.0 --model TMP117 --grant - --participants 72,72,73 --segment-action alert-response --capacity 3 --confirm-alert-response
```

The first chip and its alias share address 72. The peer uses 73.
The fake returns raw bytes 145 and 146, then an address NACK. A capacity
of 1 or 2 preserves the prefix and exits 1 with WORK_LIMIT. Capacities
3–5 allow the terminating receive. For one reset, change the campaigns
to `observe,general-call-reset`, omit the capacity from both inputs and
use `--segment-action general-call-reset --confirm-general-call-reset`.
Expect one broadcast and zero reads. This grants no PROGRAM reload.

Flat JSON uses the same keys, a string for `participants` and an integer
for scan `capacity`. A [reviewed interpretation](#serial-acquisition-and-dry-run)
uses those fields in `scope` and repeats `participants` and any `capacity`
alongside the selected `segment_action` at the top level. Use `bus_hz=100000`,
`poll_ready=false` and `trial_cycle=null`. The runner reads the original
and interpretation again before dispatch and compares both digests.
Stdin is fixed for the invocation. The JSON result reports `physical`
as `NOT RUN`.

### Direct serial segment

The [direct S3 images](cli-protocol.md#direct-s3-segment-commands) each
support one action on an isolated sensor. Check the BOM, wiring and
absence of other reachable devices or aliases independently. Start with
a dry run. These examples open no port.

```text
python -B tools/hil_tmp11x_runner.py dry-run --target esp32s3 --model TMP117 --address 75 --bus-hz 100000 --route direct --peers none --participants 75 --segment-action general-call-reset --confirm-general-call-reset
python -B tools/hil_tmp11x_runner.py dry-run --target esp32s3 --model TMP117 --address 75 --bus-hz 100000 --route direct --peers none --participants 75 --segment-action alert-response --capacity 3 --confirm-alert-response
```

For [serial acquisition](#serial-acquisition-and-dry-run) supply all
fixture and image options. Use the actual model and port. The
[accepted inventory](accepted-images.json) identifies the separate
`broadcast` and `ara` applications by source and digest. A local build or
test receipt grants no access. Keep ordinary campaigns on other images.

| Required v2 profile | Exact grant campaigns | Additional grant fields |
| --- | --- | --- |
| `broadcast` | `observe,general-call-reset` | `exclusive=yes`, `participants=75`. Omit capacity. |
| `ara` | `observe,alert-response` | `exclusive=yes`, `participants=75`, `capacity` matching the selected 1–5 callbacks. |

Use the [same grant formats](#segment-rehearsal) with the actual fixture,
direct address 75 and `peers=none`. For JSON, `participants` is the string
`"75"`. A reviewed interpretation must also bind the action, participant
and any capacity at the top level. Select one command without a campaign,
repeat, restoration or PROGRAM reload. Use full option names.

The runner checks for outstanding restorations and rechecks the grant,
interpretation, accepted inventory and BIN before port open, bootstrap,
bind, identity and dispatch. It verifies the bus and idle job slot.
A protocol 2 `FREE` slot must report null token, kind, read kind and
operation status. The runner binds the selected model and rejects any scratch or PROGRAM capability,
including PROGRAM reset. One new compatible ID read must account for the
only register traffic. It must report OK with zero detail, unknown trust,
generation zero and no startup proof on this fresh binding. A changed
cached ID, lost continuity or insufficient request or counter space
stops the run. There is no automatic retry.

Inspect `segment` in the summary for the identity, counter snapshots,
adapter attempts, response rows and terminal. A broadcast PASS covers
only a timely aggregate ACK. A late ACK remains visible on failure.
Only a zero-byte address NACK can complete a scan. The current SDKs
cannot identify that NACK. An opaque error, repetition, capacity stop
or deadline after a callback leaves the scan INCONCLUSIVE (exit 3).
An unlisted responder fails the run. Preserve the journal on any
interruption. Neither result proves individual reload or ALERT pin state.

### Programming fixture

Use the separately compiled `tmp11x_cli_program_fixture` with
`--protocol 2 --program-mask 260 --session 37 --clock fixed` and feed
[these requests](../test/cli/program.in) on stdin. The [wire contract](cli-protocol.md#host-program-job)
requires explicit consent and token-bound polls. The fake independently
arms pointers 2 and 8 (decimal mask 260). The mask constrains simulated
session writes. It grants no hardware access and reserves no cycles.

Expect 10 reads and four data writes through job retrieval, including
shutdown and unlock. [Verification](cli-protocol.md#host-program-verification)
adds one idle read, a simulated power cycle outside the driver and four
reads for ID, EEPROM_UL, THIGH and the data word. Expect 15 reads total.
Repeat with `--short-at 10` to interrupt the idle proof for pointer 8.
Both words remain issued. Only pointer 2 has completed. The
[terminal operation](../test/cli/program-fault.golden) reports the short
read even though result retrieval succeeds. The explicit finish still
checks both words. Use `--short-at 15` instead to lose the last readback.
Only THIGH has a checked value in that case.

For a controller restart, keep the same executable and options and feed
[these requests](../test/cli/program-restart.in) instead. Request 38
starts a [second session](../test/cli/program-restart.golden). The
chip retains both writes. The new controller reads five words and
makes zero data writes. `--short-at` counts across the two boots.

### Direct PROGRAM test

Use the native `tmp11x_cli_direct_program_fixture` with
`--protocol 2 --program-mask 260 --first-use 1 --clock fixed`.
Answer the [boot challenge](cli-protocol.md#direct-program-boot)
with session 37 and `provision 1 CLEAN` as in the
[golden test](../test/cli/test_golden.py). Wait for the matching unblocked
R2 session before sending
[these requests](../test/cli/program-direct.in) on stdin. The fresh
fake is at address 75. Expect a refused start before capture, nine
preimage reads, four data writes and one idle proof. The fake stays
powered. [Verification](../test/cli/program-direct.golden) stops at
EEPROM_UL after 22 total reads. The [direct commands](cli-protocol.md#direct-program-verification)
cannot cycle power or restart the controller.

The [C++ reboot cases](../test/cli/direct_program.cpp) copy the powered
chip and a [storage double](../test/cli/Fixture.h) into a fresh harness.
The driver, result and live proof stay behind. Cut after every poll
through the terminal poll. Require zero bus access after reboot until
a complete record exists. After retrieval, check fresh idle and locked
readback on all six models. Also interrupt the storage updates, corrupt
each byte, replay a clean generation and try the wrong label and model.
The same `cli_direct_program_cpp` target links the [S3 owner](architecture.md#s3-program-storage)
against a [partition double](../test/cli/esp/PartitionDouble.cpp) without an
erase function. It tests enrollment, exclusive access, each possible
byte cut during all four transitions, lost acknowledgements, mismatched
dispatch records and the final usable pages. The [direct harness](../test/cli/direct_program.cpp)
reopens the partition with a new controller on each model, rejects stale
generations before bus use and verifies reload from the pending plan.
These checks do not establish physical flash durability.

The [S3 console tests](../test/cli/s3_console.cpp) in that target run
the owner exchange, bind, preimage, confirmed polls and result through
Wire and IDF transports backed by the powered fake. Both restore
PENDING with fresh controllers on all six models. A separate lost
unlock ACK retires each adapter with zero issued locations. Require
fresh idle proof and a witnessed locked reload even in that case.

The [partition tests](../test/cli/s3_storage.cpp) reject damaged local
assignments, a permission for a different grade, a torn first-use
marker and an erased log after enrollment. Interrupt the marker write
at every byte boundary before generation one. The [USB tests](../test/cli/s3_usb.cpp)
exercise the shared S3 port with an SDK double. Queue the full
257-byte input before reading. Stall TX after the first packet of
a 64-character unit's challenge. Require the exact remaining bytes
only after completion. Check partial output, stale input, oversized
frames, a reset during output and loss of connection during a read.
Substitute the port during A2 and Q2.
Disconnect during flash validation and controller opening. Require
zero sensor traffic and no resumed parser.

Exercise one-byte fragments, backpressure, timeout across clock wrap,
queued input, oversized frames and port loss. Require no controller
open before admission. A failed open, mixed permissions, wrong rate or
transport from a different session must prevent both the Wire and
native IDF consoles from starting. After a read or write error, repeated
turns must leave the port and sensor untouched. Run `hil_runner_boot`
to check that a command sent alongside A2 leaves enrollment unresolved.

On Windows, CTest schedules PROGRAM, restart, owner, boot and serial
boot one at a time under `program_ledger_io`. It runs the paired six-model sweep
alone to prevent other fixture campaigns from competing during its
durable writes. The concurrent runner cases within those suites and
all transport and process deadlines still apply.

`firmware_image_regressions` checks the [offline PROGRAM layouts](firmware-cli-handoff.md#program-flash-layout)
separately from receipt admission. Reject ordinary tables, a stale
merged table, padded full-chip images, extra IDF writes, erase options
and conflicting or duplicate flash arguments. Layout-only mode produces
no flash manifest. Test each [PROGRAM job](firmware-cli-handoff.md#protocol-2-receipts)
with temporary artifacts. Require the exact route classes and linked
grammar, a fresh adjacent receipt and the matching complete manifest
on import. Reject direct inventory creation, altered manifests and
ordinary serial use even after a successful import. Check both Arduino
and IDF for each profile. Swap `program` and `program-reset` at import
and expect refusal. For reset builds, omit each of `idle_req`, `attempted`,
`transfer_status` and `transfer_detail` independently from ELF and BIN.
Expect rejection before receipt creation.

### Native PROGRAM general-call reload

Run `cmake -E chdir build/host ctest -C Release -R '^cli_program_reset_(cpp|golden)$' --output-on-failure --no-tests=error`
after a Release build in that directory. The [replay](../test/cli/test_program_reset.py)
launches `tmp11x_cli_program_reset_fixture` with the
[direct test](#direct-program-test) options and
`--segment-action general-call-reset --participants 75 --exclusive 1`.
Missing, repeated or conflicting segment selections must fail before
the boot challenge. The test uses pipes and a fresh fake only.

The [requests](../test/cli/program-reset.in) and
[replies](../test/cli/program-reset.golden) cover 40 commands. Request
35 establishes idle. Request 37 sends the confirmed reset. The next
`xfer` shows one general call, 20 combined reads and four data writes.
Generation 3 remains PENDING. Request 39 supplies a separate witness
for this fake and reads ID, EEPROM_UL, THIGH and the data at pointer 8.
Expect 24 reads, no further writes and generation 4 CLEAN. The
[protocol](cli-protocol.md#native-program-general-call-reload) requires
independent evidence for a real unit.

The [S3 console test](../test/cli/s3_console.cpp) runs in both
`cli_direct_program_cpp` and `cli_program_reset_cpp`. Check the
post-boot adapter permissions in both directions. On Wire and native
IDF doubles, verify one byte `06` to address zero, one segment attempt,
unchanged data-write count and no journal advance on reset. Check lost
ACK and refusal after reboot even with fresh identity and idle evidence.
Exercise the [counter limits](../test/cli/program_reset.cpp) before
dispatch. The [linked profiles](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#s3-program-reset-profile)
have separate receipt and flash checks. None of these tests opens a port.

### Protected PROGRAM reset rehearsal

Run `python -B test/test_hil_program_reset.py build/host/tmp11x_cli_program_reset_fixture.exe -v`
after building the native reset target on Windows. The [test](../test/test_hil_program_reset.py)
selects `--reset-pair 1` on the native process to rearm the fake for
restoration. It replays the compiled Q2/R2 exchange on a port double.
The complete pair checks a temporary application, receipt, flash set,
inventory and owner files. Fault cases substitute archive checks to
isolate the owner and protocol. The test leaves the tracked inventory
unchanged and never opens a device.

Expect a fresh idle check, one reset intent and one external observation
for each possible unlock without a power-cycle veto. The TMP117 example
changes THIGH and the data at pointer 8. The ACKs leave generations 3
and 6 PENDING. Each independent witness names the same unit, boot,
participant, token, idle request and reset request. Require locked
readback and verify both full images. Expect two general calls, 66
combined reads, eight data writes and generation 7 CLEAN after restoration.
Complete skips use neither a reset nor its witness. Missing replies,
changed authority and stale witnesses must preserve both charges and
block resumption. Never substitute a power cycle for an uncertain reset.

### Serial PROGRAM boot

Run `hil_runner_program_serial`, `hil_runner_program_dispatch` and
`hil_runner_program_reload` under CTest. To run all three groups
together, pass the compiled
`tmp11x_cli_direct_program_fixture` to
[`test/test_hil_program_serial.py`](../test/test_hil_program_serial.py).
This test replaces the serial driver, original grant, inventory,
archive, ledger and [protected checkpoint](architecture.md#serial-boot-checkpoint).
It exercises an existing enrollment. It has no upload or enrollment step.

Require exactly one exclusive open with DTR and RTS low. Read B2
before sending anything. Keep the original label, exact BOM, rate,
address and nonzero challenge. Check the durable intent before every
partial A2 write. A matching R2 must be the first session record and
must identify the selected build, session, generation and CLEAN or
PENDING state. A pending result needs the original request correlation.
Reject mixed frames, changed authority, disconnects, timeouts and
lost replies. Inspect the boot-only transcript for one A2 and no Q2.
For reply loss the double leaves the selected response empty. It
advances the event loop clock past the deadline on the next read.
Keep the normal request timeout during boot and ledger publication.
Check the exact last request before examining the retained charge.

For checkpoint contention, deny the atomic replacement while the owner
acknowledges a PENDING boot. The [JSON writer](../tools/hil_tmp11x_restoration.py)
can retry the same synced temporary file after Windows access or sharing
errors 5 and 32. It waits 10, 20, 40 and 80 ms between attempts. Verify
that both locks stay held and A2 and reload each appear once. Persistent
denial leaves a split publication that blocks the next open. Other I/O
errors propagate immediately. No serial command is retried.

For the [paired reservation](architecture.md#serial-boot-checkpoint)
test, require six remaining controller slots, a CLEAN boot and the
five external reload assertions. Bind `power_on_image` to that exact
array in reviewed prose. Verify each fragment against both files, the
original grant and the complete archive. Expect [five Q2 requests](cli-protocol.md#direct-program-boot)
on one stream. Refuse prior traffic before CONFIG can clear flags.
The [S3 console](../examples/esp32/S3ProgramConsole.h) invalidates live
state after binding. Require `alert_loss=1` even with zero initial
transfers. The first CONFIG read must account for every retained event
and its origin. All captured words belong to profile generation zero.
Compare the complete capture with the proposed restoration before
reserving both cycles at each selected pointer. Exiting retains the hold.

Replay compiled fixture evidence separately to exercise journal updates,
verified release and reconciliation. Interrupt both file replacements,
try a stale pair and check that a pending restart can only finish.
Protected visits defer all skip credits until verified closure.

### Serial PROGRAM dispatch

The same suite runs the [manual job](cli-protocol.md#host-program-job)
on the original stream after both reservations. It compares Q2 bytes
and replays compiled R2 replies for all six models. Pointer 7 selects
the third data word on TMP116/N and signed offset on the other four
models. The compiled process has its own disposable first-use exchange.
The serial double sees only an enrolled unit and sends no fixture controls.

Check the visit's `journal.program.writes` alongside the raw transcript.
`request` is the first poll covered by the intent. `observed.request`
is the poll that increased the data-write count or ended the job
without that transfer. An absent observation leaves the outcome
uncertain. Extra reads can separate the two requests. No passive
counter names a physical register. Check the issued mask, targets
and original words against the reservation and driver order. Keep
the final operation row for read-clear effects and callback evidence.

Between shutdown and unlock, expect CONFIG and a final guard. Three reads
cannot establish this sequence. A BUSY wait requires at least three more
reads after the BUSY observation, covering a fresh guard, CONFIG and the
final guard. An early unlock report stops the stream before another poll.
The intent and both charges remain outstanding.

Preserve the complete EEPROM_UL words. Check EUN and BUSY in bits 15 and
14 for each observation. The unused low bits can differ between reads.
Two fields describing the same read must agree on the entire word.

Inject extra guard reads, repeated wake ticks, timeout, lost serial
replies, failed I2C acknowledgements and changed authority during a
short write. Require the original charges on every exit. A result alone
cannot establish stored values or authorize another job. Use the
[paired command](#program-operator-commands) for an enrolled unit.

### Serial PROGRAM reload

Run the same [serial suite](#serial-program-boot). The
[serial owner](../tools/hil_tmp11x_program_serial.py) finishes a
retrieved result on the original port. The test also exercises
`finish_pending` on a separate fresh boot. That path accepts only the
recorded PENDING result, sends no job commands and closes the port.
The six-model test replays compiled replies through the full scan.
Only the private native pipes carry simulated power events.

The asynchronous witness callback runs once after a successful
`program-idle` and its counter check. The callback must return the
exact `physical_unit`, `model`, integer `address` and wire strings
`session`, `token` and `idle_req` supplied in its request. It must
independently attest `witnessed_power_cycle`, `same_target`,
`stable_power`, `exclusive` and `no_writes` as true booleans. It
shares the per-request timeout and must leave the controller running.
The test double supplies synthetic evidence only. A matching record
cannot authenticate a fixture or prove a physical power transition.

| Observation | Expected record |
| --- | --- |
| Complete skip | No idle or power request. Repeat the nine-word capture under the original witness. |
| Possible unlock, even with no issued locations | Check fresh idle, witness and unchanged counters before release. Inspect `controller.intent` if a reply is lost. |
| Incomplete readback | Keep the raw prefix in the transcript, the release intent and both charges. No retry. |
| Complete locked mismatch | Record CLEAN and the mismatch mask. Repeat the nine-word capture and save ID and shadow words for every issued location. Keep both charges and stop before reconciliation or restoration. |
| Matching readback | Check a new nine-word image, including unselected words. Compare only stored CONFIG bits for persistence. Retain the read effects separately. |
| Failed dispatch followed by matching readback | Keep the failure, ambiguity and available trace words. No restoration or credit. |

Inspect `journal.program.release.cycle`, the matching idle request,
the original dispatch status and each issued location's `after` image.
Require identical typed witnesses in the journal and generation log.
Reject a PENDING record that already claims a release or reload, even
when its checkpoint matches. Require observed shutdown and unlock
transfers even if no location write started. On the original boot compare the last
write time with the original guard and any reported shutdown CONFIG
time. Each earlier issued word requires at least eight milliseconds
under the driver's one-millisecond clock policy.

Check that each successful image fits the 1000 ms operation budget.
For each new pending HIGH or LOW, require a possible source in the
shutdown observations or an ALERT-mode CONFIG read. THERM readback
cannot latch either event. A first event during programming has source
9, generation zero and mixed or unknown attribution. Check its time
against the shutdown interval or the actual reload CONFIG read.

### Serial PROGRAM restoration

Run `hil_runner_program_restore` under CTest or pass the compiled
`tmp11x_cli_direct_program_fixture` to
[`test/test_hil_program_restore.py`](../test/test_hil_program_restore.py).
The serial double replays both jobs recorded from the native fixture.
Compare every Q2 with the recording. Keep provisioning, controller
restart and simulated power events on private fixture pipes.

Check four images on one stream. Verify the first result and postimage,
then require another matching preimage before admitting restoration.
Carry forward transfer counts, CONFIG observations and the clock through
wrap. A single shutdown CONFIG followed by the final guard before unlock
proves that any observed HIGH or LOW came from ALERT mode. Require
each such flag in the retained history. Extra reads can include THERM
samples, so the union alone cannot prove which flags latched.

Require distinct ordered jobs even for two full skips. Exercise mixed
skips, changed unselected words, stale counters, lost replies and grant
revocation between fragments. Reject reuse of the first cycle witness.
Keep both charges until verified restoration, including the final scan.
Then credit only proven skips. After a restart, verify a saved PENDING
restoration without sending any job command. Physical qualification
remains open.

### PROGRAM operator commands

The [runner](../tools/hil_tmp11x_runner.py) has two dedicated commands
for an **already enrolled** S3 unit. The [inventory](accepted-images.json) lists
v2 `program` and `program-reset` images for Arduino and IDF. Admission
also requires a matching flash archive, unit records and explicit grant. Exercise
the entry point offline with `hil_runner_program_cli` and
`hil_runner_program_reset_cli`. On Windows after building both fixtures,
run the following commands. The tests substitute the port, grant,
witness, protected records, inventory and evidence archive.

```powershell
python -B test/test_hil_program_cli.py build/host/tmp11x_cli_direct_program_fixture.exe -v
python -B test/test_hil_program_reset_cli.py build/host/tmp11x_cli_program_reset_fixture.exe -v
```

Use `program-dispatch` for one complete pair on a fresh CLEAN boot.
Select one reload method for both jobs. Use `program-finish` only for
a saved power-cycle result on a fresh PENDING boot. An interrupted
general-call plan cannot resume.
Neither command provisions a unit or controls power. Check the
[budget and grant fields](#programming-budget) and
[protected history](architecture.md#serial-boot-checkpoint) first.
The [firmware archive](firmware-cli-handoff.md#protocol-2-receipts)
must include an accepted application and its complete flash set.
Supply the digest of `flash-set.json` independently. Use a rereadable
original grant file. For reviewed prose, pass `--grant-interpretation`
with the same selection and five `power_on_image` assertions in the
original review for either command.

The following power-cycle template selects THIGH and TLOW. Replace all
placeholders and use only values authorized for that unit. The initial
assertions require a separately witnessed sensor reload. Do not start
without an independent observer ready for both later cycles.

```text
python -B tools/hil_tmp11x_runner.py program-dispatch --grant <path> --fixture <board> --port <port> --physical-unit <label> --model TMP117 --package <package> --supply <voltage> --add0 SCL --alert <wiring> --address 0x4B --route direct --peers none --bus-hz 100000 --baud 115200 --target esp32s3 --library <version> --firmware <source-sha> --build <elf-sha256> --image <application-bin> --flash-sha256 <manifest-sha256> --ledger <ledger> --checkpoint <independent-file> --output <directory> --timeout 5 --program-words 2:1200,3:500 --restore-words 2:1000,3:400 --cycle-budget 2:4,3:4 --reload power-cycle --witness-dir <exchange-directory> --confirm-nonvolatile --job-timeout-ms 30000 --power-on-image witnessed-reload same-target stable-power exclusive no-writes
```

For `program-finish` on this power-cycle plan, change the command name and remove
`--job-timeout-ms` and `--power-on-image` with their arguments. Retain
the exact original scope, image, plan and confirmations. Selecting
any data word requires both the `traceability-loss` grant and
`--acknowledge-traceability-loss`. Omit that flag for settings alone.
Overwriting a data word can permanently destroy traceability.

For [general-call reload](#independent-reset-evidence) use the
`program-reset` archive and its own digests. Replace `--reload power-cycle`
in the dispatch template with the following options.

```text
--reload general-call-reset --participants 75 --confirm-general-call-reset
```

Keep the nonvolatile confirmation and initial image assertions.
The extra confirmation authorizes one attempt after each eligible job
within the grant. It cannot grant programming authority or select a
standalone broadcast. Omit both reset options on power-cycle plans.

#### Witness exchange

Use an existing, access-controlled local directory for `--witness-dir`.
Only a dispatch with identical program and restoration words can omit
it. Both jobs must then skip completely. An empty path or missing
directory blocks dispatch before the output directory or port opens.
Keep the S3, port and host running. A request file carries no permission
to operate equipment. Never act on files left by an interrupted run.
The nonce correlates evidence and provides no authentication.

#### Independent power-cycle evidence

After each possible unlock require a new [idle check and witness](#serial-program-reload).
Cycle only the named sensor under the owner's separate authority.

1. After idle, the runner publishes `<run>/<nonce>/request.json` in
   the exchange directory. It contains a fresh string `nonce`, the
   physical label and the five other correlation fields described
   [above](#serial-program-reload).
2. The independent observer verifies the live request and actual power
   transition. Only after stable power, atomically publish a regular
   UTF-8 `witness.json` beside the request. Echo its seven fields with
   identical types and add exactly the five observed booleans listed
   above. Use at most 2048 bytes. The entire exchange shares one
   `--timeout` interval of at most five seconds. If any observation
   is uncertain, withhold the witness and keep the unit on hold.
3. Check `summary.json` and `transcript.jsonl` in the reported run.
   `evidence.cycles` retains requests and received bytes in hex.
   Only a checked release records the matching witness in the journal.
   The last confirmed controller state can precede a lost reply.
   Consult the protected ledger and checkpoint before any further use.

#### Independent reset evidence

Before starting, verify exclusive access, one direct sensor at address
75, no aliases or other listeners and the [exact grant](#programming-budget).
For reviewed prose include `"participants": "75"` at both levels.
Arrange independent observation **before dispatch**. The host publishes
the request **after** the attempt. Never issue another reset or cycle
power in response to that file.

1. Require retrieval and a fresh idle check on the original boot.
   The [owner](architecture.md#serial-boot-checkpoint) saves intent
   before sending the confirmed reset. A power-cycle requirement vetoes
   dispatch. Complete skips require no reset or witness.
2. After an on-time ACK and one new general call, read the fresh
   `<run>/<nonce>/request.json`. Match `nonce`, `physical_unit`, `model`,
   integer `address`, and the strings `session`, `token`, `idle_req`,
   `reset_req` and `participants` against the live visit. The participant
   string must be `"75"`. The ACK alone cannot identify the responder.
3. Only after independently witnessing the same unit reload, echo all
   nine fields in `witness.json` and add exactly five true booleans
   named `witnessed_general_call`, `same_target`, `stable_power`,
   `exclusive` and `no_writes`. Apply the same atomic publication,
   size and timeout rules as for [power cycles](#independent-power-cycle-evidence).
   Withhold evidence on uncertainty.
4. Inspect `evidence.resets` for the two distinct requests and raw replies
   when both jobs wrote. Compare the checked reset and witness in
   `finish` and `restore_finish` with the journal. Require full locked
   readback and a complete postimage after each job. A lost reply can
   leave a PENDING release even after a valid witness. Keep both charges
   and never resend, switch reload methods or use `program-finish`.

#### PROGRAM verdicts

Runs that open the port publish a review copy and hash manifest under
`docs/hil/<date>-<fixture>/<run>/`. Require the manifest as well as a
successful verdict. Exit 0 requires verified restoration and closure.
Exit 1 reports failure, 2 reports blocked admission or authority, and
3 reports an inconclusive visit. Verification of a pending first job
alone leaves both charges held and returns 3. Never restart writes to
complete an interrupted visit.

### Direct owner rehearsal

Run `hil_runner_owner` under CTest or pass the compiled
`tmp11x_cli_direct_program_fixture` to
[`test/test_hil_owner.py`](../test/test_hil_owner.py). This uses a new
fake and its own simulated ledger. The [ordinary rehearsal](#programming-rehearsal)
below uses another executable and address.

For the direct run, use the example grant below with `address=0x4B`,
`physical_unit=native-unit.1` and
`campaigns=observe,nonvolatile,traceability-loss,power-cycle,provision-log`.
Reviewed prose must also bind the boolean `provision_log` to true.
Pass the grant on stdin. Use a new output directory.

```text
python -B tools/hil_tmp11x_runner.py program-fixture --executable <tmp11x_cli_direct_program_fixture> --library 1.1.0 --output build/direct-example --grant - --physical-unit native-unit.1 --model TMP117 --program-words 2:1200,8:42330 --restore-words 2:0,8:17476 --cycle-budget 2:2,8:2 --reload power-cycle --confirm-nonvolatile --acknowledge-traceability-loss --provision-log
```

Check `simulated-ledger.json` for generation 3, PENDING, both charges
at each location and a terminal plan. By default the runner stops at
retrieval. For the complete rehearsal add both `--restart-before-reload`
and `--restore-after-reload`. Expect a fresh session with no transfers,
one idle proof and power cycle for each job, generation 7 CLEAN,
`closed=true` and two charged writes per selected location. An entirely
skipped job requires neither restart nor power cycle.

The runner selects `--bench 1` on the native process for this pair of
flags. Only that test harness accepts isolated bytes between frames
for controller replacement (01 hex) and power cycling the fake (02 hex).
Wait for the next challenge or the echoed power event respectively.
Neither event enters the command parser. The same process retains
the sensor and partition across controller replacement. A new process
always represents a different disposable setup.

The [external owner](architecture.md#external-program-owner) test kills
the issuer after a reply and checks that no new issuer can accept the
old generation. Run `hil_runner_boot` for the end-to-end pipe and
partition tests. The [boot transcript](../test/cli/program-boot.golden)
shows both exchanges with the random challenges normalized to 42 and
43 and the test sessions fixed to 37 and 38. No fixture grant, flash
receipt or physical result follows.

### Programming rehearsal

Use `program-fixture` to run a manual PROGRAM job on a new fake.
Use a fresh output directory under `build/`. The runner creates it.
This command accepts no serial port, physical image or owner ledger.
The fake starts in shutdown with stored CONFIG 1024, limits zero and
raw words 4369, 8738, 13107 and 17476 at pointers 5 through 8.
Pointer 7 is OFFSET except on TMP116/N.

The following example uses a synthetic scope for the compiled fixture.
Supply the block on stdin with `--grant -`, or give the path to the
same text. It authorizes no physical action.

```text
fixture=host-fixture
port=pipe
model=TMP117
address=0x48
route=direct
peers=none
physical_unit=fake1
exclusive=yes
campaigns=observe,nonvolatile,traceability-loss,power-cycle
program_words=2:1200,8:42330
restore_words=2:0,8:17476
cycle_budget=2:2,8:2
reload=power-cycle
```

```text
python -B tools/hil_tmp11x_runner.py program-fixture --executable <tmp11x_cli_program_fixture> --library 1.1.0 --output build/program-example --grant - --physical-unit fake1 --model TMP117 --program-words 2:1200,8:42330 --restore-words 2:0,8:17476 --cycle-budget 2:2,8:2 --reload power-cycle --confirm-nonvolatile --acknowledge-traceability-loss
```

Use the [budget fields](#programming-budget) and a 100000 Hz bus for
reviewed prose. Always confirm nonvolatile intent. Include the
traceability acknowledgement exactly when selecting data. The runner
checks the grant and the complete simulated power-on image before saving
both charges in `simulated-ledger.json`. It rechecks file grants and the
reservation before admission and each step. A changed grant stops polling
and requests bus-silent cancellation. The default job timeout is 1000 ms
on the fixture clock. Use `--cancel-after-steps 11` with this example
to stop just after issuing THIGH.

Expect nine preimage reads, then ten reads and four writes for the full
example. Inspect `result.json` for step counters, original words, masks
and the operation status. A successful job has `issued=completed=260`
and awaits reload. By default the runner leaves the reservation open
even on success. A lost reply can leave only the ledger.

In the visit's `journal.program.writes`, distinguish `shutdown` and
`unlock` from `location`. For example, step 11 requests pointer 2 and
step 19 requests pointer 8. The runner saves each possible write before
sending that poll. A null `observed` leaves the transfer uncertain.
Even `observed.transfer=true` only establishes a counter change. The
fixed-clock fake supplies the order. Do not apply it to a serial device.

Each location has the ID and all data shadows from the session's
qualified `before` image. The runner fills `after` from the complete
image following verified reload. All locations in a session share these
two observations. The runner makes no intermediate shadow reads while
unlocked. Pointer 7 appears in these data words only for TMP116/N.

Inspect `journal.program.terminal` for the original observations, targets,
unlock outcome, write tick, status and masks. A missing terminal means
the ledger has no checked plan. Keep the reservation even when there is
no proof that a possible write reached the fake. A matching ID or a new
fixture process cannot establish continuity.

Add **`--restore-after-reload`** with a new output directory to exercise
both sessions. This selects `--program-pair 1` on the fake. It permits
one more shutdown and session on the same armed locations after the first
cycle. The runner rechecks the grant, prior spending and remaining charges
before each possible mutation. After a successful job with issued words
it requests a timed idle check, a simulated power cycle, then readback
with the cycle request ID. It checks the original masks, guard, CONFIG
effects and every issued word before taking another complete power-on
image. A fully skipped job uses the unchanged boot witness and needs no
cycle. Only a verified skip removes a debit.

The runner records the first result and takes a fresh capture before
starting the reserved restoration. It repeats verification for the second
job. Expect 66 reads, eight writes, both ID and shadow images and
`closed=true` for the example. Pointers 2 and 8 each cost two cycles.
Inspect `program_finish`, `restore_preimage`, `restoration` and
`restore_finish` in `result.json` alongside the original job. Compare
the two sessions in `journal.program` and `journal.restore`. Each
`reload` retains the checked prefix even on a partial scan. A failed
job, incomplete scan or mismatch stops the pair. Keep the open ledger
and available results. There is no automatic replay or restart. Never
use fixture results or a simulated ledger as physical evidence.

Add **`--restart-before-reload`** alongside `--restore-after-reload`
to replace the controller once after the first job issues a location.
The example records 19 reads and four writes before restart, then 47
reads and four writes on the new boot. Compare `program_finish.restart`
with `journal.program.restart`. Both report the fresh session and link
to the original result. A skipped job needs no restart.

With these two options, a failed job with a checked terminal and issued
words can still undergo a witnessed verification. For example, add
`--cancel-after-steps 11`. Expect a failed run with THIGH checked,
the available postimage in `journal.program.interrupted_after`, both
charges held and no restoration job. A lost terminal, changed grant or
failed boot check stops dependent work. The runner cannot import a
ledger from a different fixture process.

### Programming budget

Use the [runner](../tools/hil_tmp11x_runner.py) to check a proposed pair
of programming and restoration sessions offline. The following example
checks THIGH and TLOW with power-cycle reloads. The command opens no port,
makes no reservation and issues no writes. Ordinary serial mode refuses PROGRAM images
before opening a port.

```text
python -B tools/hil_tmp11x_runner.py program-budget --ledger <owner-ledger> --grant <original-grant-path> --physical-unit <label> --fixture <board> --port <port> --model TMP117 --address 0x4B --route direct --peers none --bus-hz 100000 --program-words 2:1200,3:500 --restore-words 2:1000,3:400 --cycle-budget 2:4,3:4 --reload power-cycle
```

For this example, in addition to the direct fixture fields, require `exclusive=yes`,
`observe`, `nonvolatile` and `power-cycle`. The selection must match the
grant in JSON, key-value or [reviewed prose](#serial-acquisition-and-dry-run).
For reviewed prose also set `poll_ready` to false and `trial_cycle` to null.

To preview general-call reload for both jobs, replace `--reload power-cycle`
with `--reload general-call-reset --participants 75`. Keep the sole direct
device at 0x4B, no peers and 100000 Hz. Require `exclusive=yes` and
`campaigns=observe,nonvolatile,general-call-reset`. Include
`traceability-loss` when selecting a data word. The grant must also give
`reload=general-call-reset` and `participants=75`. Omit ARA capacity and
other campaigns. Each option may appear once. The result echoes the
selected reset and participant. This estimate cannot reserve cycles or
send a reset. The [protected rehearsal](#protected-program-reset-rehearsal)
tests the paired reservation offline. [Dispatch](#independent-reset-evidence)
also requires explicit reset confirmation and independent evidence.

| Grant field | Meaning |
| --- | --- |
| `physical_unit` | Stable, case-sensitive inventory label assigned by the owner. Start with an ASCII letter or digit and use at most 64 letters, digits, dots, underscores or hyphens. Keep it across fixture and port changes. Never derive it from a device ID or shadow word. |
| `program_words`, `restore_words` | Two strings with the same register pointers, each in increasing order. Separate decimal pointer and unsigned 16-bit value with a colon. Use commas between pairs, no spaces or leading zeros. Restoration must match the captured stored values before reservation. |
| `cycle_budget` | Same pointers, each paired with its cumulative write ceiling. The example allows at most four writes at each pointer including recorded history. Both sessions must fit before unlock. A new fixture or grant file does not reset spent cycles. |
| `reload` | Select `power-cycle` or `general-call-reset` under its own grant. The grant must cover both reloads. |

Use pointers 1 for stored CONFIG, 2 for THIGH, 3 for TLOW and 5–8 for
the remaining words. CONFIG must encode shutdown start in both sessions.
When changing CONFIG or either limit, combine the selected words with the
captured values before reserving cycles. In THERM mode both the programmed
and restored profiles require signed TLOW at or below signed THIGH. A budget
preview cannot check an omitted word before capture.
Pointer 7 selects OFFSET on TMP117/M/N and TMP119. On TMP116/N it selects
EEPROM3. Every data selection requires `traceability-loss`. Per-location
ceilings are owner policy. Track the whole-device total separately under
the [commissioning policy](eeprom-and-reset-policy.md#commissioning-and-power-on-defaults).

Keep one authoritative [ledger](../tools/hil_tmp11x_budget.py) on durable
local storage shared by the runners for this unit, independent of run
archives. The owner's provisioning call `enroll(path, unit, model, prior)`
accepts a Python `Path` and a dictionary of known prior counts for **all**
seven decimal pointer strings. Never provision a replacement from missing
or uncertain history. Only enrollment can create a ledger. A successful
preview reports `reserved=false`, previous charges, the device total and
the requested two cycles per location. Repeat the check under lock when
reserving. A preview cannot authorize dispatch.

The host tests exercise the reservation API directly. `reserve` records
the checked grant, both debits and a complete power-on capture before
the first session. `reconcile` records terminal masks and readback after
a witnessed reload. `begin_restore` records a fresh matching preimage
under the same grant once before the second session. A second verified
reload closes the visit. Keep issued bits charged even after a timeout
and matching readback. Only a proven skip can remove a debit. An open
visit blocks the next reservation for that unit. On a stale lock, damaged
record or lost evidence, stop and preserve the files for owner review.
Never replay a write from the ledger. The checksum detects accidental
changes. The owner must protect the file against rollback and replacement.
Protected units additionally require the [separate checkpoint](architecture.md#serial-boot-checkpoint)
and a live confirmed owner for every update. The budget enrollment call
alone cannot commission such a unit.

### Stage 41 volatile campaigns and finite soaks

Use the [v2 marker trial](#witnessed-thigh-marker) separately. It cannot
join this list or be repeated. The runner rejects lists containing
`offset` or `reset` for TMP116/N before running any earlier campaign.

Add `--campaign <names>` with names from `mode`, `avg`, `limits`, `offset`, `recover`, `reset` and `jobs`; they run in that order. Each campaign is a separate trial on the same exclusive connection. It persists `baseline-<name>.json` before the first possible write, rechecks the grant, boot, bus and identity before each typed command, attributes every data write to that command, verifies each step by readback, then restores the stable fields it changed and verifies the baseline again. Restoration refuses any other changed field. It recovers first if a lifecycle step cleared owned state, and it reads back the exact offset word before releasing management. Model or baseline conditions that prevent a campaign end it NOT RUN before its baseline and any write. A failed primary step still restores unless continuity or attribution was lost. A failed restoration is reported with each attempted step and, where a read is still safe, the remaining state; it stops later suites. A campaign whose measured step the host could not resolve ends INCONCLUSIVE. The baseline file is synced before the first write; directory durability across host power loss is not established.

| Campaign | Steps and evidence |
| --- | --- |
| `mode` | Shutdown, three managed one-shots, each with a fresh sample and exactly two attributed writes, and the CONFIG MOD readback after each. MOD=11 is accepted as shutdown only after such a completed shot. MOD during a shot stays NOT RUN: the CLI owns the instance for the whole shot. |
| `avg` | At CONV 0, bound the constant READY block period and divide by AVG (1, 8, 32 or 64). The derived per-conversion limits are 13.5–17 ms for TMP116/N and 13–17.5 ms for TMP117/M/N and TMP119. Bounds that straddle a limit are INCONCLUSIVE. At AVG 64, bracket a fresh READY and verify that shutdown fell entirely within the middle half of the block. Require no READY and unchanged TEMP for 1.5 blocks. After resume, PASS requires timing consistent only with a fresh first block. Ambiguous timing or a possible missed first indication is INCONCLUSIVE. |
| `limits` | Needs continuous mode and a zero hardware offset. From the measured TEMP: alert-mode HIGH latch, acknowledging read and re-arm, LOW latch, then therm HIGH kept by reads, the hysteresis band and release. A block ending between a READY read and its follow-up read is skipped. If the guarded limit write clears therm HIGH inside the band, hold and release are INCONCLUSIVE. It then sets each alert polarity and DATA_READY routing combination and verifies the register. Limits and comparator are restored in the order that keeps therm limits ordered. The ALERT pin level stays NOT RUN. |
| `offset` | TMP117/M/N and TMP119 only, with a captured raw preimage. A managed ±1 °C offset (downward at the top of the range) must shift TEMP by 128 counts; restoration writes the exact raw word through the guarded offset path, reads it back, then releases management. |
| `recover` | `invalidate` must change no transfer counter and must clear initialization and trust; `recover` replays the owned profile. Power loss and reconnect stay NOT RUN without a controlled power route. |
| `reset` | TMP117/M/N and TMP119 only, when the session's first register readout equals the baseline. After a routing change, the typed addressed reset must cost one attributed write and 7–255 reads for the guards, identity and profile. The observed profile must match that initial readout. Stored defaults and relock require separate evidence. The driver must retain the changed desired settings, report `CONFIG_MISMATCH` for CONFIG, clear initialization and mark trust DIRTY. Keep the reset reply and following counters. An incomplete verification or contradictory ID, count, clear mask, mismatch detail, generation, trust or ownership blocks restoration. Check the post-reset dump, settings and health again before recovery. If the changed routing remains with a consistent `OK` and UNKNOWN trust, the comparison fails. With continuity intact, recover and restore the comparator. |
| `jobs` | Synchronous `read --fresh` until a new conversion; cooperative `read` and `tryfresh` jobs under owner polling with their operation evidence; a cancelled job with no transfer; `recover`, `configure` with the same profile and `init`, each verified by readback; a one-shot job in desired shutdown with two writes; a TEMP watch stopped after two samples. Every job's writes are attributed by the counters. |

`--repeat <N>` runs the `--campaign` list N times in order for endurance; each campaign restores every time, the first iteration's baselines are kept as files and later ones are appended, synced, to `repeat-baselines.jsonl`, the summary lists every iteration's verdict with the reason for each one that did not pass, and each suite keeps its worst one. `--reboot-recovery` with `--reboot-command <cmd>` (`volatile` or `volatile-reboot`) starts from a bound-only baseline, changes the cycle, rechecks the grant, closes the port, runs the command to reset the MCU while the sensor stays powered, rechecks the grant, reopens and joins the new boot. The command's exit status and output tail are recorded but do not decide: esptool can fail on the vanished USB port after a successful reset. If the old boot still answers, the primary result fails and the cycle is restored in that boot. The new boot must declare the original bus, show no write since boot, the same ID and EEPROM words, unknown trust and a bound-only default profile; retention of the changed cycle is the primary result. Only the retained profile or the exact original profile permits `begin` then `end`. Any other profile blocks replay. Both options need a reviewed interpretation that binds the count or the exact reset command; a structured grant refuses them. Boot output queued before the reopen is journaled as `rx_preamble` and not parsed. `--expect-absent` runs alone as a read-only negative test at an address with no device on the bus (`observe`): identity, CONFIG and TEMP must each fail with a transport status and at most one bus attempt, the first must reach the bus, a later local refusal must be `I2C_BUS` from a retired adapter, and the counters must show zero data writes. Register diagnostics are health-neutral, so health is recorded only. `--soak-watch <N>` (read-only, `observe`) runs a firmware-paced TEMP watch. `--soak-oneshot <N>` (`volatile`) sets desired shutdown, runs managed one-shots, then restores the baseline mode. Both use `--soak-interval-ms` (default 1000) and close a window with a counter snapshot every `--soak-window` samples (default 600, at most 60 for one-shots). Each window starts one interval after the previous sample, and device timestamps must keep every sample at least one interval apart. A TEMP watch must add one read per sample and no writes. A one-shot window is guarded like any mutation and must add exactly two writes per shot (guarded shutdown and trigger); unexplained writes or a sensor transport error end the soak without restoration writes. Each sample must succeed, stay within 0–60 °C and change by at most 1 °C. Per-sample rows go to `soak-watch.jsonl` and `soak-oneshot.jsonl`. Protocol-v1 images carry all volatile setter routes under the `volatile-cycle` route class, which each mutating selection requires. Offline, `hil_runner_campaigns` runs every campaign, both soaks, the refusals, a partial restore and continuity loss on the compiled fixture.

Each serial run records fixture and firmware identity, timestamps, requested and accepted TX bytes, RX bytes (including incomplete lines), counts and suite verdicts. If a partial write returns after the deadline, the journal retains the accepted prefix and the runner stops sending. An operator interrupt closes the port and preserves the partial acquisition. An interruption during the trial after baseline persistence leaves unverified restoration BLOCKED. The acquisition directory retains the raw journal, summary and any trial baseline. For a run that opened the port, the runner also writes a hash-verified review copy and manifest under `docs/hil/<date>-<fixture>/<run>/`. Preserve that evidence in the fixture checkpoint. Physical PASS applies to the reported campaign. Independently proving bus traffic or the electrical state of ALERT needs a fixture trace.

For a one-shot watch, a failed sample ends the window. Count two writes
per completed shot. Only a failed shot with `write_possible=1` can add
one or two more. A pre-START refusal or physical transport fault blocks
restoration even when the job reports `OPERATION_TIMEOUT`. Check
`write_refused_detail` and `last_physical_status` before accepting the
counter increase.

On the exclusive direct route, each cooperative job and each one-shot
watch window must also account for every transfer. Compare the total
callbacks for admitted jobs with the increase in reads plus data writes.
A combined read counts once. Token exhaustion before admission adds no
callbacks. A mismatch blocks restoration even when the write count alone
fits the expected range.

### Interpreting bench observations

| Question and evidence rows | Finite observation recipe and remaining uncertainty |
| --- | --- |
| Alert latching and re-arm (R02, R03, R08, F09, F15) | At each externally documented temperature crossing, retain a campaign and an independent time-aligned ALERT trace. Compare scalar CONFIG before its acknowledge with the later dump's CONFIG and retained pending flags. The snapshots alone cannot establish electrical re-arm timing. |
| Averaging and cadence (R06, R07, F06) | Record actual CONFIG AVG and CONV, TEMP, timestamps and each observed READY indication. If the cycle trial is authorized, compare a selected cycle with its verified baseline and restore it. Repeated counts are valid and READY observations give no count of missed conversions. |
| Saturation and word coherence (R01, R12, R16 where present, F08, F10) | Record signed TEMP, limits and existing offset while an independently measured input changes. Compare sequential words against that reference. An endpoint sample alone cannot resolve comparator ordering or byte latching during an update. The cycle trial leaves offset management with its original owner. |

Run an ordinary fixture watch with `python -B tools/hil_tmp11x_runner.py --fixture <fixture-executable> --library <linked-version> watch 3 10`. This requests three TEMP reads spaced 10 ms from the preceding completion. JSON includes the admission, samples and an interleaved counter snapshot. A failed acquisition returns a nonzero exit and its reported read-clear uncertainty.

Add `--stop-after-samples N` to request a stop after observing N samples. Samples already in flight can arrive before the stop reply. A watch interrupted before completion exits nonzero and includes the stop terminal and any retained operation. For explicit one-shot trials, `hil_runner_fixture` initializes and configures shutdown in one fixture session, then calls `run_oneshot_watch(count, interval_ms, timeout_ms)`. The single-command CLI starts a new bound-only fixture, so `watch 2 10 --oneshot 1000` reports `NOT_INITIALIZED`.

Use `cmake -E chdir build/host ctest -C Release -R "^register_transport_cpp$" --output-on-failure`
to run just the transport cases. The fake records each callback's bytes and
result. Use the filters `^identity_cpp$` for the private identity cases and
`^binding_cpp$` for the public lifecycle cases.
Adapter timing, repeated START and ACK/NACK on the wires require separate
adapter and fixture evidence. [Bus framing](board-integration.md#register-transfers).

The [Arduino package example](../examples/arduino_package/platformio.ini)
declares the TMP11x GitHub archive by full commit in `lib_deps`. Copy the
`examples/arduino_package` directory to a standalone application directory
and run `scripts/pio.cmd run -d <application-directory> -e esp32s3dev` from
this checkout. The build downloads that library revision and links the S3
sketch using the pinned platform. The sketch prints the linked version and
the typed TMP117 capabilities without starting a bus.

The [portable shared-bus consumer](../examples/shared_bus) also builds with
the pinned TMP102 driver. Configure that project with
`-DTMP11X_WITH_TMP1X2=ON -DBUILD_TESTING=ON`, build it, then run CTest in
its build directory. For an installed TMP11x dependency, also pass
`-DTMP11X_USE_INSTALLED=ON -DCMAKE_PREFIX_PATH=<moved-prefix>`. The
application's `Peer.cmake` resolves the separately pinned TMP1x2 source.
The optional `shared_bus_peer_cpp` suite cancels the
TMP102 before its first write and after its trigger while the TMP117 finishes
its own shot. It also checks the peer's address and pointer policy and fault
propagation across both bindings.

### Run the compiled CLI fixture

The tests-on build produces `tmp11x_cli_fixture`. Start it with stdin/stdout pipes.
The fixture emits its boot header before reading its first request and flushes
each response while stdin remains open. Its default target is a bound TMP117
at 0x48 with a synthetic −1 °C word and no startup transfers. Only that address
is authorized for discovery. A default launch chooses a boot nonce. Supply
`--session 37` for repeatable captures, `--model TMP116N` to change the BOM model,
or `--short-at 3` to inject a one-byte result at the third combined read.
The owner services jobs and watches while the host is idle. Its live test clock
starts at tick 100 and advances with elapsed monotonic time. The golden replay
uses `--clock fixed` to hold observation timestamps at 100. A synthetic ADC
feeds one complete averaging block after an explicit one-shot trigger.
The fixed `host-fixture/scripted/native` metadata identifies the synthetic
application in the golden files. [Framing and commands](cli-protocol.md)

The fixture defaults to v1. Pass `--protocol 2` to the fixture or to
the runner's `--fixture` command to select v2 before boot. The runner
applies that choice to both ends of the pipe. Serial sessions take
their protocol from the admitted image. The golden test checks that
wrong-version requests leave the bus and request watermark untouched.

The v2 observation campaign uses `unique-id` in the EEPROM step.
It preserves the `eeprom` result slot and records the counter snapshot
under `checkpoints["unique-id"]`. The transfer totals stay the same.
For v1 the runner refuses a standalone `unique-id` before sending it.
The [TMP116N](../test/cli/unique-id-TMP116N.golden) and
[TMP117](../test/cli/unique-id-TMP117.golden) transcripts show the two
maps and a short final word. [Interpreting the raw rows](cli-observations.md#raw-unique-id-words)

For [adoption](cli-protocol.md#verify-only-adoption), choose the entire
expected live profile explicitly. The commands below match the ordinary
fixture's synthetic zero limits. The runner brackets the operation with
`xfer`, checks each available word and verifies the installed `settings`
on success. The [timed transcript](../test/cli/adopt.golden) uses a separate
CONV 2 stimulus. It retains a short CONFIG read followed by a successful
job under a new request.

```sh
cmake -E chdir build/host ctest -C Release -R "^(cli_parser_cpp|cli_operations_cpp|cli_golden|hil_runner_fixture)$" --output-on-failure --no-tests=error
python -B tools/hil_tmp11x_runner.py --fixture build/host/tmp11x_cli_fixture --library 1.1.0 --protocol 2 xfer
python -B tools/hil_tmp11x_runner.py --fixture build/host/tmp11x_cli_fixture --library 1.1.0 --protocol 2 unique-id
python -B tools/hil_tmp11x_runner.py --fixture build/host/tmp11x_cli_fixture --library 1.1.0 --protocol 2 adopt continuous 0 1 0 0 alert low threshold unmanaged
python -B tools/hil_tmp11x_runner.py --fixture build/host/tmp11x_cli_fixture --library 1.1.0 --protocol 2 job adopt continuous 0 1 0 0 alert low threshold unmanaged
python -B tools/hil_tmp11x_runner.py --fixture build/host/tmp11x_cli_fixture --library 1.1.0 --protocol 2 --retained-temp adopt continuous 0 1 0 0 alert low threshold unmanaged
python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --retained-temp --adopt continuous 0 1 0 0 alert low threshold unmanaged
python -B tools/hil_tmp11x_runner.py --fixture build/host/tmp11x_cli_fixture --library 1.1.0 --protocol 2 --trigger-only quiescent adopt shutdown 0 1 0 0 alert low threshold unmanaged
python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --trigger-only quiescent --adopt shutdown 0 1 0 0 alert low threshold unmanaged
python -B tools/hil_tmp11x_runner.py --fixture build/host/tmp11x_cli_fixture --library 1.1.0 --protocol 2 reset-unverified
python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --reset-unverified
python -B tools/hil_tmp11x_runner.py --fixture build/host/tmp11x_cli_fixture --library 1.1.0 --protocol 2 power-on-image witnessed-reload same-target stable-power exclusive no-writes --compare-defaults 7 continuous 0 1 0 0 alert low threshold unmanaged
python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --power-on-image witnessed-reload same-target stable-power exclusive no-writes
python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --adopt continuous 0 1 0 0 alert low threshold unmanaged
```

Serial `--adopt` requires a v2 image with the `observe` class. The
serial runner performs the observation baseline first and rechecks the
original observation grant immediately before synchronous adoption.
A reviewed prose interpretation must include `adopt` as the exact array
of nine argument strings. A match changes the
driver's desired profile and initializes it. The runner leaves this
verified state in place. The command can consume flags and sends no
sensor data writes.

Add `--retained-temp` to check [retained TEMP](cli-protocol.md#retained-temp)
after successful adoption. The fixture accepts either synchronous adoption
or `job adopt`. The serial runner requires `--adopt`, exclusive observation
scope and both image classes from the [handoff](firmware-cli-handoff.md#matching-an-image).
A reviewed interpretation must also bind `retained_temp` to JSON true.
For the [S3 build pair](firmware-cli-handoff.md#protocol-2-receipts),
verify that `address` and `retained` cannot exchange receipts or flash
manifests even at identical bus settings. The adapter tests bind each
transport at `0x4B` with the retained profile and inject a short receive
and a timeout. Neither failure may cause a retry or a pointer write.
The runner rechecks scope before each TEMP read. It validates one combined
read, then one receive with no TX. It checks signed counts, generation,
READY acknowledgement and the cache after success or failure. A failed
first read stops the pair. A failed receive never triggers a fallback.
The [literal fixture transcript](../test/cli/retained-temp.golden) uses
`--retained-temp 1 --short-at 10` on the executable. That fault index
counts both kinds of reads. The runner's flag has no numeric argument.

For [trigger-only issuance](cli-protocol.md#trigger-only-one-shot),
`--trigger-only quiescent` asserts that no earlier shot can still complete
at adoption. The compiled fixture starts in shutdown for this selection.
Serial requires the explicit shutdown profile, `observe` and `volatile`
in the grant, exclusive access and the [matching image classes](firmware-cli-handoff.md#matching-an-image).
A reviewed interpretation must also bind `trigger_only` to the string
`quiescent`. No v1 image qualifies. This selection runs without other trials.

The runner rechecks firmware, bus, verified settings, identity, counters
and scope before issuing one command. On timely acknowledgement it checks
scope again and reads CONFIG once. A pass covers issuance and that read.
The first read can precede READY. Inspect `trigger_only.config.trigger_ready`
for attribution. The [fixture transcript](../test/cli/trigger-only.golden)
uses a synthetic completed averaging block. The runner never retries,
polls to completion or changes stable settings. No restoration write follows.

For [unverified addressed reset](cli-protocol.md#unverified-addressed-reset),
use `--reset-unverified` alone. This is an intentional change that can lose
live settings. The runner performs no restoration. It requires a v2 image
with `observe` and `addressed-reset`, the four permissions above and a
supported model. Reviewed prose must bind `reset_unverified` to JSON true.
For the separate verified trial bind `campaign` to the ordered selection
including `reset`. Only the verified trial changes and restores the comparator.

The standalone run skips the normal observation campaign. It checks the
firmware, bus, capabilities, uninitialized state, UNKNOWN trust, free slot,
zero writes since boot and compatible ID. It rechecks outstanding
restorations and the grant before issuing one command. With an idle guard
the total is four combined reads including the runner's ID check, and one
data write. The runner checks the [preflight row](../test/cli/reset-unverified.golden),
timing, flags, command encoding, counter changes and passive state.
A pass establishes timely issuance only. After an interrupted reply or
ambiguous attempt, resolve the device state independently before proceeding.

For a [witnessed power-on capture](cli-protocol.md#witnessed-power-on-capture),
use serial `--power-on-image` with the five literal assertions shown above.
It runs alone or before the [THIGH marker](#witnessed-thigh-marker)
on an exclusive direct route with an observation grant
and a v2 observation image. The operator must independently establish the
reload and continuity. The runner checks bootstrap, bus and counters,
then captures without a preceding observation campaign. It never issues a
reload. In reviewed prose, bind `power_on_image` and, when selected,
`compare_defaults` to the exact argument arrays of strings. The runner
rechecks scope before each command.

The optional `--compare-defaults` takes the mask and nine profile tokens.
The runner supplies the current capture request number and checks the
returned mask against the words. A [partial match](../test/cli/power-on-image.golden)
is a valid comparison but fails the requested check with exit 1. A failed
capture suppresses comparison. The [fixture tests](../test/test_hil_fixture.py)
inject a short read at each pointer and verify counts on all six models.
[Serial replay](../test/test_hil_serial.py) uses a synthetic v2 image.

### Limits of the register fixture

The ordinary bus fixture treats an invalid frame, an unmapped pointer, a transfer outside `0x48–0x4B`,
or a data write to EEPROM_UL or a shadow as a test failure, even in a
scenario expecting a NACK. Data at pointer `0x07` requires an attached
offset-capable device. The transport suite deliberately submits forbidden
frames to test this distinction. It also checks the exact error code, message
and detail on invalid write-purpose encodings and malformed callback statuses.

`FakeTmp11xBus::allowRetainedTemperature` defaults off. Enabling it permits
only the receive callback for two bytes at a target with TEMP selected.
The trace has no TX bytes. The device holds its pointer across fixture
aliases. Both the combined-read and write callbacks keep their original
frame checks. Pointer retention in this fixture assumes continuity across
STOP. Stage 64 owns that measurement on hardware.

`FakeTmp11xBus::allowAlertResponse` separately enables a one-byte receive
at `0x0C`. Seed `activeAlertHigh` on each active threshold pin with its
direction. The lowest address wins. The fixture follows the timing
diagrams for this case and leaves CONFIG flags intact while releasing
only the winning alert-mode pin. A therm assertion can win again. Use
`TransferOutcome::alertByte` for explicitly scripted replies, including
foreign responders and DATA_READY routing. This keeps those cases separate
from the threshold model. The real flag outcome still needs a CONFIG read.

The lifecycle suite uses fixed-storage callbacks to count ordinary C++
allocations, bus transfers and clock reads through successful begin, configure,
recover and latest-read calls on every BOM selection. The register fake used
by other tests allocates its trace in the harness.

The fake accepts an application-selected model and a scenario's raw register
words. An outside writer can share the simulated chip through a separate bus
trace. This lets a test change volatile settings, report the interference to
the driver and inspect exactly which frames the driver sends during recovery.
Stored cells for POR/general-call reload come from a separate test image.
Only the separate `generalCall` callback accepts `00 06` with
`allowGeneralCall` explicitly enabled. Seed `generalCallImage` separately
on each part that reloads. Unseeded parts retain their words. The script
chooses the aggregate result independently. A proven pre-START refusal
leaves every image unchanged.
Addressed-reset cases supply their own outcomes.

For EEPROM fault tests, seed `generalCallImage` and use either
`armScratch(pointer)` or `armSession(locationMask)`. Both default to off.
Each bit in the session mask selects one register pointer. The fake checks
locked shutdown, CONFIG verification, renewed guard, exact unlock and
unlocked idle readback before programming. Scratch permits one locked
shadow write after an adjacent guard and rejects every write to `04`.
The ordinary transport tests keep both gates off.

The Wire, native IDF and shared-bus suites vary all 32 combinations of
the five independent adapter permissions. They check every pointer under
scratch and session permissions, every disallowed unlock and session
CONFIG value, ordinary denials, address and length checks,
disabled controllers and insufficient grants before dispatch. The routed
suite runs `writeEepromScratch` through the selected mux channel, including
capture of the previous scratch value on the next call. It also executes
the guarded unlock and seven location writes through that channel.

Advance the device explicitly with `advanceMs`. The default simulated
program lasts 7 ms and leaves live shadows unchanged until reload.
Set `reloadMs` for a visible startup interval. A zero interval loads
the seeded cells immediately. `failedWriteWord` selects a physical effect
on a transfer error. A pre-START refusal always leaves the part unchanged.
`cycles` counts accepted programs per pointer, including interrupted ones.
The application must still budget every possible program dispatch.

During programming, call `interruptPower` to choose the old, new or an
unknown word and the observed EUN state independently. For an unknown
word, supply a sample readback. The fake retains the corresponding bit
in `unknownCells` across reload. These are host scenarios. They establish
neither a silicon timing bound nor the outcome of an actual supply loss.

Tests choose the two conflicting TMP116 startup BUSY indications, possible
OFFSET writes during TMP117/TMP119 startup, and alternative READY or
alert-latch observations on shutdown entry. Therm HIGH follows hysteresis
while therm mode continues. The averaging stimuli use integral means. The
timing and flag fixtures leave physical TEMP byte coherence, the clear edge
on the bus, shutdown pin persistence and offset/comparator ordering open.
TMP116 block-end comparison is inferred. Grade rows describe the populated
BOM under the specified conditions. [Behavior vectors](registers/behavior-vectors.json),
[accuracy conditions](board-integration.md#guaranteed-accuracy).

## Arduino callback qualification

The [Wire tests](../test/test_arduino_wire.cpp) simulate elapsed time and
controller state. Physical timing remains open on both S2 and S3. Use
only a fixture and actions covered by the [owner grant](prompts/COMMON.md#blocked-tasks-and-the-final-verdict).
Keep fault injection off a live shared bus.

For each board, record the linked image digest, wiring, SCL setting,
task priorities and load. Capture SDA, SCL and the callback entry and
return boundaries on a common time base. Include instrument resolution
and any overhead from marking those boundaries. Compare the full elapsed
time with the actual grant passed to the callback, including on failure.

| Case | Evidence to retain |
|---|---|
| First and repeated register reads | One pointer, repeated START, two bytes, final NACK and STOP. Compare first-use setup with later calls. |
| Short budget or unsafe bus before dispatch | No sensor START and no new adapter attempts. A bus fault prevents later dispatch at either address. |
| Authorized volatile write | One complete pointer and MSB-first word. Record the original setting and verify restoration within the grant. |
| NACK, timeout or bus held after START | Record STOP or the last SDK recovery edge relative to return. Continue capturing after return to detect late pulses. Confirm that a retired adapter issues no further transfer. |

Any overrun or post-return controller activity fails that case. Save raw
traces and the corresponding session and `xfer` deltas. Separately justify
finite worst-case costs for the [timing allowances](reports/prompt_34.md#admission-and-remaining-qualification)
under the supported task and interrupt load. A measured maximum alone
cannot bound all schedules.

## Source consumer

CMake provides the `TMP11x` target with its public include directory and C++17
requirement. `TMP11X_BUILD_TESTS` defaults to `OFF`. With tests off, the library
uses a C++ compiler and CMake build tools. Python and Git package discovery can
be disabled without affecting the build. The example sets
`TMP11X_BUILD_TESTS=OFF` and accepts `TMP11X_SOURCE_DIR` to select a separate
library source tree. From the checkout root, configure the consumer separately.

```sh
cmake -S examples/native_consumer -B build/consumer -DCMAKE_BUILD_TYPE=Release -DCMAKE_DISABLE_FIND_PACKAGE_Python3=TRUE -DCMAKE_DISABLE_FIND_PACKAGE_Git=TRUE
cmake --build build/consumer --config Release --parallel
./build/consumer/tmp11x_native_consumer
```

On Windows with MinGW, add `-G "MinGW Makefiles"` and use the executable's
`.exe` suffix. With a multi-config generator, run the executable under
`build/consumer/Release/`. It checks the public register policy for TMP117
offset, inspects a new device's health and exercises the missing-bus-hook
path for every BOM selection. It then supplies callbacks and a floor clock
to the [measurement function](../examples/native_consumer/read_temperature.h).
It checks four profile writes, a stored −1 °C sample, and a fresh 25 °C
conversion after a simulated 1 s wait and 5 ms retry. It then verifies
the retained HIGH event and detaches. Success prints the
linked version after a header comparison.
`sync_api_cpp` runs that path with the register fixture, including the
returned word, Celsius value, acquisition kind and callback trace.
The paced case checks a 15.5 ms period rounded up to 16 ms, two 5 ms
waits across clock wrap, a deadline with insufficient transfer budget,
a late wake, a stalled clock and an address NACK without retry.
The [stage 33 verification plan](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_33.md#verification-plan)
includes the isolated source build, the expected stdout and a separate link
of that six-model fixture to the exported library.

## Hosted software checkpoint

Use the [CI history](https://github.com/janhavelka/TMP11x/actions/workflows/ci.yml)
to check a specific revision. The [S3 timing firmware](https://github.com/janhavelka/TMP11x/actions/runs/51346516306)
and [its receipt integration](https://github.com/janhavelka/TMP11x/actions/runs/51348481837)
passed all eight jobs. The [timing retest](hil/2026-12-23-likal-coils-u2-com3/timing.md)
identifies the exact images and runner used on COM3.

[CI for `b62529f`](https://github.com/janhavelka/TMP11x/actions/runs/51073050637)
passed all eight jobs. GCC 13 with fatal UBSan and Clang 18 each passed
the same 90 tests, seven selected by name and 83 in the remaining group.
The firmware jobs linked 13 Arduino and 17 native ESP-IDF images.
The package job checks the current archive on the host. Its S3 sketch
uses the pinned Git dependency. Repeat the [local consumer checks](#protected-consumers)
for the current-archive sketch, optional host peer and component pack.
See the [comparison set](feature-coverage.md#stage-75-comparison) and
[image inventory](accepted-images.json) before selecting firmware.

The [stage 61 checkpoint](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#phase-d-acceptance) exercised
83 tests in both Release and UBSan trap builds. To reproduce the trap
run with GCC, use a separate Release build directory and add
`-DCMAKE_CXX_FLAGS="-fsanitize=undefined -fsanitize-undefined-trap-on-error"`
at configure time. Build all targets before running CTest. Compare the
registered test names and results with the ordinary Release build.

The CI workflow runs on pushes, pull requests and manual dispatches. GCC 13
with fatal UBSan and Clang 18 each run the Release CTest suite. Seven named
CLI and runner tests run individually, followed by every other registered
test. The package job checks a PlatformIO archive with the same local consumer
checker, then builds the standalone S3 application from its pinned GitHub
dependency. Each step reports its own outcome. [CI workflow](../.github/workflows/ci.yml)

The Arduino and ESP-IDF jobs verify each unsigned BIN's appended SHA-256
alongside its embedded ELF digest, target and source revision. Each job logs
the source SHA and both file hashes. Each target's job retains its ELF, BIN and
map files for seven days. To repeat the native firmware job from the repository
root, activate ESP-IDF 5.5.5 and run `python scripts/ci_idf.py <target> <full-source-sha>`
with that environment's Python. Valid targets are `esp32s2`, `esp32s3` and
`esp32p4`. Before repeating the S3 job, preserve earlier evidence and
start with fresh `build/ci-idf/esp32s3-program` and
`build/ci-idf/esp32s3-program-reset` paths. The script refuses an
existing directory for either profile. The P4 paired profile fetches
the pinned TMP1x2 source.
Physical serial acquisition requires the separate fixture procedure above.

After pushing checkpoint inputs, use the following commands with the resulting
SHA and run ID. Confirm the run belongs to this workflow and its `headSha`
matches the pushed SHA. Inspect the terminal conclusion of every required job
and its steps, including the package acquisition and firmware image checks.

```sh
gh run list --workflow ci.yml --commit <full-source-sha>
gh run view <run-id> --json headSha,url,status,conclusion,jobs
```

If GitHub accepted the push without creating a run, dispatch `ci.yml` once
on the branch while it still points at the checkpoint SHA. A repair that
changes workflow inputs needs verification at its new SHA. Record the run
and job URLs before publishing the evidence commit.

## Public API reference

From a development checkout, run these checks with Doxygen on PATH.

```sh
python tools/check_doxygen.py
python tools/test_check_doxygen.py
```

The checker runs the version check and generates fresh HTML and XML in an
isolated directory under `build/`. It verifies the eight public headers and
the [observation](cli-observations.md) and [troubleshooting](troubleshooting.md)
guides. It checks the generated links, assets, public member anchors and
descriptions, including enum values. CI pins Doxygen 1.13.2.
Check the local version with `doxygen --version` and record it with
the results.

To keep a browsable copy, run `doxygen Doxyfile` at the repository root
with the `build/` directory present, then open `build/doxygen/html/index.html`.
The SDK-free source and installed consumers build with tests off.

## Version and package checks

From the checkout root, edit the `version` in `library.json` and run `sync`
to update the generated header, the top-level version in
`idf_component.yml` and the quoted `PROJECT_NUMBER` in `Doxyfile`. Keep the double-quoted IDF version on the first content
line. Use three decimal components in `X.Y.Z` form, each in the range 0
through 65535. Both check commands are read-only and exit nonzero on drift.

```sh
python scripts/generate_version.py sync
python scripts/generate_version.py check
python tools/check_version_sync.py
```

Run the native qualification with Python 3.10+, CMake and a C++17 toolchain.

```sh
python tools/check_package.py
python tools/test_check_package.py
```

The first command prepares a tar.gz from the manifest inclusion list and
checks its exact regular files and bytes against the core, native sample and
MIT notice in this checkout. It runs the six-model native application against
a copied source package and the extracted archive. It then installs the
static library, headers, license and CMake configuration, removes both
package sources and builds, moves the prefix and builds a new application
with `find_package`. CMake's code model identifies the actual compiled sources
and include directories. Two external clients also build against the
extracted sources and the moved prefix. Git and Python sentinels watch
the five builds and seven executions. The checker itself uses Python.
Use `--generator "MinGW Makefiles"` to select an explicit generator.

To check the archive produced by the managed PlatformIO installation,
pack and validate it from the same revision.

```powershell
New-Item -ItemType Directory -Force build/package | Out-Null
scripts/pio.cmd pkg pack . --output build/package/TMP11x.tar.gz
python tools/check_package.py --archive build/package/TMP11x.tar.gz
```

The archive contains the portable source and headers, build and package
metadata, MIT license, changelog, README and native consumer. The host suite
uses the development checkout. Firmware links, remote CI and physical fixtures have their own
[verification requirements](prompts/VERIFICATION.md).

### Protected consumers

Append `--work-dir ../_archive/TMP11x-consumer-run` to the archive check
for a fresh directory outside the checkout. The checker refuses to reuse
an existing directory. It keeps `moved prefix`, `installed-build`,
`installed-qualified` and the isolated clients for inspection. Without
that flag it uses temporary storage under `build/package`. Use the same
compiler and Release flags when comparing sizes.

| Application | Compatibility evidence |
| --- | --- |
| [Native example](../examples/native_consumer/main.cpp) | `package_consumers` runs `tmp11x_native_consumer` three times with optional hooks absent, for TMP116, TMP116N, TMP117, TMP117M, TMP117N and TMP119. `sync_api_cpp` checks its callback trace. `package_regressions` rejects unexpected files, sources or include paths. |
| [Public routes](../test/consumer/public_routes.cpp) | `package_consumers` runs `public_routes` twice on the same six models. Public headers alone support identity, observations, adoption, sampling, guards and cancellation. The deny callback must stay unused. Positive optional effects belong to the separate fake suites `scratch_cpp`, `programming_cpp`, `power_on_image_cpp`, `general_call_cpp` and `alert_response_cpp`. |
| [Two TMP117 routes](../test/consumer/shared_owner.cpp) | `package_consumers` runs `shared_owner` twice with copied example headers and no peer. Each channel has its own token, limit, sample, recovery and health. See `shared_bus_cpp`, `job_lifecycle_cpp`, `configuration_jobs_cpp`, `adoption_cpp` and `measurement_jobs_cpp` for deeper fault cases. |
| [Shared bus](../examples/shared_bus) | Run `tmp11x_shared_bus_consumer` with `TMP11X_USE_INSTALLED=ON` and `CMAKE_PREFIX_PATH` pointing at the moved prefix. Check `TMP11X_WITH_TMP1X2=OFF` first. With it ON and `BUILD_TESTING=ON`, also run `shared_bus_peer_cpp` in that separate build. Only the paired application needs the pinned peer. |
| [Arduino package](../examples/arduino_package) and native IDF [minimal](../examples/esp_idf/minimal), [basic](../examples/esp_idf/basic) and [P4](../examples/esp_idf/p4) | Keep the downloaded pin separate from the current archive. Check links and maps per target, `arduino_adapter_cpp` and `idf_adapter_cpp` for transport behavior, `doxygen_public` and `doxygen_regressions` for the installed interface. See [firmware sizes](firmware-cli-handoff.md#consumer-link-baseline). |

### Consumer build baseline

The stage 74 comparison uses core `0e912d82a03ceb4dc644b9557b4440ec4949247f`
and the revised native example. No core source or installed header changed.
The 51 source archive files are the following groups.

- At the root, `CMakeLists.txt`, `library.json`, `idf_component.yml`,
  `README.md`, `CHANGELOG.md` and `LICENSE`.
- In `examples/native_consumer`, `CMakeLists.txt`, `main.cpp` and `read_temperature.h`.
- In `include/TMP11x`, the headers CommandTable, Config, Configuration,
  Status, TMP11x, Temperature, Timing, Version and detail/OperationBudget.
- In `src`, both `.cpp` and `.h` for Acquisition, Apply, DeviceEvidence,
  Identity, LatestRead, OperationBudget, Operations, Programming,
  RegisterTransport and Reset. Also ModelDescriptor.h and the `.cpp` files
  AlertResponse, CommandTable, Config, Configuration, Diagnostics, GeneralCall,
  PowerOnImage, Scratch, TMP11x, Temperature, Timing and Version.

The Release install contains only the nine headers, `lib/libTMP11x.a`,
`lib/cmake/TMP11x/TMP11xConfig{,-release,Version}.cmake` and
`share/licenses/TMP11x/LICENSE` on MinGW. The exact-version import has
no interface link dependencies. `nm -Cu` on the library found only `round`
outside TMP11x. The package supplies no CLI, test header, SDK or peer.

The [reverse index](feature-coverage.md#public-operations-and-dispatch)
names the public operations. Compile `external/test/consumer/public_routes.cpp`
with `g++ -std=c++17 -O0 -fno-inline -I"<moved prefix>/include" -c`
and inspect the object with `nm -C`. It calls 71 device signatures under
66 names. `begin`, `adopt`, `startAdopt`, `resetUnverified` and
`programPowerOnDefaults` each have two overloads. Nine are inline
(`isBound`, `isInitialized`, `configTrust`, `desiredSettings`, `identityInfo`,
`getAlertStatus`, `operationActive`, `resultPending` and `invalidateRetainedPointer`).
The Release client's 80 external TMP11x references comprise the remaining
62 plus these 18 entries.

- `generalCallReset`, `verifyGeneralCallIdle`, `scanAlertResponses`.
- `version`, `isValidModel`, `getCapabilities`, `command::accessFor`,
  `validateSettings`, `encodeConfiguration`, `decodeConfiguration`,
  `compareExpectedRegister`, `getConversionTiming`, `temperature::encodeCelsius`.
- `RegisterObservation::{name,signedCounts}`, `EepromLockObservation::{busy,unlocked}`
  and `ConfigurationObservation::rawMode`.

Windows x64, CMake 4.0.1, MinGW Makefiles, GCC 15.1.0, Release
`-O3 -DNDEBUG`. GNU `size` 2.44 reports whole executable sections in bytes.
The diagnostic fixture also uses `-std=c++17 -Wall -Wextra -Wpedantic -Werror`
and includes its host simulator. Inspect imports with `objdump -p`.
Every row imports KERNEL32 and UCRT. The last column lists additional DLLs.

| Client | text | data | bss | Additional imports |
| --- | ---: | ---: | ---: | --- |
| Native at `0e912d8`, missing-hook path | 114772 | 308 | 464 | libstdc++-6 |
| Native, relocated | 115988 | 308 | 464 | libstdc++-6 |
| public_routes, relocated | 163792 | 372 | 3008 | None |
| shared_owner, relocated | 187796 | 372 | 3008 | libstdc++-6, libgcc_s_seh-1 |
| tmp11x_cli_fixture | 237648 | 372 | 3008 | libstdc++-6, libgcc_s_seh-1 |

## READY trace and restoration evidence

`cli_trace_cpp` exercises firmware-scheduled CONFIG reads through the shared
CLI on six simulated BOM selections. `hil_runner_fixture` pulls a complete
publication over the compiled fixture's byte stream and fits the simulated
15.5 ms period. It rejects conflicting copies of a poll, mixed clear masks,
impossible spacing and duration combinations, and inconsistent READY counts.
The 97th indication fills the final-read record after 96 brackets and ends
the capture with WORK_LIMIT. The result remains inconclusive.
`hil_runner_campaigns` checks the console and trace criteria,
count aliases, missed indications and schedule-quality limits. A 13.2 ms
per-conversion estimate gives different verdicts on TMP116 and TMP117.
The [wire contract](cli-protocol.md#firmware-timed-ready-trace) describes the
read-to-clear effects, session clock, window selection and page validation.
These suites are host-fixture evidence. See [December 21](hil/2026-12-21-likal-coils-u2-com3/README.md)
and [December 22](hil/2026-12-22-likal-coils-u2-com3/stress.md#timing-results)
for historical COM3 measurements. The [December 23 follow-up](hil/2026-12-23-likal-coils-u2-com3/timing.md)
qualified all 204 schedules. A valid schedule alone says nothing about
the number of missed READY indications. The 5 ms interval resolved
both tested profiles on all four images. Denser polling left some
runs without a unique in-budget fit.
The read-duration ceiling applies to every poll,
including poll zero. Only the period fit discards the first READY.
At CONV 0 and AVG 1 the fit also requires maximum separation plus two
clock quanta strictly below 9,750 µs. A 10 ms sweep can characterize
spacing, but cannot resolve that cadence under this rule.

Use the same model, address, bus, target, firmware revision, ELF digest,
request timeout and trace options in the dry run and the acquisition. This
example prints the primary closure plan offline. For a particular build add
its `--target`, `--firmware`, `--build` and `--timeout` to the dry run.

```text
python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --address 0x4B --bus-hz 400000 --trace-sweep guarded --trace-intervals-us 1000 --repeat 20 --trace-seed 69
```

| Selection | Profile and read effects | Required fixture classes |
| --- | --- | --- |
| `--campaign avg --avg-timing trace` | Measure CONV 0 at AVG 1, 8, 32 and 64. After AVG 64 release, obtain a new cleared-to-READY bracket before the guarded shutdown test. The result records cadence and abort verdicts separately. Each campaign restores its baseline. | `observe`, `trace`, exclusive `volatile-avg` or `volatile` |
| `--trace-sweep guarded` | Each qualification and repetition captures its own baseline, selects continuous AVG 1 / CONV 0, and verifies restoration. | `observe`, `trace`, exclusive `volatile-trace` or `volatile` |
| `--trace-sweep bind-only` | Verify continuous CONV 4 / AVG 8 and bound-only ownership before and after each capture. The 1 s profile includes standby. A resolved fit reports cycle cadence. | `observe`, `trace` |

For a sweep, `--trace-intervals-us` is a comma-separated list and
`--trace-exposure-us` is the minimum scheduled first-to-last start span per
cell. The runner rounds up to whole intervals. For guarded averaging, the
four intervals are in AVG order and the exposure scales with the block time.
The dry run's `trace_plan` includes the integer poll counts, MCU deadlines,
schedule and clock limits, window positions, period domains, missing-count
allowance, byte limits and seeded start offsets for every repetition.
Offsets are requested host waits. Actual conversion phase is unknown.

Include that exact JSON object as `trace_plan` in the reviewed prose
interpretation, or in a JSON original that explicitly grants the plan.
A reviewed interpretation also binds `repeat` for multiple repetitions
and `campaign` for guarded averaging. The selected image needs the trace
class, the corresponding live capability and a qualifying MCU clock.
Writing routes additionally require the image's `volatile-cycle` class.
Historical images without trace report NOT RUN before the port opens.

Each sweep interval has one preliminary schedule qualification followed by
the requested independent repetitions. Compare the number of completed,
qualified repetitions with the frozen plan. An incomplete repetition keeps
the cell unresolved unless a complete repetition fails the timing criterion.
The interpreter retains partial captures and checks the published transfer
deltas against independent counter reads. A sensor transport failure, identity
mismatch or contradictory counter or profile evidence blocks further writes,
including restoration. The manifest hashes the raw
serial transcript and per-capture evidence. For guarded averaging there is
one evidence file per campaign iteration. With `--archive-raw`, these files
stay in the acquisition directory.

`hil_runner_trace_sweep` runs the stock serial entry point over pipes using
a synthetic image receipt. To exercise the imported S3 IDF 400 kHz BIN,
run `python -B test/test_hil_trace_sweep.py <fixture-executable> --closure-bin <application.bin> TraceSweep.test_primary_closure`.
The runner checks the archived BIN and receipt. The host fixture emulates
the image's source and ELF identity, supplies the ADC stimulus and reports
its own linked library version. Use a fixture built from the current checkout.
The [stage 69 images](firmware-cli-handoff.md#stage-69-trace-images) themselves
link 0.1.0. The pipe test does not execute the ESP32-S3 binary.

Before a stock serial mutation, the runner looks for an open baseline for
the fixture, port or matching stable unit label in the acquisition directory
and the repository HIL archive. A label matches only if both records supply
it. Before changing both fixture and port, review unlabeled holds (including
COM18) against the physical unit. Direct segment commands do not accept a
unit label. Each new mutation campaign persists its baseline before dispatch
and records verified restoration beside the manifest. An interruption
retains the hold across output-directory changes. To resume an attributable
same-boot repair, the exclusive reviewed interpretation must name
`volatile-restore` and the exact `--restore-baseline SHA256`. The runner
checks the device, route, write counters and last verified state before
using the original trial's typed setters. The dry run lists the common
preflight commands through the snapshot's final `xfer`. The held state
determines any later setters. If a later run already restored
the unit, `--restore-witness SHA256` binds that published summary to fresh
readback on a boot with zero writes. Both paths require the complete
original profile to match before recording a close.
