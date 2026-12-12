# Stage 69 — Firmware-timed DATA_READY trace

**COMPLETE, 2026-12-13.** All 48 native tests and eight hosted jobs
passed on [`96c7b16`](#final-verification). All four S3 flash sets from
`47de01b` are archived. The [host rehearsal](#archive-import-and-host-rehearsal)
passed schedule qualification and 20 restored repetitions with the archived
400 kHz IDF application selected. Stage 70 owns physical timing.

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
  receipts remain usable for their original routes.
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
and raised `TraceUnavailable` for the guarded sweep.

The wrapper synchronized the four documentation paths at `ff27133` on
December 10 at 22:17:10 Prague time. Its parent `47de01b` is the firmware
revision. For each fixture profile, the matching S3 job log identifies the
linked application and ELF immediately before the flash-set digest. All four
BIN and ELF identities were absent from the 48-row inventory at that point.
The wrapper synchronized the application digest table at `c50c190` on
December 10 at 22:31:20 Prague time.
The December 10 download retry encountered a Windows socket denial on both
the GitHub API and the connector file host. A digest search of the checkout
and external run archive found neither ZIP nor any matching application BIN.

## Archive import and host rehearsal

The December 12 input was `aa36dd04897d32464409d2555742aff6835c1382`.
Git and the 08:19:25 Prague wrapper receipt confirmed `main` and
`origin/main` at the stage 54 closure. The push run for the **firmware**
revision `47de01bbf27e56115a9bc16c66d6ec6cc711f695` still reports eight
successful jobs. The S3 artifact IDs and GitHub ZIP digests match the
[firmware handoff](../firmware-cli-handoff.md#stage-69-trace-images).
The local inputs were extracted directories under `build/p69/ci-47de01b`.
Each retained source revision, ELF, BIN and manifest digest matched
the corresponding S3 job log.

With Python 3.12.10, `python -B tools/check_fixture_flash.py <dir> <backend> <profile> <firmware-sha>`
passed for Arduino and IDF, each at `address` and `bench`, before and after
copying to the handoff's durable archive. All 34 files matched byte for
byte. Each directory contained exactly its manifest and listed files.
The four archived applications passed the following import.

```text
python -B tools/check_firmware_image.py <app.bin> --cli --target esp32s3 --revision 47de01bbf27e56115a9bc16c66d6ec6cc711f695 --from-receipt <image-receipt.json> --record docs/accepted-images.json
```

Rows 1–48 equal `git show ff27133:docs/accepted-images.json`. Rows 49–52
match the four archived receipts, ELF and BIN hashes and CI profile definitions.
Inventory SHA-256 is `01470fec64a794d06d19480b5d8e7fd00a22c8b92a84859295843ed0650b783c`.
`accepted_image` admitted both sweep forms for each new BIN and rejected
24 substitutions of address, speed or source. All six
`python -B tools/test_check_firmware_image.py -q` tests passed.

The wrapper's MinGW Release fixture from the stage 54 acceptance build
at `f8a61ae` reports 1.0.0, matching this checkout. Only documentation
changed between that build and `aa36dd0`. The archived images and earlier
`build/p69/closure-fixture.exe` use 0.1.0. With the same emulated source
and ELF identity, `ExpectedTarget.check_version` accepted each host boot
with its own version and refused the other version.

```text
python -B test/test_hil_trace_sweep.py build/agent-loop/local-verification/host/tmp11x_cli_fixture.exe --closure-bin <archive-root>/IDF/bench/tmp11x_observation.bin --evidence-dir <rehearsal-root> TraceSweep.test_primary_closure
```

The stock runner checked the archived 400 kHz IDF application and the
pending inventory. Only the compiled host fixture ran, over pipes.
The reviewed plan used seed 69, TMP117 at `0x4B`, AVG 1, CONV 000,
1 ms slots and a 798 ms deadline. Schedule qualification and **20/20**
repetitions passed. Across 21 distinct trace requests, each captured
789 polls with zero skipped slots and 50–51 usable brackets. Each fit
contained the 15.5 ms stimulus. Published and independent counters agreed
on 16,569 CONFIG reads and zero capture data writes. Each trial restored
its own hardware baseline and returned to bound-only state.

The rehearsal root is
`C:\Users\Honza\agent-loop-logs\TMP11x\rehearsals\20261212-082704-47de01b`.
Below `test_primary_closure`, both `raw` and `review/docs/hil` contain
`2026-12-12-host-rehearsal/072910-3b98171786f6`. The review manifest
SHA-256 is `2c0e193b278be4e9282a4a0f7652a163fb67d022822edb533d443fbc6c9adeef`.
Rechecking all 23 review hashes and 22 external files passed. The review
directory holds the VERIFIED disposition. The acquisition retains the
transcript and all 21 traces.

`python -B scripts/check_references.py` verified 14 pinned PDFs.
`python -B scripts/check_promptset.py` passed for 70 stages and
`git diff --check HEAD` passed for this import.
`scripts/pio.cmd --version` reported managed Core 6.2.0. Read-only TMP1x2
at `0d5b1ab` was clean with no change to the cited CLI since `8823c98`.

## Independent review

The eight paths in `commit_20261212-082704.json` match the diff from
`aa36dd0` to `94eae959d8346ff883f9e986661e191eb630b832`, the phase c input.
The wrapper recorded the import at 08:34:54 Prague time on December 12
and verified upstream equality at 08:34:58. The inventory blob is
`df141ee798c9a7a3f444717778599832838fb72d`. Repeating the four archive
checks above confirmed the manifest digests, the 48 unchanged rows and
the four exact receipt matches. CI run 48647021973 covers the firmware
at `47de01b`. This review changed host code, tests and documentation only.

Two independent read-only reviews covered the changes from `3ed40c1`
through `ae09b58` and `47de01b` and the resulting implementation at
`94eae95`. One examined scheduling, destructive CONFIG reads, publication
and both owner loops. The other examined inference, admission, restoration
and evidence. Rechecking the pinned timing tables above and flag clearing
on TMP116 p. 13, TMP117 p. 14 and TMP119 p. 16 confirmed the assumptions.

- Both reviews found that only the final poll had to match the slot count.
  Moving poll 2 to 1999 µs in a copy of the archived qualification and
  adjusting the spacing bounds gave PASS despite two polls sharing slot 1.
  The decoder now checks every known poll, including READY predecessors.
  Cumulative missed slots must stay nonnegative, never decrease and never
  exceed the published count. Replay rejected the altered trace and retained
  PASS for all 21 unchanged captures.
- A short second CONFIG transfer in the guarded sweep previously allowed
  restoration and returned exit 3. Transport errors and identity mismatches
  now break continuity even with matching counters. The fixture returned
  exit 2, retained the partial publication and possible flag consumption,
  skipped further sensor access and left restoration OPEN with no restore steps.
- The six-model CLI test now bootstraps while holding a result, retrieves
  its last page again and checks that a new boot rejects the old session
  and has no result for its token. The [campaign guide](../testing.md)
  now describes the per-model limits and the AVG 64 resume decision.

Focused checks passed on the edited tree with Python 3.12.10 and the
existing `build/agent-loop/local-verification/host/tmp11x_cli_fixture.exe`
as `<fixture>`. The archived IDF application remained a selection input.

| Check | Result |
| --- | --- |
| MinGW GCC 15.1.0, first trace compile command above with output `build/p69/review-trace.exe`, then run that executable | Six models passed |
| `test/test_hil_fixture.py` function `trace_trial(<fixture>, "1.0.0")` via Python asyncio | Complete, damaged and short captures passed |
| `python -B test/test_hil_trace_sweep.py <fixture> -q` and `python -B test/test_hil_campaigns.py <fixture> -q` | 7 sweep and 36 campaign tests passed |
| Repeat the archived IDF `--closure-bin` command above using temporary evidence | Qualification and 20 restored repetitions passed |
| `python -B tools/test_check_firmware_image.py -q`, `python -B scripts/check_references.py`, `scripts/pio.cmd --version` | 6 tests, 14 pinned PDFs and managed Core 6.2.0 |

## Phase d acceptance

The subject and ten paths in `commit_20261212-084204.json` match the diff
from `94eae95` to `42a353e23bcac2baccd0304db020d316d5571f04`. The wrapper
committed at 08:51:39 Prague time on December 12 and verified upstream
equality at 08:51:42. Both refs still matched at entry. The December 13
receipt `local-checks/20261213-001204-acceptance-30672/receipt.json`
records clean source and matching fingerprints at `42a353e`. Git whitespace,
MinGW Release configure and build, and all 48 native tests passed with
CMake 4.0.1 and GCC 15.1.0 in `build/agent-loop/local-verification/host`.
All eight jobs passed in [CI for that revision](https://github.com/janhavelka/TMP11x/actions/runs/48949185671).

The separate [firmware CI run](https://github.com/janhavelka/TMP11x/actions/runs/48647021973)
at `47de01b` still reports eight successful jobs. Both S3 artifact IDs
and ZIP digests match the handoff. Repeating the four `check_fixture_flash.py`
checks verified the archived manifests and their contents. The 34 files
account for all four sets. Inventory rows 49–52 match the receipts exactly
and rows 1–48 remain unchanged.

Two fresh read-only reviews covered the final diff. The restoration review
found no blocker. Both guarded routes stop on lost continuity and leave
the durable hold open. The timing review found that the decoder accepted
contradictory late-start counts. On a copy of the archived qualification,
setting `late_starts=789` despite on-time polls still yielded PASS. So did
moving poll 2 to 2001–2114 µs, allowing 999–1001 µs spacing and 1114 µs
separation, and keeping the count at zero.

The [decoder](../../tools/hil_tmp11x_trace_pages.py) now counts each known
poll once across overlapping records. Unpublished polls bound the possible
additional late starts. Zero late starts require whole-slot spacing, and
constant whole-slot spacing preserves the initial offset. The checks reject
contradictions before fitting a period. A late start by itself remains valid.

Focused checks on the edit over `42a353e` used Python 3.12.10 and the
wrapper's existing fixture in the host directory above.

- `test/test_hil_fixture.py` function `trace_trial(<fixture>, "1.0.0")`
  via asyncio failed before the fix on a false zero and passed afterwards.
  The regression accepts a visible late poll with or without an additional
  late poll outside the published windows and brackets.
- Offline `decode_trace` and `estimate_trace` replay passed all 21 unchanged
  captures and rejected both contradictions. The decoder also accepted
  102 synthetic schedules with on-time, uniformly late and mixed starts.
- Repeating the archived IDF `--closure-bin` command above with temporary
  evidence passed qualification and 20 restored repetitions over pipes.
- `python -B scripts/check_references.py` verified 14 PDFs.
  `scripts/pio.cmd --version` reported managed Core 6.2.0.
  `python -B scripts/check_promptset.py` and `git diff --check HEAD` passed.

### Final verification

The subject and five paths in `commit_20261213-001204.json` match the
correction from `42a353e` to `96c7b16d19ed5d4d2b7bc48e8d123050c1f97d3a`.
The wrapper committed at 00:20:57 Prague time on December 13 and verified
`main` and `origin/main` at that SHA at 00:21:01. The closure edits cover
documentation only.

Receipt `local-checks/20261213-002103-acceptance-30848/receipt.json`
records clean source, matching fingerprints and four zero exits at
`96c7b16`. With `H=build/agent-loop/local-verification/host`, the wrapper
ran the following checks using CMake 4.0.1 and MinGW GCC 15.1.0.

```text
git diff --check HEAD
cmake -S . -B <H> -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON
cmake --build <H> --config Release --parallel 4
ctest --test-dir <H> -C Release -j 4 --output-on-failure --no-tests=error
```

All 48 tests passed, including `cli_trace_cpp`, `hil_runner_fixture`,
`hil_runner_campaigns`, `hil_runner_trace_sweep` and the firmware image
regressions. [Push CI 49039601215](https://github.com/janhavelka/TMP11x/actions/runs/49039601215)
passed all eight jobs at the same SHA. These covered GCC 13, Clang 18,
PlatformIO 6.2.0 S2, S3 and package builds, and ESP-IDF 5.5.5 S2, S3 and P4.

Two independent reviewers checked the corrected counter logic against
the firmware scheduler and the regression against CTest registration and
the acceptance log. Neither found a blocker. Replaying all 21 hash-checked
archived captures on this revision returned PASS. The decoder rejected
both contradictory counts above and accepted the shifted poll with either
one or two reported late starts.

All four archived flash sets passed `check_fixture_flash.py` again. The
48 historical rows and four imported receipts matched. The stock
`--closure-bin` command above passed qualification and 20 restored
repetitions using the accepted host fixture over pipes. Python 3.12.10
verified all 14 pinned PDFs and the 70-stage promptset. The managed
PlatformIO launcher reported Core 6.2.0. The closure diff passed
`git diff --check HEAD`.

Stage 70 can consume `ready-trace` through the [shared CLI](../../examples/common/CliTrace.cpp),
[stock runner](../../tools/hil_tmp11x_runner.py), [period estimator](../../tools/hil_tmp11x_trace.py)
and [archived images](../firmware-cli-handoff.md#stage-69-trace-images).
The image build remains `47de01b` and the inventory import remains
`94eae95`. No physical port opened. The stage 41 inconclusive timing
results stand. COM18 run `093250` remains held pending authorized live
verification of witness `093959`.
