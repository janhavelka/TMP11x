# TMP11x repository conventions

These instructions apply to the whole repository. `AGENTS.md` is the single
source of project guidance; `CLAUDE.md` imports it.

## Standards and technical references

The owner authorizes agents to find, read and download standards and
specifications from the owner's accessible Google Drive, local files and
online sources without further approval. For internal project work, agents
may unpack, convert, OCR, annotate and compare copies and extract text,
tables, figures and technical facts. Preserve originals and follow source
terms. Keep restricted material and private links out of Git and uploads.

Verify the edition and amendments. Cite relevant clauses or tables in
original notes. Do not purchase material, bypass access controls or
redistribute restricted content. Record unavailable inputs and continue
independent work.

## CI and local verification

- Work with CI in mind from the start: inspect the relevant workflows and checks
  before implementation, reuse their commands, and keep changes compatible with
  their platforms, pinned dependencies, generated files and test registration.
- Run focused local checks for each change. Reserve remote CI dispatch and waiting
  for major changes: substantial behavior/API changes, cross-module integration,
  persistence/security changes, build/toolchain/dependency/workflow changes, and
  release or major integration milestones. Judge impact, not just diff size.
- Small documentation, comment, formatting and low-risk isolated edits need
  appropriate local verification, not a CI run after every commit or push. Batch
  related work before requesting CI; do not repeatedly dispatch unchanged suites.
- For major changes, use existing CI and verify the exact final commit through
  terminal results; dispatch it if needed. Fix confirmed failures without weakening
  checks. Report checks not run, blocked or failed honestly; never claim an older
  green run verifies a new commit. Honor required merge/release checks and existing
  hooks; do not change workflow triggers or bypass checks to avoid CI.
- Before tagging a release, check CI for every commit pushed for the release
  and for the exact commit to tag. Fix each failure at its cause without
  weakening checks, push the fix and tag only a commit whose complete CI run
  passed. After pushing the tag, confirm its own CI run passes. If a run fails
  before the release is published, fix it and move the unpublished tag to the
  fixed commit. Report each failed run with its cause and fixing commit.

For numbered prompt execution, follow the checkpoint policy in
[COMMON.md](docs/prompts/COMMON.md); it overrides deliberate remote-CI dispatch,
polling and waiting under the major-change rule for every stage before 43 in
the execution sequence, including the interleaved audits. Stage 43 owns
the first workflow/checkpoint; stage 44 reruns that procedure for CI-covered
fixes before final closure. Keep existing automatic workflow triggers intact.

## Git workflow

- Before editing, inspect status, branch, HEAD, configured remote and upstream.
  Fetch/check incoming changes; fast-forward only when safe.
- Keep the whole promptset on its existing branch. Do not create a branch or
  worktree per prompt or agent unless the user asks.
- Assume concurrent agents. Preserve unrelated changes; never stash, discard,
  overwrite, or commit them. A dirty worktree alone is not a blocker.
- After relevant checks pass, stage only your own files or hunks, then commit
  and push each meaningful completed chunk, including multiple times within
  one prompt and before finishing. No further permission is needed.
- When using subagents, the lead owns shared contracts, integration and Git
  mutations. Assign disjoint write scopes or read-only reviews.
- Confirm synchronization with the intended repository's upstream. Report
  conflicts or unavailable access; never force-push to resolve them.
- Sibling repositories are read-only references. Inspect pinned clean sources
  or record local modifications separately; do not fetch into, edit, build,
  push to or dispatch CI on them. Put any needed separate clone outside this repo.

## Scope and navigation

- Work within the user's requested scope. An audit, preparation task or single
  prompt does not authorize executing the entire implementation sequence.
- Use [START_HERE](docs/prompts/START_HERE.md) for prompt execution and
  [PROGRESS](docs/prompts/PROGRESS.md) for current evidence. Read COMMON and the
  selected prompt before stage work. Verify actual artifacts; plans are not
  implemented behavior or passing tests.
- Finished stages are retired: `retired: true` in SEQUENCE, with the prompt
  and report kept in Git at `retired_commit`. Link to them only through
  those permalinks and do not restore them; the
  [development history](docs/development-history.md) lists them.
- The [SEQUENCE](docs/prompts/SEQUENCE.json) `prompts` array defines execution
  order. Stage IDs stay stable for filenames, reports and completion markers.
  [HANDOFFS](docs/prompts/HANDOFFS.md) explains artifact
  boundaries and integration owners. Update connected contracts together.
- Prefer small, direct changes to existing owners. Add abstractions only for
  a concrete current caller or test. Do not introduce speculative frameworks,
  placeholder drivers or successful no-op implementations.
- Use short, precise engineering language. Deliver behavior, meaningful public
  Doxygen, relevant tests and affected documentation together.

## Workspace hygiene

- Put local build, test, package, and generated documentation output under the
  ignored `build/` directory. Use subdirectories such as `build/host`,
  `build/consumer`, and `build/package`. Reuse a matching build directory or
  use a short separate subdirectory when the toolchain or configuration differs.
- At a checkpoint, record the verification commands and results. Keep artifacts
  that unfinished work still uses and preserve unique evidence outside the
  checkout with its location in the handoff. Remove or archive retired output
  after confirming it is generated and no active session uses it. Preserve
  source, pinned references, tracked evidence, and unrelated local work.

## Project guidance

- TMP11x targets TMP116/TMP116N, TMP117/TMP117M/TMP117N and TMP119, with TMP117
  as the primary intended device. TMP114/TMP118 and other similarly named
  families are outside this driver. Select the exact model from the BOM;
  compatible ID/revision bits do not prove an exact part or accuracy grade.
- Public headers belong in `include/TMP11x/`, implementation in `src/`.
  Keep the core standard C++17 with no Arduino, ESP-IDF, FreeRTOS, logging,
  allocation, tasks, sleeps, bus/pin ownership or hidden retries.
- Follow [CONVENTIONS](docs/prompts/CONVENTIONS.md) and
  [ENGINEERING](docs/prompts/ENGINEERING.md) for the typed Status/API, lifecycle,
  passive health, configuration trust and operation contracts. Count physical
  tracked transport attempts separately from precondition or logical failures.
- Applications own I2C initialization, pins, clocks, routing, serialization and
  recovery. Callbacks are synchronous, terminal, timeout-bounded and must not
  retain borrowed buffers or re-enter the instance. Public APIs are not
  internally thread-safe or ISR-safe; the owner serializes access.
- Binding, job admission, cancellation, result consumption and teardown are
  bus-silent. Explicit synchronous operations and owner-driven poll steps have
  bounded I/O and visible failure paths. Settings operations never replace the
  binding; recovery replays the owned profile without hidden reset or rollback.
- Treat temperature value, fresh-conversion evidence and configuration trust
  separately. CONFIG/TEMP reads can consume flags. Preserve dirty state after
  ambiguous writes and uncertain observations after destructive reads.
- The library is general purpose: every documented chip feature becomes usable
  through an explicit public operation, and the application decides what to
  use. Stay compatible with FieldCore-node without tailoring the core to one
  product, board or fixture.
- Ordinary initialization, recovery, settings, acquisition and diagnostics
  never unlock or program EEPROM, write EEPROM data words or emit bus-wide
  traffic. EEPROM programming and power-on defaults, general-purpose word
  writes, general-call reset and SMBus alert response are separate opt-in
  operations specified by stage 56 and implemented by stages 57–61, each with
  its own guard, deadline,
  evidence and invalidation. Until a stage implements one, the current
  refusal stays. Physical nonvolatile writes and bus-wide commands need an
  owner grant that names them for the fixture.
  Check startup readiness and EEPROM lock/busy before volatile writes.
  TMP116 has no addressed reset or hardware offset; its `0x07` is EEPROM
  data. Apply model gates to every API, diagnostic and CLI route.
- Offset management is opt-in; preserve unmanaged calibration. One-shot and
  supported addressed reset are explicit operations, not replayable settings.
  Managed one-shot requires desired shutdown and an explicit guarded
  shutdown/baseline boundary; MOD readback alone is not proof. Observation
  firmware uses bind-only diagnostics without implicit initialization writes.
- Exact-part TI PDFs pinned in [the reference manifest](docs/reference/manifest.json)
  govern silicon facts. Recheck register masks, timing and side effects against
  those sources; retain contradictions and unknowns. [SILICON](docs/prompts/SILICON.md)
  and [FULL_COVERAGE](docs/prompts/FULL_COVERAGE.md) track the evidence and scope.
  Sibling implementations establish conventions, not this chip's protocol.
- Framework/board glue belongs in examples/adapters. Arduino and native ESP-IDF
  share one framework-neutral CLI under `examples/common/`; native IDF must
  not compile an Arduino facade. Keep examples and test doubles out of core.
- Once package metadata exists, `library.json` owns versioning. Use the
  repository's generator/check commands and keep `Version.h` checked in;
  do not hand-edit generated versions or copy another package's identity.
- On Windows use `scripts/pio.cmd` for the existing VS Code-managed PlatformIO.
  Do not use an unrelated executable on PATH or install another Core. Report a
  missing installation precisely and continue independent work.
- Run checks appropriate to the changed scope, using
  [VERIFICATION](docs/prompts/VERIFICATION.md) and the actual available tools.
  Preserve separate evidence for native tests, full MCU links, remote CI and
  physical fixtures. Do not invoke future tools or claim unavailable checks.
- Preserve source attribution and license notices for adapted MIT material.
  Vendor documents and incompatible reference code retain their own terms;
  keep URLs/revisions/hashes, exclude references from runtime packages and
  never copy GPL code into the MIT core.

## Commit and pull request attribution

Credit human contributors for their work. Omit AI co-author trailers, AI-generated
signatures or sign-offs, generated-by footers, session links, and other AI
attribution from commit messages and pull request titles and descriptions.
