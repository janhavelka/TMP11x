# Chip feature and scope promptset review

22 December 2026 · preparation against `049b365`

Three independent reviewers examined the proposed prompts, shared
contracts and execution order. The lead checked findings against the
repository and integrated the corrections. This review covers the plans.
It does not execute stages 71–79 or change a driver, image or fixture.

## Findings and dispositions

| Review | Finding | Correction |
|---|---|---|
| Silicon and tests | The comparator reset campaign changes polarity and pin selection. The unverified command checks issuance. Neither proves THIGH reload. | [73](https://github.com/janhavelka/TMP11x/blob/efc2c93d7e374715e096249751cdb623d669e75d/docs/prompts/73_chip-test-routes.md) requires an offline-tested THIGH route or an explicit blocker. [64](../prompts/deferred/64_hil-nonvolatile-bus.md) and [65](../prompts/deferred/65_audit-64.md) separate all three trials, trigger-only, scratch and persistent programming evidence. |
| Silicon and tests | Controlled pin, coherence and offset measurements pointed at retired stage 41. | [79](../prompts/deferred/79_hil-reversible.md) takes the remaining reversible cases after actual read-only qualification. Stage 40 stays read-only and 70 retains the frozen image and timing limits. |
| Library boundary | The caller must choose the BOM model and address. A retained policy dependency could otherwise receive a clean scope verdict. | [CHIP_SCOPE](../prompts/CHIP_SCOPE.md) separates selection from validation. [78](https://github.com/janhavelka/TMP11x/blob/a266b610c42d6cb2be67439881156d24816379ea/docs/prompts/78_audit-library-scope.md) and [44](https://github.com/janhavelka/TMP11x/blob/c14965d6b41fed4253e732ba46c0980a2e19604a/docs/prompts/44_final-independent-audit.md) carry residual coupling as PARTIAL or BLOCKED even after review. |
| Boundary and execution | Removing the prompts could discard the boundary. Release instructions predated 1.0.0. | [68](../prompts/deferred/68_repository-cleanup-release.md) transfers durable guidance and checks protected routes before retirement. Version planning starts from the actual release. Existing owner gates remain. |
| Execution and CI | The route stage used an undeclared map. A changed route could reach the bench before review. | Stage 73 consumes the map. The [physical retest gate](../prompts/HANDOFFS.md#physical-retests) requires applicable review and CI evidence for changed paths. |

The reviewers rechecked the revisions. The final wording explicitly
applies exclusive observation, volatile and addressed-reset permissions
to all three reset trials. Machine-readable queue tests verify both
ordered subsets, the separate physical deferral and audit inputs.

## Local checks

Python 3.12.10 passed `scripts/check_promptset.py` for 79 stages and
all 45 cases in `scripts/test_check_promptset.py`. The reference checker
verified 14 pinned PDFs. The register ledger checker passed for all six
models and its 35 regression cases passed. Comparison with `049b365`
confirmed the original stage order and all 62 retired entries were
preserved. These checks cover planning and existing reference integrity.
No new target builds or hardware runs were part of this review.

## Next handoff

Begin [set A](../prompts/CHIP_FEATURES.md) at 71.
[Set B](../prompts/SCOPE_REDUCTION.md) requires the resulting reviewed
baseline. No hardware authorization, code removal or release approval
follows from this review.
