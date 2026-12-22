# Promptset A — Exercise the whole chip

Run this set when the objective is to expose and test every TMP11x
capability in a standalone library. Begin with [START_HERE](START_HERE.md)
and [CHIP_SCOPE](CHIP_SCOPE.md). Its five prompts share the repository
[manifest](SEQUENCE.json), [handoffs](HANDOFFS.md) and [progress](PROGRESS.md).

| Stage | Task | Exit evidence |
|---|---|---|
| [71](https://github.com/janhavelka/TMP11x/blob/ccaa39c41259f5e4effa11ee4afdb8d9b09e0a00/docs/prompts/71_chip-test-map.md) | Inventory complete | [Six-model map](../feature-coverage.md#chip-test-map) and [ordered gaps](../feature-coverage.md#ordered-gaps) |
| [72](https://github.com/janhavelka/TMP11x/blob/b883632071db564214ac59a13de13f16d13b831c/docs/prompts/72_chip-operations.md) | Device tests complete | [All four native gaps](../feature-coverage.md#ordered-gaps) closed across six models |
| [73](https://github.com/janhavelka/TMP11x/blob/efc2c93d7e374715e096249751cdb623d669e75d/docs/prompts/73_chip-test-routes.md) | Diagnostic access complete | [Offline recipes](../testing.md#offline-chip-recipes) and [reviewed firmware](../firmware-cli-handoff.md#reviewed-v2-applications) |
| [74](https://github.com/janhavelka/TMP11x/blob/d53594fab672f879976bb0db12a18c3f7fbe2a37/docs/prompts/74_firmware-consumer.md) | Consumer proof complete | [External clients](../testing.md#protected-consumers) and [owner responsibilities](../owner-operations.md#firmware-owner-decisions) |
| [75](75_audit-chip-features.md) | Independent audit | Reviewed feature and test baseline with residual gates |

## Run only this set

```text
Execute TMP11x promptset A, stage 75 in docs/prompts/CHIP_FEATURES.md.
Apply the single-stage procedure and COMMON to each eligible stage. Check
real inputs and record unresolved obligations. Do not operate hardware,
start scope reduction or run final cleanup. Stop after the stage 75 handoff.
```

A physical run needs a separate request and the original fixture permissions.
Use [40](deferred/40_hil-readonly.md), [64](deferred/64_hil-nonvolatile-bus.md),
[70](deferred/70_hil-ready-timing.md) and [79](deferred/79_hil-reversible.md) for their
respective remaining measurements.
Report what can be tested locally even when hardware is unavailable.
The [scope reduction set](SCOPE_REDUCTION.md) consumes the baseline.
