# 74 — Prove the installed driver meets firmware needs without product dependencies

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Chip feature qualification**. Type: **software**.
Prerequisites: [73](https://github.com/janhavelka/TMP11x/blob/efc2c93d7e374715e096249751cdb623d669e75d/docs/prompts/73_chip-test-routes.md).
Produces: `firmware-consumer-proof`.
Consumes: `chip-test-map`, `chip-operation-tests`, `chip-test-routes`, `package-qualification`, `consumer-integration`.

## Objective and boundaries

Prove a firmware author can use the supported features through public
headers. Keep a small, runnable integration example. Do not copy an
application loop, scheduler, telemetry service or persistence backend.

## Source audit

Inspect examples/native_consumer, examples/shared_bus, extracted package
and installed consumer tests, [usage](../usage.md), owner operations and
the actual export lists. Use the [boundary](CHIP_SCOPE.md) to compare
peer capabilities and consumer needs with verified local call sites.

## Complete implementation work

- Map firmware needs to typed inputs, result evidence, readiness hint,
  maximum bus work, cancellation, recovery and invalidation responsibilities.
  Show how to select a BOM model, bind, observe or adopt, configure,
  obtain a fresh sample, handle flags and detach. Explain when the caller
  must choose how to proceed after a fault or possible write.
- Exercise two instances sharing callbacks, independent settings and
  results, route invalidation, time advancement and a denied or failed
  transfer. Verify that only the owner schedules the next step. Include
  an example of a consumer choosing to do nothing after a failure.
- Compile and link the public routes identified in 71, including guarded
  capabilities, using a consumer outside the source tree. Run dangerous
  paths only against fakes. Reuse existing consumers and tests. Add a
  case only for a demonstrated gap. No dependency on test headers, CLI,
  Python, framework glue or another repository in the shipped core.
- Record public symbols, exported files, linked dependencies and comparable
  size measurements for the minimal consumer and diagnostic example where
  available. Capture toolchain, flags and baseline commit for 76–78.

## Verification and exit criteria

Run the extracted source and installed/relocated CMake consumer checks,
package checker on the actual archive, relevant shared-bus and API tests,
and Doxygen checks. Verify ordinary builds without optional features and
qualified optional builds separately. Report Arduino, IDF and P4 links
independently. No example should require FieldCore or MachineCore.

## Documentation and delegation

Update existing usage, integration and package documentation. Name each
protected consumer and compatibility test for the independent audit.
List application-owned behaviors explicitly with the primitive they use.

Follow [CHIP_SCOPE](CHIP_SCOPE.md), [VERIFICATION](VERIFICATION.md)
and [DELEGATION](DELEGATION.md). Keep this stage offline with respect to
hardware. Assign disjoint reviews and keep integration and Git with the lead.

## Checkpoint and report

Write `docs/reports/prompt_74.md` using [COMMON](COMMON.md). Record the
input revision, artifacts, tests, verdicts and unresolved gates. Update
PROGRESS and the report index, commit verified work, push and check sync.
Stop at this handoff unless the request explicitly includes later stages.
