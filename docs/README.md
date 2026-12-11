# TMP11x engineering documentation

The C++17 driver supports the six BOM selections in the [model guide](variants.md).
Use the [board and precision guide](board-integration.md) to check grade,
supply, address, bus and mounting requirements for the populated part.

- [Device API and binding contracts](api-contracts.md), [architecture](architecture.md) and [owner-driven jobs](owner-operations.md)
- [Freshness, timing and alerts](device-behavior.md) and [EEPROM and reset policy](eeprom-and-reset-policy.md)
- [CLI commands](cli-protocol.md), [CLI observations](cli-observations.md), [image identification](firmware-cli-handoff.md) and [troubleshooting](troubleshooting.md)
- [Public API reference build](testing.md#public-api-reference) and [feature qualification](feature-coverage.md)
- [Native builds, version tools, tests and the HIL runner](testing.md)
- [Hardware evidence](hil/2026-12-10-likal-coils-u2-com3/README.md) from the qualification fixtures under `docs/hil/`

## Development and evidence

- [Development history](development-history.md): how the library was
  built, the retired stages with their reports, and residual obligations
- [Execution guide](prompts/START_HERE.md), [ordered stage index](prompts/README.md)
  and [current progress](prompts/PROGRESS.md) for the remaining stages
- [Open questions and decisions](open-questions.md) and [report index](reports/index.md)
- [Complete register and feature requirements](prompts/FULL_COVERAGE.md) and
  [producer/consumer inventory](prompts/HANDOFFS.md)
- [Library comparison](library-comparison.md), [source adoption](source-adoption.md),
  and [toolchain/package plan](toolchain-and-package-plan.md)
- [Reference archive](reference/README.md) and [provenance manifest](reference/manifest.json)
