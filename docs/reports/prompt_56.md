# 56 — Full chip-feature contract

**NOT_STARTED · intake recorded 2026-12-05.** This file holds the intake for
stage 56. It is not stage evidence. Stage 56 confirms each fact on the cited
datasheet page and then extends this report.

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
| SMBus alert response | Excluded (X03). The read frame requires a pointer and a 2-byte reply. | One-byte read from `0x0C`. Only a device with active ALERT ACKs and returns `1001 0 A1 A0 Stat` (1 above THIGH, 0 below TLOW). Lowest address wins and its pin deasserts; repeat until NACK. No effect in therm mode. TMP116 p.21 says the winner clears its alert status, but Figure 23 shows LOW latched until a CONFIG read: record as a conflict. Both-flags and DATA_READY-routing cases unspecified. |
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
