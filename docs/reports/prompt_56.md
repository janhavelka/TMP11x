# 56 — Full chip-feature contract

**COMPLETE · [Clean-source acceptance](#clean-source-acceptance) passed on December 13 at `f56c85a`.**
Stages 57–61 implement the accepted contract. The December 5
intake records the original proposals. The [phase-c review](#phase-c-independent-review)
records the corrections to the [phase-b contract](#phase-b-delivery).

## Owner direction

On 2026-12-05 the owner directed that TMP11x be a general-purpose library.
Every documented chip feature becomes usable through the public API, and the
application decides what to use. The library stays compatible with
FieldCore-node but is not tailored to one product, board or fixture. EEPROM
programming is wanted so an application can store its configuration as
power-on defaults and later only verify that a sensor is already configured.
Physical nonvolatile writes and bus-wide commands still need an owner grant
that names them for the fixture.

## Datasheet audits (read-only leads)

Three read-only reviews compared SBOS740A, SNOSD82D and SNIS236 with the
public API on 2026-12-05. They found no factual error in the values the code
uses for pointers, masks, factory words, timing, ID rules or addresses. The
missing features below are the same on all three families unless noted.

| Feature | Current state | Datasheet requirements to confirm |
| --- | --- | --- |
| Verify-only adoption | Missing. `begin()` and `recover()` always write shutdown, both limits and the final mode (src/Apply.cpp WRITE_SHUTDOWN–WRITE_MODE). `verifyConfiguration()` needs prior initialization. | Identity, startup wait and `0x04` guard, then compare CONFIG (stable mask `0x07FC`), THIGH, TLOW and managed OFFSET with zero writes. A match proves EEPROM content only if no volatile write occurred since the last reload; locked writes change only registers (TMP116 pp.17, 29; TMP119 p.37). |
| EEPROM programming and power-on defaults | Excluded (X01). `Access::PROTECTED_WORD`, `checkWrite` and the sticky `_eepromUnsafe` latch refuse it. | Flow TMP116 pp.17–18, TMP117 pp.18–19, TMP119 pp.20–21 (Fig 7-8): startup complete, EUN=0/busy=0, volatile shutdown while locked, write `0x8000` to `0x04`, one location per write, wait 7 ms then poll busy at `0x04`, no write while busy, no conversion while unlocked, finish with a general-call reset after BUSY clears and read back. The live effect of an unlocked CONFIG write is unknown, so only shutdown-start defaults are safe until evidence exists; a busy deadline expiry establishes uncertainty, not completion. Programming time 7 ms typical with no maximum. Endurance 1,000 minimum, 50,000 typical; per-location scope unknown. Retention 10 years minimum. Storable: CONFIG bits 10:2 (MOD only 00/01, bits 15:12 and 1:0 zero), THIGH, TLOW, OFFSET on TMP117/TMP119 (map footnote; the p.20 list omits it) and the general-purpose words. |
| General-purpose EEPROM words and unique ID | Read-only (`readEepromWord`, `readEepromSnapshot`). Volatile scratch writes and programming excluded. | Locked writes change only the register; unlocked writes program NVM. TI places a factory unique ID in the general-purpose EEPROM without documenting which words or bits hold it. TMP116 warns for EEPROM[4:1] (pp.17, 29). TMP117 and TMP119 warn for every general-purpose word in the overview and EEPROM1 prose (pp.18, 30 / 20, 37); EEPROM2 "functions the same as EEPROM1" though its table says only scratch pad (p.31 / 38); EEPROM3 prose names EEPROM[1] while its table says "this register" (p.32 / 39). Preserve every mapped word; expose raw words only. |
| General-call reset | Excluded (X02). `isValidAddress` allows only `0x48`–`0x4B`; the transport allows only 3-byte register writes. | Address `0x00` write, then byte `0x06`; the part acknowledges the address and responds to the command byte. Internal registers reset to power-up values and reload from EEPROM, about 1.5 ms typical with no maximum (TMP116 pp.17, 21, 35; TMP117 pp.18, 22, 34; TMP119 pp.20, 24, 29). Writes are ignored during reload for all registers on TMP116 (p.17) but documented only for CONFIG and limits on TMP117/TMP119 (pp.18, 20). TMP116 BUSY may read clear during the load (p.17 versus pp.26, 29). EUN is cleared; TEMP reads `0x8000` until the first conversion. The pointer resets to `0x00` (pp.19 / 20 / 22) and CONFIG flags to 0 (pp.26 / 27 / 34) on a device that reset, but an aggregate or failed broadcast gives no per-device pointer or flag state. Reaches every responding device on the segment. TMP116 has no other reset. |
| SMBus alert response | Excluded (X03). The read frame requires a pointer and a 2-byte reply. | One-byte read from `0x0C`. Only a device with active ALERT ACKs and returns `1001 0 A1 A0 Stat` (1 above THIGH, 0 below TLOW). The lowest address wins. With threshold routing, ARA releases the winning pin in alert mode and cannot clear it in therm mode (TMP116 pp.15–16, TMP117 pp.16–17, TMP119 pp.18–19). TMP116 p.21 says the winner clears its alert status, but Figure 23 shows LOW latched until a CONFIG read: record as a conflict. Both-flags and DATA_READY-routing cases unspecified. |
| Pointer-retained reads | Excluded (X04). | The pointer is retained between transactions, so repeated reads of the same register need no pointer write (TMP116 pp.19–20, 22; TMP119 pp.22–25). TMP117/TMP119 reset the interface state on STOP; TMP116 does not say so. |
| Addressed reset from an unverified device | Refused: `reset()` requires initialized and verified state (src/Reset.cpp:38–42). | TMP117/TMP119 Soft_Reset CONFIG[1], stated duration 2 ms (TMP117 p.28, TMP119 p.35), distinct from the ~1.5 ms typical POR/general-call reload. Whether it reloads EEPROM or clears EUN is undocumented. |
| Therm limit ordering | Library rejects low > high in therm mode. | No ordering rule in the datasheets (TMP119 p.19). |
| Power-on image readback | Missing. | Stored cells cannot be read directly. The live registers equal the stored image only right after a reload and before any write, under exclusive ownership (TMP117 pp.18–19). No reset or power-on flag exists; TEMP `0x8000` is only a weak hint. |
| Lightweight one-shot | Partial. Each managed shot costs a guard read, CONFIG compare, shutdown write, CONFIG read, trigger, CONFIG polls and TEMP. | MOD 11 returns to shutdown; only AVG sets its duration (TMP117 pp.15, 27). A trigger-only operation and a near-simultaneous trigger across sensors are missing. |
| Capability flags | `Capabilities` has no fields for programming, general call or ARA. | Add the storable CONFIG mask, programming, general-call, ARA and traceability-word mask per model. |
| Soft_Reset while unlocked | Already refused: `src/Reset.cpp` stops on the EEPROM-unsafe latch and reads the `0x04` guard before writing. | Soft_Reset is a CONFIG write; with EUN=1 every write programs its location (TMP117 pp.18, 30). Keep the refusal, including for the reset from an unverified device, and document why. |

Open conflicts to add to the ledger: TMP116 ARA clear wording (p.21 versus
Figure 23); the TMP119 EVM screenshot showing ID `0x0117` (SNOU199 p.9); the
nonexistent `CONVERT TEMP (0x44)` command in SNOU199 p.8; TMP117 NIST
warnings that cover all words on p.18 but name EEPROM1 on p.30, call EEPROM2
a scratch pad on p.31 and warn for EEPROM3 on p.32 (TMP119 likewise on pp.20,
37–39). The addressed Soft_Reset duration (2 ms) and the POR/general-call
reload time (1.5 ms typical) describe different operations; record both, not
as a conflict. SBAT024 p.4 and SNOU161 p.22
support three TMP117 words, and SNOU161 pp.20, 22 support a stored OFFSET.

Unknowns that need bench evidence before the library relies on them, cheapest
first: whether the TMP117/TMP119 addressed reset reloads EEPROM (volatile THIGH
write, reset, read back); whether writing `0x0000` to `0x04` relocks; ARA with
DATA_READY routing, in therm mode and with both flags latched; and, at one
programming cycle each, whether an unlocked CONFIG write updates the live
register, the real busy duration and what reads return while EUN=1. The TMP116 EVM
guide's lock-after-write order (SNOU145A p.18) contradicts the datasheet flow;
follow the datasheet.

## Places that state or enforce the exclusions

- Checker rule: `tools/check_register_ledger.py` lines 97–109 require policy
  `deny-write` for every register named `EEPROM*`, with regression
  `test_release_denies_writable_shadows_and_unlock`.
- Core code: `src/CommandTable.cpp` (`PROTECTED_WORD`), `src/RegisterTransport.cpp`
  (`checkWrite`, `readFrame`, `writeFrame`), `src/RegisterTransport.h`
  (`WritePurpose`), `include/TMP11x/Config.h` (`isValidAddress`), the
  `_eepromUnsafe` latch in `src/DeviceEvidence.cpp`, `src/Acquisition.cpp`,
  `src/Apply.cpp`, `src/Operations.cpp`, `src/Reset.cpp` and its Doxygen in
  `include/TMP11x/TMP11x.h`.
- Adapters: `examples/arduino/WireTransport.h`, `examples/esp_idf/basic/main/IdfTransport.h`
  and `examples/shared_bus/SharedBus.h` keep their own write allowlists.
- CLI: `examples/common/Tmp11xCli.cpp` route table has no EEPROM-write,
  general-call or ARA route.
- Tests: `protectedWritesDenyEveryPayload`, `invalidWritePurposes`,
  `forbiddenFrameControls`, `forbiddenFixtureTransfers`,
  `publicRoutesPreserveEeprom` and `invalidFrames` in
  `test/test_register_transport.cpp`; `test/test_command_table.cpp`;
  `FakeTmp11xDevice::exchange()`; `invalidAndForbidden` in
  `test/cli/operations.cpp`; adapter tests in `test/test_arduino_wire.cpp`
  and `test/test_idf_adapter.cpp`. Keep the denial tests for ordinary routes;
  move the rest behind the new opt-in operations.
- Prose: `docs/eeprom-and-reset-policy.md`, `docs/architecture.md`
  (Deliberate release limits), `docs/feature-coverage.md` X01–X04 and
  R13–R15, `docs/device-behavior.md`, `docs/variants.md`, `docs/cli-protocol.md`,
  `docs/testing.md`, `docs/library-comparison.md`, `docs/source-adoption.md`,
  `docs/open-questions.md`, `docs/troubleshooting.md`, `README.md`,
  `docs/prompts/SILICON.md`, `SOURCE_MAP.md`, `CLI_CONTRACT.md`,
  `COVERAGE.md`, `VERIFICATION.md`, `DELEGATION.md`, `START_HERE.md` and
  the register ledger interpretation and per-register write texts.
  Completed stage prompts and reports stay as dated records.

AGENTS.md, COMMON.md, ENGINEERING.md, CONVENTIONS.md, FULL_COVERAGE.md,
`scripts/check_promptset.py` and its regressions were updated with the new
prompts on 2026-12-05. A fresh read-only review of prompts 56–66 then
tightened compare-before-write, the general-call and ARA API shape, the
trigger-only one-shot contract, the not-committed status and the physical
grant classes.

## FieldCore-node compatibility review

A read-only review on 2026-12-05 (FieldCore-node `a23d833a`, TMP11x `66b87da`)
found that the callback signatures, `Status` shape, bus-silent bind/start/
cancel/take and per-turn budget already fit FieldCore's I2C owner. Generic
improvements, in priority order: a bus-silent wait hint in the operation
snapshot so an owner can park the device; a defined adapter status for a write
that never started; verify-only adoption; passive access to the EEPROM-unsafe
latch, startup proof and pending readiness; scheduling the first
continuous-fresh check from the active-conversion estimate; route guidance
that allows owner-cached verified routes; convenience getters; and a tagged
release. Stage 57 owns adoption and stage 58 the rest. FieldCore glue (module
code, configuration v2, 64-bit stamping, source lists) stays in FieldCore.

The stage 40 bench part is an owner-confirmed TMP117. The library does not
depend on that board.

## Phase b delivery

Base `ff5f1b44567423530aee2a4e4533cd2e37b80b08`, on `main`. The
December 10 09:30:35 wrapper receipt verifies equality with `origin/main`.
Stage 54 still awaits acceptance for its own revision. Its outstanding
manifest issue does not change the stage 56 prerequisites.

**Inputs.** Stage 5's [register ledger](../registers/tmp11x.json),
[validator and regressions](../../tools/check_register_ledger.py), stage 7's
[safety policy](../eeprom-and-reset-policy.md), stage 8's [API contract](../api-contracts.md),
stage 9's [owner operations](../owner-operations.md) and stage 43's
[CI record](prompt_43.md#phase-d-acceptance) were present at the base.
The latter records eight successful hosted jobs at `208715c`. It qualifies
that earlier revision. Inspection of `Apply.cpp`, `Configuration.cpp`,
`DeviceEvidence.cpp`, `Reset.cpp`, `RegisterTransport.cpp` and the example
adapters confirmed the existing write, compare, latch and bus-retirement
boundaries described in the intake.

**Source confirmation.** Three fresh read-only reviewers each examined one
pinned datasheet. The lead checked the register maps, programming flows,
reset text, timing figures and the EVM discrepancy against the PDFs.
Page columns below are TMP116 SBOS740A / TMP117 SNOSD82D / TMP119 SNIS236.
Family rows also cover their selected BOM grades.

| Confirmed facts or unresolved wording | Exact pages |
| --- | --- |
| Electrical tables give 7 ms typical programming, 1,000 minimum and 50,000 typical writes, ten years minimum retention. No programming maximum or endurance scope is stated. The programming flows show unlock, individual writes, wait, BUSY polling, general-call reload and readback. TI directs applications to avoid conversions while unlocked. The library prohibits them on all six models. | 6,17–18 / 7,18–19 / 8,20–21 |
| Stored CONFIG bits 10:2 exclude MOD1. The maps include limits, the per-model data words and OFFSET where supported. TMP117/119 overview lists omit OFFSET. General-purpose word warnings do not establish an ID layout. Original raw words matter even for locked scratch. | 17,24,26–31 / 18,25,27–32 / 20,32,34–39 |
| Startup and general-call reload take about 1.5 ms typical. TMP116 contradicts itself on BUSY during load. Ignored writes cover every register on TMP116 and only CONFIG/limits in the other two descriptions. The addressed reset is absent on TMP116 and specified as 2 ms on TMP117/119. No addressed relock or reload guarantee. | 5,17,21,25–26,29,35 / 7,18,22,26–28,34 / 8,20,24,29,33–35 |
| The pointer is retained. Reset pointer and flags describe an individual device that reset. An aggregate ACK cannot attribute them. TMP117/119 separately describe the interface-state reset on STOP. | 19–22,26 / 20–23,27 / 22–25,34 |
| ARA lowest-address arbitration and direction are documented. Figures 23, 7-5 and 7-6 show LOW outlasting the winning pin release. Winner-clears-status wording differs. Therm pin clearing, DATA_READY routing and both-flags direction have distinct dispositions in the API contract. | 15–16,21,23 / 16–17,22–23 / 18–19,24,26 |
| One-shot returns to shutdown. READY can outlive a conversion until CONFIG/TEMP is read. A pin level alone has no shot identity. TI specifies therm hysteresis without a limit-write ordering rule. | 13–16,26–28 / 14–17,27–29 / 16–19,34–36 |

SNOU145A p.18 describes an EVM lock control. Use SBOS740A pp.17–18 for the
actual programming flow. SBAT024 p.4 and SNOU161 pp.20,22 support the TMP117
word count and stored OFFSET. SNOU199 p.9 shows `0117` in the EVM GUI and
p.8 mentions an undocumented `44` command. Neither changes TMP119 identity
matching or the CONFIG one-shot encoding. [Silicon notes](../prompts/SILICON.md#stage-56-source-qualifications).

**Produced contract.** The [commissioning policy](../eeprom-and-reset-policy.md#commissioning-and-power-on-defaults)
defines locked shutdown, per-word waiting and accounting, the three session
states across cancellation/restart, reload evidence, qualified comparison,
traceability preimages and locked scratch. Conservative decisions are
shutdown-start only, a 7 ms first wait and ≥1 ms poll spacing, 100 ms example
deadlines and a 100-program-write lifetime recommendation across the device.
Stage 61 owns persistent reservations. There is no field-level endurance
claim. The ledger contains 12 planned operation records for the TMP116
profile and 11 each for TMP117 and TMP119. Existing ordinary policies remain
enforced. Each profile has an empty fixture-observation array.

The [API contract](../api-contracts.md#stage-57-adoption-trigger-and-reset-contract)
sets adoption admission, candidate commit, issuance-only shot attribution,
unverified reset and the three bus frame classes. DIRTY takes precedence
over initialized because recovery owns repair. Otherwise an initialized
caller gets `INVALID_CONFIG` for the inadmissible operation. Reading
unmanaged OFFSET once preserves calibration provenance. Therm ordering
remains mandatory because the effect of crossed limits is unspecified.
Unidentified ARA receive failure is indeterminate and leaves the adapter
available for an addressed check. Explicit timeout or bus fault retires it.

The [owner interface](../owner-operations.md#planned-stage-58-owner-interface)
freezes the wait hint, pre-START refusal, passive state, first-ready schedule
and route rules. The read-only FieldCore-node checkout at
`bb9d9178f1e9f649e7a9958cccbaa312903098fd` was clean on `rodtester`.
`include/TunnelMonitor/i2c/I2cOwnerTransport.h` distinguishes write effect,
physical completion time and transport status. Adopt the separation of
evidence. Product routing, scheduler and 64-bit time ownership stay in
the application. The [older audit dispositions](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/audit.md#stage-56-disposition-of-earlier-findings)
and both coverage inventories now distinguish planned operations from
existing API, tests and fixture evidence.

**Focused verification** (Python 3.12.10, working tree against the base):

| Command | Result |
| --- | --- |
| `python -B tools/check_register_ledger.py` | PASS, all six BOM models and required conflict pairs. |
| `python -B tools/test_check_register_ledger.py` | PASS, 35 tests. Rejections cover missing and extra operations, wrong model/pointer, masks, conditional modes, relock, unmanaged OFFSET, absent traceability acknowledgement and inappropriate use of fixture evidence. The ordinary denial regression remains registered. |
| `python -B scripts/check_promptset.py` | PASS, 68-stage manifest, handoffs, source pages and coverage. |
| `python -B scripts/test_check_promptset.py` | PASS, 36 checker tests. |
| `python -B scripts/check_references.py` | PASS, paths, sizes and SHA-256 for 14 pinned PDFs. |
| `git diff --check` | PASS. |

The managed `scripts/pio.cmd --version` reported 6.2.0. No firmware or
physical qualification is claimed here. The wrapper owns repeatable native
checks and the checked-files commit. COMMON batches stage 56 without a
deliberate CI dispatch. Phase c reviews the resulting revision and phase
d requires the wrapper acceptance receipt before closure.

**Unresolved evidence.** Stage 64 owns unit-scoped experiments for addressed
reset reload/EUN, the effect of a relock write, unlocked CONFIG live mode,
BUSY timing and reads during programming, retained TEMP across STOP, and
ARA pin/flag behavior with both flags or DATA_READY routing. The relock-write
experiment needs a dedicated granted method outside the public interface.
Without that method or the applicable grants these remain open. No stage 56
fixture action, new runtime operation or runtime test of those operations
was performed. Stages 57–61 implement the contract. Stage 62 reviews the
first implementation group.

### Phase b checkpoint reconciliation

The 09:56:36 wrapper receipt deferred the first phase-b commit. On the
working tree based on `ff5f1b4`, whitespace, configure and Release build
passed. The full CTest log records 42/46 passing. The version generator
and version-sync checks require the version on the first content line of
`idf_component.yml`. The concurrent bench copy has `version: 0.1.0` on
line 22. HEAD has `version: "0.1.0"` on line 1. Doxygen and package
consumers stopped at this same version check. The receipt and full log are
`local-checks/20261210-095542-native-59536/{receipt.json,04.log}` in the
wrapper log directory. This result predates the following corrections.

Three fresh read-only reviewers checked the source ranges above, one per
datasheet. The lead confirmed the following changes against the programming
flows (SBOS740A pp.17–18, SNOSD82D pp.18–19, SNIS236 pp.20–21), lock
fields (pp.29 / 30 / 37) and the stage 56 and 60 admission rules.

- A complete power-on image needs a locked, idle guard and BUSY-clear
  CONFIG under continuous ownership. An interrupted unlock is itself the
  last possible write for the 7 ms wait when no location write followed.
  A subsequent program write needs EUN still set. Late proof of idle
  cannot authorize a general-call finish after an ambiguous program write
  or a per-word BUSY timeout.
- The ARA terminator requires an adapter-identified address NACK and zero
  received bytes. An inconsistent NACK with data ends the scan as
  indeterminate. The program and bus implementation prompts carry the
  corresponding verification cases.
- The reordered-page regression now selects the TMP116 startup conflict
  by ID. Its field-table citation spans pp.26 and 29. Adding single-page
  ARA citations at the head of the ledger had made the reversal ineffective.

All five focused commands above passed again on the reconciled change
with Python 3.12.10, including 35 ledger tests, 36 promptset tests and 14
pinned PDF hashes. `git diff --check` passed. The wrapper owns the new
native receipt and commit.
Stage 56 remains PARTIAL pending independent phase-c review and phase-d
acceptance on the revision to be closed.

### Phase b follow-up on the deferred commit

The second wrapper attempt at 10:06:59 also deferred the commit on
`ff5f1b4`. Its working-tree receipt and full test log are
`local-checks/20261210-100556-native-2556/{receipt.json,04.log}`.
Configure and build passed. Tests 37, 38, 42 and 46 all stopped on the
bench manifest's version line. The other 42 tests passed. The manifest,
its backup and the untracked bench evidence are outside this commit.

Three fresh read-only reviewers checked the pinned TMP116, TMP117 and
TMP119 sources. Comparison of their findings with the pages and actual
ledger and policy changes produced three corrections.

- In all three EUN field records, ordinary access observes the lock.
  The planned session can issue the unlock. Restoring lock evidence
  requires a power cycle or eligible general-call reload, new startup
  proof and a locked/idle observation. Writing zero to relock remains
  undocumented. The flows and EUN fields are on pp.17–18,29 /
  18–19,30 / 20–21,37. The TEMP records now identify the retained-read
  prerequisite separately from an ordinary addressed read.
- A locked shutdown CONFIG read with BUSY=1 consumes flags and cannot
  verify shutdown. The commissioning policy and stage 60 trace require
  a renewed guard, a timely BUSY-clear MOD=01 read and the final locked
  guard before unlock. Stage 60's fake admits the unlock while locked,
  program writes while session-owned and idle, and scratch writes only to
  locked data words. These are software admission rules.
- Figure 23, Figure 7-5 and Figure 7-6 show LOW surviving the ARA pin
  release (pp.15 / 16 / 18). The arbitration text on pp.21 / 22 / 24
  describes the winner clearing alert status. The API reports the actual
  addressed CONFIG bits. It cannot reconstruct them from an ARA reply.

The FieldCore-node transport header at local `main` (`34592b5`) still
separates status, write effect and completion time as at the pinned
`rodtester` revision above. The local checkout contained an untracked
`.cache/`. Only the committed header was consulted.

The five focused commands in the verification table passed on this
follow-up, including 35 ledger regressions, 36 promptset regressions and
14 PDF hash checks.

### Startup proof on a fresh binding

The 10:23:12 wrapper receipt on `ff5f1b4` again records a successful
configure and build and 42/46 passing tests. The full log identifies four
failures at the IDF manifest version check (37, 38, 42 and 46).
See `local-checks/20261210-102206-native-65436/{receipt.json,04.log}`.

Three fresh reviewers checked the retained contract against their respective
datasheets. The lead confirmed that an addressed read can succeed during
reload on all three parts (SBOS740A p.17, SNOSD82D p.18, SNIS236 p.20).
The startup policy now allows adoption and image capture to establish proof
from their own compatible ID read and clock-rounded wait on a fresh binding.
Calling a writing initializer first would invalidate the power-on image.
The standalone scratch path requires compatible ID and startup proof before
reading the original words, then a locked/idle guard immediately before its
write. Stage 60 owns the ID mismatch, startup expiry and ordered-read traces.
The three MOD field records now distinguish managed acquisition from a
trigger-only acknowledgement. Only a quiescent boundary and a later
attributable READY observation can qualify the new shot (pp.14,26 / 15,27 /
17,34).

The package test stopped before checking README links. The lead reproduced
a separate stage 56 failure with the package checker's own inventory and
corrected the commissioning link to the repository URL used by the other
packaged guides. This focused command passed against all 45 inventory files:

```sh
python -B -c "from tools.check_package import ROOT, inventory, check_packaged_links; check_packaged_links(inventory(ROOT))"
```

The five stage 56 commands in the verification table and `git diff --check`
passed on the reconciled working tree. The wrapper owns the native rerun
and commit. During verification the bench owner committed `79b3a7f`, which
contains the checked `register_ledger` row in `docs/testing.md` alongside
the HIL changes. The lead verified the row in the commit and a clean diff
for that file. The request covers the other 33 paths. Phase c reviews those
changes once the wrapper records the commit. The earlier native receipt
covers the working tree at its recorded base `ff5f1b4`.

## Phase c independent review

The wrapper deferred the 10:27 phase-b request because HEAD changed during
the run (10:39:00 entry in `runs.log`). Phase c reviewed its 33 working
paths against `79b3a7f50bfc2d2b4fb016cc3cc8514724a4b2cf` and the
`docs/testing.md` ledger row in that commit against `ff5f1b4`.
Three fresh read-only reviewers each checked the full page ranges assigned
to one pinned datasheet in prompt 56. The lead checked their findings
against the diff, the TI pages and the existing reset and guard paths.

| Review | Correction and forward verification |
| --- | --- |
| TMP116/N, SBOS740A pp.17–18 | Read back every location whose write may have reached the device. An ambiguous last write to EEPROM3 at `0x07` could otherwise escape verification. Stage 60 checks both matching and differing values after a power cycle and retains the uncertain dispatch and its endurance charge. |
| TMP117/M/N, SNOSD82D pp.18–19,28 | An observed foreign unlock can precede a broadcast even on an instance that never opened a programming session. Stage 59 checks refusal through an alias until exclusive ownership, the wait and a complete idle read establish eligibility. The ledger and safety policy now match `Reset::issueCommand` on retaining the 2 ms wait after an ambiguous addressed reset. Stage 58 distinguishes a proven pre-START refusal. |
| TMP119, SNIS236 pp.17,20–21 | The preparatory locked shutdown can abort a conversion even on a THIGH-only request. Stage 60 checks cancellation before unlock and ambiguous shutdown completion. The previous desired profile survives, live CONFIG becomes dirty and the old READY and shot evidence are invalid. The same shutdown behavior appears in SBOS740A p.13 and SNOSD82D p.14. |

During integration the lead also checked the interval between image capture
and programming. The no-write and ownership conditions extend through the
decision to skip each selected word. Stage 60 checks an intervening volatile
write. All these traces belong to the implementation stages.

**Verification.** The lead exported `79b3a7f` with `git archive` to
`build/p56/c` and overlaid the 33 requested paths. The five Python 3.12.10
commands in the phase-b verification table passed on that scoped tree
(68 stages, 36 promptset and 35 ledger regressions, 14 pinned PDF hashes).
The package-link check above passed for 45 inventory files. The reviewed
paths passed `git diff --check`. Managed PlatformIO reported 6.2.0.
No firmware, fixture or deliberate remote CI run was required for this
contract review.

During review the shared checkout's promptset check reported two concurrent
HIL links to a missing `docs/hil/2026-12-10-likal-coils-u2-com3/README.md`.
Those links also affected its promptset regressions. The prior native
receipt on `ff5f1b4` recorded 42/46 tests passing, with four stopping
on the bench manifest's version-line check. Both sets of files belong to
other work. Phase d requires a passing wrapper acceptance receipt on the
revision containing this review.

## Phase d acceptance

The December 10 attempts below left the clean-source gate open.
The [December 13 receipt](#clean-source-acceptance) closed it.

The wrapper committed all 33 paths from the 15:42 request at 15:48:11 on
December 10 and verified synchronization at 15:48:15. Local `main` and
`origin/main` both pointed to `0f631151f2e8e4dbb07e46571dae98a84be838cb`
at the 20:57 acceptance run.

The 20:42 and 20:57 wrapper runs both passed whitespace, MinGW Release
configure and build, and all 46 native tests in
`build/agent-loop/local-verification/host`. These include the ledger
validator and regressions, version sync, public Doxygen and package consumers.
Both receipts record `clean_source: false`. At 20:48:16 the wrapper deferred
the first closure request because final acceptance requires committed source.
The second receipt has the same source fingerprint. It matches exactly the
modified bench manifest `idf_component.yml` and its untracked
`idf_component.yml.orig` backup. The three stage 56 documentation edits
are outside that fingerprint. See `local-checks/20261210-204204-acceptance-31756/receipt.json`
and `local-checks/20261210-205703-acceptance-41552/receipt.json`.

With Python 3.12.10, `python -B scripts/check_promptset.py` validated
70 stages, `python -B scripts/test_check_promptset.py` passed 36 tests and
`python -B scripts/check_references.py` verified all 14 pinned PDFs.
COMMON batches remote CI for stage 56. Phase d remains open until the
wrapper records passing acceptance with `clean_source: true` on a revision
containing the corrected contract.

Three fresh reviewers confirmed the committed contract against the pinned
datasheets. The lead checked TMP116 EEPROM3 at `0x07` and the required
readback after an ambiguous write (SBOS740A pp.17–18,24), the TMP117 2 ms
addressed reset and stage 59's foreign-unlock guard across aliases
(SNOSD82D pp.18–19,28), and the TMP119 shutdown conversion abort and
managed OFFSET at `0x07` (SNIS236 pp.17,32,38). Stage 57 awaits closure.
Stages 57–61 own implementation and stage 64 owns
the outstanding fixture observations.

### Earlier acceptance attempts

On December 10, local `main` and its `origin/main` tracking ref both pointed
to `5793a678b53956741e850cd1098e1843e3eecd66`. The 10:42 phase-c request
listed 33 paths. Its run has no commit or push receipt in `runs.log`, and
those paths still have working-tree changes. Compared with the phase-c copy
in `build/p56/c`, 31 matched byte for byte. The other two, HANDOFFS and
PROGRESS, differed only by changes already committed since `79b3a7f`.
The COM3 evidence link that failed during phase c now resolves.

The wrapper tested the dirty checkout in
`build/agent-loop/local-verification/host`. Receipt
`local-checks/20261210-151204-acceptance-47644/receipt.json` records passing
whitespace, configure and Release build checks. The full `04.log` records
42/46 tests passing. Tests 37 (version generator), 38 (version sync),
42 (public Doxygen) and 46 (package consumers) all stopped at the same
manifest check. The bench copy of `idf_component.yml` had an unquoted
version on line 22. Its `.orig` backup matches the committed file byte for
byte, including the quoted version on line 1 required by the generator.
The manifest and backup belong to separate bench work.

Three fresh reviewers confirmed the model-specific conclusions from phase c.
The lead verified TMP116 EEPROM3 readback, the TMP117 reset wait and alias
guard, and the TMP119 shutdown side effects against the contract, planned
test cases and pinned sources cited above. All five commands in the phase-b
verification table passed on this checkout with Python 3.12.10 (70 stages,
36 promptset regressions, 35 ledger regressions and 14 PDF hashes). The
package link check passed for 45 files. Managed PlatformIO reported 6.2.0.
COMMON batches remote CI for this stage. This stage requires a passing wrapper
acceptance receipt on the revision containing the reviewed contract. Stage
57 still depends on that result.

The 15:20 native check deferred the 15:12 commit request. The 15:28
acceptance check repeated the same four failures on the same HEAD.
Both full logs show 42/46 passing, including the ledger validator and its
regressions. See `local-checks/20261210-151916-native-16312/04.log` and
`local-checks/20261210-152704-acceptance-24812/04.log`.

The lead restored the quoted version declaration to the first line of the
local bench manifest and verified every other byte against the archived
bench copy. The committed manifest already has the required declaration.
`python -B tools/check_version_sync.py` now passes in the shared checkout.
The commit request covers only the 33 reviewed stage paths. A passing
wrapper acceptance receipt on the resulting revision remains outstanding.

The 15:35 native checkpoint and 15:42 acceptance run on the dirty checkout
at `5793a67` each passed 45/46 tests, including version sync and package
consumers. Only `doxygen_public` failed. Both logs identify the commissioning
link at `docs/troubleshooting.md:29`. See
`local-checks/20261210-153411-native-50240/04.log` and
`local-checks/20261210-154203-acceptance-64036/{receipt.json,04.log}`.

The troubleshooting guide is a Doxygen input. Its commissioning policy
target is published in the repository. Using the same repository section
URL as the README fixed the reference. On the corrected working tree,
`python -B tools/check_doxygen.py` passed with Doxygen 1.13.2 (10 inputs,
101 HTML pages). The five stage checks above passed with Python 3.12.10
(70 stages, 36 promptset tests, 35 ledger tests and 14 PDF hashes).
The package-link check passed for 45 files.

Three fresh read-only reviewers confirmed the phase-c findings against
their respective pinned datasheets. The lead checked the TMP116 EEPROM3
readback case in stage 60, the TMP117 reset wait in `src/Reset.cpp` and
the alias guard in stage 59, and the TMP119 shutdown effects in the
commissioning policy and stage 60. The wrapper must commit the corrected
33 paths and record passing acceptance on that revision before closure.

## Phase b reconciliation after release

On December 13 the wrapper verified `main` and `origin/main` at input
`b60dd6f8437ec3cd84fcce6e20c7312d81709b37`. The December 10 receipts
confirm the contract at `0f63115` and the outstanding acceptance record
at `3ed40c1`. The latter changed only the report, index and progress.
The [earlier acceptance](#phase-d-acceptance) used a modified manifest.

From `0f63115` through v1.0.0 (`a2bfb87`) to this input, the pinned PDFs,
ledger, validator, regressions and `src/` are unchanged. Only the generated
version header changed under `include/`. The API, commissioning and owner
guides distinguish the planned operations from the shipped interfaces.
`checkWrite` still denies protected words and `Reset::issueCommand` still
requires verified trust. The ledger retains 12, 11 and 11 planned records
for TMP116, TMP117 and TMP119 respectively, with no fixture observations.

Three fresh reviewers checked the page ranges in prompt 56. The lead
verified the conversion guidance directly. SBOS740A p.17 says “must avoid”
and SNOSD82D p.18 and SNIS236 p.20 say “Avoid”. The prompt and commissioning
policy now identify the uniform prohibition as library policy. Locked
shutdown, readback and the final guard remain mandatory. The live effect
of an unlocked CONFIG write remains unknown pending model-specific evidence.

The clean local FieldCore-node checkout at `2592659` adds mux transport
and binding types to `include/TunnelMonitor/i2c/I2cOwnerTransport.h` since
`34592b5`. It still separates status, write effect and completion time.
Route selection and invalidation stay with the owner.

The five [phase b checks](#phase-b-delivery) passed with Python 3.12.10
on this documentation change. They covered 70 stages, 40 promptset tests,
six BOM selections, 35 ledger tests and 14 PDF hashes. The package link
check passed for 45 files and `git diff --check HEAD` passed. Managed
PlatformIO reported 6.2.0. COMMON batches CI. Phase c reviews this change.
Phase d still needs a passing wrapper receipt with `clean_source: true`
on the reviewed revision before stage 57. No hardware work was performed.

## Phase c review after release

On December 13 the six requested documentation changes landed at
`23f0e083e4b916306ef44bbfc5b0978169626c8c` over `b60dd6f`. The wrapper
verified upstream equality at 00:47:04. The [phase b comparison](#phase-b-reconciliation-after-release)
with `0f63115`, `3ed40c1` and v1.0.0 still holds. The earlier 46-test
receipt has `clean_source: false`. The ledger still lists 12/11/11 planned
operations and no observations. The checked transport still rejects
protected writes, and addressed reset still requires verified trust.

Three fresh read-only reviewers checked the assigned pages of the pinned
datasheets. The lead confirmed the conversion guidance on SBOS740A p.17,
SNOSD82D p.18 and SNIS236 p.20. Keep verified locked shutdown, the final
guard and refusal of continuous-start programming pending model-specific
evidence. Stages 57–61 own implementation and stage 64 owns fixture evidence.

All three reviewers found that X03 overstated what a CONFIG read clears.
The lead verified SBOS740A pp.15–16,26, SNOSD82D pp.16–17,27 and SNIS236
pp.18–19,34 against `src/Configuration.cpp`, `src/DeviceEvidence.cpp` and
`test/test_alert_comparator.cpp`. The read clears DATA_READY in both modes.
Only alert mode also clears HIGH and LOW. The corrected policy and API
distinguish therm hysteresis from ARA pin release. The conflicting ARA
status wording and unknown DATA_READY routing effects remain open.

On the documentation changes over `23f0e08`, all five Python 3.12.10
commands in the [phase b verification table](#phase-b-delivery) passed
(70 stages, 40 promptset tests, six BOM models, 35 ledger tests and 14
pinned PDFs). The package link check passed for 45 files and
`git diff --check HEAD` passed. Managed PlatformIO reported 6.2.0.
COMMON batches CI. No hardware was used. Phase d needs the wrapper's
clean-source native acceptance on the commit containing this correction.

## Clean-source acceptance

**COMPLETE, 2026-12-13.** The seven documentation paths and subject in the
phase c request match the diff from `23f0e08` to
`f56c85a3b82b28dd81203d208f3d4c71f0dab191`. The wrapper committed the
correction at 01:01:50 and verified `main` and `origin/main` at that SHA
at 01:01:53 Prague time.

Receipt `local-checks/20261213-010155-acceptance-63868/receipt.json`
records `clean_source: true` on that commit. Git whitespace, configure,
build and **48/48 native tests passed**, including the ledger validator
and regressions, register transport, EEPROM, reset and alert comparator.
The wrapper used CMake 4.0.1 and GNU C++ 15.1.0 in the following commands.

```sh
cmake -S . -B build/agent-loop/local-verification/host -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON
cmake --build build/agent-loop/local-verification/host --config Release --parallel 4
ctest --test-dir build/agent-loop/local-verification/host -C Release -j 4 --output-on-failure --no-tests=error
```

The five [phase b verification commands](#phase-b-delivery) passed again
on this commit with Python 3.12.10. They checked 70 stages, 40 promptset
regressions, six model selections, 35 ledger regressions and 14 pinned
PDF hashes. Managed PlatformIO reported 6.2.0. COMMON batches remote CI
for stage 56. No firmware or hardware runs were made.

Three fresh reviewers confirmed the [phase c correction](#phase-c-review-after-release)
against the assigned datasheet ranges. The lead checked the committed diff,
the CONFIG decoder, retained alert evidence and comparator tests. The
[ARA conflicts](../prompts/SILICON.md#stage-56-source-qualifications)
remain open. No further corrections were required.

This closes `full-feature-contract`. Stage 57 takes the
[adoption, trigger and reset rules](../api-contracts.md#stage-57-adoption-trigger-and-reset-contract).
The ledger's opt-in operations remain planned. Stage 64 owns the
unit-specific evidence gaps listed under [phase b](#phase-b-delivery).
