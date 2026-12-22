# Producer/consumer handoffs

This inventory describes **planned deliverables**, not completed work.
`SEQUENCE.json` declares each stage's `produces` and `consumes` IDs; the same
lines appear in every numbered prompt. Each ID has one initial producer.
Later stages may extend that artifact, but must preserve its contract or update
all affected consumers, tests and documentation together.

The checker verifies unique producers, known inputs, dependency reachability
and agreement with this table's Produced IDs column and numbered declarations.
Coverage-ID/owner and PDF-page checks are structural only. It cannot prove that
an implementation exists, that a test is meaningful or that a fixture passed.
At execution, inspect actual artifacts and their required evidence.

## How to use a handoff

- Required input producers must be reachable through `depends_on` and precede
  the consumer in the manifest. Do not add a later-stage
  prerequisite to hide an early impossible promise; move the actual work or
  assign a clear earlier producer.
- Check inputs at the required evidence level. A stage can have usable source
  while its MCU link is blocked; that source may be consumed independently.
  Do not mark the producer COMPLETE with required checks missing, or treat
  a source handoff as proof of a binary/hardware result.
- Research stages produce documents, literal vectors and policies. Code stages
  produce working scoped behavior with tests. A private seam may be tested
  before its public lifecycle integration; that integration has a named owner.
  Unimplemented public operations cannot return invented success.
- When adding a feature, update the existing shared engine and test entrypoint.
  Report extensions to earlier artifacts explicitly; do not create a second
  register table, replay algorithm, parser, version authority or test runner.
- Each stage report names input revision/path, produced artifacts, executed
  checks, forward integration obligations with owner, and remaining evidence.
  A future-owner obligation does not count as an already executed test.

## Handoffs in execution order

Exact consumers are in SEQUENCE; descriptions below explain boundaries rather
than duplicating every transitive consumer list. There are 88 produced IDs and
420 declared input links after the 2026-12-10 addition of stages 69 and 70.

| Stage | Produced IDs | Usable output and boundary |
|---:|---|---|
| 1 | `ecosystem-audit` | `docs/library-comparison.md` and `docs/source-adoption.md`; source revisions/license decisions; consumers: see SEQUENCE. Research, no copied driver. |
| 2 | `tooling-plan` | `docs/toolchain-and-package-plan.md`; selected build/layout/test tools; consumers: see SEQUENCE. Installed SDK discovery is not a firmware build. |
| 3 | `ti-archive` | Pinned PDFs/manifest, review notes and public-code catalog; exact sources; consumers: see SEQUENCE. Optional inaccessible example code does not block intake. |
| 4 | `variant-contract`, `board-guide` | `docs/variants.md` and initial `docs/board-integration.md`; model/grade and board facts; consumers: see SEQUENCE. Stages 34/35 extend the guide independently. |
| 5 | `register-ledger`, `feature-ledger`, `register-validator` | `docs/registers/tmp11x.json`, `docs/feature-coverage.md`, `tools/check_register_ledger.py` and `tools/test_check_register_ledger.py`; one fact/policy inventory, with standalone regression command before stage 10 registers it. |
| 6 | `behavior-contract`, `behavior-vectors` | `docs/device-behavior.md` and `docs/registers/behavior-vectors.json`; source-backed traces; consumers: see SEQUENCE. No pre-driver executable test claim. |
| 7 | `safety-policy` | `docs/eeprom-and-reset-policy.md` and refined stage 5 access/reset policy; guards/exclusions; consumers: see SEQUENCE. |
| 45 | `audit-1-7` | [stage 45 report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_45.md) records independent findings, scoped fixes and repeated checks for prompts 1–7. |
| 8 | `api-contract` | `docs/api-contracts.md` and architecture; one-shot/binding/settings/failure contracts for all code. Declarations alone are not implementations. |
| 9 | `owner-contract` | `docs/owner-operations.md`; immutable binding, clock, admission/result/cancellation rules; consumers: see SEQUENCE. |
| 46 | `audit-8-9` | [stage 46 report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_46.md) records independent findings, scoped fixes and repeated checks for prompts 8–9. |
| 10 | `build-foundation`, `version-tools`, `host-test-entrypoint` | Real CMake library/test skeleton, scripts/generate_version.py, tools/check_version_sync.py and docs/testing.md; registers stage 5's validator and regressions, then later stages add tests to this host entrypoint. |
| 11 | `value-types` | Pure Status/Config/model/value types and single capability table; consumers: see SEQUENCE. No I2C or device-success placeholders. |
| 12 | `register-transport`, `command-table`, `register-fake` | Private checked transport, include/TMP11x/CommandTable.h and initial reusable test/support/FakeTmp11xDevice.{h,cpp}; literal ledger-derived test behavior, extended by later owners. Public unbound guards integrate at stage 14. |
| 13 | `identity-engine` | Private identity engine using stage 12's binding view. Public identity/probe integration belongs to stage 14. |
| 14 | `binding-api`, `public-identity-api` | Real bus-silent bind/end/unbind and public bound identity/probe. Stage 18 extends bind profile validation; job-slot lifecycle tests belong to stages 28–30. |
| 15 | `transport-health` | Tracked transport health independently of initialized state; identity/probe stays health-neutral. Initialization integration belongs to stage 18. |
| 16 | `temperature-codec`, `latest-read-engine` | Signed codecs plus latest-read engine/cache; consumers: see SEQUENCE. Managed API remains guarded until real initialization 18; private seams are tested now. |
| 17 | `config-codec` | Pure CONFIG codecs, stable comparison and profile validation using stage 16; no duplicate capability table. Physical apply belongs to stage 18. |
| 47 | `audit-10-17` | [stage 47 report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_47.md) records independent findings, scoped fixes and repeated checks for prompts 10–17. |
| 18 | `safe-apply-engine`, `sync-initialize-recover` | Real bounded begin/recover over resumable apply/readback phases, full available bind validation and desired/dirty state; offset management arrives at stage 23. |
| 19 | `config-trust` | Shared observed configuration/trust and retained destructive-read evidence around stage 18's engine; setters extend it, stage 28 adds job ownership. |
| 48 | `audit-18-19` | [stage 48 report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_48.md) records independent findings, scoped fixes and repeated checks for prompts 18–19. |
| 20 | `conversion-settings` | Mode/cycle/AVG wrappers, explicit shutdown and timing helpers over stages 18/19; execute stage 6 vectors and provide a verified continuous baseline. |
| 21 | `sync-acquisition` | Resumable latest/continuous-fresh/owned-one-shot acquisition; explicit blocking kinds, guarded shutdown baseline and no MOD-only freshness proof. |
| 49 | `audit-20-21` | [stage 49 report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_49.md) records independent findings, scoped fixes and repeated checks for prompts 20–21. |
| 22 | `limits-alert` | Typed limit/alert wrappers over stages 18/19; bus-silent consumption of retained alert evidence, no duplicate limits engine. |
| 23 | `offset-feature` | Opt-in guarded offset management extends the full-profile engine; unmanaged calibration remains observed only. Freshness uses stage 21; diagnostics/CLI integrate at stages 26/38. |
| 24 | `readonly-eeprom` | Read-only EEPROM-shadow APIs and shared write denials; diagnostics integrate at stage 26 and CLI at stages 37/38. |
| 25 | `device-reset` | Guarded addressed reset/refusal with unresolved effects retained; nonfactory reset/recovery tests use stage 23's managed/unmanaged offset policy. |
| 26 | `diagnostics` | One bound-only diagnostic route and identity-gated ordered dumps; all CONFIG reads retain evidence. No public raw register-data write API. |
| 27 | `sync-api` | Complete synchronous public API/snapshots and compile consumer; reconcile feature coverage; consumers: see SEQUENCE. |
| 50 | `audit-22-27` | [stage 50 report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_50.md) records independent findings, scoped fixes and repeated checks for prompts 22–27. |
| 28 | `job-lifecycle` | Admission/result slot with a passive snapshot for stage 37's `jobs` query. The result retains the last callback's complete read observation even at expiry. Unrelated I2C is BUSY while active/result pending. Unconnected public kinds reject. Stages 29/30 connect the engines and 31 exercises late and short transfers. |
| 29 | `configuration-jobs` | Initialize/configure/recover reuse stages 18/19/23 phases with immutable binding; execute lifecycle cases against real jobs. |
| 30 | `measurement-jobs` | Latest/try-fresh/one-shot reuse stage 21; execute lifecycle/interleaving cases and operation-local guards. |
| 31 | `fault-closure` | Adversarial fault closure of existing synchronous/cooperative recovery and transport/result policies; not the first recovery implementation. |
| 32 | `variant-fixtures` | Consolidated independent variant fixtures built incrementally since 12; literal source vectors and explicit unknown assumptions. |
| 33 | `native-qualification` | Native correctness and source-consumer qualification; stages 37–39 extend the registered host suite with CLI/runner tests. |
| 51 | `audit-28-33` | [stage 51 report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_51.md) records independent findings, scoped fixes and repeated checks for prompts 28–33. |
| 34 | `arduino-adapter-source`, `arduino-build-record` | Arduino fixed demo/byte-I/O adapter, identity, attempt counters and build record. Stage 38 attaches final CLI; resumed backend work refreshes the current handoff. |
| 35 | `idf-adapter-source`, `idf-build-record` | Independent IDF fixed demo/byte-I/O adapter, identity, counters and build record. No Arduino dependency; stage 38 attaches CLI, resumed backend work refreshes it. |
| 36 | `p4-consumer-source`, `p4-build-record` | P4 consumer source and build record using 35; no physical board needed for linking. Reuses an existing stage-42 coexistence sample if resuming later; missing SDK/target remains explicit. |
| 52 | `audit-34-36` | [stage 52 report](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_52.md) records independent findings, scoped fixes and repeated checks for prompts 34–36. Retains any missing P4 source or target link evidence. |
| 37 | `cli-baseline`, `cli-protocol` | Shared observation CLI, docs/cli-protocol.md and golden transcripts in test/cli; complete grammar but only implemented help/routes. Host tests independent of MCU SDKs. |
| 38 | `cli-complete`, `firmware-cli-handoff` | Complete CLI/jobs/help, host tests and docs/firmware-cli-handoff.md; attach available stage 34/35 adapters and refresh links, retaining pending target gates. |
| 39 | `hil-runner` | tools/hil_tmp11x_runner.py and host unit/subprocess tests against the actual stage 37/38 fixture; concrete physical target/scope validation, optional physical-mode pyserial. |
| 53 | `audit-37-39` | [stage 53 report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_53.md) records independent findings, scoped fixes and repeated checks for prompts 37–39. |
| 40 | `readonly-hil-record` | Read-only physical evidence or blocked record. Requires authorized fixture and one current CLI-integrated stage 34 or 35 image after stage 38. |
| 42 | `package-qualification`, `package-doc-tools` | Package/relocation/coexistence/docs qualification and tools/check_package.py + tools/check_doxygen.py; reuses actual stage-36 coexistence source if available, otherwise creates the shared sample independently. Target links remain separate evidence. |
| 55 | `audit-42` | [stage 55 report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_55.md) records independent findings, scoped fixes and repeated checks for prompt 42. |
| 43 | `ci-record` | Exact-SHA remote CI record including current CLI/Python suites and final firmware sources; absent access remains blocked, no physical port by default. |
| 66 | `hil-runner-images` | Checked accepted-image inventory from per-build CI receipts, digest-bound reviewed-prose grants and a read-only polling campaign, so stage 41's observation, polling and cycle trial need no bench driver. |
| 67 | `hil-runner-campaigns` | Stock runner entry points with offline tests for stage 41's mode and one-shot, averaging, limits and ALERT, offset restore, recovery and finite soak campaigns, plus polling verdicts that keep INCONCLUSIVE and NOT RUN distinct from FAIL. |
| 41 | `volatile-hil-record` | Volatile/restore/soak evidence or blocked record; physical work requires stage 40's actual fixture qualification, not merely a report. Campaigns without a runner entry point and offline test are NOT RUN. |
| 54 | `audit-40-41` | [stage 54 report](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_54.md) records independent findings, scoped fixes and repeated checks for prompts 40–41. Requires actual stage 40/41 physical evidence; final closure can proceed while this audit is blocked. |
| 69 | `ready-trace` | Shared CLI `trace-ready` route with firmware-scheduled CONFIG reads, timed READY brackets and bounded all-poll windows published after capture; an optional microsecond clock hook in the example glue; a separate trace estimator with derived model-specific criteria; and stock runner entry points for trace-based averaging timing and the trace sweep. Code and offline tests only. |
| 70 | `ready-timing-hil-record` | Trace-based block cadence with the COM3 native IDF 400 kHz AVG 1 case as the primary closure, other stacks and rates, and DATA_READY loss rates per profile and poll schedule with declared exposure, as fixture observations. Restoration outcomes are reported separately; the historical INCONCLUSIVE results stay. |
| 56 | `full-feature-contract` | [stage 56 report](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_56.md), the revised safety policy, ledger write policies and API contract for opt-in adoption, EEPROM programming, general-purpose words, general-call reset, ARA, pointer-retained reads and owner-loop items. Use the [commissioning states](../eeprom-and-reset-policy.md#commissioning-and-power-on-defaults), [API gates](../api-contracts.md#stage-57-adoption-trigger-and-reset-contract) and [owner interface](../owner-operations.md#owner-scheduling-and-write-evidence). Stage 60 enforces the three opt-in write records. |
| 57 | `adopt-api` | Public synchronous and cooperative verify-only adoption with zero writes, guarded addressed reset from an unverified TMP117/TMP119, trigger-only one-shot and the limit-ordering decision, with six-model tests. |
| 58 | `consumer-integration` | Wait hint, not-started write status, passive state fields, first readiness scheduling and route-cache invalidation for cooperative bus owners such as FieldCore-node. |
| 62 | `audit-56-58` | [stage 62 report](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_62.md) records independent findings, scoped fixes and repeated checks for prompts 56–58. |
| 59 | `bus-commands` | Bus-level general-call reset over a caller-listed segment with aggregate ACK and invalidation, bounded SMBus alert response with identified-NACK or indeterminate termination, retained TEMP reads (two-byte receive), independent [adapter enables](../board-integration.md#optional-bus-frames), `Config::receiveScope` for pre-dispatch refusal and model/address-bound write allowlists. |
| 60 | `eeprom-programming` | Programming session with three persistent states, shutdown-start defaults until evidence allows continuous start, requested-field compare-before-write, power-on image readback, locked scratch and persistent general-purpose writes with traceability acknowledgement, and the fake NVM model. |
| 61 | `cli-full-features`, `hil-runner-v2` | CLI routes and golden transcripts for every new operation, runner campaigns gated by the per-action permission intersection, a durable per-unit programming ledger with pre-dispatch reservation, inventory v2 with declared route classes, and a dedicated destructive image profile. [ResetEvidence](../api-contracts.md#stage-57-adoption-trigger-and-reset-contract) preserves the unverified reset preflight for the [v2 runner](../cli-protocol.md#unverified-addressed-reset). Stage 64 checks physical effects. Release preparation belongs to stage 68. |
| 63 | `audit-59-61` | [Audit report](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/reports/prompt_63.md) with the programming and bus traces, fixes and repeated checks for prompts 59–61. Require CI on the final commit before stage 64. |
| 71 | `chip-test-map` | Per-model feature, denial, test and bench routes in docs/feature-coverage.md with a finite gap list and owning stages. |
| 72 | `chip-operation-tests` | Verified device operations, model-specific refusals and registered native fault tests for gaps from 71. |
| 73 | `chip-test-routes` | Verified CLI and runner recipes, offline transcripts, image capability and receipt checks, and explicit physical prerequisites. |
| 74 | `firmware-consumer-proof` | Standalone installed and source consumers and an updated operation-to-owner guide with measured dependency and resource baselines. |
| 75 | `chip-feature-audit` | Independent row-level reconciliation, executable coverage baseline and residual evidence gates for 76 and 44. |
| 76 | `scope-inventory` | Path and symbol decisions, protected features, measured baselines and a finite change list or justified no-change finding. |
| 77 | `scope-reduction` | Small verified changes limited to approved candidates, or evidence that no change was warranted, with compatibility results. |
| 78 | `scope-audit` | Independent scope verdict and before/after parity for API, CLI, tests, builds, safety gates and retained duties. |
| 79 | `reversible-chip-evidence` | Remaining per-model volatile, pin and measurement tests with grants, bounded stock recipes, independent observations and verified restoration, or a specific missing gate. |
| 64 | `nonvolatile-hil-record` | Physical adoption, trigger-only, addressed reset, retained read, scratch, programming, general-call and ARA evidence or a blocked record, with separate per-campaign verdicts scoped to unit and fixture. Each action needs a grant naming it; routed and multi-responder campaigns stay NOT RUN until supported. |
| 65 | `audit-64` | `docs/reports/prompt_65.md` audits stage 64 evidence offline; a physical rerun needs its own grant and budget. Final closure can proceed while it is blocked. |
| 44 | `final-audit` | [The stage 44 report](https://github.com/janhavelka/TMP11x/blob/c14965d6b41fed4253e732ba46c0980a2e19604a/docs/reports/prompt_44.md) audits all rows, stages 56–67, 69 and 71–78 and available stage 36/40/41/43/54/64/65/70/79 evidence. After CI-covered fixes, run stage 43's procedure within this stage before closing; missing gates remain explicit. |
| 68 | `clean-release` | Current user documentation, condensed run evidence, durable rules moved out of the promptset, the promptset, reports and audits removed with `docs/development-history.md` naming the last commit that holds them, a documentation checker replacing the promptset checker, and release preparation verified in CI. Tagging needs the owner's OK. |

## Physical retests

Before physical use of a changed path, verify independent review and
terminal CI for the selected firmware and runner changes, including the
applicable safety and recovery logic. Check the actual image receipt,
source revision and dependencies. For 71–74 changes use the 75 checkpoint,
and for 76–77 changes use 78. A prior 63 pass cannot cover new code.
Recheck any subsequent fixes. Preserve independent eligibility of
unchanged previously reviewed paths. Neither CI nor a matching artifact
grants physical permission.

## Conditional integration and evidence gates

Stages 71–75 establish the [chip baseline](CHIP_FEATURES.md). Stages 76–78
consume it for [conditional reductions](SCOPE_REDUCTION.md). Missing
target builds or fixtures do not prevent verification of available software.
Use only checked inputs. Keep incomplete evidence explicit and retain
affected code if the comparison is unavailable. Stage 64 requires the
actual admitted route and image for each action. Stage 44 reconciles both
software audits and the available physical evidence.

Stages 34/35 own independent firmware backends. Stage 37 freezes the shared
wire protocol; stage 38 integrates its final commands/identity into available
backends and records full-link results or missing gates in the firmware
handoff. These are conditional source/build integrations, not mandatory SDK
dependencies for host CLI/runner development. Stages 42/43 refresh affected
links if later changes invalidate the recorded images.
If stage 34/35 resumes after stage 38, the resumed backend owner integrates the
current shared CLI and updates `docs/firmware-cli-handoff.md` and its link record.

Stage 40 has an **OR** gate: one actual current Arduino or IDF image containing
the completed stage 37/38 protocol/routes, plus runner compatibility and an
authorized fixture. A pre-CLI example build, a missing-build record or an
unmatched library version is insufficient. Stage 41 needs actual stage 40
fixture qualification before physical mutation; a blocked report never grants
that qualification.

Stage 52 audits the required Arduino and ESP-IDF sources and records whatever
P4 evidence exists. Stage 54 audits actual physical evidence from both hardware
stages. Stage 44 may review software while the P4, hardware or remote CI evidence
is absent, and reviews the physical audit record when available.
It must name those missing gates. This does not convert missing evidence to
PASS or permit claiming an older green SHA covers later code.

The named post-stage tools are: register validator from 5, version generator/
checker from 10, and package/Doxygen checkers from 42. Stages 37–39 append CLI
and runner tests to the standard host entrypoint established at 10; 43 executes
that current inventory. Preparation checks do not invoke tools before creation.
