# Promptset B — Keep the library focused on TMP11x

This separate set answers whether the repository contains procedures
better owned by upper-level firmware. Run it against the reviewed
[feature baseline](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/reports/prompt_75.md). Use [CHIP_SCOPE](CHIP_SCOPE.md)
for decisions, [SEQUENCE](SEQUENCE.json) for order and [HANDOFFS](HANDOFFS.md)
for inputs. Use the same [progress](PROGRESS.md) and report IDs across
both sets. No fixture or product firmware is required.

| Stage | Task | Exit evidence |
|---|---|---|
| [76](https://github.com/janhavelka/TMP11x/blob/1089a05e606e870254d2ecd0676f3dad80596b63/docs/prompts/76_scope-inventory.md) | Inventory complete | [No justified cuts, protected callers and evidence](https://github.com/janhavelka/TMP11x/blob/1089a05e606e870254d2ecd0676f3dad80596b63/docs/reports/prompt_76.md) |
| [77](https://github.com/janhavelka/TMP11x/blob/adab89e2d510238b909ab39976a57a203f871179/docs/prompts/77_reduce-library-scope.md) | Verification complete | [No cuts, matched payloads and passing tests](https://github.com/janhavelka/TMP11x/blob/adab89e2d510238b909ab39976a57a203f871179/docs/reports/prompt_77.md) |
| [78](78_audit-library-scope.md) | Independent comparison | Feature parity, retained safeguards and ownership verdict |

## Run only this set

```text
Execute TMP11x promptset B in docs/prompts/SCOPE_REDUCTION.md, stage 78
only. Apply START_HERE and COMMON. Independently compare the stage 76
inventory and the verified no-change outcome in 77 with the stage 75
baseline. Check chip features, public compatibility, safety evidence,
CLI, examples and tests. Stop at 78 without release cleanup.
```

If the baseline is missing, identify the missing inputs and report the
blocked dependency. Do not silently run set A or make speculative cuts.
For the existing analysis, see [stage 76](https://github.com/janhavelka/TMP11x/blob/1089a05e606e870254d2ecd0676f3dad80596b63/docs/reports/prompt_76.md).
Never infer permission to remove an API, weaken a guard, operate a board
or edit consumer repositories.
