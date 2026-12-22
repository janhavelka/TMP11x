# Deferred TMP11x prompts

These stages remain open in the [main manifest](../SEQUENCE.json).
See [progress](../PROGRESS.md) for the evidence and remaining gates.
The [local manifest](SEQUENCE.json) keeps the queue empty so AgentCore
cannot run this folder in numeric order.

| Prompts | Pending input |
|---|---|
| [34 Arduino](34_arduino-examples.md) and [35 ESP-IDF](35_idf-examples.md) | Adapter timing and fault evidence |
| [40 Read-only observations](40_hil-readonly.md) | Additional authorized fixtures |
| [70 READY timing](70_hil-ready-timing.md) | Qualified schedule and fixture access |
| [79 Reversible tests](79_hil-reversible.md) | Qualified fixture, stock test route and exclusive grant |
| [64 Restricted operations](64_hil-nonvolatile-bus.md) | Per-action grants and matching images |
| [65 Evidence audit](65_audit-64.md) | Actual stage 64 results |
| [68 Cleanup and release preparation](68_repository-cleanup-release.md) | Owner request and every other stage complete or explicitly closed |

To requeue a stage after its prerequisites are met, move its file back
to `docs/prompts/`. Keep its ID and filename, update its path in the main
manifest, remove both `archived` and `agentcore_deferred` from that entry
and adjust relative links in both directions. Update this list, progress
and the queue test in `scripts/test_check_promptset.py`. Run both
`python -B scripts/check_promptset.py` and `python -B scripts/test_check_promptset.py`.
Changing the queue grants no hardware or release permissions.
