# Stage 67 — Stage 41 runner campaigns and stage 66 runner gaps

## Delivery

Input was `3aa7883690d6` on `main`, equal to `origin/main`. The owner granted volatile writes on the COM3 board on 2026-12-08, which makes stage 67 the next step before stage 41's physical campaigns. Stage 66's runner, the stage 40 transcripts and the 2026-12-07 READY soak records supplied the protocol, counters and timing evidence. [Stage 66 report](prompt_66.md) · [Soak record](../hil/2026-12-07-likal-coils-u2-com3/README.md)

| Work item | Delivered |
| --- | --- |
| Trial engine | `tools/hil_tmp11x_trial.py` generalizes the cycle trial: persisted baseline before the first write, guard before each typed command, write attribution against counters, readback, scope-limited restoration in a fixed order and an independent restoration verdict. The cycle trial now runs on it unchanged in behavior. |
| Campaigns | `tools/hil_tmp11x_campaigns.py`: `mode` (shutdown, managed one-shots, MOD readback after each), `avg` (bracketed conversion-time bounds at AVG 1/8/32/64 and a mid-block shutdown abort), `limits` (alert latch, acknowledgement and re-arm, LOW latch, therm hold and release), `offset` (preimage capture, managed step, exact typed restore), `recover` (bus-silent invalidate, recover). |
| Finite soaks | Read-only TEMP watch and managed one-shot soak in counter windows, with the interval kept across windows and checked on device ticks. |
| Serial runner | `--campaign`, `--soak-watch`, `--soak-oneshot`, `--soak-interval-ms`, `--soak-window`; grant classes `volatile`, `volatile-<campaign>`, `volatile-soak`; reviewed-interpretation fields `campaign`, `soak_watch`, `soak_oneshot`, `soak_interval_ms`, `soak_window`; per-campaign baselines in the archive; a verdict reducer (FAIL, BLOCKED, INCONCLUSIVE, PASS). |
| Polling verdicts | PASS, INCONCLUSIVE or NOT RUN with separate `config_clear`, `temp_clear` and `ready_spacing` verdicts; each clear experiment needs a 1.25-cycle wait margin in device ticks. |
| Host fixture | `--stimulus-period-us` with the matching CONV code; the virtual clock includes time spent in blocking operations, and idle turns service the owner loop. |
| Regressions | Live bus-rate mismatch at admission; grant change between observation and polling. |
| CI | A `bench` link variant (400 kHz, `0x4B`) for both S2 and S3 so later sources can be admitted at the owner's main rate, and the receipts of the current workflow imported into the inventory. |
| Documentation | [Testing](../testing.md#stage-41-volatile-campaigns-and-finite-soaks), the [stage 41 recipe](../prompts/41_hil-volatile-soak.md), the mixed-grant rule. |

Protocol-v1 images carry every volatile setter route under the `volatile-cycle` route class, because all v1 CLI images share `examples/common/CliOperations.cpp`. Each mutating selection requires that class. Stage 61 owns per-profile route classes.

## Independent review

The openai-auditor (`gpt-6.2-astra`, complex depth, audit `aud-20261208-121209-bf082f`) reviewed the uncommitted change against stages 67, 41 and COMMON. It reported 17 findings. Each was checked against the code; fixes were verified by the tests below.

| Finding | Assessment and action |
| --- | --- |
| F1 one guard for a multi-window one-shot soak (critical) | Agreed. Every one-shot window is guarded (scope, boot, bus, identity, counters), checks the admission target and schedules at most 60 shots. Shots require a trial. |
| F2 failed window can adopt unexplained writes | Agreed. Unexplained writes, a route change or a sensor transport status raise continuity loss, which forbids restoration writes. A read-only soak compares its start counters with the previous checkpoint. |
| F3 invalidate not tracked or proved bus-silent | Agreed. Invalidate counts as a mutation, is bracketed by counters that must not change, and restoration recovers first if owned state was cleared. |
| F4 shot attempt treated as completed | Agreed. A shot needs a fresh sample and exactly two attributed writes; MOD=11 is accepted only after such a completed shot. |
| F5 coarse grant and image classes, unbound cadence | Partly agreed. Per-campaign grant classes and cadence binding were added. The v1 image class is kept, as explained above. |
| F6 mixed prose and unknown keys | Partly agreed. Stage 66 deliberately keeps non-scope `=` text as reviewed prose. The documentation now states the rule precisely. |
| F7 directory durability of the baseline | Recorded as a limitation in [testing](../testing.md#stage-41-volatile-campaigns-and-finite-soaks); the file is synced before the first write. |
| F8 restoration verified only at the end | Agreed. The restored offset word is read back before management is released, and a failed restoration records the remaining state when a read is safe. A test covers genuinely inverted alert limits. |
| F9 soak interval across windows | Agreed. The host waits one interval between windows; device ticks must keep every sample at least one interval apart. |
| F10 averaging and abort timing | Agreed. Conversion time is bounded from READY polls and the reads before them; a stale first READY is discarded; the abort lands half a block after READY with a ticked bracket, and the first block after resume must be a full one. Unresolved bounds are INCONCLUSIVE. |
| F11 alert checks | Agreed. A block ending between two reads is skipped; a therm HIGH cleared by the limit write leaves hold and release INCONCLUSIVE; a nonzero offset makes the campaign NOT RUN. |
| F12 offset step at the range limit | Agreed. The step reverses at the top and needs TEMP headroom. |
| F13 MOD in shot, ALERT pin, power loss | Not implementable without CLI or fixture capability. They stay NOT RUN with conditional reasons. |
| F14 polling margin and per-experiment verdicts | Agreed and implemented. |
| F15 verdicts | Agreed. A reducer keeps BLOCKED and INCONCLUSIVE apart from FAIL; the READY soak needs a polling PASS; restoration is aggregated on exceptional exits too. |
| F16 fixture owner service | Agreed. One owner turn always runs; extra idle turns apply only to the virtual clock. |
| F17 completeness | Addressed by this report, the recipe, added failure tests and the pending receipt import below. |

## Verification

Windows 11, Python 3.12.10, GCC 15.1.0 (MinGW), CMake Release build in `build/host`.

| Command | Result |
| --- | --- |
| `cmake --build build/host --config Release --parallel`, then `cmake -E chdir build/host ctest -C Release --output-on-failure --no-tests=error -j 4` | **46/46 passed**, including the new `hil_runner_campaigns`. |
| `python -B test/test_hil_campaigns.py <fixture>` | 16 tests: each campaign with restoration, both soaks, the interval across single-sample windows, an unattributed write and a withdrawn grant inside a one-shot soak, failed invalidate checks, inverted limits, offset refusals and partial restore, continuity loss, and polling verdicts for a 15.5 ms cycle and a conversion between consecutive CONFIG reads. |
| `python -B test/test_hil_serial.py` | 25 tests, including grant classes, cadence binding, image route checks, verdicts, the bus-rate and grant-change regressions, and baseline archiving. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_trial.py <fixture>`, `python -B test/test_hil_fixture.py <fixture>` | 43 tests, 6 trial tests and the fixture suite passed. |
| `python -B scripts/check_promptset.py`, `git diff --check` | Passed. |

Remote CI was not dispatched deliberately (COMMON). The automatic push run 48059959365 on `35af3ec` passed all eight jobs, including the new `bench` links. Its ten CLI receipts (six Arduino, four IDF) matched the build definitions and were imported with `tools/check_firmware_image.py --from-receipt`, which rechecked each ELF, BIN, map and source stamp. The inventory now holds 41 images. [Hosted images at 35af3ec](../firmware-cli-handoff.md#hosted-images-at-35af3ec)

## Acceptance

**COMPLETE** at `35af3ec` plus the receipt import. Remaining rows without a route stay NOT RUN: MOD during a shot, the ALERT pin route, power loss and reconnect. Stage 41 runs the campaigns on hardware.
