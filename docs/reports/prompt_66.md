# Stage 66 — HIL runner images and read-only polling

## Phase b delivery

Input was `ba6a124082bb2e3171b6fa618395abb87801a763` on `main`, equal to the wrapper-supplied upstream. The stage 39 runner, firmware handoff and stage 43 CI record supply the protocol, accepted builds and build jobs. Stage 40 supplies two nonempty read-only transcripts for one owner-confirmed TMP117 at 0x4B. The earlier transcript stops at passive `latest`; the passing one also contains the final counter snapshot. All three archived manifest sets matched their file digests. [Runner acceptance](prompt_39.md#phase-d-acceptance) · [CI record](prompt_43.md#phase-d-acceptance) · [Bench evidence](../hil/2026-12-05-likal-coils-u2-com3/README.md)

The `hil-runner-images` handoff includes 29 accepted CLI images from five source revisions. It covers the seven local builds at `64115f5`, the stage 40 native image and seven CLI profiles from each hosted revision. The hosted S2 boundary images used mask 1. The current workflow builds that profile with mask 8. Build jobs emit per-profile receipts beside the binaries. A reviewed import checks the matching ELF, BIN, map and source stamp before updating the inventory. Serial admission checks the selected image, then the live boot identity, bus speed and address mask before sensor traffic. [Inventory](../accepted-images.json) · [Receipt production and import](../firmware-cli-handoff.md#accepted-firmware-builds)

The runner accepts flat JSON, key-value records and a separately recorded manual interpretation of original prose. The prose path checks the original byte digest, selected fixture and actions. File-based grants are reread before port opening, polling and possible trial mutations. The summary records the interpretation, grant digest, selected image and inventory digest. Stage 41 has the read-only polling command and the separate exclusive volatile cycle route. Its other physical trials and their authorizations remain with stage 41. [Runner usage](../testing.md#serial-acquisition-and-dry-run) · [Stage 41 recipe](../prompts/41_hil-volatile-soak.md)

Polling requires continuity with the preceding observation's identity, boot, request and counters. It derives the nominal cycle from observed MOD, CONV and AVG, checks consecutive CONFIG reads and a TEMP/CONFIG pair, then retains up to three READY indications with a TEMP word after each. Ambiguous clear observations, unresolved spacing and shutdown leave qualification unsuccessful. The runner compares unsaturated same-session read counters and requires zero data and mux writes. A bound-only `latest` returns `MEASUREMENT_NOT_READY`. The conversion tables agree across the three families. The 35% plus 1 ms spacing window is a runner criterion. [TMP116 p. 27](../reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=27) · [TMP117 p. 28](../reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=28) · [TMP119 p. 35](../reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=35)

The clean read-only TMP1x2 checkout at `8823c989bb967d13e0b76ae9a7519e316c2704d6` documents dry-run and streamed transcript collection. The existing TMP11x session and journal already own both. The new checks use TMP11x word semantics, boot identity and counters.

## Focused verification

Python 3.12.10 and GCC 15.1.0 exercised the edited tree. The first wall-clock fixture run exposed an intervening conversion during the clear experiment. The opt-in fixture now accepts a virtual tick with each request and supplies conversions on a deterministic 250 ms grid. The serial campaign uses the host monotonic deadline and firmware observation ticks.

| Command or check | Result |
| --- | --- |
| `python -B tools/test_check_firmware_image.py` | 4 tests passed, including idempotent import, conflicting records, unknown profiles, route limits and embedded identity mismatch. |
| `python -B test/test_hil_runner.py` | 37 tests passed, including both nonempty stage 40 journals, all nominal cycle table entries, tick wrap, ambiguous timing and baseline discontinuity. |
| `python -B test/test_hil_serial.py` | 14 tests passed, including changed prose before port opening, automatic grant restrictions, retained interpretation and suppression of the volatile trial after inconclusive polling. |
| `python -B test/test_hil_fixture.py build/p66-poll/fixture.exe` | Six-model observation suite, fault cases, jobs, watches, continuous polling and shutdown passed. |
| `python -B tools/hil_tmp11x_runner.py --fixture build/p66-poll/fixture.exe --library 0.1.0 --model <model> poll-ready` | TMP116, TMP117 and TMP119 each reported intervals of 265 and 232 ms, zero data or mux writes, unsaturated counters and the expected empty cache. |
| `python -B test/test_hil_trial.py build/agent-loop/local-verification/host/tmp11x_cli_fixture.exe` | 6 existing guarded volatile trial tests passed on the host. |
| Inventory and receipt import | Matched all 29 digest pairs to the tracked firmware handoff. Rechecked seven retained stage 55 BINs and the stage 40 BIN. Produced and reimported the stage 40 receipt under `build/p66-image/`. Hosted rows use their recorded build evidence. |
| Repository checks | Promptset (66 stages), reference verifier (14 PDFs), register ledger and its 31 regressions, workflow YAML parsing and Git whitespace passed. Managed `scripts/pio.cmd --version` reported Core 6.2.0. |

The focused fixture link used the wrapper's existing Release libraries.

```text
c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -Iinclude -Itest -Iexamples/common test/cli/fixture.cpp test/support/FakeTmp11xDevice.cpp -Lbuild/agent-loop/local-verification/host -ltmp11x_cli -lTMP11x -o build/p66-poll/fixture.exe
```

## Phase c review

Two independent read-only reviewers inspected the change from `ba6a124` to `ebfa63339e4d6c5e7edb4b12f11a3026f2e7196c`. The subject and all 19 paths matched the phase-b commit request. The wrapper recorded 45/45 native tests on the edited base before committing, then verified upstream equality at 00:23:45 on December 6.

| Reproduced on the reviewed commit | Fix and regression evidence |
| --- | --- |
| The compiled fixture passed with a final TEMP timestamp of 0 following READY at 1257 ms. | The runner checks each CONFIG and TEMP timestamp in acquisition order with unsigned wrap handling. Fixture regressions reject the backward reply and mark a final TEMP delayed by a full cycle inconclusive. |
| On a 1000 ms profile, READY intervals of 1250 ms passed despite two unsampled intervals of 1124 ms. | Qualification now requires every CONFIG poll gap between the first and last READY to be shorter than the nominal cycle. The summary records the maximum gap. Regressions cover 999, 1000 and 1124 ms. Both archived polling traces meet the criterion. |
| A bracketed heading or a prose line beginning `SCL=100000` prevented use of a digest-matched interpretation. Deeply nested JSON in a grant or image inventory raised an uncaught decoder exception. | The runner accepts those prose forms and still refuses interpretations that override structured scope. Malformed nesting now takes the grant, review or inventory error path. Serial tests verify refusal before port opening. |

Focused checks used Python 3.12.10 and the existing wrapper fixture at `build/agent-loop/local-verification/host/tmp11x_cli_fixture.exe`.

| Command or artifact | Result on the edited tree |
| --- | --- |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py`, `python -B tools/test_check_firmware_image.py` | 38, 15 and 4 tests passed. |
| `python -B test/test_hil_fixture.py <fixture>`, `python -B test/test_hil_trial.py <fixture>` | Compiled fixture suite and all six guarded trial tests passed. |
| `python -B tools/hil_tmp11x_runner.py --fixture <fixture> --library 0.1.0 --model <model> poll-ready` | TMP116, TMP117 and TMP119 each reported 265/232 ms READY intervals, a 34 ms maximum poll gap and zero data or mux writes on a 250 ms profile. |
| Image inventory and bench archive | All 29 digest pairs matched the handoff. Eight retained application BINs passed admission. The stage 40 ELF, BIN and map produced a receipt that imported to the exact tracked row under `build/p66-c-review/`. All three archived manifests matched their files. |
| Project checks | Promptset, 14 pinned PDF hashes, register ledger and its 31 regressions, workflow YAML parsing and Git whitespace passed. Managed PlatformIO reported Core 6.2.0. |

## Phase d acceptance

**COMPLETE.** The wrapper committed the 11 reviewed paths at `d2a80c14249445b4cf93950c62d7a7035e4efd13` and verified that `main` matched `origin/main` at 00:35:25 Prague time on December 6. The clean acceptance receipt `local-checks/20261206-003527-acceptance-20404/receipt.json` records successful whitespace, MinGW Release configuration and build, and **45/45 native tests** on that revision. Its `04.log` confirms passes for `hil_runner_unit`, `hil_runner_serial`, `hil_runner_fixture`, `hil_runner_trial` and `firmware_image_regressions`.

The offline `poll-ready` command on the accepted fixture reproduced the phase-c results for TMP116, TMP117 and TMP119. Each run reported READY intervals of 265 and 232 ms, a maximum poll gap of 34 ms, zero data or mux writes and the expected `MEASUREMENT_NOT_READY` from passive `latest`. The stage 41 dry-run selected TMP117 at 0x4B and printed the polling plan. All 29 inventory digest pairs matched the handoff, the eight locally retained ELF/BIN pairs passed verification, and all three stage 40 manifests matched their archived files. [Image inventory](../accepted-images.json) · [Stage 41 recipe](../prompts/41_hil-volatile-soak.md)

Stage 66 delivers `hil-runner-images` to stage 41. Physical testing was NOT RUN, and COMMON batches deliberate remote CI for this stage. Stage 40 remains PARTIAL. Stage 41 needs a directly verified grant for its volatile trials and soak. Audit 54 needs the resulting physical evidence. Stage 56 is the next eligible software prompt.
