# Full feature/variant ledger and deliberate first-release limits

This is the mandatory **requirements inventory**, not implementation evidence.
Stage 5 creates `docs/feature-coverage.md` and the checked register ledger from
these rows and the original PDFs. Preserve the row IDs through implementation,
tests, CLI and final review. Split rows where fields/models need different
evidence; matching addresses do not imply matching access/reset/side effects.
In `docs/feature-coverage.md`, put each preserved ID in the first column of a
Markdown table. A split row may use a suffix such as `R01.tmp116` or
`R01-tmp117`; every base R/F/X ID must remain represented. Prose mentions alone
do not satisfy the inventory check. This is structural preservation, not proof
of per-model implementation or test coverage.

Source audits: [TMP116/N](../reference/extracted/tmp116-coverage-audit.md),
[TMP117/M/N](../reference/extracted/tmp117-coverage-audit.md),
[TMP119](../reference/extracted/tmp119-coverage-audit.md), and
[excluded TMP114/TMP118](../reference/extracted/excluded-families-audit.md).
They cover the pinned datasheets' register, functional, interface, electrical,
application and orderable sections. They supplement the original PDFs and
[SILICON](SILICON.md); stages 4–7 still own the final variant, register,
timing and safety decisions.

## Models and complete register coverage

The BOM selects TMP116, TMP116N, TMP117, TMP117M, TMP117N or TMP119. Models
share register capabilities where the exact-part maps agree. A register read
checks compatibility. The BOM records the accuracy grade. The six-model
scope excludes TMP119M because the pinned addendum gives no TMP119M ordering
code. Every row requires per-model applicability, including explicit refusal
of absent features. See the [variant contract](../variants.md).

| ID | Hardware function | Planned owners | Required closure evidence |
|---|---|---|---|
| R01 | TEMP 0x00, signed16, 1/128 °C, initial 0x8000 | 5–6, 16, 21, 32–33 | Independent signed vectors, endpoints vs rated range, initial validity vs confirmed conversion, DATA_READY read effect |
| R02 | CONFIG 0x01 HIGH/LOW flags [15:14] | 5–6, 17, 22, 32 | Alert latch/acknowledge/re-arm vs therm hysteresis; equality; TEMP versus CONFIG reads |
| R03 | CONFIG DATA_READY [13] | 5–6, 21, 26, 30, 32 | Complete averaged conversion, consumed evidence, diagnostics/failed reads; not a sample counter |
| R04 | CONFIG EEPROM_Busy [12] and 0x04 busy [14] | 5–7, 18–19, 21, 23, 25, 29–30, 32 | Mirror semantics; guard reads 0x04; startup conflict, bounded observation, no write/fresh claim on unsafe state |
| R05 | CONFIG MOD [11:10] | 5–6, 17, 20–21, 30, 57, 61 | MOD=10 aliases continuous and reads back 00. A one-shot returns physically to shutdown but MOD readback is unknown. Use an explicit shutdown boundary. MOD1 is never stored in EEPROM. The [v2 trigger](../cli-protocol.md#trigger-only-one-shot) preserves desired shutdown. |
| R06 | CONFIG CONV [9:7] | 5–6, 17, 20, 32 | All eight encodings × four AVG settings, continuous total period vs active/standby; no OS duration effect |
| R07 | CONFIG AVG [6:5] | 5–6, 17, 20–21, 32 | Counts 1/8/32/64; readiness after full average; model-specific timing bounds |
| R08 | CONFIG T/nA [4] | 5–6, 17, 22, 32 | Alert latch vs therm hysteresis/LOW=0; transitions with old status explicitly assessed |
| R09 | CONFIG POL [3] | 5–6, 17, 22, 34–35, 41, 79 | Logical active-high/low vs physical open-drain pin/pull-up, no push-pull assumption |
| R10 | CONFIG DR/Alert [2] | 5–6, 17, 22, 32, 41, 79 | DATA_READY vs threshold output; all mode/polarity/routing combinations |
| R11 | CONFIG [1:0] per-model meaning | 5, 7, 17, 25–26, 32, 57, 61, 64 | Reserve bits 1:0 on TMP116/N. Supported addressed reset keeps bit 1 out of replay. Stage 57 uses guarded, observed CONFIG on an unverified target. [V2 preflight](../cli-protocol.md#unverified-addressed-reset) retains the command input even after invalidation. Stage 64 investigates reload and EUN. |
| R12 | THIGH 0x02, TLOW 0x03, signed16 each | 5, 16–19, 22, 29, 32 | Negative/end-point vectors, register order, pair-policy vs silicon encoding, full-profile replay/readback |
| R13 | EEPROM_UL 0x04 EUN[15], busy[14], reserved[13:0] | 5, 7, 18, 24, 26, 32, 56, 60, 64 | Read EUN/BUSY together. Ordinary writes are forbidden. Only the stage 60 session may send 0x8000 after locked shutdown and a renewed guard. No relock write. Confirm reload with new startup, lock and per-word evidence. |
| R14 | TMP116/N EEPROM1/2/3/4 at 0x05/06/07/08 | 5, 7, 24, 26, 32, 60–61 | Four raw words at bounded indices. Accept conflicting reset contents. Protect all four for scratch or programming with a prior read and acknowledgement. 0x07 is EEPROM3. |
| R15 | TMP117/M/N and TMP119 EEPROM1/2/3 at 0x05/06/08 | 5, 7, 24, 26, 32, 60–61 | Three raw words at explicit pointers. Accept arbitrary contents. Protect all three for scratch or programming with a prior read and acknowledgement. Never burst over OFFSET. |
| R16 | TMP117/M/N and TMP119 offset 0x07 | 5, 7–8, 16, 23, 25–26, 29, 32, 38, 41, 56, 60, 64, 79 | Preserve signed offset, saturation and typed guard/replay. Read unmanaged calibration once during adoption. Only engaged managed OFFSET may enter a session. TMP116 offset requests refuse before I²C. |
| R17 | DEVICE_ID 0x0F | 4–5, 13, 26, 32 | TMP116 full 16-bit 0x1116 versus 117-family low-12-bit DID plus revision nibble; no exact-part/grade inference; identity-first diagnostic dumps |
| R18 | Reserved pointers 0x09–0x0E and invalid upper bits | 5, 12, 26, 32–33 | Reject without I2C; never mask invalid input into valid pointer or dump through holes |

Reset/default entries distinguish factory value, EEPROM-loaded value, unknown
factory data, status and command behavior. Record field-level NVM eligibility:
CONFIG is not uniformly persistent; MOD1 is not stored. Include THIGH/TLOW/
OFFSET factory values and programmable reset domains without assuming a used
device retains factory settings. Separate hardware access from release policy.

## Behavior outside the register table

| ID | Behavior/integration requirement | Planned owners | Required closure evidence |
|---|---|---|---|
| F01 | BOM model/grade/package and identity confidence | 4, 8, 13, 32, 40, 42 | Orderable, accuracy/operating-range conditions/conflicts; no grade auto-detection |
| F02 | ADD0 GND/V+/SDA/SCL →0x48/49/4A/4B | 4–5, 12–13, 34–36, 40 | Board strap, 7-bit address, collisions; no core strap control or broad scan |
| F03 | Pointer, MSB-first word and retained pointer | 5, 12, 24, 26, 34–35, 59, 64 | Ordinary reads send one explicit pointer with zero upper nibble, repeated START, ACK first/NACK last. No auto-increment. `readRetainedTemperature` receives two TEMP bytes only under X04 pointer ownership. [Wire tests](../../test/test_arduino_wire.cpp) count receive-only calls without a pointer write. [Six-model traces](../../test/test_sync_api.cpp) check byte order and DATA_READY consumption. |
| F04 | I2C timing and sensor interface timeout | 5, 9, 12, 34–36, 40, 42 | 1–400 kHz, sensor never drives SCL, 20–40 ms timeout (35 ms typical); STOP-reset/ignore-until-START explicit for TMP117/119, not TMP116; separate callback/operation deadlines and actual bus load |
| F05 | POR/EEPROM load and initial sample invalidity | 6–9, 14, 18–19, 21, 25, 29–32, 41, 60, 64 | Stable power and FIRST_ACK establish startup independently of BUSY. Retain the TMP116 BUSY conflict and model-specific ignored writes. Reload is about 1.5 ms, with no specified maximum. TEMP alone cannot establish conversion or reload. |
| F06 | Continuous/shutdown/owned-one-shot transitions | 6, 20–21, 30, 32, 57, 61 | Keep managed shutdown/baseline and one trigger, 32 continuous combinations and four one-shot AVG durations independent of CONV. Trigger-only reports issuance. V2 CONFIG reports attribution separately. A fresh claim needs a quiescent boundary and attributable CONFIG READY. |
| F07 | Configuration writes during conversion | 6, 17–23, 29–32 | Documented transitions vs unknown same-value/AVG/CONV-write behavior; conservative profile invalidation, no invented restart rule |
| F08 | TEMP acquisition during update | 6, 12, 21, 30, 32, 41, 79 | Two-byte transfer; datasheets do not explicitly specify byte latching. Record continuous coherence assumption/evidence gate; assess stable owned-one-shot result separately |
| F09 | Alert latch/re-arm, therm hysteresis and GPIO | 6, 19, 22, 32, 41, 59, 64, 79 | Retain threshold events across CONFIG acknowledgement. Therm HIGH follows hysteresis. Validate therm low ≤ high before I²C. [Alert response tests](../../test/test_alert_response.cpp) separate pin effects, direction and CONFIG flags, including unknown DATA_READY routing effects. [IDF tests](../../test/test_idf_adapter.cpp) retain late or failed response bytes. [Stage 59 acceptance](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_59.md#clean-source-acceptance) covered both adapter enable states on the host. |
| F10 | Offset and limit comparator path | 6, 22–23, 32, 41, 79 | TEMP saturation documented; exact offset/comparator ordering requires evidence; do not encode an unsupported comparator assumption |
| F11 | Complete desired/observed/trusted profile | 8, 18–19, 22–23, 27, 29–31 | Stable CONFIG plus limits and opt-in managed offset; unmanaged offset observed only; readback, partial failure/cancel and full owned-field replay; no unsupported 0x07 access |
| F12 | Reset domains and outside access | 6–7, 19, 25, 31–32, 57, 59–61 | Supported addressed reset takes 2 ms and has unknown reload/EUN effects. [Stage 61](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#unverified-addressed-reset) checks the named reset permission and uninitialized state after issuance. An attempted general call invalidates every listed instance even on NACK or transport failure. [Segment traces](../../test/test_general_call.cpp) check loss of retained TEMP and independent startup before the new guard. Outside power/reset/write/ARA invalidates affected proof. Recovery remains explicit. [Mux tests](../../test/test_shared_bus.cpp) separate selector failure from a reset attempt. |
| F13 | Shadow data and NIST provenance limits | 4–7, 24, 26, 40, 42, 60–61 | Expose raw shadow words in map order, retaining the factory and reset uncertainties. The [v2 observation](../cli-observations.md#raw-unique-id-words) reports unknown provenance. No serial validity or certificate inference. The [scratch runner](../testing.md#locked-scratch-campaign) saves raw preimages before dispatch and compares readback even after an ambiguous acknowledgement when continuity holds. |
| F14 | API/jobs/CLI coverage | 8–9, 27–30, 37–39, 44, 57–58, 61 | Map typed operations to synchronous and bounded job interfaces, passive evidence and the shared CLI. The [ordinary S2/S3 profiles](../firmware-cli-handoff.md#protocol-2-receipts) select v2 and prohibit optional frames. Only the separate S3 `retained` profile adds the receive callback. Only `dedicated` includes the scratch grammar. The [host PROGRAM fixture](../testing.md#programming-fixture) adds confirmed manual polls and [witnessed readback](../cli-protocol.md#host-program-verification). The [runner](../../tools/hil_tmp11x_program.py) checks each transfer count. Check image admission and grants separately. Synthetic receipts give no board or fixture credit. |
| F15 | Destructive reads and snapshots | 6, 19, 21–22, 24, 26–27, 30, 38–40 | Read order, non-atomicity, consumed flags, bound-only unknown trust; failed reads may consume status |
| F16 | Electrical and thermal integration | 4, 34–36, 40–42 | Voltage vs temperature/grade, logic levels, open-drain pulls, decoupling, leakage/traffic, thermal response/strain/self-heating, package-specific layout |
| F17 | Accuracy conditions vs resolution/code range | 4, 16, 20, 23, 40–42 | Averaging/cadence/supply/test and assembly conditions; no guarantee from typical curves, resolution or an offset setting |
| F18 | Health/deadlines/cancellation/ownership | 8–9, 14–15, 27–31, 33 | Passive OFFLINE, post-callback clock, finite work, exclusive sensor authority across dependent transfers, exactly-once results |
| F19 | Variant and incompatible-neighbor tests | 13, 32–33 | All six selected models, named TMP114/TMP118 negative fixtures; ACK/unrelated pointer data never unique part proof |
| F20 | Independent consumers and evidence layers | 10, 33–36, 40–44 | SDK-free C++17 core, linked S2/S3/P4, installed package, exact CI SHA, per-fixture HIL; missing evidence never PASS |
| F21 | Verify-only adoption and power-on image comparison | 56–57, 60–61, 64 | Admit UNKNOWN/uninitialized only. Commit on a complete timely live match with zero writes. V2 exposes [synchronous and cooperative adoption](../cli-protocol.md#verify-only-adoption). Failure preserves the target and reports valid observations. V2 [power-on capture and comparison](../cli-protocol.md#witnessed-power-on-capture) require a documented same-target reload, uninterrupted ownership and no intervening write. |

### Prompt 4 source and documentation evidence

The links cover the documented layer for the six selected BOM models.
Implementation, adapter and physical evidence remain open under the owners
listed above.

- **F01** records the exact grade, packages, supply and orderable limits in
  the [BOM matrix](../board-integration.md#orderable-packages-and-conditions).
  The [identity decision](../variants.md#identity-decision) also supplies the
  source rule and example words for R17.
- **F02** records the [ADD0 straps and seven-bit addresses](../board-integration.md#pins-and-add0-straps).
  The [neighbor inventory](../variants.md#excluded-and-shared-bus-devices)
  supplies the shared-bus exclusions for X07.
- **F13** records the per-model [EEPROM shadow map and provenance limits](../variants.md#eeprom-shadow-and-traceability).
  The same evidence documents the factory-identity limit for X06.
- **F16** records [I/O limits, timing, pullups and decoupling](../board-integration.md#pullups-logic-levels-and-decoupling)
  and [package-specific thermal layout](../board-integration.md#thermal-layout-and-precision).
- **F17** records [guaranteed accuracy and its conditions](../board-integration.md#guaranteed-accuracy),
  including averaging, cycle, assembly, code range and startup sentinel.

## Opt-in, excluded or application-owned hardware functions

An exhaustive audit includes these rows. X01–X04 became explicit opt-in
operations on 2026-12-05; X05–X08 stay excluded or application-owned.
Unsupported operations must not become successful no-ops or raw/CLI escape
paths. Record silicon capability and release disposition separately.

The [stage 63 audit](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/reports/prompt_63.md) checks X01–X04 together.
For X01, renew shutdown verification after a busy final guard. Reject an
early unlock in the serial transcript and stop polling. Keep both
charges and capture the ID and shadows after a complete locked mismatch.
For X02–X04, keep the segment and retained-read permissions separate from
scratch and programming. Reject stale profile or startup evidence after
the segment runner binds. Stage 64 owns physical confirmation.

| ID | Function | Planned owners | Disposition and evidence |
|---|---|---|---|
| X01 | EEPROM unlock/relock, shadow writes, programming, persistent startup | 7, 24, 26, 33, 38, 56, 60–61, 64 | Compare selected words before shutdown. Unlock only a locked, verified shutdown target. Enforce per-word waits, persistent state and readback after documented reload. Ordinary routes forbid EEPROM_UL/data-shadow writes and addresses 0x00/0x0C. Guard and shadow reads are allowed. [Locked scratch](../cli-protocol.md#locked-scratch-write) uses a fresh locked and idle guard, one data word and no NVM debit. [Host reservations](../testing.md#programming-budget) charge both sessions per physical unit and pointer before unlock. [PROGRAM results](../cli-protocol.md#host-program-job) distinguish issued, ambiguous and completed locations. The [native rehearsal](../testing.md#programming-rehearsal) journals possible location writes and checks both reloads for an opted-in restoration. Each location references the session's ID and data images. [Restart](../cli-protocol.md#host-controller-restart) restores the typed plan before I2C and requires fresh idle proof. The [native direct test](../testing.md#direct-program-test) requires the idle request ID and an external power-cycle witness. An [interrupted poll](../architecture.md#direct-program-journal) without a complete result blocks reboot traffic. [S3 flash tests](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#s3-program-storage) check the owner generation and reject torn records without fallback. The [external owner](../architecture.md#external-program-owner) withholds boot authority after a lost transition reply. [Direct boot](../cli-protocol.md#direct-program-boot) matches the fresh challenge and the original dispatch before restoring a pending plan. [Both adapter tests](../../test/cli/s3_console.cpp) require session-only permissions, preserve a lost unlock ACK and stop on console loss. [S3 enrollment and USB](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#s3-unit-and-usb) require matching local records and one uninterrupted owner stream. [S3 PROGRAM firmware](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#s3-program-firmware) requires owner admission before opening I2C and checks the flash set on receipt import. [Serial boot tests](../testing.md#serial-program-boot) require the enrolled unit checkpoint and retain the claim after an uncertain reply. [Protected visits](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#protected-paired-reservations) hold both charges until verified closure. [Serial dispatch](../testing.md#serial-program-dispatch) retains the intent through repeated guard reads and checks each observed write against retrieval. [Serial reload](../testing.md#serial-program-reload) checks the fresh idle request, independent power witness and full postimage. [Serial restoration](../testing.md#serial-program-restoration) compares a fresh capture and checks the second job on the original boot before crediting skips. [Operator tests](../testing.md#program-operator-commands) require a new independent witness after each possible unlock and preserve interrupted results. The [native reset fixture](../testing.md#native-program-general-call-reload) keeps a reset ACK separate from locked readback of every issued word. The [protected reset test](../testing.md#protected-program-reset-rehearsal) checks both job witnesses, full images and restoration before closure. The [S3 reset profile](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#s3-program-reset-profile) requires a separate linked declaration and the protected PROGRAM layout. The [operator](../testing.md#independent-reset-evidence) preserves both charges on lost readback after a valid second witness. Retain every issued charge. Missing results or readback keep the hold. |
| X02 | General-call reset and broadcast-synchronized conversions | 7, 18, 25, 33, 38, 56, 59, 61, 64 | `generalCallReset` requires every listed instance and alias free, no pending result, no possible programming and no session requiring a power cycle. After foreign EUN, `verifyGeneralCallIdle` waits 7 ms under exclusive ownership before checking BUSY. [Loss of ownership](../../test/test_general_call.cpp) requires fresh timed proof even if the last idle word showed a lock. Aggregate ACK or failure invalidates all participants. Only reloaded continuous mode supports synchronized start. The [host broadcast](../../test/cli/general-call-reset.golden) requires its own grant and counts one attempt. The [S3 broadcast profile](../cli-protocol.md#direct-s3-segment-commands) checks identity before each reset. [Direct serial replay](../testing.md#direct-serial-segment) verifies one compatible read after bind and retains late ACK. [PROGRAM reset](../cli-protocol.md#native-program-general-call-reload) requires the native reset target or [dedicated S3 reset profile](../firmware-cli-handoff.md#protocol-2-receipts), same-boot retrieval and fresh idle proof. A power-cycle requirement vetoes the attempt. The [paired owner](../architecture.md#serial-boot-checkpoint) records the attempt separately from the controller generation and refuses a reset after restart. Check the [clean reset archive replay](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#program-reset-operator) for both backends. Ordinary routes never address 0x00. [Adapter permissions](../board-integration.md#optional-bus-frames) default to off. |
| X03 | SMBus ARA, arbitration and acknowledgement | 7, 22, 32–33, 35, 38, 56, 59, 61, 64 | Only `scanAlertResponses` receives one byte at 0x0C. Retain raw bytes, including late, unknown and repeated responders. Stop at repeat, capacity or deadline. Only an identified address NACK at 0x0C with zero bytes terminates normally. A [mux selector NACK](../../test/test_shared_bus.cpp) leaves the scan indeterminate. Other receive failures are indeterminate. The [native runner](../../tools/hil_tmp11x_segment.py) checks a separate grant, responder order and the terminating receive. The [direct ARA profile](../../test/cli/direct_segment.cpp) separates failed receives from combined reads. [Serial replay](../../test/test_hil_serial_segment.py) preserves failed bytes and incomplete stops. Ordinary routes never address 0x0C. Wire and IDF keep the bus available after an unclassified ARA failure. Identified timeouts, busy bus and controller faults retire it. |
| X04 | Public raw data writes, bare current-pointer reads and multi-register bursts | 8, 12, 24, 26, 56, 59, 61, 64 | Permit retained TEMP only after a successful owned acquisition. Failed/partial I/O, writes, other-pointer or diagnostic/snapshot reads, resets, route/target change or interference lose that knowledge. Report route changes with `invalidateRetainedPointer`. Ordinary reads supply a pointer. V2 [`read-retained`](../cli-protocol.md#retained-temp) requires VERIFIED trust and has a separate attempt counter. [S3 adapter tests](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#retained-temp-board-profiles) cover direct receive scope and retirement after a fault. No raw writes or bursts. [Adapter tests](../../test/support/AdapterRegisters.h) cover model-specific 07 and address guards. Mux reselection alone never qualifies. The [fixture](../../test/test_register_transport.cpp) rejects a zero-budget receive before consuming READY. |
| X05 | Bus rate/pulls/pins/mux/GPIO interrupts/recovery/retries | 9, 34–36, 40 | Application-owned integration and sensor timing constraints, no core bus ownership. Authorized mux routing is recorded separately from sensor writes. |
| X06 | Authenticated factory identity/certificate or calibrated system accuracy | 4, 24, 40–42 | No driver claim; explain provenance and fixture limits. |
| X07 | TMP114/N, TMP118, TMP102/112/1075/110, speculative TMP119M | 4, 13, 32 | Excluded; record incompatibilities, no data writes/protocol probing to identify excluded parts; identity pointer access only on authorized compatible fixtures. |
| X08 | Undocumented CRC/PEC/fault queue/extended mode/sample counter | 4–6, 8, 22, 33 | Do not import features from other sensors or SMBus terminology; each owner records unsupported capabilities at its ledger/API/test layer. |

## Completion accounting

For **every row and applicable model**, record source revision/page, hardware
capability, release disposition, owner stage, implementation path, registered
test, CLI command (or justified not applicable), real board/grade and remaining
evidence. Keep `documented`, `implemented`, `host-tested`, `MCU-linked`,
`remote-CI` and `physically-qualified` separate. These six names are canonical
throughout the promptset. Thermal integration closes
with a reviewed guide/fixture record, not a fake unit test of physics.
A source contradiction requires evidence or a bounded explicitly unresolved
claim. A simulated assumption is never primary evidence.

[Stages 71–75](CHIP_FEATURES.md) extend verification across every row.
[Stages 76–78](SCOPE_REDUCTION.md) preserve that baseline and check
the [library boundary](CHIP_SCOPE.md). These cross-cutting duties leave
the original per-row implementation owners in place.

Stages 33/44 reconcile **all R/F/X rows** and finer stage 5 rows. Every included
software feature needs executing tests where observable; denied mutations need
zero-transfer/forbidden-pattern assertions. One model's physical run cannot
close another model or grade's HIL row.
