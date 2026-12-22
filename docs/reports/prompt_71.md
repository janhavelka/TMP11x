# Stage 71 — Chip test map

**COMPLETE · 22 December 2026.** The [existing matrix](../feature-coverage.md#chip-test-map)
now classifies every requirement for each BOM selection. Product
qualification remains **PARTIAL**. The next software owner is
[72](../prompts/72_chip-operations.md). No runtime, test stimulus, image
inventory, hardware or release changed in this inventory.

## Inputs and provenance

Clean `main` matched `origin/main` at
`f92ebf0c9a771c28c88719bac7fe36d4c580129c` after fetch from
`https://github.com/janhavelka/TMP11x.git`. The first checkpoint,
`d31b966734df786e4f561af0f7f7e137ef60c9fa`, updated the board guide
and both ledgers. Push and upstream comparison passed. The retirement
record identifies the verified map and report commit.

| Artifact | Evidence examined |
|---|---|
| `register-ledger`, `feature-ledger` | [Register profiles](../registers/tmp11x.json), [vectors](../registers/behavior-vectors.json), [variants](../variants.md), [coverage](../feature-coverage.md) and [full inventory](../prompts/FULL_COVERAGE.md). Rechecked pinned PDFs by hash and read the original register, conversion, interface, programming, integration and grade pages. |
| `native-qualification` | [33](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_33.md) and [42](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_42.md) at `ba20399`. Compared [registration](../../CMakeLists.txt), [assertions](../../test/), [consumer](../../examples/native_consumer/main.cpp) and [package checker](../../tools/check_package.py). |
| `full-feature-contract`, `consumer-integration` | [56](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_56.md) and [58](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_58.md) at `2b07501`. Checked [API](../api-contracts.md), [EEPROM guards](../eeprom-and-reset-policy.md), [owner contract](../owner-operations.md), `src/Operations.cpp` and [shared-bus adapter](../../examples/shared_bus/SharedBus.h). |
| `audit-59-61` | [63](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/reports/prompt_63.md) at `2ca7a78`. Checked `src/Programming.cpp`, `GeneralCall.cpp`, `AlertResponse.cpp`, actual CLI dispatch, grant checks, profiles and archived binaries. |
| `ready-trace` | [69](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_69.md), [CliTrace](../../examples/common/CliTrace.cpp), [estimator](../../tools/hil_tmp11x_trace.py), [image handoff](../firmware-cli-handoff.md#stage-69-trace-images) and all 23 recent [COM3 summaries](../hil/2026-12-21-likal-coils-u2-com3/README.md). |
| `chip-test-map` produced | [Field lookup](../feature-coverage.md#field-and-operation-lookup), [public paths](../feature-coverage.md#public-operations-and-dispatch), [vectors and conflicts](../feature-coverage.md#independent-vectors-and-unresolved-facts), [runner eligibility](../feature-coverage.md#runner-and-image-key) and [ordered gaps](../feature-coverage.md#ordered-gaps) extend the same 47 rows. |

Checked the prerequisite prompts and reports with `git show` at the
recorded revisions. Compared `git diff v1.0.0..f92ebf0 -- include src examples/common tools`.
The shipped tag resolves to `a2bfb879cc0c80efd9afbc66f44964a9ff9b7dd1`.
Its ordinary driver and v1 CLI predate adoption, trigger-only,
unverified addressed reset, owner wait and pre-START evidence,
persistent programming, scratch, general call, ARA and retained TEMP.
The current [changelog](../../CHANGELOG.md) distinguishes those additions.
The library version alone still says 1.0.0. The December trace images
link 0.1.0. `git diff --exit-code bd5d16c f92ebf0 -- src include examples tools test .github CMakeLists.txt`
was empty. This comparison limits reuse to unchanged paths.

Read-only sibling `rev-parse HEAD`, `--no-optional-locks status --porcelain`
and `git ls-remote` checks found clean local trees. TMP1x2 `0d5b1ab`,
ADS1115 `56179c5`, LDC1614 `a875dcb` and MachineCore `7c8ecff` matched.
MotorControl-CAN `3144ae7`, MotorControl-RS `973801e` and FieldCore-node
`09a85c9` differed from remote heads `772e7b8`, `f78ce01` and `0bc7b9e`.
Used the pinned local READMEs and sensor headers (`TMP1x2.h`, `ADS1115.h`,
`LDC161x.h`) for owner-supplied callbacks and explicit polling. Retained
chip-specific masks and freshness rules. Rejected product scheduling,
motion procedures and storage ownership as requirements for this driver.
No sibling modifications, builds or source imports.

## Coverage and independent review

| Selection | Base IDs mapped | Register words / fields / opt-in entries | Address / CONFIG / period / scratch cases | Physical rows complete / partial / NOT RUN |
|---|---|---|---|---|
| TMP116 | 47 | 10 / 22 / 12 | 4 / 512 / 32 / 4 | 0 / 0 / 47 |
| TMP116N | 47 | 10 / 22 / 12 | 4 / 512 / 32 / 4 | 0 / 0 / 47 |
| TMP117 | 47 | 10 / 24 / 11 | 4 / 512 / 32 / 3 | 0 / 29 / 18 |
| TMP117M | 47 | 10 / 24 / 11 | 4 / 512 / 32 / 3 | 0 / 0 / 47 |
| TMP117N | 47 | 10 / 24 / 11 | 4 / 512 / 32 / 3 | 0 / 0 / 47 |
| TMP119 | 47 | 10 / 24 / 11 | 4 / 512 / 32 / 3 | 0 / 0 / 47 |

These counts include alternate-map and refusal dispositions. The
[model key](../feature-coverage.md#coverage-by-model) defines the
denominators. The 39 ledger conflicts remain open. The matrix locates
11 traces with 81 primary steps/cases plus alternates, 36 numeric and
pin rows, five schedule and three origin examples and seven unknowns.
An equivalent boundary assertion does not imply a literal trace replay.

Three independent readers reviewed disjoint paths on the input. The lead
rechecked the following findings against the tables, source and assertions.

1. **Silicon and fields.** SBOS740A pp.24–31, SNOSD82D pp.25–32 and
   SNIS236 pp.32–39 agree on the 07 split. In each family the v2 fixture
   `observe` takes `unique-id` through `CliObservations.cpp`,
   `readEepromSnapshot`, `readEepromWords` and the selected descriptor.
   `dump` also reads 07 through `readDiagnosticWord` and `accessFor`.
   TMP116/N returned ID 1116, 05/06/07/08, raw EEPROM3 at 07 with null
   counts. TMP117/M/N and TMP119 returned compatible 0117, 05/06/08,
   signed OFFSET at 07 and EEPROM3 at 08. Counters were 19 or 18
   combined reads respectively and zero data writes. In
   `scratch_cpp` / `writeOutcomes` a lost index-3 ACK preserves
   possible change. `programming_cpp` / `plans` distinguishes selection
   bits 0080 and 0100. Review also exposed the active-bus attachment
   restriction (SNOSD82D p.20), characterization above the 400 kHz
   limit (pp.7,9) and the SBOS740A p.36 Figure 44 resistor discrepancy.
   Recorded the stricter prose and TMP119 p.23 precision advice.
2. **Opt-in boundary and consumers.** Programming, scratch, general
   call, ARA and retained reads are distinct opt-ins. X05–X08 give no
   bus ownership, certificate, neighboring protocol or PEC support.
   `programming_cpp` / `interruptedUnlock` and `restartDuringWrite`
   challenge uncertainty. `general_call_cpp` / `attempted` invalidates
   after NACK. `alert_response_cpp` / `arbitration` stops at an identified
   empty address NACK. `cli_ara_cpp` retains byte 151 before a generic
   failure and stops indeterminate. A bare current-pointer read and a
   continuous-start CONFIG program are refused. The packaged example
   demonstrates missing callbacks only.
3. **Routes and images.** Checked `Tmp11xCli.cpp` and both board
   `main.cpp` files against `hil_tmp11x_serial.py`, `hil_tmp11x_images.py`
   and the compiled fixture. Two simulated responders and an alias work
   in `hil_runner_segment`. Physical segment support is direct 75 only.
   `reset_campaign` flips routing and polarity. That test cannot show a
   changed THIGH reloaded. The runner's dry-run and serial bounds differ.

## Verification

Windows, Python 3.12.10, Git 2.52.0.windows.1, CMake/CTest 4.0.1,
MinGW Makefiles, GCC 15.1.0, Doxygen 1.13.2. The Release build started
on `f92ebf0`. Only documentation and ledger edits overlapped the run.
Logs and reproducible fixture output are local under `build/71/`.

| Command or inspection | Result |
|---|---|
| `python scripts/check_references.py` | PASS, all 14 pinned PDF sizes and SHA-256 values. PyMuPDF extraction and visual check of Figure 44 used these files. |
| `cmake -S . -B build/host -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release` and `cmake --build build/host --config Release --parallel 4` | PASS, existing matching generator. |
| `ctest --test-dir build/host -C Release -N` and `ctest --test-dir build/host -C Release --output-on-failure --no-tests=error` | PASS, 83 discovered and 83 passed in 709.26 s. Includes CLI, golden, runner, ledger, package, version, image and Doxygen cases. |
| `ctest --test-dir build/host -C Release -R "^(measurement_jobs_cpp\|eeprom_cpp\|timing_cpp\|register_ledger\|doxygen_public)$" --output-on-failure --no-tests=error` | PASS, 5/5 focused checks. |
| `python -B tools/hil_tmp11x_runner.py --fixture build/host/tmp11x_cli_fixture.exe --library 1.0.0 --model MODEL --protocol 2 observe` | PASS, substituted each of the six spellings and checked the raw map and counters above. |
| `python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --soak-watch 0` | Reproduced a stage 73 defect. Exit 0 plans zero samples. Serial validation requires at least one. No port opened. |
| `python tools/check_register_ledger.py` and `python tools/test_check_register_ledger.py` | PASS, six models and 35 regressions. |
| `python -B scripts/check_promptset.py`, `python -B scripts/test_check_promptset.py` and `git diff --check` | PASS, 79 stages, 47 regression cases and clean whitespace. |
| Local Python comparison of F/R/X first cells, profile counts, method declarations, route initializers, conflict suffixes, vector IDs and `ctest -N` output | PASS, 47 IDs, 66 public driver method names in 71 signatures plus three segment functions, 66 grammar entries across 54 names and 83 registered suite names. Function names locate assertions within those suites. |

**MCU links and CI** were NOT RUN here under COMMON. Rechecked the
[prior eight-job run](https://github.com/janhavelka/TMP11x/actions/runs/50745157038)
from local artifacts under `build/63/review/50745157038/artifacts`.
Used `python -B` with `hil_tmp11x_images.load_inventory`,
`verify_build_profile`, `verify_bin`, ELF/BIN hashes and
`check_fixture_flash.describe` against saved manifests. All 25 v2 CLI
profiles (13 Arduino and 12 IDF) and 16 S3 sets matched `bd5d16c`.
None are admitted. The other five historical links belong to separate
consumers. The same check on the four `47de01b` S3 sets in the
[stage 69 archive](../firmware-cli-handoff.md#stage-69-trace-images)
matched four admitted v1 trace receipts. No inventory import.

**Physical work** was NOT RUN. The December 21–22 COM3 record used
`214dd67` runner code and v1 `47de01b` images. Both stacks at 100 and
400 kHz passed functional checks on one TMP117AIDRVR at 0x4B.
Attempt `214723` failed the boot counter gate without a new write.
Arduino 400 kHz passed all averaging cases. At 100 kHz AVG 1 lacked a
fit. IDF primary `214717` recorded 49 READY indications in 789 polls,
799 µs maximum against 500 µs, no repetitions and an inconclusive
verdict. The 28,801-read watch passed. Sensor changes were restored and
the controller image verified. COM18 `093250` remains held.

## Ordered handoff

The [sixteen ordered gaps](../feature-coverage.md#ordered-gaps) give
minimal cases and acceptance evidence. Work in this order.

1. **72, items 1–4.** Extend narrower identity, interrupted apply/read,
   GPIO, shadow continuity and timing tests. Check pre-START refusal,
   lost ACK, dirty fields and preservation of historical evidence.
2. **73, items 5–9.** Reconcile dry-run bounds and protocol, same-session
   v2 recipes, missing direct diagnostics, THIGH-marker restoration and
   actual image admission. Preserve exclusions and the independent grants.
3. **74, item 10.** Exercise real public operations with doubles from
   extracted and relocated consumers. Capture dependency and size evidence.
4. **76, item 11.** After 75, check the owner boundary for test thresholds,
   scheduling, storage and recovery choices. Keep safety mechanisms intact.
5. **34/35/40/64/70/79, items 12–16.** Controller bounds, board and
   exact-grade evidence, opt-in operations, frozen timing and controlled
   reversible measurements remain independent. No automatic hardware work.

Stop at this handoff. No stage 72 implementation or deliberate CI dispatch.
