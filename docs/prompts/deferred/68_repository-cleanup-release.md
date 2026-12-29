# 68 — Clean up the repository and prepare the next release

Apply [COMMON.md](../COMMON.md) and root [AGENTS.md](../../../AGENTS.md). Phase: **Package, CI and final review**. Type: **software**.
Prerequisites: [36](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/36_p4-consumer.md), [41](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/41_hil-volatile-soak.md), [54](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/54_audit-40-41.md), [70](70_hil-ready-timing.md), [64](64_hil-nonvolatile-bus.md), [65](65_audit-64.md), [44](https://github.com/janhavelka/TMP11x/blob/c14965d6b41fed4253e732ba46c0980a2e19604a/docs/prompts/44_final-independent-audit.md), [79](79_hil-reversible.md).
Produces: `clean-release`.
Consumes: `p4-build-record`, `volatile-hil-record`, `audit-40-41`, `ready-timing-hil-record`, `nonvolatile-hil-record`, `audit-64`, `final-audit`, `reversible-chip-evidence`.

## Objective and boundaries

Run last, after testing, soaks and the final audit. Leave a lean repository
that a new user or maintainer can read without the development scaffolding:
current user documentation, condensed run evidence and no finished prompts,
reports or audits in the tree. Git history keeps everything removed. Then
prepare the next release. Creating and pushing a tag needs the owner's
explicit OK; this stage stops before it.

The owner directed this cleanup on 2026-12-07, including condensing tracked
run evidence, which AGENTS otherwise preserves. Start only when the owner
starts this stage in a visible message; a whole-set run stops before it.
Every other stage must be COMPLETE or **CLOSED**. A stage is CLOSED only when
the owner's visible message closes it with its remaining work NOT RUN.
Record the date and quote in PROGRESS; the closure does not make the stage
COMPLETE. Removing the promptset ends further stage execution, so never
start the removal while any stage can still run.

On 2026-12-11 the owner requested an early partial cleanup and the 1.0.0
release. The stages an audit confirmed finished were retired: their manifest
entries carry `retired: true`, and their prompts and reports stay at the
`retired_commit` permalinks. [Release 1.1.0](https://github.com/janhavelka/TMP11x/releases/tag/v1.1.0)
followed on December 24 with the deferred work still open. Neither release
closed the remaining stages. Start version planning from the current tag
and package metadata.

## Source audit

List every tracked file with `git ls-files` and classify it as product
(`include/`, `src/`, `examples/`, `test/`, `tools/`, `scripts/`, build and
package files, CI), user documentation, run evidence (`docs/hil/`,
`docs/accepted-images.json`), development scaffolding (`docs/prompts/`,
`docs/reports/`, `START_HERE.md`, prompt audits) or reference material
(`docs/reference/`, `docs/registers/`, licenses and notices). For each file
find its consumers: Markdown links, plain-text paths in documents and JSON,
code that reads it (for example `tools/check_register_ledger.py` reads
`SEQUENCE.json` and `test/test_hil_runner.py` reads stage 40 transcripts),
CI steps, CTest registrations, the package manifests,
`tools/check_package.py` export lists and Doxygen inputs. Read the stage 44
report and its residual obligations first.

## Complete implementation work

- **User documentation first.** Bring the root README, CHANGELOG, every
  guide under `docs/`, the example READMEs and public Doxygen up to date
  with the final code: supported models and their differences, all public
  operations including the opt-in EEPROM programming, scratch writes,
  general-call reset, alert response, adoption and retained reads, their
  guards and costs, the Arduino and ESP-IDF quick starts, the HIL runner,
  the residual obligations from stage 44 and the known silicon unknowns.
  Replace links into prompts and reports with links to permanent documents.
- **Move durable rules out of the promptset.** Normative content that stays
  true after development (from CONVENTIONS, ENGINEERING, SILICON,
  CHIP_SCOPE, CLI_CONTRACT, FULL_COVERAGE, EVIDENCE and VERIFICATION) moves into
  permanent documents under `docs/`, merged into an existing guide where one
  fits. Preserve the driver, fixture and application responsibility matrix
  and protected API, CLI and test paths from [CHIP_SCOPE](../CHIP_SCOPE.md)
  in the architecture and owner guides. Verify them against stage 78 and
  reference them in permanent project guidance before removal.
  Draft the new root `AGENTS.md`: keep the CI, Git, scope, hygiene and
  project guidance, point at the permanent documents, drop stage numbers and
  prompt navigation, and state the condensed-evidence rule that replaces
  "preserve tracked evidence". `CLAUDE.md` keeps importing `AGENTS.md`.
- **Condensed evidence plan.** For each session under `docs/hil/` and each
  soak, plan a README with the fixture, grant digest and scope, image
  identity, date, commands, verdicts and key numbers (counts, temperatures,
  timing, failures and their causes), plus `summary.json` and the manifest
  with hashes. Plan to remove raw transcripts, probe sources and one-off
  bench scripts once the README and summary carry every claim that depends
  on them; record each file's SHA-256 and the last commit that contains it.
  Move a transcript that a test reads into `test/` fixtures, or keep it.
  Summarize failed or superseded runs in one README line each.
- **Retirement plan.** Draft `docs/development-history.md`: how the library
  was built, a compact table of final stage statuses (COMPLETE or CLOSED),
  the physical evidence sessions, the residual obligations and the commit
  that last contains the full promptset, reports and audits. Plan to remove
  `docs/prompts/`, `docs/reports/`, `START_HERE.md` and finished planning
  documents such as superseded parts of `docs/toolchain-and-package-plan.md`
  or `docs/open-questions.md` once their live content is merged. Keep
  datasheets, the reference manifest and its scripts, the register ledger
  and its checker, licenses, notices and the MIT adaptation and attribution
  record in `docs/source-adoption.md`.
- **Checks after removal.** Remove the ledger checker's dependency on
  `SEQUENCE.json` (owner stage IDs) and keep its CTest passing. Remove
  `scripts/check_promptset.py`, its tests and their CI steps with the
  promptset, because their subject is gone. Move Markdown link and PDF page
  checking for the remaining documents into a small documentation checker
  with its own test and CI step, and make it also reject plain-text
  references to removed paths. Do not weaken any other check or change
  workflow triggers.
- **Owner review.** Have one read-only reviewer check the removal list
  against every consumer, the condensed READMEs against the claims they
  keep, the new `AGENTS.md` and the release files. Then send the owner the
  removal list, the new `AGENTS.md` and the evidence plan, and wait for the
  owner's OK before removing anything.
- **Removal.** In one commit, remove the planned files and add the new
  `AGENTS.md`, `docs/development-history.md`, the condensed READMEs, the
  documentation checker, the CI step change and the ledger and test fixes,
  so no pushed commit leaves CI broken. Commit and push the documentation
  updates before it, and the release preparation after it.
- **Local workspace.** Remove retired output under the ignored `build/`
  directory after confirming no active session uses it. Copy unique
  uncommitted evidence to a location outside the checkout first and record
  that location in the development history.
- **Release preparation.** Propose the next version from `library.json`,
  the current release and compatibility impact. Use the version generator and
  `tools/check_version_sync.py`; never hand-edit generated versions. Write
  the CHANGELOG release section, run the package checks and consumer builds,
  link every firmware profile and write a short release checklist in
  `docs/`. List what the release supports and what was not physically
  qualified. Then stop and ask the owner for the tag.

## Verification and exit criteria

The full native suite (including the register ledger and HIL runner
tests), the UBSan trap build, the package and consumer checks, every
firmware link, the documentation and reference checkers, Doxygen and the
version check pass. No tracked file links to or names a removed path. CI
passes on the exact final commit. The tag is not created in this stage
without the owner's OK.

## Documentation and delegation

Follow [COMMON.md](../COMMON.md), [VERIFICATION.md](../VERIFICATION.md) and
[DELEGATION.md](../DELEGATION.md) until they are removed. Delegate disjoint
documentation rewrites and the read-only review; the lead owns the removal,
`AGENTS.md`, the release files and all Git changes.

## Checkpoint and report

Write `docs/reports/prompt_68.md` before the removal and fold its content
into `docs/development-history.md`, so the final tree keeps the result.
Update `docs/prompts/PROGRESS.md` before removing it. Sync each commit on
the existing branch and verify synchronization.
