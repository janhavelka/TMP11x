# Design and silicon findings

Reviewed against [892a93e](https://github.com/janhavelka/TMP11x/tree/892a93e6860fd40fea9ed7df681dae932b791717).
[Current conclusions](audit-triage.md) · [Implementation findings](audit-implementation.md)

The [November 16 audit](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/audit.md)
examined plans before the driver existed. Its 68 severity labels cannot be
used as counts of reproduced software defects. The findings below use
the original IDs, including where the proposed remedy was later superseded.
**Closed** records a correction or a now-covered requirement. **Narrow**
keeps only the supported claim. **Drop** rejects the conclusion or remedy.
**Open** records a remaining evidence gap.

Source page references use the [pinned editions](../reference/README.md).
The [implementation map](../feature-coverage.md#chip-test-map) gives the
code and test entry points. Names such as `Apply` and `DeviceEvidence`
refer to files in [src](../../src). The [archived preparation records](../development-history.md#preparation-records)
preserve the original wording and dates.

## EEPROM and device behavior

| ID | Verdict | What survives review |
|---|---|---|
| SAF-1 | Narrow | Missing trigger guard in one plan. `AcquisitionSteps::readGuard` and `triggerOneShot` read 04 before writing. A minimum endurance rating does not predict a failure time. |
| SAF-2 | Closed | `observeGuard` uses EUN and BUSY from 04. CONFIG busy is only an observation. See SBOS740A p. 29, SNOSD82D p. 30 and SNIS236 p. 37. |
| SAF-3 | Closed | `managedOffsetRefusals` exercises guards. OFFSET is programmable on 117/119 only. See their maps on pp. 25/32 respectively. |
| SAF-4 | Narrow | Fresh and ordinary mutation paths use operation-local guards under exclusive ownership. A timed BUSY observation can lead to rechecking. A transport failure ends the attempt. No lock-age API is needed. |
| SAF-5 | Narrow | `Reset::issueCommand` uses a defined encoding, invalidates and waits. Readback tests observed fields. The wait cannot prove reload, relock or treatment of other bits. |
| SAF-6 | Narrow | Ordinary operation refuses an unsafe unlock. `ProgramSteps::verifyReload` separately checks a witnessed reload. No generic relock write. POR and general call can clear EUN. |
| BEH-1 | Narrow | MOD readback is uncertain. Managed acquisition checks CONFIG before writing SD, clears a baseline, triggers once and waits for READY. An owned MOD=11 is compatible evidence only. |
| BEH-2 | Closed | `captureConfig` merges alert events. `observeRegister` records possible loss and `takeAlertEvents` consumes history. Therm HIGH is a level. |
| BEH-3 | Closed | `ApplySteps::finish` installs a generation baseline after verification. Acquisition spends eligible READY once. Throwing away one result would not prove mid-average behavior. |
| BEH-4 | Narrow | `Timing.cpp` separates active estimates and nominal period. Continuous margins are policy. SNOSD82D p. 6 conditions the conversion row on one-shot. |
| BEH-5 | Closed | `validateSettings` rejects inverted therm targets. `readLimit` orders and verifies writes in shutdown. Separate writes cannot guarantee glitch-free output. |
| BEH-6 | Narrow | Therm HIGH has conversion-based set/clear rules while therm mode persists without reset. Pin persistence through SD is inferred. Alert-mode and READY retention remain unsettled. |
| BEH-7 | Narrow | Sparse polling is justified. No evidence justifies returning a time-only or GPIO-only fresh result, retriggering or requiring a new error. Managed acquisition can time out. |
| BEH-8 | Narrow | `AcquisitionSteps::prepare` uses the averaged upper estimate for the first managed-shot poll. SNIS236 p. 23 recommends quiet time. No schedule proves precision. |
| BEH-9 | Narrow | `test_timing.cpp` and `test_averaging_blocks.cpp` cover continuous combinations and one-shot independence. Equality and saturation on a board need controlled inputs. |
| BEH-10 | Open | SBOS740A p. 14 omits the explicit averaging qualification. Block-end comparison on 116 remains an inference. |

## Silicon claims

| ID | Verdict | What survives review |
|---|---|---|
| SIL-1 | Narrow | SNIS214E p. 4 separates TMP114 supply and I/O limits. Pullup voltage alone cannot establish compatible logic levels for a fixture. |
| SIL-2 | Closed | [Silicon notes](../prompts/SILICON.md) retain diagram and field conflicts. Detailed maps give three data words plus offset for 117/119. |
| SIL-3 | Narrow | SBOS740A p. 17 covers register writes during startup. SNOSD82D p. 18 and SNIS236 p. 20 name CONFIG and limits. Extending that statement to OFFSET lacks support. |
| SIL-4 | Closed | SNOSD82D pp. 6, 46 show DRV and YBG options. The DRV unsoldered-pad condition spans grades. The M orderable range is 0–85 °C. |
| SIL-5 | Narrow | SBOS740A p. 36 Fig. 44 does show ALERT open, alongside other omitted connections. It gives no general unused-ALERT instruction. The pp. 3/32 wiring ambiguity remains. |
| SIL-6 | Narrow | STOP reset language applies on SNOSD82D p. 20 and SNIS236 p. 23. SBOS740A p. 21 describes timeout reset. None proves the pointer resets at STOP. |
| SIL-7 | Closed | SNIS236 Table 4-1 conflicts with detailed electrical rows. Use exact-part conditions, including SBOS740A p. 4 for TMP116 supply. |
| SIL-8 | Narrow | Unsupported-register rules and absent 0F entries imply an ordinary zero response. Neither a named 0F guarantee nor an omitted-CRC outcome follows. `snapshotPrefixes` checks identity-first behavior. |
| SIL-9 | Closed | [Register ledger](../registers/tmp11x.json) separates literal R from read effects. SBOS740A Table 4 has no RC legend. |
| SIL-10 | Narrow | Retain corrected page references, model-specific 07 and typical-only reset timing. Linux is secondary. The older TMP117 note already cited p. 7. The manifest combines dated visual reviews. |

## API and ownership

| ID | Verdict | What survives review |
|---|---|---|
| API-1 | Closed | Synchronous and cooperative entries share `ApplySteps` and `AcquisitionSteps`. Each step dispatches at most one transport callback. |
| API-2 | Narrow | Overwriting calibration was a design risk. The optional target defaults to unmanaged. `readOffset` observes it and only a managed value reaches WRITE_OFFSET. |
| API-3 | Narrow | The peer comparison needed qualification. `isOnline` requires initialization and READY or DEGRADED. Tracked transport outcomes can exist independently. Exact peer parity was never necessary. |
| API-4 | Narrow | TEMP and CONFIG consume READY. ID and EEPROM do not. `jobOccupied` also protects the retained result against unrelated I/O. |
| API-5 | Closed | `validateProfile` gates fresh operations on verified state. LATEST may report untrusted data. Recovery still needs binding, budget and safety. |
| API-6 | Closed | `Operations::admit` and `poll` sample the configured hook. Compatibility parameters cannot set time. |
| API-7 | Narrow | `readIdentityStep` anchors a wait to the current successful compatible read when proof is absent. ACK alone cannot certify POR. A caller timestamp is unnecessary. |
| API-8 | Closed | `bind` validates settings before replacing state. `commitTarget` applies at the first attempted settings write. These are different transitions. |
| API-9 | Narrow | Repeated plans did not establish duplicate code. `ModelDescriptor.h` and `command::accessFor` supply the shared policy. |
| API-10 | Narrow | Arbitrary writes remain excluded. Typed trigger-only, scratch, programming, ARA and reset routes now have callers and guards. The old blanket exclusion expired. |
| API-11 | Closed | `readLatest`, `readFreshBlocking` and `readOneShotBlocking` select distinct kinds. |
| API-12 | Closed | `LatestRead::finish` reports kind, generation, trust, timestamp validity and offset provenance. |
| API-13 | Closed | `finishTransfer` checks completion time. `finishJob` suppresses a late sample while retaining transport evidence and possible effects. |
| API-14 | Narrow | Unsampled complete clock wraps are indistinguishable. [Owner guidance](../owner-operations.md) separates clock service, callback responsibility and diagnostics. |
| API-15 | Narrow | The unused early scaffolding was removed. `OperationTestAccess` exercises actual transitions with test-local definitions. There is no need to move the public job API or introduce fake production behavior. |

## Prompt structure

| ID | Verdict | What survives review |
|---|---|---|
| CON-1 | Narrow | [COMMON](../prompts/COMMON.md) assigns deliberate checkpoints by sequence. Automatic triggers are independent. |
| CON-2 | Closed | Stage 44 records the rerun after its fixes. See the [final review](../feature-coverage.md#stage-44-audit). |
| CON-3 | Closed | Both framework examples attach the shared processor under `examples/common`. [Firmware handoff](../firmware-cli-handoff.md) owns linked identities. |
| CON-4 | Closed | TMP117 is primary. Six models have native cases. Physical evidence stays per unit. |
| CON-5 | Closed | `test/support/FakeTmp11xDevice.cpp` is the shared fixture. Its behavior cannot settle unknown silicon semantics. |
| CON-6 | Closed | CMake registers `register_ledger` and `register_ledger_regressions`. |
| CON-7 | Closed | FULL_COVERAGE separates the evidence columns. A host pass does not close the hardware column. |
| CON-8 | Narrow | [Coverage owners](../prompts/FULL_COVERAGE.md) include R04 and F13. Integration ownership can legitimately span multiple stages. |
| CON-9 | Narrow | `check_promptset.py` checks declared structure, IDs and links. Source correctness and meaningful assertions need independent review. |
| CON-10 | Narrow | Separate CLI and package checkpoints help review. Stage size alone establishes no defect and does not justify cutting features. |
| CON-11 | Closed | Bit ranges and stage references were editorial fixes. No mask change follows. |
| CON-12 | Closed | [SEQUENCE](../prompts/SEQUENCE.json) carries explicit inputs. The older counts belong to earlier revisions. |
| CON-13 | Narrow | Entry guidance limits execution to the requested work. A prompt review grants no physical operations. |
| CON-14 | Closed | `TMP11X_BUILD_TESTS`, `Doxyfile`, `docs/testing.md` and the HIL runner now exist. |
| CON-15 | Closed | [Index](index.md) separates report status and evidence. `packConfiguration` emits canonical continuous bits. |
| CON-16 | Narrow | Dated SHAs and test counts belong to each checkpoint. Current claims must use the live receipts. |

## Tooling and HIL

| ID | Verdict | What survives review |
|---|---|---|
| TOOL-1 | Narrow | `scripts/pio.cmd` honors `PLATFORMIO_CORE_DIR` and otherwise uses the user installation. Here the unset case printed 6.1.19 and an explicit `C:\pio` printed 6.2.0.post1. Neither proves which environment the IDE selected in November. |
| TOOL-2 | Narrow | A directly readable scoped grant is required. An agent's narrative cannot grant permission. No blanket expiry or new permission per transfer follows. |
| TOOL-3 | Closed | [Protocol](../cli-protocol.md) specifies framing, lifecycle, job pacing and stop. Shutdown is an alias. |
| TOOL-4 | Narrow | Counter snapshots include pointer, read, data and mux attempts. Zero instrumented writes do not establish wire-level absence. |
| TOOL-5 | Open | Actual SDK conversion and repeated waits matter. Two ticks do not establish a hard bound. The [S2/S3 clear-loop claim](prompt_35.md#target-check) is overstated. |
| TOOL-6 | Drop | Reject the broad scope cut. A link-only P4 example would lose routed and paired coverage. Retain the useful details. `tools/check_version_sync.py` delegates to the generator, the [protocol](../cli-protocol.md) has a boot header, and physical claims depend on the fixture. |
| TOOL-7 | Narrow | FieldCore provides ownership examples. The native P4 consumer has independent link evidence. Actual board operation remains open. |
| TOOL-8 | Narrow | Discovery and mux selection require explicit scope. A pointer write may affect another device. Ordinary operation excludes bus-wide commands. |
| TOOL-9 | Closed | `Doxyfile`, `tools/check_doxygen.py` and `ci.yml` define checked inputs and the CI Doxygen version. |
| TOOL-10 | Closed | The serial runner uses optional pySerial. [Testing](../testing.md) specifies durable manifests, digests and archive references. |
| TOOL-11 | Closed | Minimal IDF consumer, package entry point and CI Core pin exist. Lot may remain unknown. SNOU161 pp. 3, 22 require attention to the EVM controller and prior GUI use. |

## First follow-up

The [review of cb73740](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/audit-followup-cb73740.md)
has 42 response IDs. Where a claim repeats an earlier finding, the ID in
the last column points to the specific check above. The historical object
names in the attachments are unavailable in this checkout. The comparisons
below use the corresponding reachable changes `bd0d387`, `7476d13` and
`1b575e4` by subject and content, without assuming identical commit IDs.

| ID | Verdict | Deciding check |
|---|---|---|
| A1 | Closed | BEH-1. `Phase::PREFLIGHT` precedes the first shutdown write. |
| A2 | Narrow | `compareExpectedRegister` accepts a confirmed owned one-shot. Its MOD value cannot certify completion. |
| A3 | Narrow | API-7. The first compatible read remains useful. The proposed caller seed was removed. |
| A4 | Narrow | TOOL-2. Recheck target continuity and grant scope. A new approval per transfer is unnecessary. |
| A5 | Narrow | Wire and IDF compute tick and transfer floors. Whole-call qualification remains open. See TOOL-5. |
| A6 | Closed | SAF-4. `renewGuard` waits only on timed paths. The original propagation claim was premature. |
| A7 | Closed | Named research outputs include the ledger checker and regressions. |
| B1 | Closed | CON-6. Both checker commands are registered. |
| B2 | Closed | `packConfiguration` emits 00 for continuous. Readback accepts the 10 alias. |
| B3 | Closed | Pointer 07 is EEPROM3 on 116 and OFFSET on 117/119. |
| B4 | Narrow | SIL-6. No blanket STOP or pointer guarantee. |
| B5 | Closed | `HANDOFFS.md` and the sequence identify required inputs. |
| B6 | Closed | The bit 11 and bits 9:2 references are legible in SILICON. |
| B7 | Closed | R04 observes busy. F13 covers shadows and provenance. No additional destructive CONFIG read is required. |
| B8 | Closed | FULL_COVERAGE and the feature matrix distinguish evidence types. |
| B9 | Closed | `Reset::issueCommand` checks the addressed-reset capability before I/O. |
| C1 | Closed | `captureConfig` preserves events. `ApplySteps::finish` clears pending READY for the new generation. |
| C2 | Closed | API-6. Mismatched compatibility times cannot replace the clock hook. |
| C3 | Closed | `jobOccupied` protects active and retained slots. External interference remains the owner's responsibility. |
| C4 | Closed | API-3. `isOnline` is a passive state query. |
| C5 | Closed | Typed offset and diagnostic paths need no arbitrary register writer. |
| C6 | Narrow | Timed continuous entry now uses the active estimate plus slack. Later polls use nominal cadence. `tryReadFresh` leaves pacing to the owner. |
| C7 | Closed | `captureConfig` uses the first missing baseline as a boundary only. It cannot grant profile trust. |
| C8 | Closed | Limits, routing and polarity all use `applySettings`. Final mode follows the target. |
| C9 | Closed | `captureConfig` handles each observation, including those outside the main poll pair. |
| C10 | Narrow | BEH-6. The therm flag and the physical pin require different evidence. |
| C11 | Open | TMP116 averaging/flag correlation and shutdown observations still need a suitable unit. |
| C12 | Closed | Stage 44 used the checkpoint procedure after the stage 43 workflow existed. |
| C13 | Closed | `COMMON.md` retains initial workflow ownership and automatic triggers. |
| C14 | Closed | P4 has a concrete application and reuses the native adapter. |
| C15 | Closed | CLI shutdown alias, query-only model/address and mux counters are documented in the protocol. |
| C16 | Closed | TMP119 CONFIG[12] is observed. 04[14] supplies the guard. |
| C17 | Closed | `test_eeprom.cpp` and the shared fake distinguish the two maps at 07. |
| C18 | Closed | SNOSD82D pp. 25, 27–28 and SNIS236 pp. 32, 34–35 identify the stored subset. |
| C19 | Narrow | SIL-8. TMP114 ordinary 0F behavior is inferred. CRC omission remains separate. |
| C20 | Closed | The shared CLI processes lines. Backends provide bounded byte transport. |
| C21 | Closed | Wrapper prints the chosen executable to stderr. See TOOL-1. |
| C22 | Closed | [History](../development-history.md) retains the scope of the completed preparation work. |
| D1 | Narrow | Of the nine B-related rows only CON-6/8/11 and SIL-6 changed between the two corresponding review commits. Other corrections landed in prompts. |
| D2 | Narrow | BEH-7 and API-15 accepted limited clarification. Neither requires the proposed fallback or API move. |
| D3 | Closed | Recounted 61 outputs and 263 inputs at `7476d13`. The checker reports validation separately. |
| D4 | Narrow | SAF-4, SIL-1/9/10, API-8/9/10 and TOOL-5 require the source qualifications above. Correcting citations changes no register operation. |

## Second follow-up

[Review of 6b173cc](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/audit-followup-6b173cc.md)

| ID | Verdict | Deciding check |
|---|---|---|
| 1 | Closed | [Verification rules](../prompts/VERIFICATION.md) require a directly readable user source. |
| 2 | Closed | `Config` carries no startup seed. FIRST_ACK avoids reusing a timestamp from before power restoration. |
| 3 | Closed | Guard renewal and untimed refusal are implemented in `AcquisitionSteps`. |
| 4 | Closed | `setLimits` and `setAlert` share shutdown application. |
| 5 | Closed | Managed one-shot preflight compares before SD. Explicit trigger-only has its own narrower contract. |
| 6 | Narrow | Owned provenance can survive completion. `observeWrite` and invalidation govern its lifetime. |
| 7 | Closed | Timestamp fallback and CLI placeholder questions depended on a removed option. |
| 8 | Narrow | `end` clears live proof while retaining binding. `unbind` drops binding. Reset wait and startup proof are separate. No caller seed survives. |
| 9 | Narrow | F05 covers lifecycle, reset and HIL. No producer is needed for a removed public value type. |
| 10 | Closed | Stage 10 gained the validator input. `1b575e4` has 61 outputs and 264 inputs. The earlier 263 count remains accurate for that revision. |
| 11 | Closed | SIL-8. The 0F result is labeled as an inference. |
| 12 | Closed | General-call and EUN citations include SBOS740A p. 17, SNOSD82D p. 18 and SNIS236 p. 20. |
| 13 | Narrow | D1. Several responses stayed unchanged while the instructions they described changed. |
| 14 | Closed | Recomputed both submitted-text digests using their specified CRLF and LF conventions. Both match. |
| 15 | Closed | The native consumer and package example no longer require a future P4 build to exist. |
| 16 | Closed | TMP117 bit-number spacing corrected. No change in mask. |
| 17 | Narrow | The 32-bit multiplication cap is valid for the selected kernel. The generic loop's 51 ticks are a reserve on S2/S3. Neither target waits for completion in that loop. |

## Per-chip coverage reviews

These references predate commissioning. Earlier exclusions remain correct
for ordinary calls. Explicit opt-in routes are covered by the [current policy](../eeprom-and-reset-policy.md).
For reports without IDs, rows follow the order of the original response
tables.

| Finding | Verdict | Deciding check |
|---|---|---|
| [116](../reference/extracted/tmp116-coverage-audit.md) · Bus | Closed | 1–400 kHz and held-line timeout are distinct from the callback budget. No assumed STOP reset. |
| 116 · Transition and coherence | Open | Same-value restarts, MOD readback and TEMP byte coherence remain unproven. Therm HIGH has a defined comparison rule. |
| 116 · Operating range | Narrow | SBOS740A p. 4 includes +150 °C. Pages 5, 10 and 43 limit specified operation to +125 °C. No accuracy extension. |
| 116 · Latch and rearm | Closed | `alertWindowAckAndRearm` covers CONFIG acknowledgement and a later comparison. Pin evidence remains separate. |
| 116 · EEPROM defaults | Narrow | Map p. 24 conflicts with pp. 29–31. Arbitrary shadow words remain valid observations. |
| 116 · Persistence | Closed | CONFIG bit 11 is excluded from 07FC. A one-shot cannot be replayed as a stored setting. |
| 116 · Missing hardware functions | Narrow | Separate ARA, general call and programming operations now exist. No physical qualification follows. |
| 116 · Board conditions | Closed | [Board guide](../board-integration.md) retains the exact 1.9–5.5 V supply and assembly conditions. |
| 116 · ALERT wiring | Narrow | SIL-5. The ground recommendation and functional pullup circuit require context. Fig. 44 does not resolve them. |
| [T117-G1](../reference/extracted/tmp117-coverage-audit.md) | Closed | SIL-4. Model and package come from the BOM. Accuracy conditions include eight averages and 1 Hz. |
| T117-G2 | Narrow | Pointer and frame shapes are tested in `register_transport_cpp`. Wire-level timing still needs a capture. |
| T117-G3 | Closed | The 20–40 ms interface timeout is independent of poll and job deadlines. |
| T117-G4 | Open | Guarded shutdown reduces reliance on undocumented phase changes. Partial commits and byte latching remain unknown. |
| T117-G5 | Narrow | `averaging_blocks_cpp` and offset vectors cover block and saturation assumptions. Comparator ordering remains unknown. |
| T117-G6 | Narrow | Mode/routing/polarity tests and sticky events exist. The historic blanket bus-command exclusion is obsolete. |
| T117-G7 | Closed | Board guide separates thermal design and DRV pad conditions from the bus schedule. No measured accuracy claim. |
| T117-G8 | Narrow | Keep EEPROM2 heading versus table and 250 nA prose versus conditioned 150 nA typical. See SNOSD82D pp. 6, 14, 31. |
| 117 · Addressed reset guarantees relock and reload | Drop | POR and broadcast behavior do not prove all addressed-reset effects. Check 04 and the observed fields separately. |
| 117 · Conflicting summaries | Narrow | Preserve count, diagram, ALERT and address-reference conflicts. Detailed field and electrical tables control. |
| [119](../reference/extracted/tmp119-coverage-audit.md) · Bus | Closed | SNIS236 p. 11 characterizes 1 MHz. The p. 8 operating table stops at 400 kHz. |
| 119 · Defaults | Narrow | Preserve EEPROM2 and 0117/2117 ID conflicts. `selectedModelsAndIdBits` accepts either revision without selecting a grade. |
| 119 · Application conditions | Narrow | SNIS236 p. 23 recommends quiet conversions. Sparse polling cannot certify accuracy. |
| 119 · Persistence and AVG | Closed | The masks and 32 continuous timing cases are covered. Offset is opt-in. |
| 119 · Exclusions | Narrow | X rows distinguish guarded operations from ordinary traffic. |
| 119 · M suffix | Narrow | SNIS236 p. 7 names M, but p. 45 does not identify a corresponding orderable. Keep the existing model list. No conclusion about market availability. |
| [Excluded 1](../reference/extracted/excluded-families-audit.md) · Address overlap | Closed | ACK is insufficient. Verify the selected model before mutation. See SIL-1 for electrical scope. |
| Excluded 2 · Unsupported pointer | Narrow | SNIS214E pp. 24, 29 and SNIS237A pp. 23, 26 support the 0F inference only. |
| Excluded 3 · Model/raw bypass | Closed | Binding rejects invalid models before I/O. No public raw write escape. |
| Excluded 4 · Independent literals | Closed | `test_identity.cpp`, `test_register_transport.cpp` and `test_eeprom.cpp` check model-specific ID masks and pointer layouts. |
| Excluded 5 · Coverage rows | Closed | X03 and X08 preserve scope and negative controls. |
| Excluded · Internal inconsistencies | Narrow | TMP114 reserved rows, clear wording and labels and TMP118 rate notes remain source issues outside the supported families. |

## Earlier preparation audits

The [promptset, feature-gap and handoff tables](../development-history.md#preparation-records)
predate the 68-ID review. Each row below maps an original finding to the
later check. The 44 prompt descriptions are a change list. They do not
identify 44 additional defects.

| Promptset finding | Verdict | Deciding check |
|---|---|---|
| Reliance on busy-clear at startup | Closed | API-7 requires a separate wait. SBOS740A p. 17 conflicts with pp. 26/29. |
| MOD alias and command replay | Closed | B2 and BEH-1. Stable settings exclude reset and one-shot. |
| Conflated cadence and conversion duration | Closed | BEH-4. Standby and averaging affect the relation. |
| Flag effects conflated | Closed | BEH-2 and BEH-6 distinguish CONFIG, TEMP and therm. |
| Shadow reads mislabeled as factory NVM | Closed | An observed word has no immutable origin. See 116 defaults and T117-G8. |
| Reset and offset edges | Narrow | SAF-3/5 and API-2 guard the software paths. Reload effects remain uncertain. |
| Missing clock sample after callback | Closed | API-13 requires a completion clock sample. |
| Short transfer check assigned to wrong layer | Closed | A callback without a byte count must establish completeness itself. `RegisterTransport` can check a reported count on receive. |
| Read-only boot writes | Closed | Stage 40 used bind-only observation. Counters cover the measured boot. |
| CLI and restoration conflict | Closed | TOOL-3. Campaigns restore stable fields. Setter commands deliberately leave changes in place. |
| Adapter, P4 and soak evidence | Narrow | TOOL-4/5/7. Each build, instrument and time window has its own scope. |
| Ordering and optional sources | Closed | CON-3/5/6/12. Host fixtures are independent of optional SDK inputs. |

| Feature-gap finding | Verdict | Deciding check |
|---|---|---|
| Broad feature list | Closed | [Model map](../feature-coverage.md#coverage-by-model) identifies operations and test destinations. |
| Interface limits | Narrow | T117-G2/3. Host frames cannot establish electrical timing. |
| Recovery forgets settings | Narrow | `Apply` replays owned limits and managed offset only. |
| Averaging and alert edges | Closed | BEH-2/3 and T117-G5/6. |
| Fake could imply undocumented guarantees | Closed | [Open questions](../open-questions.md) retain unanswered transition and latching cases. |
| Reset metadata | Narrow | Field domains are recorded. An addressed reset does not certify defaults. |
| Grade and application conditions | Closed | SIL-4/5/7 and the board matrix. |
| Omitted exclusions in coverage | Closed | The X rows make exclusions explicit. Commissioning changed the API scope. Ordinary calls remain restricted. |
| Foreign-family fixtures | Closed | Excluded 1–5. No foreign-map probe fallback. |
| API/CLI coverage drift | Narrow | [Operation map](../feature-coverage.md#public-operations-and-dispatch) distinguishes native-only, guarded and CLI calls. |

| Handoff | Verdict | Deciding check |
|---|---|---|
| 12/13 → 14 | Closed | Private transport, identity and fake precede bus-silent binding. |
| 14 → 16/17/18 | Closed | API-8 checks full validation and rejected rebind. |
| 5/6/7 → implementation | Narrow | Ledger and behavior vectors are inputs. Separate executable assertions exercise the driver. |
| 18 → 19/22/23/29/31 | Closed | API-1. `ApplySteps` serves both execution forms. |
| 19 → 20/22 | Closed | Shared `applySettings` and `captureConfig` own application and event retention. |
| 8/11/18/21 → 23 | Narrow | API-2. Offset arrives as an opt-in field. |
| 16 → 17 and 21 → 23 | Closed | Codec and acquisition dependencies appear in the sequence. |
| 8/9 → 21/30/38 | Narrow | BEH-1. Use shutdown plus baseline and READY, never MOD alone. |
| 8/9 → 28/29 | Closed | API-8 distinguishes binding from first-attempt commitment. |
| 14/19 → 28–30 | Closed | API-15. Actual transitions and jobs have tests. |
| 23/24 → 26/37/38 | Closed | Diagnostics and CLI share model permissions. |
| 5/10/12/42 → CI | Closed | CMake and the workflow include validators, header tests and package checks. |
| 4 → 34/35 → 42 | Narrow | The board guide covers both adapters. It cannot certify hardware. |
| 34/35 → 37/38 → 39 | Closed | Host protocol checks and firmware identity checks are separate. |
| 37 → 38 | Closed | Parser, actual routes and golden transcripts are registered separately. |
| 34/35/38 → 40 | Narrow | At least one suitable linked image and a scoped grant are needed per fixture. |
| 33 → 37–39 → 43 | Closed | The host suite gained CLI and runner tests. Each CI result applies only to its revision. |

The seven [tooling recommendations](../toolchain-and-package-plan.md#promptset-and-agent-entry-audit)
are process controls.

| Item | Verdict | Deciding check |
|---|---|---|
| 1 · Single guidance source | Closed | `CLAUDE.md` imports `AGENTS.md`. |
| 2 · Execution scope | Closed | Entry guidance distinguishes preparation, single-stage and complete execution. |
| 3 · Git ownership | Closed | Repository guidance keeps one integration owner and the existing branch. |
| 4 · Structural validation | Closed | `check_promptset.py` checks metadata and declared relationships. |
| 5 · Lightweight fixtures | Closed | `test_check_promptset.py` copies selected text and represents other link targets without copying the checkout. |
| 6 · Evidence status | Narrow | [Progress](../prompts/PROGRESS.md) keeps software and physical gates separate. |
| 7 · Refresh sibling evidence | Narrow | A different historical SHA is not itself a discrepancy. [Adoption notes](../source-adoption.md) record the relevant seam. |

## Full-feature extension

[December 7 review](https://github.com/janhavelka/TMP11x/blob/bd5d16c6332775d7107d46c09bad83be310d7975/docs/prompts/audit-full-feature-extension.md#response--2026-12-07).
These are the review's own IDs. Subsequent implementation fixes appear in
[stages 62 and 63](audit-implementation.md#stages-62-and-63).

| ID | Verdict | Deciding check |
|---|---|---|
| 66.1 | Narrow | `hil_tmp11x_images.py` matches per-build application identity. A receipt alone grants neither physical permission nor a measured bus rate. |
| 66.2 | Closed | `check_grant` accepts structured grants and a scoped interpretation tied to an original. A key-value-only description was incorrect. |
| 66.3 | Narrow | Fixture stimulus and timing checks exist. A virtual clock cannot establish silicon read/set races. |
| 41 | Closed | `hil_tmp11x_campaigns.py` implements the additional campaigns. Availability is independent of permission to run them. |
| 56.1 | Open | Programming uses shutdown entry and retains uncertainty after timeout. Live unlocked CONFIG behavior, relock and guaranteed maximum programming time remain unresolved. |
| 56.2 | Closed | `compareExpectedRegister` handles MOD before masking. `ProgramSteps::allows` checks individual pointers and values. |
| 56.3 | Narrow | Traceability, addressed reset and broadcast have separate evidence. An aggregate ACK cannot prove per-chip reload. |
| 56.4 | Closed | FULL_COVERAGE separates R13/R16, ordinary reads, selected writes and bus-wide operations. |
| 57.1 | Closed | `validateAdoption` gates state. `readAdoptionWord` compares a candidate without committing it on mismatch. |
| 57.2 | Closed | The plan relied on unverified pin evidence. Issuance or an already asserted pin cannot prove freshness. `triggerReady` needs the owned boundary and is distinct from a managed sample. |
| 57.3 | Narrow | `Reset::readCommandInput` uses observed CONFIG for unverified issuance. Limit order is driver policy. |
| 58 | Closed | `ApplySteps::writeConfig` commits after an attempted transfer. Route activity and a pre-START refusal are counted separately. |
| 62 | Closed | A blanket prohibition on EEPROM traffic would forbid guard and shadow reads. Tests restrict writes and special addresses. |
| 59.1 | Narrow | ARA is segment-wide. `scanAlertResponses` distinguishes address NACK with zero bytes from an indeterminate receive. A participant in therm mode cannot veto the whole scan on that basis alone. |
| 59.2 | Narrow | `generalCallReset` invalidates participants after an attempt. `readRetainedTemperature` requires pointer continuity and a separate receive. No synchronized result guarantee. |
| 60.1 | Closed | `selectDefaults` requires explicit fields. OFFSET needs management. Data words require deliberate selection. |
| 60.2 | Closed | `ProgramSteps::finish`, `verifyIdle` and `verifyReload` keep the session separate from job consumption. Scratch has its own gate. |
| 61.1 | Narrow | The owner ledger uses a stable unit and reserves both charges. Per-location limits are owner policy. The rating does not define a per-cell failure schedule. |
| 61.2 | Closed | Separate permissions, route classes, model allowlists and counters distinguish ARA, broadcast, scratch and PROGRAM. |
| 63 | Closed | The [archived stage review](../development-history.md#retired-stages) traces interrupted writes and recovery. No release authorization follows. |
| 64.1 | Open | No stock relock or unlocked-CONFIG experiment. BUSY observations can bracket an interval only. |
| 64.2 | Open | A direct single-target rehearsal cannot qualify a mux or multiple physical responders. |
| 65 | Narrow | [Deferred review](../prompts/deferred/65_audit-64.md) is a plan. Reanalyze saved evidence before considering any additional write. |
| 44 | Closed | The final review includes hardware limitations alongside the software verdict. |

## Timing and chip planning

The [December 10 summary](https://github.com/janhavelka/TMP11x/blob/bd5d16c6332775d7107d46c09bad83be310d7975/docs/reports/audit-prompts-69-70.md)
counts 11 first-pass and 10 revised-pass items. It retains six grouped
responses without the individual submissions. Their exact wording,
severity and duplication between passes are unavailable in the repository.
The following rows review each identifiable claim in the summary.

| Claim | Verdict | Deciding check |
|---|---|---|
| Fast polling cannot rule out loss | Narrow | `hil_tmp11x_trace.py` bounds coalescence only under a minimum period. A coincident read remains ambiguous. |
| Ambiguous or incomplete fits | Closed | `fit_periods` retains alternatives and a search limit. Unsupported or exhausted fits cannot establish a unique count. |
| Single 13–17.5 ms band misclassifies 116 | Closed | `conversion_criterion_us` uses 13.5–17 ms for 116/N. Other grades retain their own conditions. |
| Conversion time confused with cadence | Closed | Standby can dominate. Report block cadence separately. |
| Stop unavailable during response drain | Closed | `CliTrace.cpp` uses capture, retained pages and explicit release. |
| Unachievable sampling schedule | Narrow | Inspect the observed gaps and read durations. Failure to meet a schedule limits the measurement. See the frozen primary in the [implementation review](audit-implementation.md#stages-75-78-and-44). |
| READY brackets insufficient for continuous polling | Closed | `hil_tmp11x_trace_capture.py` and `hil_tmp11x_trace.py` retain distinct evidence for all-poll windows and READY brackets. |
| Missing sweep entry points | Closed | `hil_tmp11x_trace_sweep.py` offers read-only and guarded operation. The latter mutates. |
| AVG64 abort without an anchor | Closed | The averaging campaign establishes READY before timing the abort. |
| Trace needs a separate receipt | Closed | The trace route class separates images without changing historical receipts. |
| Restoration must survive a restart | Closed | `outstanding` still returns COM18 093250. |
| Unit-specific authorization | Narrow | Each fixture needs directly readable scope. Historical permission cannot admit a new image or experiment. |
| Separate controller and sensor restoration | Closed | [COM3 records](../hil/2026-12-22-likal-coils-u2-com3/README.md) track flash and sensor restoration separately. |
| Fix primary criteria before capture | Closed | [Stage 70](../prompts/deferred/70_hil-ready-timing.md) preserves the failed primary and its criteria. |
| General loss rate unknown | Open | A denominator, phase sampling and model assumptions matter. Later timings do not establish an independent skip bound or universal rate. |
| Per-build timing and memory margins | Open | Schedule observations cover the recorded builds. RAM, service delays and period variation cannot be generalized to every image or board. |

The [December 22 planning review](https://github.com/janhavelka/TMP11x/blob/83880bd63483acb53add5f6b94b62a5f54b040f1/docs/reports/chip-promptset-review.md) contains five
rows, with the following separate decisions.

| Claim | Verdict | Deciding check |
|---|---|---|
| Existing trials lack THIGH reload evidence | Narrow | `hil_runner_marker` checks a different procedure offline. Physical marker evidence is missing. |
| Retired stage 41 still assigned physical work | Closed | [Stage 79](../prompts/deferred/79_hil-reversible.md) carries the unperformed reversible work. |
| BOM and address selection belongs to caller | Closed | The caller selects them. `validateTransportBinding` checks them. |
| Risk of overlooking residual policy coupling | Closed | [Boundary rules](../prompts/CHIP_SCOPE.md) require residual coupling to be recorded. |
| Retirement could lose boundary guidance | Closed | [Stage 68](../prompts/deferred/68_repository-cleanup-release.md) requires transfer of durable guidance before cleanup. |
| Obsolete pre-1.0.0 release instructions | Closed | `library.json` records 1.1.0. Earlier plans cannot determine a new release. |
| Route stage lacked a map input | Closed | Stage 73 consumes the chip test map in SEQUENCE. |
| Missing review before physical retest | Closed | [Retest rules](../prompts/HANDOFFS.md#physical-retests) require the applicable review and image evidence. |
