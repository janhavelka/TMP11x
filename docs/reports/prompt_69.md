# Stage 69 — Firmware-timed DATA_READY trace

**PARTIAL, phase b, 2026-12-10.** The firmware, page reader and period fit
run together on the deterministic fixture. The physical runner selections,
stage 70 rehearsal and qualified images remain open.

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

## Remaining phase b work

1. Connect the validated page reader and estimator to the stock guarded
   averaging campaign and both sweep forms. Bind target, image classes,
   live capability, clock, profile, interval, exposure, repetitions, phase,
   deadline, poll and byte budgets to the reviewed interpretation and
   dry-run plan. Keep raw evidence and hashes. Refuse before mutation on
   disagreement and retain partial captures without console fallback.
2. Release the AVG 64 trace, then obtain a fresh cleared-to-READY bracket
   for the abort anchor. Widen the phase by its uncertainty before assigning
   an abort verdict. Rehearse stage 70's primary closure through the stock
   entry point, including repeated independent trials and restoration.
3. Qualify 0x4B S3 Arduino and IDF images at 100 and 400 kHz. Preserve each
   application with its matching bootloader, partition arrangement and
   digests. Verify exact-commit CI, import receipts and record the durable
   location and distinct built/import revisions. Phase c reviews the
   integrated artifacts, followed by phase d acceptance. Physical timing
   belongs to stage 70.
