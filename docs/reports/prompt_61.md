# Stage 61 — CLI and HIL runner integration

**PARTIAL, 2026-12-14.** Started on main at
`ea522d7903099e23b000e531f0ea641043c1e4e7`. The stage 60 closure
matched the requested subject and four documentation paths over
`b703673`. Wrapper receipt `20261214-064457-docs-45432` passed. The run
log confirmed equality with origin/main at 06:45:01 Prague time.

## Input evidence

| Consumed artifacts | Sources and boundaries |
| --- | --- |
| `cli-complete`, `firmware-cli-handoff`, `hil-runner`, `audit-37-39` | [Archived CLI](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_38.md), [runner](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_39.md) and [audit](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_53.md). The shared [parser](../../examples/common/Tmp11xCli.cpp) uses Q1/R1, fixed argument domains and bounded replies. [Serial admission](../../tools/hil_tmp11x_serial.py) checks direct routing, grants and the selected image before opening a port. |
| `hil-runner-images` | [Stage 66](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_66.md) supplied reviewed prose, polling and receipt import. The [inventory](../accepted-images.json) now has 48 protocol-1 rows with observe and volatile-cycle plus four [stage 69 images](../firmware-cli-handoff.md#stage-69-trace-images) that also declare trace. Preserve this distinction when extending admission. |
| `adopt-api`, `consumer-integration`, `bus-commands`, `eeprom-programming` | [Public operations](../../include/TMP11x/TMP11x.h) include adoption, trigger, reset, retained reads, segment commands and the [commissioning handoff](prompt_60.md#stage-61-integration-handoff). [Adapter bindings](../../examples/common/BusFrames.h) gate optional transfers independently. This slice enables none of them. |

The clean local TMP1x2 checkout at `0d5b1ab0858db48cb7ce5210097498e2b95461ca`
checks firmware identity in `tools/hil_tmp1x2_runner.py`. TMP11x keeps its
full revision and ELF/BIN checks. No sibling code or silicon rules changed.

## Receipt production

The [Arduino job](../../.github/workflows/ci.yml) and [IDF job](../../scripts/ci_idf.py)
now pass one `--route-class` per supported class. The [checker](../../tools/check_firmware_image.py)
previously listed every known class in every new receipt. It now writes
only declared classes and rejects overrides during import. The current CLI
profiles declare observe, volatile-cycle and trace. No protocol, accepted
inventory or fixture permissions changed.

Python 3.12.10 on the edited tree over `ea522d7`, with output under `build/`.

| Check | Result |
| --- | --- |
| `python -B tools/test_check_firmware_image.py` | 6 passed before edits. The new omission case reproduced a successful undeclared receipt. All 7 passed after the fix, including omitted, unknown, duplicate, missing observe, trace mismatch and import override cases. |
| `python -B build/p61/replay.py` (local replay) | Parsed CI YAML, checked Bash syntax, expanded Arduino commands and captured IDF checker arguments with build subprocesses mocked. Rechecked the actual ELF, BIN and map sets from `b703673` in `build/p60` and `build/ci-idf`. All 7 Arduino and 6 IDF receipts matched byte for byte and imported into `build/p61/inventory.json`. No new links. |
| `python -B test/test_hil_runner.py`, `python -B test/test_hil_serial.py` | 45 and 34 passed offline. |
| `python -B scripts/check_references.py`, `.\scripts\pio.cmd --version` | 14 pinned PDF hashes matched. Managed PlatformIO 6.2.0. |
| `python -B scripts/check_promptset.py`, `python -B tools/check_register_ledger.py`, `python -B tools/test_check_register_ledger.py`, `git diff --check HEAD` | 70 stages, six-model ledger, 35 regressions and whitespace passed. |

## Remaining work

Next, check imported backend, profile, mask, rate and classes against
independent build definitions. Historical profiles include different S2
boundary masks. The importer still relies on review for those fields.
Both `hil-runner-v2` and `cli-full-features` remain open, including
dedicated firmware, grant intersections, per-unit reservations, transcripts
and forbidden-transfer tests. Full native, UBSan trap, package, firmware
and exact final commit CI evidence remain outstanding. No hardware access.
