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

Independent phase-c review and exact-revision native acceptance remain open. The wrapper owns the full native suite and Git synchronization. COMMON batches deliberate remote CI for this stage. Physical testing was NOT RUN.
