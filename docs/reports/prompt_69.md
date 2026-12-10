# Stage 69 — Firmware-timed DATA_READY trace

**PARTIAL, phase b, 2026-12-10.** The stock runner completed the 20-repetition
primary rehearsal over pipes with a synthetic S3 IDF receipt. CI qualified
all four S3 flash sets at `47de01b`. The durable archive, inventory import
and rehearsal with the imported IDF application remain open.

## Inputs and source audit

The wrapper committed the three stage 56 evidence paths requested by
`commit_20261210-205703.json` and verified `main` against `origin/main` at
21:03:13 Prague time. The stage 69 input revision is
`3ed40c1bfd01e8d59e550531dfae0f7ffb0a46d8`. Stages 38 and 67 are COMPLETE.
The shared CLI and host fixture supply `cli-complete`. The stage 39 runner,
stage 43 workflow, stage 66 inventory and stage 67 campaigns supply
`hil-runner`, `ci-record`, `hil-runner-images` and `hil-runner-campaigns`.
All 48 rows in the input inventory have the observe and volatile-cycle
classes. The [firmware handoff](../firmware-cli-handoff.md) identifies the builds.

The stage 41 COM3 record reports 20 inconclusive IDF AVG 1 repetitions.
Console round trips left too few READYs preceded by a cleared poll. COM18
has a separate history and an unverified exact part. The stage 69 fixture
supplies its own stimulus and can deliberately lose a set during a CONFIG
read. TI leaves that coincident edge unspecified. The cited TI E2E excerpts
remain unverified. [Stage 41](prompt_41.md) ·
[COM3](../hil/2026-12-10-likal-coils-u2-com3/README.md) ·
[COM18](../hil/2026-12-10-likal-coils-com18/README.md) · [Silicon notes](../prompts/SILICON.md)

| Pinned TI document | Timing entry, minimum / typical / maximum |
| --- | --- |
| TMP116 SBOS740A p. 5 | 13.5 / 15.5 / 17 ms active time for one conversion. Figure 13 plots temperature and supply dependence. |
| TMP117 SNOSD82D p. 6 | 13 / 15.5 / 17.5 ms in one-shot mode. Figure 6-11 plots temperature and supply dependence. |
| TMP119 SNIS236 p. 7 | 13 / 15.5 / 17.5 ms without internal averages. |

CONV 000 in continuous mode has no standby. Multiplying the model's limits
by AVG derives the campaign's block-cadence criterion. It is not a TI
conformance test. The 1 s profile includes standby, so its READY spacing
can measure cycle cadence only. Temperature, supply and physical clock
calibration remain fixture evidence. [Pinned sources](../reference/manifest.json)

The clean read-only TMP1x2 checkout at `8823c989bb967d13e0b76ae9a7519e316c2704d6`
has finite owner-driven watches and hardware-command exclusion in
`examples/common/Tmp1x2Cli.cpp`. TMP11x extends its own v1 processor and
diagnostic CONFIG path. The sibling's streamed watch records do not provide
immutable timed brackets.

## Delivered in phase b

- Both firmware backends supply a microsecond clock. The IDF timer wakes the
  serialized console owner between RTOS ticks. All capture I/O goes through
  `readRegister(config)`. Admission, stop, paging and release are bus-silent.
  The result holds up to 96 READY brackets and 32 elapsed-time window reads.
  One physical result survives a short transfer, deadline or evidence overflow.
  Each capture includes scoped transfer counters. [Wire contract](../cli-protocol.md#firmware-timed-ready-trace)
- The Python page reader checks the boot, token, identity, record and page
  indices, overlapping observations and window publication. The period fit
  projects each admissible integer count assignment onto an exact rational
  interval for a constant block period. It reports count ambiguity, exhausted
  search, empty fits, schedule limitations and partial captures separately.
  A strict separation bound uses the declared minimum period and clock
  uncertainty. A coincident loss can still occur. Both the trace and the
  console estimator use one model-to-criterion function. Only the console
  method applies the cleared-poll rule.
- New image receipts require the trace command and schedule markers in the
  verified binary. Import and selection check consistency. Historical
  receipts remain usable for their original routes. No trace receipt has
  been imported.
- Serial mutations check the persistent preimage before opening the port
  and again after obtaining it. The stock runner can restore an attributable
  interrupted setter or reverify an explicitly identified, previously
  published restoration. The archive scan found no open COM3 preimage.
  COM18 run `093250-bef95f806322` remains held. Offline comparison identified
  `093959-abe0d7eaf616` as a candidate witness. A future authorized live
  readback is required to close it. [Restoration procedure](../testing.md#ready-trace-and-restoration-evidence)

## Checked working tree

| Focused command or check | Result |
| --- | --- |
| MinGW GCC 15.1.0, `g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude -Iexamples/common test/cli/<name>.cpp test/support/FakeTmp11xDevice.cpp examples/common/*.cpp build/host/libTMP11x.a -o build/p69/<name>.exe` for trace, operations, parser and fixture | Linked all four with the existing portable core. Trace, operations and parser executables passed. |
| `python -B test/cli/test_golden.py build/p69/fixture.exe` and `python -B test/test_hil_fixture.py build/p69/fixture.exe` | Passed. The compiled byte path published a 690-poll trace, 32 window reads and at least 41 usable brackets around a known 15.5 ms period. The C++ suite exercises all six models, stalled TX, known onset and coincident loss, wrap, cutoff, overlong/short reads, BUSY, stop races, overflow, replay and wide fields. |
| `python -B test/test_hil_campaigns.py build/p69/fixture.exe -q`; `python -B test/test_hil_trial.py build/p69/fixture.exe -q` | 30 campaign and 8 trial tests passed. A 13.2 ms period passes on TMP117/M/N and TMP119 and fails on TMP116/N under both methods. |
| `python -B test/test_hil_serial.py -q`, `python -B test/test_hil_runner.py -q`, `python -B tools/test_check_firmware_image.py -q` | 33 serial, 43 runner and 4 firmware-receipt tests passed. |
| ESP-IDF 5.5.5 S3 compile profile from `build/p40/basic-esp32s3-4b/compile_commands.json` | Xtensa G++ passed `-fsyntax-only` for the basic owner and all four shared CLI translation units. Logs in `build/p69/*.idf.log`. |
| `python -B scripts/check_references.py`, `scripts/pio.cmd --version` | All 14 pinned PDF hashes matched. The managed PlatformIO installation reported Core 6.2.0. |
| `python -B scripts/check_promptset.py`, scoped `git diff --check` and relative document-link checks | Passed for all 70 stages and the edited documents. |

The wrapper owns the full native build and test receipt for this edit
checkpoint. The unrelated `idf_component.yml` edit and its `.orig` remain
outside the request. This stage opened no physical port.

## Stock runner and image build checkpoint

The 33 paths in the previous commit request match the diff from
`3ed40c1` to `ae09b58e91c29fd879fc4820d9ae58484ad33b4b`. The wrapper
tested the pending changes on the parent (47/47 native, receipt
`20261210-212937-native-54476`), committed them at 21:30:35 Prague time
and verified upstream equality at 21:30:38. This continuation uses
`ae09b58` as its input.

The guarded avg campaign and both sweep forms use the same capture
executor and exact fit. The full dry-run plan binds the capture count,
forecast exposure, poll and byte budgets, model, image, bus, caps,
clock limit and seeded starting offsets. Guarded sweeps use a distinct
baseline for the qualification and each subsequent repetition. The
bind-only path checks the continuous 1 s / AVG 8 profile and zero writes.
Hashed evidence preserves the immutable publication, independent transfer
counters and restoration readback for each repetition. [Operator commands](../testing.md#ready-trace-and-restoration-evidence)

The primary rehearsal used the stock serial entry point, 0x4B, 400 kHz,
a synthetic S3 IDF receipt and the compiled fixture's ideal 15.5 ms
stimulus. The plan froze 1 ms slots, 789 polls per capture, a 798 ms
deadline, 750–1250 µs allowed spacing, zero skipped slots and a 10 µs
maximum clock quantum. One schedule qualification and all 20 independent
repetitions passed, with 50–51 usable brackets per capture, 16,569
CONFIG polls, zero capture data writes and 21 verified restorations.
The acquisition and hashed review copy are under
`C:\Users\Honza\agent-loop-logs\TMP11x\rehearsals\20261210-214203-final\test_primary_closure`,
run `205900-f5214679471d`. Manifest SHA-256
`af29b7dd500d0a306dcc10bff82333324eb12cf5a0be166a211a9f1fa1fc4150`.
The fixture emulates the boot announcement. No physical port opened.

A read-only reviewer identified three failure paths. A structured
`trace_plan` field could pass the prose detector. A contradictory
transfer delta could reach a restoring setter. A delayed or destructive
resume readback could make a later READY look like a fresh first block.
The runner now rejects the mixed grant, retains the contradictory
publication and holds further writes, and reports unresolved resume
timing when a missed first indication remains feasible. An unwritten
trial closes through read-only verification.

The faster fixture owner exposed a race in the cancellation regression.
The host sometimes sent `stop` after the final poll. The cancellation
stimulus now queues both timestamped commands in one pipe write and
verifies both terminals. The six-model CLI suite separately covers stop
after completion.

| Focused working-tree check | Result |
| --- | --- |
| MinGW GCC 15.1.0, `g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude -Iexamples/common test/cli/fixture.cpp test/support/FakeTmp11xDevice.cpp examples/common/*.cpp build/host/libTMP11x.a -o build/p69/closure-fixture.exe` | Linked the deterministic 0x4B / 400 kHz profile and ordinary fixture. |
| `python -B test/test_hil_trace_sweep.py build/p69/closure-fixture.exe` with `--evidence-dir` pointing to the rehearsal archive | Six tests passed, including guarded and bind-only sweeps, guarded AVG 1/8/32/64 with independent abort, incomplete repetitions, receipt and grant refusals, and an open restoration hold. |
| `python -B test/test_hil_campaigns.py build/p69/closure-fixture.exe -q`, `python -B test/test_hil_fixture.py build/p69/closure-fixture.exe`, `python -B test/test_hil_trial.py build/p69/closure-fixture.exe -q` | 36 campaign cases, six-model fixture suite and 8 trial cases passed. |
| `python -B test/test_hil_serial.py -q`, `python -B test/test_hil_runner.py -q`, `python -B test/cli/test_golden.py build/p69/closure-fixture.exe` | 34 serial cases, 43 runner cases and golden transcripts passed. |
| `python -B tools/test_check_firmware_image.py -q` | Six checks passed, including altered bootloader, partition, app, map, manifest and boot metadata. |
| ESP-IDF 5.5.5, S3 single-address build, 100/400 kHz | Local links passed with the 4 MiB layout. Logs in `build/p69/idf-fixture-link-retry.log` and `build/p69/idf-fixture-bench.log`. |
| `scripts/pio.cmd --version`; S3 fixture environment | Managed Core 6.2.0 resolved the configuration. The local Arduino link was blocked by sandbox access to `C:\pio\platforms.lock`. |
| `python -B scripts/check_references.py`, `python -B scripts/check_promptset.py` | 14 pinned PDF hashes and the 70-stage promptset passed. |

## Exact-commit CI and archive status

The wrapper tested the pending source over `ae09b58` (48/48,
receipt `20261210-220229-native-45708`). All 32 requested paths matched
the resulting commit `47de01bbf27e56115a9bc16c66d6ec6cc711f695`.
The wrapper committed at 22:03:34 Prague time and verified upstream equality
at 22:03:38. The push workflow passed all eight jobs. GCC 13 and Clang 18
each passed seven individually selected suites and the remaining 41 tests.
PlatformIO passed S2, S3 and package jobs. ESP-IDF 5.5.5 passed S2, S3 and
P4 jobs. [CI run 48647021973](https://github.com/janhavelka/TMP11x/actions/runs/48647021973)

Both S3 jobs checked the direct `0x4B` flash sets at 100 and 400 kHz.
The firmware handoff records the four job-reported manifest digests,
two artifact IDs and ZIP hashes. The GitHub connector retrieved both ZIPs
as file references. The PC sandbox denied outbound connections to GitHub
and to the connector's file hosts. The workspace and fixture archive had no
local copies of those manifests. [Firmware handoff](../firmware-cli-handoff.md#stage-69-trace-images)

`python -B tools/test_check_firmware_image.py -q` passed all six checks.
The inventory validator read 48 historical rows. The image selector
accepted the archived IDF `d104df5` 400 kHz application for observation
and raised `TraceUnavailable` for the guarded sweep. The pipe rehearsal
with the hosted stage 69 application awaits receipt import.

The wrapper synchronized the four documentation paths at `ff27133` on
December 10 at 22:17:10 Prague time. Its parent `47de01b` is the firmware
revision. For each fixture profile, the matching S3 job log identifies the
linked application and ELF immediately before the flash-set digest. All four
BIN and ELF identities are absent from the 48-row inventory, which matches
the inventory at the firmware revision. The firmware handoff now pairs each
application digest with its manifest for checking the eventual import.
The December 10 download retry encountered a Windows socket denial on both
the GitHub API and the connector file host. A digest search of the checkout
and external run archive found neither ZIP nor any matching application BIN.

## Remaining phase b work

Retrieve the two ZIPs from run 48647021973 into the workspace. Check the
four extracted profiles, copy them into the named archive and repeat the
flash-set checks there against the recorded CI hashes. Import the four
receipts, then run `TraceSweep.test_primary_closure` with `--closure-bin`
pointing to the retained 400 kHz IDF application. Record the archive,
rehearsal and resulting import commit before handing off phase c for
independent integrated review. Stage 70 owns physical timing.
