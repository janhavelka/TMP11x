# TMP11x engineering documentation

The C++17 driver supports the six BOM selections in the [model guide](variants.md).
Use the [board and precision guide](board-integration.md) to check grade,
supply, address, bus and mounting requirements for the populated part.

- [Device API and binding contracts](api-contracts.md), [architecture](architecture.md) and [owner-driven jobs](owner-operations.md)
- [Freshness, timing and alerts](device-behavior.md) and [EEPROM and reset policy](eeprom-and-reset-policy.md)
- [CLI commands](cli-protocol.md), [image identification](firmware-cli-handoff.md) and [troubleshooting](troubleshooting.md)
- [Public API reference build](testing.md#public-api-reference) and [feature qualification](feature-coverage.md)

## Development and evidence

- [Native builds, version tools and tests](testing.md)
- [Execution guide](prompts/START_HERE.md), [55-stage index](prompts/README.md),
  and [current progress](prompts/PROGRESS.md)
- [Open questions and decisions](open-questions.md)
- [Preparation evidence](reports/preparation.md) and [report index](reports/index.md)
- [Full promptset audit and remaining source conflicts](reports/promptset-audit.md)
- [Datasheet/functionality gap audit](reports/feature-gap-audit.md) and
  [complete register/feature requirements](prompts/FULL_COVERAGE.md)
- [Prompt handoff audit](reports/handoff-audit.md) and
  [producer/consumer inventory](prompts/HANDOFFS.md)
- [Library comparison](library-comparison.md), [source adoption](source-adoption.md),
  and [toolchain/package plan](toolchain-and-package-plan.md)
- [Reference archive](reference/README.md) and [provenance manifest](reference/manifest.json)

Stages 4–9 established the checked silicon ledger, timing and safety policy,
and API contracts. See the [stage 10 report](reports/prompt_10.md) for the
library foundation and its verification evidence.
