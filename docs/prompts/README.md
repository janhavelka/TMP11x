# TMP11x implementation and audit promptset

Use the `prompts` array in [SEQUENCE.json](SEQUENCE.json) to select the first
eligible unfinished stage. The table below lists the same execution order.
IDs 1–44 identify the original prompts and 45–55 the interleaved audit
checkpoints. IDs 56–65 extend the library to every documented chip feature
after the owner's 2026-12-05 direction; 66 and 67 generalize the HIL runner.
69 and 70 (added 2026-12-10) add a firmware-timed DATA_READY trace and
qualify conversion timing with it ([independent review](../reports/audit-prompts-69-70.md)).
Stage 44 closes after them. Stage 68 runs last, on the owner's request.

## Running with AgentCore

Open **Run prompts** and select `docs/prompts` in a fresh run. The current
queue contains only [stage 44](44_final-independent-audit.md). Check its
prerequisites against [progress](PROGRESS.md) before starting. The
[stage 63 audit](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/reports/prompt_63.md) closed the software review. Physical
qualification remains open.

AgentCore skips entries with `archived: true`. For an open stage,
`agentcore_deferred` records the missing input. The prompt stays in the
checkout and all stage checks still apply. Once the input is available,
remove both fields from that entry, update the queue expectation in
`scripts/test_check_promptset.py` and run the promptset checks. A queue
change grants no permission to operate hardware or publish a release.

| Stage IDs | Scope and prerequisites |
| --- | --- |
| 34, 35 | Finish adapter timing and post-fault measurements with a logic analyzer. |
| 40, 70 | Use authorized fixtures for the remaining read-only and READY timing work. Preserve the COM18 restoration hold. |
| 64, 65 | Qualify explicitly authorized physical actions after 63, then audit the evidence. |
| 44 | Perform the final independent review with the available physical evidence. |
| 68 | Start only on the owner's explicit request once all other stages are COMPLETE or CLOSED. |

The manifest keeps all stage IDs and dependencies. Completed entries have
both `retired: true` and `archived: true` so AgentCore skips them. Each
`retired_commit` on an entry overrides the manifest default. The
[development history](../development-history.md) links the original prompts
and reports. For offline reading, use `git show <commit>:docs/prompts/<file>`
or `git show <commit>:docs/reports/prompt_<id>.md` from a checkout with history.

## Stage index

Start with [START_HERE.md](START_HERE.md), load [COMMON.md](COMMON.md) for each
stage, and verify actual artifacts and tests when resuming from
[PROGRESS.md](PROGRESS.md). The preparation audits and the
[2026-11-17 finding responses](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/audit.md#response--2026-11-17)
are history. Mandatory R/F/X requirements are in [FULL_COVERAGE](FULL_COVERAGE.md),
and the [handoff inventory](HANDOFFS.md) maps every stage's outputs. For the
prompts added in `a15b665`, use the
[full-feature extension review](audit-full-feature-extension.md) and its
[2026-12-07 response](audit-full-feature-extension.md#response--2026-12-07).

Each prompt is a bounded work unit with evidence inputs, verification and a
report/commit checkpoint. Audit prompts name the original range, require
parallel reviewers and scope fixes to those prompts. A single-stage invocation
ends at its checkpoint. Use the whole-set invocation in START_HERE to continue.

## Shared working contracts

| File | Purpose |
|---|---|
| [COMMON.md](COMMON.md) | Required task intake, safe execution, blocked stages and commit/sync |
| [HANDOFFS.md](HANDOFFS.md) | Every producer/consumer boundary, artifact ownership and conditional evidence gates |
| [SOURCE_MAP.md](SOURCE_MAP.md) | Exact sibling GitHub repositories, source code routes and adopted behavior |
| [SILICON.md](SILICON.md) | Initial TI part comparison and flagged source contradictions |
| [EVIDENCE.md](EVIDENCE.md) | Primary PDF authority, hashes, literal vectors and source-status limits |
| [CONVENTIONS.md](CONVENTIONS.md) | Public type, status, model and I2C callback naming |
| [ENGINEERING.md](ENGINEERING.md) | EEPROM, freshness, ownership, conversion state and recovery rules |
| [FULL_COVERAGE.md](FULL_COVERAGE.md) | Complete per-silicon feature and per-variant capability obligations |
| [COVERAGE.md](COVERAGE.md) | Non-normative navigation summary; FULL_COVERAGE owns exact rows and stages |
| [VERIFICATION.md](VERIFICATION.md) | Native, firmware, HIL, package, docs and CI evidence gates |
| [CLI_CONTRACT.md](CLI_CONTRACT.md) | Bounded shared console commands and HIL record format |
| [DELEGATION.md](DELEGATION.md) | Disjoint subagent delegation with lead integration |
| [PROGRESS.md](PROGRESS.md) | Actual stage status, preparation evidence and remaining gates |

## Ordered prompts

| # | Complete task | Requires | Type |
|---:|---|---|---|
| 1 | [Audit current sensor-driver ownership and APIs](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/1_ecosystem-core-audit.md) | — | software |
| 2 | [Audit build, examples, prompt and test infrastructure](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/2_tooling-peer-audit.md) | 1 | software |
| 3 | [Acquire and pin official TI source documents](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/3_ti-reference-intake.md) | 1, 2 | software |
| 4 | [Freeze included models, IDs and capability classes](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/4_family-identity.md) | 3 | software |
| 5 | [Create exhaustive per-variant register and bitfield ledger](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/5_register-ledger.md) | 3, 4 | software |
| 6 | [Verify conversion, averaging, freshness and alert timing](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/6_timing-status.md) | 3, 5 | software |
| 7 | [Set nonvolatile, identity and reset safety policy](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/7_eeprom-reset-policy.md) | 3, 4, 5, 6 | software |
| 45 | [Audit preparation and silicon evidence (prompts 1–7)](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/45_audit-1-7.md) | 1, 2, 3, 4, 5, 6, 7 | audit |
| 8 | [Freeze public API and variant architecture](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/8_api-architecture.md) | 1, 2, 4, 5, 6, 7, 45 | software |
| 9 | [Freeze cooperative ownership, timing and result contract](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/9_owner-deadline-contract.md) | 8, 6, 7 | software |
| 46 | [Audit API and owner contracts (prompts 8–9)](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/46_audit-8-9.md) | 8, 9 | audit |
| 10 | [Create the independent buildable library skeleton](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/10_package-foundation.md) | 2, 8, 9, 46 | software |
| 11 | [Implement portable Status, model and value types](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/11_status-values.md) | 8, 9, 10 | software |
| 12 | [Implement bounded 16-bit I2C register transactions](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/12_i2c-register-transport.md) | 5, 8, 9, 10, 11 | software |
| 13 | [Implement identity validation and explicit model capabilities](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/13_identity-selection.md) | 4, 5, 8, 11, 12 | software |
| 14 | [Implement bus-silent binding and lifecycle state](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/14_binding-lifecycle.md) | 8, 9, 11, 12, 13 | software |
| 15 | [Implement tracked transport health and error observation](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/15_passive-health.md) | 8, 11, 12, 14 | software |
| 16 | [Implement signed temperature and threshold codecs](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/16_temperature-codec.md) | 5, 6, 11, 12, 13, 14, 15 | software |
| 17 | [Implement type-safe CONFIG codecs and validation](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/17_config-codecs.md) | 5, 6, 7, 8, 11, 12, 16 | software |
| 47 | [Audit library foundation and read path (prompts 10–17)](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/47_audit-10-17.md) | 10, 11, 12, 13, 14, 15, 16, 17 | audit |
| 18 | [Implement EEPROM-safe initialization and configuration writes](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/18_safe-initialize.md) | 7, 8, 9, 12, 13, 14, 16, 17, 47 | software |
| 19 | [Implement observed configuration, verification and dirty state](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/19_config-trust.md) | 7, 8, 15, 17, 18 | software |
| 48 | [Audit safe initialization and configuration trust (prompts 18–19)](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/48_audit-18-19.md) | 18, 19 | audit |
| 20 | [Implement continuous operation, averaging and cycle timing](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/20_conversion-settings.md) | 6, 8, 16, 17, 18, 19, 48 | software |
| 21 | [Implement fresh-conversion acquisition and one-shot behavior](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/21_fresh-one-shot.md) | 6, 9, 16, 18, 19, 20 | software |
| 49 | [Audit conversion settings and freshness (prompts 20–21)](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/49_audit-20-21.md) | 20, 21 | audit |
| 22 | [Implement temperature limits, therm/alert and ALERT pin](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/22_limits-alert.md) | 5, 6, 7, 16, 17, 19, 21, 49 | software |
| 23 | [Implement hardware offset for TMP117/TMP119 only](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/23_offset-feature.md) | 4, 5, 7, 11, 12, 16, 17, 19, 21, 49 | software |
| 24 | [Implement safe EEPROM reads and traceability metadata](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/24_readonly-eeprom.md) | 4, 5, 7, 11, 12, 13, 19, 49 | software |
| 25 | [Implement supported per-device reset and invalidation safely](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/25_per-device-reset.md) | 5, 7, 9, 14, 18, 19, 21, 23 | software |
| 26 | [Implement read-only register snapshots and checked diagnostic access](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/26_diagnostic-access.md) | 5, 7, 12, 13, 19, 21, 22, 23, 24 | software |
| 27 | [Complete synchronous API, samples and snapshots](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/27_sync-helpers-cache.md) | 16, 19, 20, 21, 22, 23, 24, 25, 26 | software |
| 50 | [Audit synchronous features and diagnostics (prompts 22–27)](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/50_audit-22-27.md) | 22, 23, 24, 25, 26, 27 | audit |
| 28 | [Implement bus-silent jobs and exactly-once results](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/28_cooperative-admission.md) | 9, 14, 15, 27, 50 | software |
| 29 | [Implement cooperative initialization, settings and recovery](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/29_cooperative-config.md) | 18, 19, 25, 28 | software |
| 30 | [Implement owner-driven fresh measurement and one-shot jobs](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/30_cooperative-measurement.md) | 20, 21, 22, 28, 29 | software |
| 31 | [Harden cancellation, ambiguous effects, timeout and health](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/31_failure-recovery.md) | 15, 19, 25, 28, 29, 30 | software |
| 32 | [Complete independent multi-model device register simulators](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/32_variant-model-fixtures.md) | 13, 17, 18, 21, 23, 24, 29, 30, 31 | software |
| 33 | [Close independent native correctness and source-consumer gates](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/33_native-suite.md) | 16, 17, 18, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32 | software |
| 51 | [Audit cooperative operations and native qualification (prompts 28–33)](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/51_audit-28-33.md) | 28, 29, 30, 31, 32, 33 | audit |
| 34 | [Implement Arduino/PlatformIO adapters and reusable example](34_arduino-examples.md) | 27, 30, 33, 51 | software |
| 35 | [Implement native ESP-IDF examples and framework adapter](35_idf-examples.md) | 27, 30, 33, 51 | software |
| 36 | [Qualify clean ESP32-P4 integration and shared-bus consumer](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/36_p4-consumer.md) | 33, 35 | software |
| 52 | [Audit firmware adapters and P4 integration (prompts 34–36)](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/52_audit-34-36.md) | 34, 35 | audit |
| 37 | [Create one shared bounded diagnostic CLI engine](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/37_cli-baseline.md) | 27, 28, 30, 33, 51 | software |
| 38 | [Add full safe configuration, job and diagnostic CLI routes](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/38_cli-device-operations.md) | 22, 23, 24, 25, 26, 28, 29, 30, 31, 37 | software |
| 39 | [Implement correlated Python HIL runner and finite campaigns](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/39_python-hil-runner.md) | 37, 38 | software |
| 53 | [Audit CLI and HIL runner (prompts 37–39)](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/53_audit-37-39.md) | 37, 38, 39 | audit |
| 40 | [Qualify read-only TMP11x hardware identity and measurement](40_hil-readonly.md) | 39, 53 | physical |
| 42 | [Finish packaged consumers, public Doxygen and user documentation](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/42_package-docs.md) | 33, 34, 35, 38, 39, 52, 53 | software |
| 55 | [Audit package and documentation (prompt 42)](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/55_audit-42.md) | 42 | audit |
| 43 | [Run one dedicated remote CI integration checkpoint](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/43_ci-checkpoint.md) | 33, 35, 42, 55 | ci |
| 66 | [Generalize the HIL runner image gate and add a read-only polling campaign](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/66_hil-runner-images.md) | 39, 43 | software |
| 67 | [Add the stage 41 runner campaigns and close the stage 66 runner gaps](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/67_hil-runner-campaigns.md) | 66, 31 | software |
| 41 | [Qualify volatile settings, recovery and finite hardware soak](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/41_hil-volatile-soak.md) | 31, 39, 40, 66, 67 | physical |
| 54 | [Audit physical qualification evidence (prompts 40–41)](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/54_audit-40-41.md) | 40, 41 | audit |
| 69 | [Add a firmware-timed DATA_READY trace and model-specific timing verdicts](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/69_firmware-ready-trace.md) | 67, 38 | software |
| 70 | [Qualify conversion timing and DATA_READY loss with the firmware trace](70_hil-ready-timing.md) | 69, 41 | physical |
| 56 | [Extend the silicon policy and API contract to every chip feature](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/56_full-feature-contract.md) | 5, 7, 8, 9, 43 | software |
| 57 | [Implement verify-only adoption of an already configured sensor](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/57_verify-only-adoption.md) | 56, 19, 25, 27, 29, 32 | software |
| 58 | [Improve owner-loop integration for shared-bus consumers](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/58_owner-loop-integration.md) | 57, 28, 31, 42 | software |
| 62 | [Audit full-feature contract, adoption and owner-loop integration (prompts 56–58)](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/62_audit-56-58.md) | 56, 57, 58 | audit |
| 59 | [Implement general-call reset, SMBus alert response and pointer-retained reads](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/59_bus-level-commands.md) | 56, 58, 62, 22 | software |
| 60 | [Implement EEPROM programming, power-on defaults and general-purpose words](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/60_eeprom-programming.md) | 59, 24, 25 | software |
| 61 | [Expose the full feature set in the CLI, HIL runner and examples](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/61_cli-runner-full-features.md) | 60, 38, 39, 53, 66 | software |
| 63 | [Audit bus commands, EEPROM programming, CLI and runner (prompts 59–61)](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/prompts/63_audit-59-61.md) | 59, 60, 61 | audit |
| 64 | [Qualify adoption, EEPROM programming and bus-wide commands on hardware](64_hil-nonvolatile-bus.md) | 41, 61, 63 | physical |
| 65 | [Audit nonvolatile and bus-wide physical evidence (prompt 64)](65_audit-64.md) | 64 | audit |
| 44 | [Perform independent silicon/API/safety/consumer closure](44_final-independent-audit.md) | 31, 32, 33, 38, 39, 42, 55, 62, 63, 67, 69 | audit |
| 68 | [Clean up the repository and prepare the first release](68_repository-cleanup-release.md) | 36, 41, 54, 70, 64, 65, 44 | software |

## Completion policy

If the required evidence is unavailable, record physical work as BLOCKED
or NOT RUN and continue eligible software work. Firmware builds require
the matching target toolchains. Stage 43 established the CI checkpoint.
Stage 44 repeats it for CI-covered fixes before closure and reconciles
software and physical evidence.
Stage 40 additionally requires one current fully linked observation image from
a stage 34 **or** 35 backend after the final stage 38 CLI integration, matching
the runner protocol/build identity, and an authorized fixture. It does not
require both frameworks. Stage 37's host CLI tests do not require an SDK.
