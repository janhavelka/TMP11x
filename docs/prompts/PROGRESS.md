# TMP11x implementation progress

**State:** All six model selections support guarded initialization and recovery, configuration verification and dirty-state tracking, typed conversion settings and timing estimates, latest and fresh temperature reads, and explicit one-shot acquisition. The driver also supports signed temperature limits, therm hysteresis, retained alert events and optional ALERT pin sampling.
TMP117/M/N and TMP119 preserve unmanaged calibration and support guarded volatile offset writes. Fresh samples record the calibration used. TMP116/N refuses offset operations before I²C.
All six models support read-only observations of individual EEPROM shadows and a non-atomic snapshot with identity and lock/busy evidence.
TMP117/M/N and TMP119 support guarded addressed reset. TMP116/N refuses addressed reset before I²C.
All six models support checked register reads after binding. An ordered dump checks identity first and retains completed words and possible flag loss on failure.
The synchronous API can apply a full settings profile, return the last sample with its original acquisition evidence, and measure its age using the bound clock.
The cooperative slot retains its terminal result until a matching take. Configuration jobs use the shared Apply phases. LATEST, CONTINUOUS_FRESH and ONE_SHOT use the shared Acquisition phases.
**Target:** 70 stages in manifest order, including 14 audit checkpoints. Stages 56–67 (added 2026-12-05 and 2026-12-07) generalize the HIL runner and extend the library to every documented chip feature before the final audit. Stages 69 and 70 (added 2026-12-10) add a firmware-timed DATA_READY trace and qualify conversion timing with it. Stage 68 (added 2026-12-07) runs last: repository cleanup and release preparation after testing and soaks. TMP117 is primary, with all six selected BOM-model capability gates covered by every relevant stage.
**Release:** 1.0.0 on 2026-12-11 with the current feature set; see the [changelog](../../CHANGELOG.md).
**Resume after 1.0.0.** Stage [63](63_audit-59-61.md) has [review findings and local fixes](../reports/prompt_63.md). Exact-commit CI remains open. Stage [70](70_hil-ready-timing.md) needs an authorized fixture. Keep retired stages archived and apply the separate release gate for stage 68.
**Repository:** `main`, tracking `origin/main` at `https://github.com/janhavelka/TMP11x.git`.
**Preparation input HEAD:** `6c5e4496d5c896af689228d4bee4382a53c20626` (clean and synchronized at entry).
**Hardware:** Stage 40 is PARTIAL. On 2026-12-05 one Likal_coils head on COM3 answered at 0x4B with DEVICE_ID 0x0117 and passed the read-only campaign with zero sensor data writes. The owner confirmed a TMP117 (TMP117AIDRVR). On 2026-12-07 the stock runner repeated the read-only campaign with read-only polling and passed with the native IDF and the Arduino S3 image. [Rerun](../reports/prompt_40.md#stock-runner-rerun-2026-12-07) The owner then made 400 kHz the main rate and started the soak. Within the read-only grant, the runner's new `--soak-ready` mode passed a 10 min smoke soak, an 8 h soak (28,800 samples) at 400 kHz and a 1 h soak at 100 kHz with zero data writes. The runner inferred missed READY indications at about 0.04% (400 kHz) and 0.25% (100 kHz). At ordinary poll density, CONFIG reads overlapped the predicted conversion window for all 21 inferred missing indications. The exact clear edge remains unobserved. [Soak record](../hil/2026-12-07-likal-coils-u2-com3/README.md#read-only-soak-400-khz-main-and-100-khz) On 2026-12-08 the owner granted volatile writes and stage 41 passed the volatile campaigns at both rates and a 3,600-shot soak at 400 kHz with verified restoration. [Stage 41 record](../hil/2026-12-08-likal-coils-u2-com3/README.md) On 2026-12-09 IDF repeated the campaigns on COM3. The second, TMP117-compatible unit on COM18 passed the campaigns at 400 kHz and a 3,600-shot soak at 100 kHz. [IDF record](../hil/2026-12-09-likal-coils-u2-com3/README.md) · [Second unit](../hil/2026-12-09-likal-coils-com18/README.md)

**Unattended runs, December 9–10.** Each READY soak, the COM18 watch and the COM3 one-shot soak collected 28,800 samples. The one-shot samples spanned 9 h 11 min. Both 20-iteration endurance runs restored the baseline. AVG 1 timing was inconclusive in every COM3 iteration. COM18 had one inconclusive averaging result with no recorded cause. Two firmware mismatches stopped before sensor traffic. COM18 reboot run `093250` failed and `093338` stopped before writing. A separate session verified the restored profile, but the runner still requires authorized live readback. Three MCU reboot trials passed with the sensor powered. [COM3 unattended](../hil/2026-12-10-likal-coils-u2-com3/README.md) · [COM18 unattended](../hil/2026-12-10-likal-coils-com18/README.md)

**Next AgentCore run:** [Stage 63 only](README.md#running-with-agentcore). Verify the final pushed SHA in CI before closing the audit. Stage 34 adapter qualification remains blocked.

**Last completed stage:** 61 (CLI, HIL runner and examples).
**Last update:** 2026-12-21. [Stage 63](../reports/prompt_63.md) resumed at `d1f5181`. The serial runner now stops on premature unlock evidence and rejects stale binding or conflicting capability records before bus-wide commands. All 25 protocol 2 receipts matched the temporary inventory. The accepted inventory remains v1. [Development history](../development-history.md)

The [development history](../development-history.md) links the 49 stages
retired on December 11 at `ba20399` and the 12 retired on December 18 at
`2b07501`. It preserves their reports, final evidence and remaining limits.
The 2026-12-05 owner direction superseded the preparation audits'
exclusions of EEPROM programming, general-call reset and alert response; see
the [stage 56 contract record](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_56.md) and the
[extension review response](audit-full-feature-extension.md#response--2026-12-07).

| Open stage | Objective | Current state and evidence |
|---|---|---|
| [34](34_arduino-examples.md) | Arduino adapters and observation example | PARTIAL — [Checks before and after dispatch](../reports/prompt_34.md#checks-before-and-after-dispatch) at `aa1737f`. All 13 Arduino links, eight S3 flash sets, 12 focused tests and 83 host suites passed locally. Hard callback timing and post-fault controller quiescence remain BLOCKED pending finite SDK bounds and [authorized measurements](../testing.md#arduino-callback-qualification). The owner declined a logic analyzer on 2026-12-07. |
| [35](35_idf-examples.md) | Native ESP-IDF adapter and observation example | PARTIAL — [phase-d acceptance](../reports/prompt_35.md#phase-d-acceptance). All 32 native tests and five S2/S3 links passed at `f0b5cc8`. Hard callback wall time and terminal controller quiescence after a fault remain NOT RUN residual obligations; the owner declined a logic analyzer on 2026-12-07. Stage 36 can consume the verified source. |
| [40](40_hil-readonly.md) | Read-only hardware qualification | PARTIAL — One owner-confirmed TMP117 (TMP117AIDRVR, ID `0x0117`) at `0x4B` passed identity, CONFIG, TEMP, DATA_READY read-to-clear and EEPROM-shadow observations with zero data writes. TMP116/N, TMP117M/N, TMP119 and alert latches NOT RUN. [Physical record](../reports/prompt_40.md#physical-session-2026-12-05) |
| [70](70_hil-ready-timing.md) | Trace-based timing and DATA_READY loss on hardware | NOT_STARTED — requires authorized access to the stage 41 fixtures. The COM18 restoration hold remains open. |
| [63](63_audit-59-61.md) | Audit prompts 59–61 | PARTIAL — [Three independent reviews and local checks](../reports/prompt_63.md) covered the bus, programming and runner. Release and UBSan each passed 83/83. All 30 links and 16 flash sets passed. Exact-commit CI, PlatformIO packing and the pinned dependency download remain blocked. |
| [64](64_hil-nonvolatile-bus.md) | Physical adoption, EEPROM programming and bus-wide qualification | NOT_STARTED; each campaign needs an owner grant naming the action, unit and reload path; routed and multi-responder campaigns need runner support. |
| [65](65_audit-64.md) | Audit prompt 64 | NOT_STARTED; fixture-dependent |
| [44](44_final-independent-audit.md) | Final independent audit | NOT_STARTED — reviews stages 56–67 and 69 and available 40/41/54/64/65/70 physical evidence; absent physical results keep the overall result PARTIAL. |
| [68](68_repository-cleanup-release.md) | Repository cleanup and release preparation | NOT_STARTED — The early 1.0.0 release left full cleanup open. Start only at the owner's request once every other stage is COMPLETE or CLOSED. Removal and tagging each need separate approval. |

The [report index](../reports/index.md) lists the open stages' evidence. Final commit/upstream synchronization is recorded in the
task handoff; use Git history to identify the commit containing this checkpoint.
A stage may be COMPLETE only when its owned exit criteria are met. A required
physical stage remains BLOCKED when invoked without a fixture; software tests
and compiled firmware never substitute for physical evidence.
