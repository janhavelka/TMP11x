# EEPROM, identity and reset safety

The release policy permits addressed observations and a typed volatile profile.
Applications select the exact BOM model, seven-bit address and bus route.
Identity checks read one word at `0x0F` on that target before any dependent
access in initialization, recovery or a multi-register diagnostic. A mismatch
ends the attempt. Preserve the raw word and any revision in the evidence.
[Variant and identity contract](variants.md#identity-decision).

## Model gates

EEPROM read and scratch indices are one-based. In a programming request,
array entry `data[i]` corresponds to index `i + 1`. Each index selects one
complete MSB-first word. Reject an out-of-range index, unsupported offset or unsupported reset
before any I²C. OFFSET management starts disabled and preserves unmanaged
calibration. TMP116/N uses pointer `0x07` for EEPROM3 and permits a checked
shadow read there. An offset request on those models returns `UNSUPPORTED`
or the equivalent typed error.

| BOM model | Compatible identity | EEPROM shadow indices in order | Typed OFFSET | Addressed reset |
| --- | --- | --- | --- | --- |
| TMP116 | Full word `0x1116` | `0x05`, `0x06`, `0x07`, `0x08` | Unsupported | Unsupported |
| TMP116N | Full word `0x1116` | `0x05`, `0x06`, `0x07`, `0x08` | Unsupported | Unsupported |
| TMP117 | `(raw & 0x0FFF) == 0x0117` | `0x05`, `0x06`, `0x08` | Opt-in at `0x07` | CONFIG bit 1 |
| TMP117M | `(raw & 0x0FFF) == 0x0117` | `0x05`, `0x06`, `0x08` | Opt-in at `0x07` | CONFIG bit 1 |
| TMP117N | `(raw & 0x0FFF) == 0x0117` | `0x05`, `0x06`, `0x08` | Opt-in at `0x07` | CONFIG bit 1 |
| TMP119 | `(raw & 0x0FFF) == 0x0117` | `0x05`, `0x06`, `0x08` | Opt-in at `0x07` | CONFIG bit 1 |

On the last four rows, bits 15:12 are revision information. The compatible
DID alone cannot identify the exact part, package or accuracy grade.
[TMP116 map p.24 and DID p.31](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=24),
[TMP117 map p.25 and DID p.32](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=25),
[TMP119 map p.32 and DID p.39](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=32).

## Protected data and traceability

At power-up the device loads prior EEPROM contents into the register map.
Programmed startup values can differ from TI's factory values. The maps and
field tables identify the EEPROM-backed CONFIG subset (MOD0 and bits 9:2),
limits, supported OFFSET and the mapped EEPROM data words. TMP117/TMP119
startup prose omits DR/Alert and OFFSET. The CONFIG diagrams identify
DR/Alert as EEPROM-backed. The register map footnotes identify OFFSET as
EEPROM-backed. MOD1, status, commands and reserved bits are outside the
stored CONFIG subset. The known general-call reload uses the
programmed startup data. Addressed Soft_Reset has separate evidence below.
[TMP116 pp.17,24,26–27](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=17),
[TMP117 pp.18,25,27–28,31](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=18),
[TMP119 pp.20,32,34–35,38](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=20).

TI describes a unique ID programmed into general-purpose EEPROM at production
to support NIST traceability. Its tier 1B evidence requires preserving the
factory-encoded ID and the lot code from the original shipment-box label.
Reads return volatile shadows, which a prior writer could have changed.
After reported power loss, call `invalidateDeviceState()` even if the
next scan returns identical bytes. It drops the prior comparison image
and startup proof. Only a separate owner witness of an unchanged target
after reload permits `readPowerOnImage`. A raw `readEepromSnapshot`
cannot supply that witness. The parts cannot start in one-shot mode
(SBOS740A pp. 14, 26, SNOSD82D pp. 15, 27 and SNIS236 pp. 17, 34).
Reject `MOD=11` before masking CONFIG for a witnessed capture, skip
decision or issued-word reload check. The runner also rejects this
contradiction before reserving cycles or accepting a release. Retain
the pending record and resolve the unit history before proceeding.
See the [three-boot test](../test/test_eeprom.cpp).

An ordered multiword snapshot is non-atomic. Preserve every raw word,
including zero, without inferring ID layout,
authenticity, physical EEPROM contents or calibration of an installed
system. The TMP116 shadow map says zero for all four words, while its detail
tables give unknown for words 1, 2 and 4. TMP117/TMP119 repeat four-word prose
and diagrams, but map three shadows and OFFSET. Their EEPROM2 reset headings
say zero where the field tables and maps say unknown. The EEPROM1/EEPROM3
prose also reuses inconsistent word labels. Protect the entire mapped set.
[TMP116 pp.17,24,29–31](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=17),
[TMP117 pp.18,20,25,30–32](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=25),
[TMP119 pp.20,22,32,37–39](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=32),
[TI traceability tiers and models, SBAT024 pp.2–4](reference/source/NIST-Traceability-for-Temperature-and-Humidity-Sensors-Overview-SBAT024.pdf#page=2).

EUN powers up locked (`0`). With EUN clear, silicon permits volatile changes
to EEPROM-backed registers. EUN set can make a write program EEPROM, including
otherwise ordinary CONFIG and limit writes. Ordinary routes forbid every data
write to `0x04` (including relock) and every data write to any EEPROM data
shadow, even with EUN clear. Ordinary typed operations may write only CONFIG,
THIGH, TLOW and, with opt-in on a supported model, OFFSET under the guard
below. Programming takes 7 ms typical with no specified maximum. The ratings
are 1,000 writes minimum (50,000 typical) and 10 years retention minimum
(100 typical), under the stated datasheet conditions.
[TMP116 pp.6,17,29](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=6),
[TMP117 pp.7,18,30](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=7),
[TMP119 pp.8,20,37](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=8).

## Startup and operation guard

One application authority must exclude competing access to the selected
sensor from admission through the last dependent transfer. Control power and
keep the route stable. A lock that serializes individual transfers leaves a
gap where another owner or a second controller can unlock EEPROM between the
guard and the write. Waits release the bus for unrelated devices, subject to
the application's routing and ownership guarantees.

1. Require startup evidence independently of BUSY. After any pending reset
   wait, timestamp the operation's own first successful compatible ID read
   using the owner clock (`FIRST_ACK`) if startup proof is absent.
   Synchronous and cooperative adoption establish this proof using reads
   alone. Power-on image capture requires the same sequence.
   Running a writing initializer first would invalidate the image.
   A read can succeed during the load. Wait at least 3 ms from that completion,
   rounding conservatively for the clock resolution. Bind time and caller
   timestamps supply no origin. The post-reset path below also uses a new
   origin. Managed fresh acquisition needs existing proof. Reuse proof while
   power and ownership remain valid. Unknown power history requires new proof
   before dependent work. The 3 ms interval is policy. TI lists about 1.5 ms for startup, with
   no maximum. TMP116 p.17 says BUSY is clear during load and all register
   writes are ignored. Its pp.26 and 29 say BUSY is set. TMP117/TMP119 state
   BUSY is set and name ignored CONFIG and limit writes. The OFFSET write
   response during load is unknown.
   [Clock, startup and busy evidence](device-behavior.md#startup-and-reset-evidence).
2. At entry to every mutating or freshness-producing operation, before its
   first dependent write or freshness observation, read one complete `0x04`
   word. Check EUN bit 15 (`0x8000`) and BUSY bit 14 (`0x4000`) together. BUSY
   mirrors CONFIG bit 12. Mask the returned word with `0xC000`. The guard passes
   when the masked value is zero. Bits 13:0 are unused. CONFIG
   reads consume flags and cannot supply this guard. The guard applies to
   adoption, initialize/apply/recover, settings (including shutdown), limits, managed
   offset, one-shot, addressed reset and every managed fresh attempt.
   `readLatest()` requires initialization, accepts dirty settings and reads
   stored TEMP without a new lock guard. A bound caller can inspect TEMP
   before initialization with `readRegister()`. Both routes can acknowledge
   DATA_READY and report unknown conversion freshness.
3. EUN set refuses an ordinary operation immediately, even with BUSY set or when asked to shut down.
   Report `EEPROM_UNSAFE` or the equivalent. A complete diagnostic `0x04`
   read showing EUN set establishes the same unsafe condition. Remain fail-closed
   until an application power cycle or a documented general-call reload
   under the [segment admission rules](api-contracts.md#stage-59-bus-operations), followed by per-target startup,
   ownership and locked/idle evidence after invalidation. An ordinary
   recovery, a later diagnostic zero word or an addressed reset cannot clear
   that condition. The library sends no command to stop conversions on an
   unlocked part. If the guard transfer failed, end the attempt without a
   write or fresh result. Retain the transport failure and unknown lock state.
   Unknown lock blocks mutation and fresh publication.
   A separate attempt needs a new complete safe observation.
4. With EUN clear and BUSY set, a timed operation may make only paced `0x04`
   rereads within its deadline and work cap until a complete safe word arrives.
   Each transfer must succeed to continue. No time or budget means no further
   transfer. Untimed `tryReadFresh` returns busy/not-ready after that one read.
   A successful but late callback cannot authorize a later transfer or result.
5. Reuse a passing word only within this uninterrupted operation. Reset,
   rebind, interference, ambiguous transfer and any observed BUSY invalidate
   the guard. A subsequent CONFIG observation of BUSY retains any returned
   flag evidence. A timed operation needs a fresh safe `0x04` before another
   dependent step. An untimed `tryReadFresh` ends with busy/not-ready and
   has no second guard read or TEMP read. BUSY alone leaves stable profile
   trust unchanged.
   [Owner and guard rules](prompts/ENGINEERING.md#eeprom-safety-and-reset).

## Addressed reset and recovery

TMP116/N CONFIG bits 1:0 are reserved. TMP117/M/N and TMP119 field tables
describe CONFIG bit 1 `Soft_Reset` as a write-one command with a 2 ms reset
interval and an always-zero readback. The diagrams label the field `R-0`.
Use the detailed command definition and retain the access discrepancy.
EEPROM reload, EUN changes, application of companion bits and I²C ACK
availability during this command are unknown. General-call behavior supplies
no evidence for these effects of addressed reset.
[TMP116 p.26](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=26),
[TMP117 pp.27–28](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=27),
[TMP119 pp.34–35](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=34).

Only an explicit request on a supported model can issue the command. Require
startup and the operation-local guard. `reset()` uses last verified stable
CONFIG input. [Unverified reset](api-contracts.md#stage-57-adoption-trigger-and-reset-contract)
uses a fresh BUSY-clear CONFIG after compatible ID, startup and guard.
It sends `(raw & 0x07FC) | 0x0002` and returns after the command callback.
Encode that input with canonical continuous (`MOD=00`) or shutdown (`MOD=01`),
bits 15:12 and bit 0 clear, and bit 1 set. Exclude transient `MOD=11`, raw
status flags and reserved bits. Ordinary CONFIG writes keep bit 1 clear.
Immediately before the single addressed command attempt, invalidate startup,
guard, initialization, profile trust, fresh conversion/owned-trigger and live
alert evidence. Preserve desired settings and historical alerts with their
prior generation and reset/unknown provenance. An ambiguous callback retains
the invalidation and uncertain command effect. It never triggers a resend.

After a possibly issued command, retain a clock-rounded wait of at least
2 ms from callback completion, including after a transport error. A failed
operation returns its error. The next reset-dependent identity read must
honor the remaining interval. Its compatible completion
supplies a new FIRST_ACK. Within `reset()` the driver then waits
its separate clock-rounded 3 ms startup interval before observing lock/BUSY
at `0x04` and reading back the profile. A later write needs its own locked/idle
guard. Use the observed words to assess the outcome. Time, ACK and command-bit
zero cannot establish a particular reset image.
Reapply only when the caller explicitly requests recovery with replay. The
reset path never assumes factory settings or a relock.
[Reset implementation and test requirements](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/25_per-device-reset.md).

Any ambiguous volatile data write can leave its target changed. Mark the
affected profile dirty/untrusted, record transport and operation evidence,
and stop dependent work. For explicit recovery, check identity, startup and
lock/busy, then replay and verify only the owned volatile profile (stable
CONFIG, both limits and any supported, managed offset). Preserve unmanaged
offset even when its programmed startup value differs from the prior shadow.
Do not hide reset, rollback or retries in recovery. A failed CONFIG/TEMP read
may already have consumed status. Preserve previously retained evidence and
mark the affected ready/alert observation uncertain. Diagnostic reads alone
cannot repair trust or publish freshness.
[Trust and destructive-read rules](device-behavior.md#temp-destructive-reads-and-sample-publication).

## External interference

Known power loss/cycle or external reset invalidates startup proof, guard,
initialized/configuration trust, freshness, the owned trigger and live alert
evidence. Outside writes invalidate the guard and affected profile, conversion
or status evidence. Unknown write scope requires full invalidation. A known
external ARA can acknowledge a threshold alert in alert mode. Among
responding devices the lowest seven-bit address wins arbitration. TI describes
that winner's ALERT pin becoming inactive and losing responders retaining
their asserted pin. The timing diagrams show LOW staying latched until the
illustrated CONFIG read, while the arbitration prose says the winner clears
its alert status. Record only the flags actually returned by a later
addressed CONFIG read. The response's low bit is 1 for a high-threshold alert
and 0 for a low-threshold alert. TI does not specify which direction wins
when both flags are latched. Effects on DATA_READY routing remain unspecified.
Invalidate affected live alert/acknowledgement evidence and retain historical
events. If the outcome is unknown, mark the affected evidence uncertain.
Outside CONFIG/TEMP reads can consume the corresponding flags as well. The
application must report interference and reestablish ownership. A valid DID
or later matched CONFIG word cannot detect every outside action.
[TMP116 Figure 23 and pp.21,23](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=15),
[TMP117 Figure 7-5 and pp.22–23](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=16),
[TMP119 Figure 7-6 and pp.24,26](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=18).

Use the bus-silent invalidation lifecycle where full invalidation is needed.
Stop or finish the active job and consume any result before invalidating,
then recover only after stable power and exclusive access are restored.
Retain desired settings, historical evidence and transport history across
invalidation. Accepted bind/rebind, end/unbind and reset clear prior startup
proof. Treat a known unlocked physical target as unsafe across repeated calls
until the owner has taken the external corrective action above.
[Owner lifecycle](prompts/ENGINEERING.md#eeprom-safety-and-reset).

## Commissioning and power-on defaults

The [image capture and comparison API](api-contracts.md#power-on-image)
and [locked scratch](api-contracts.md#locked-scratch) are available in
1.1.0. [`startProgram` and `programPowerOnDefaults`](api-contracts.md#commissioning-job-evidence)
share the commissioning job. The owner arranges a witnessed reload and
calls `verifyProgrammingReload` to check each possibly programmed word.
The ledger enforces `locked-scratch`, `session-unlock`
and `session-program` separately. Leave the session adapter permission
off outside explicitly authorized commissioning. Use the selected
model's register map for each grade. Every model supports programming with
stored CONFIG mask `0x07FC`. In a pointer-indexed traceability mask
(`1 << pointer`), protect `0x01E0` on TMP116/N and `0x0160` on TMP117/M/N
and TMP119. These masks cover all mapped general-purpose words. TI does
not specify which bits encode the unit ID. The sources for the following
policy are SBOS740A pp.6,17–18,24–31, SNOSD82D pp.7,18–19,25–32 and
SNIS236 pp.8,20–21,32–39.

1. Select the physical unit, route, exact BOM model and requested words
   under exclusive ownership. A power-on image needs a caller-witnessed
   power cycle or documented general-call reload on this target, uninterrupted
   ownership, completed startup and no intervening data write. Confirm identity
   and establish missing startup proof as above before reading the image.
   Pointer selections for reads do not modify the image. Read `04` once and require a complete,
   timely EUN=0/BUSY=0 word. Then read `01,02,03,05,06,07,08` once each as
   separate addressed words. Interpret `07` by model and retain CONFIG read
   effects even if CONFIG reports BUSY. A BUSY CONFIG, interrupted ownership
   or an incomplete or late read disqualifies the image for comparison.
   Leave the device uninitialized. This operation never initiates a reload.
   TEMP and an MCU restart do not prove POR.
2. Before any shutdown write, compare requested fields against a qualified
   image of this target. Ownership and the write-free interval must extend
   from the witnessed reload through this comparison. An intervening data
   write, including a possibly issued write, invalidates the image for
   skipping. Pointer selections for reads preserve it. Skip each match.
   If all match, return without any write. With no qualified image, program
   each requested location. Select
   only stored CONFIG bits 10:2, complete THIGH/TLOW, an explicitly engaged
   managed OFFSET on a capable model, or explicitly selected data words.
   Never infer an OFFSET or data-word request from a missing image.
   The THERM ordering check covers the final target. The device programs
   one word at a time, so a power loss between THIGH and TLOW can leave
   the new high limit below the old low limit. After an interruption,
   verify every issued word and check the full reloaded profile before use.
3. Keep the general-purpose words untouched by default. At commissioning
   record their raw values using `readEepromWord` or `readEepromSnapshot`
   and store application data elsewhere. Both persistent and locked scratch
   writes need a prior read of the original words returned to the caller
   and explicit traceability-loss acknowledgement. For a scratch write,
   verify compatible identity and establish startup proof before reading
   the original words. On either path, if an original contradicts a
   qualified image, retain the conflicting word, discard live proof and
   stop before writing. Keep exclusive ownership through a fresh `04` read
   (EUN=0, BUSY=0) immediately before the single write. It obscures the live
   word until reload and consumes zero NVM cycles. `writeEepromScratch`
   requires `TraceabilityLoss::ACKNOWLEDGE` and the separate
   `i2cScratchWrite` hook. Save `ScratchResult::original` even on failure.
   A possibly dispatched write disqualifies a previously captured image.
   A later scratch call sees the current shadows, including earlier changes.
4. Require a compatible identity, startup proof and locked/idle `04`
   guard. Write canonical shutdown CONFIG while locked. MOD=01 aborts an
   active conversion (SBOS740A p.13, SNOSD82D p.14, SNIS236 p.17).
   As soon as this write may have reached the part, preserve the desired
   profile, mark live CONFIG dirty and invalidate readiness, shot attribution
   and live alert evidence. Cancellation before unlock retains those effects.
   The all-match path and a proven pre-START refusal leave prior trust intact.
   Require a complete, timely CONFIG read showing BUSY=0 and MOD=01.
   If BUSY=1, retain the read effects, renew the locked/idle `04` guard and repeat the CONFIG
   read within the deadline. After shutdown is verified, read `04` again
   immediately before unlock and require locked/idle under the same
   ownership. If this final guard reports BUSY, wait for a fresh locked/idle
   guard, verify shutdown again and repeat the final guard under the same
   deadline. Write only `04=8000` (hex), then read
   back `04` to confirm unlock and idle before issuing a location write.
   A foreign unlock cannot be adopted. SBOS740A p.17 says applications
   must avoid conversions while unlocked. SNOSD82D p.18 and SNIS236 p.20
   direct applications to avoid them. The library forbids conversions
   on all six models while unlocked. Do not issue a one-shot or Soft_Reset
   while unlocked. Never write while BUSY. Never send a relock word.
5. Issue one selected location per write. Wait at least 7 ms from the last
   possible write before checking BUSY in `04`, with subsequent polls at
   least 1 ms apart. Seven milliseconds is typical programming time. TI
   gives no maximum. Before the next selected write, the same timely,
   complete `04` read must show BUSY=0 and EUN=1 under uninterrupted session
   ownership. Unexpected EUN=0 stops the sequence. Report issued,
   skipped, failed and ambiguous locations separately. Never retry an
   ambiguous write. Caller deadlines govern, with 100 ms per word and
   100 ms for reload readiness in examples.
6. Store only MOD=01. Refuse a continuous-start CONFIG before unlock.
   Physical evidence or a model-specific TI clarification must establish that an
   unlocked CONFIG write preserves live shutdown through BUSY clear until
   reload before MOD=00 can be admitted for that model. Program that CONFIG
   last. Use a shutdown start at commissioning and verify-only adoption
   at boot. Then issue explicit one-shots or call `setMode(Mode::CONTINUOUS)`.
   The mode change uses the full guarded volatile apply sequence.

| Persistent session state | Evidence and permitted transition |
| --- | --- |
| 1. Possibly unlocked or programming | Enter before the unlock attempt. Retain the completion time of the last possibly issued write, including the unlock if no location write followed. Cancellation, ambiguous completion or expiry stops the write sequence. An interrupted session permits only read-only `04` polling or an owner power cycle. A complete BUSY=0 read at least 7 ms after that last possible write proves idle. Power cycling during uncertainty leaves the programming outcome unknown. |
| 2. Idle awaiting reload | Enter after the final required idle observation or when an interrupted sequence is proven idle. The only possible write is the explicit segment reset. A per-word BUSY timeout or an ambiguous program write disqualifies that session from a general-call finish, even if a later poll proves idle. The application can power cycle and verify the resulting image. A readiness timeout following a reload attempt stays in state 2. |
| 3. Reloaded and locked | Enter only after a documented reload, new independent startup proof, a complete EUN=0/BUSY=0 observation and individual readback of every location whose program write may have reached the device. Compare stored CONFIG bits under `0x07FC` and every bit of a selected limit, OFFSET or data word. Missing readback leaves verification incomplete. Report each mismatch. A matching value after an ambiguous write records the resulting image and preserves the uncertain write outcome and cycle charge. |

Cancellation stops the software sequence and result consumption frees the
slot. Neither advances the physical state. Ending or rebinding an instance
cannot lift the lockout on that physical target or its aliases. A broadcast
ACK cannot advance it either. Following an MCU restart the owner calls
`invalidateDeviceState()`, recovers the unit-specific
history, and rebuilds evidence through `04` reads. If the last possible
write time is lost, wait the full interval from resuming observation. With
unknown ownership or unknown requested words, preserve the uncertainty.

Report a possible session on the fresh binding before allowing ordinary
traffic or segment reset. [`restoreProgrammingSession`](api-contracts.md#commissioning-job-evidence)
keeps the veto across rebinding when the record is missing. Even a complete
record starts again in state 1. Reserve each possible write before dispatch
so a restart during the callback cannot lose the cycle charge. If the
outcome is lost, treat the location as ambiguous and require a power cycle.

The job reserves the session before dispatching unlock. A proven
pre-START refusal of unlock releases that reservation. Any other unlock
outcome blocks ordinary writes until verified reload. `verifyProgrammingIdle`
requires the owner in the alias list and waits the full interval from
entry, so even a new clock epoch cannot shorten it. An alias reporting a
different raw ID for this address blocks idle qualification and broadcast.
The segment helper alone cannot advance the session. A new binding needs
new timed permission. Matching identity bits cannot establish continuity.

TI gives endurance without a per-word or per-device scope. For planning,
charge the whole device and recommend at most 100 program writes over its
life. Per visit allow at most one program and one restore write per location
in separate sessions. Before either entry point can dispatch writes,
reserve every selected location in the owner's durable per-unit record.
After a terminal result, reconcile against `program->issued`. Keep each
possible cycle charged through readback, including ambiguous writes.
Missing results require conservative accounting. Physical work needs
all applicable named grants and a funded reload/restore path.

## Operation boundaries

| ID | Release disposition |
| --- | --- |
| X01 | Ordinary initialization, recovery, settings, acquisition and diagnostics forbid data writes to `04,05,06,08` and to TMP116/N `07`. Reads still select the pointer. On TMP117/M/N and TMP119, ordinary writes to `07` require explicit volatile OFFSET management. Version 1.1.0 added separate programming and locked scratch operations. Programming can select managed OFFSET on those models. Scratch writes to `07` are possible only on TMP116/N, where it holds EEPROM3. |
| X02 | Ordinary routes never address `0x00`. Only [generalCallReset](api-contracts.md#stage-59-bus-operations) sends `06` there. A foreign unlock requires a timed idle check under exclusive ownership. A programming session can veto the broadcast independently. Aggregate ACK cannot prove which parts reloaded. |
| X03 | Ordinary routes never address `0x0C`. Only [scanAlertResponses](api-contracts.md#stage-59-bus-operations) requests a byte there. With threshold routing, ARA can release the winner's alert-mode pin but cannot clear a therm assertion. An addressed CONFIG read clears DATA_READY in both modes and HIGH/LOW only in alert mode. Therm HIGH follows hysteresis and LOW reads zero. See SBOS740A pp.15–16,26, SNOSD82D pp.16–17,27 and SNIS236 pp.18–19,34. |
| X04 | Each ordinary read selects a mapped pointer and requests one word. Only [retained TEMP](api-contracts.md#stage-59-bus-operations) may reuse an owned selection. A reset cannot establish that ownership. Arbitrary register writes and multiword bursts remain excluded. |
| X05 | The application owns bus clock, pulls, pins, mux routing, GPIO interrupts, bus recovery and retries. Account for authorized route changes separately from sensor traffic. The core calls bounded transfers. |
| X06 | Preserve EEPROM data and shipment provenance. A shadow dump alone supplies neither an authenticated factory ID/certificate nor a calibrated system accuracy claim. |
| X07 | Reject out-of-family model selections (TMP114/N, TMP118 variants, TMP102/112/1075/110 and unmapped TMP119M). Use the authorized target and compatible identity rule before dependent I/O. No foreign protocol probes. |
| X08 | Exclude undocumented CRC/PEC, fault queue, extended mode and sample counter. Process DATA_READY as one eligible indication per observation. |

[Coverage inventory](prompts/FULL_COVERAGE.md#opt-in-excluded-or-application-owned-hardware-functions),
[TMP116 general call and sync example pp.21,35](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=35),
[TMP117 pp.22,34](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=34),
[TMP119 pp.24,29](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=29).

## Transcript vectors for implementation

`R(addr, selector, 2)` means one addressed combined pointer/read transfer.
`W(addr, bytes)` means one addressed write transfer. `addr` is the bound
seven-bit address. The examples use `0x48` on the application-selected route.
Pointer traffic for `R(0x48, 0x00, 2)` selects TEMP and is valid. These ordinary-route vectors
apply to all six models where the capability exists.

| Case | Inputs and allowed transcript | Forbidden transcript or outcome |
| --- | --- | --- |
| Identity and shadow indices | After compatible identity where required, use one explicit `R` for each requested index, with selectors in model order. On a `0x1117` read, accept the last four BOM selections, retain revision 1, and refuse TMP116/N. On `0x1116`, accept TMP116/N only. Exercise zero, nonzero and externally changed shadow contents. | No dependent access after identity mismatch. No callback for invalid index, TMP116/N offset/reset or out-of-family selection. No read of `0x07` in a three-word EEPROM dump, no request for a fourth word, no bare read or burst. |
| Startup | With proof absent and first compatible read completing at 50.9 ms on a 1 ms floor clock, tick 54 is the earliest safe tick for the 3 ms wait. After the wait require `R(0x48, 0x04, 2) => 0x0000` before dependent I/O. | No write or fresh result before the wait and guard, even with an early zero BUSY on TMP116/N. An old bind timestamp or CONFIG BUSY clear cannot authorize work. |
| Busy or guard failure | With valid startup, `0x4000` permits only a paced `R(0x48, 0x04, 2)` on a timed path. After a timely `0x0000`, proceed within the same operation. A synthetic `0x3FFF` input must give the same lock/busy decision, since only bits 15:14 enter the guard. Untimed fresh stops after `0x4000`. If CONFIG later returns `0x3000` (DATA_READY and BUSY), retain the returned flag evidence. Timed work needs a new safe word. Untimed fresh ends busy/not-ready. On partial read, timeout, expired budget or late success, stop using the attempt's guard. | No CONFIG condition polling as substitute, retry of a failed transfer, unsafe write or fresh result. No second guard read or TEMP read when untimed fresh sees CONFIG BUSY. |
| Unlocked | `R(0x48, 0x04, 2) => 0x8000` or `0xC000` terminates a guarded operation with `EEPROM_UNSAFE`. Also exercise an initial diagnostic that sees EUN set, a later diagnostic zero and ordinary recover before the owner's correction. | No shutdown, command reset, attempted relock or other data write. No fresh publication and no busy polling after EUN set. |
| Protected memory and raw escape | The checked transport refuses shadow writes. For a known supported OFFSET, permit `W(0x48, [0x07, MSB, LSB])` only for an explicitly managed offset change or owned-profile replay under the guard. | No `W(0x48, [0x04, MSB, LSB])`, including `[0x04, 0x00, 0x00]`. No data write to `0x05`, `0x06`, `0x08` on any model, or `0x07` on TMP116/N. Reject equivalent attempts through diagnostic, job and CLI dispatch. |
| Verified reset | After safe preflight, with last verified stable code `0x0220` (continuous) or `0x0620` (shutdown), one `W(0x48, [0x01, 0x02, 0x22])` or `W(0x48, [0x01, 0x06, 0x22])`, respectively. Invalidate before the attempt. On success at 50.9 ms, a 1 ms floor clock allows postwait observation from tick 53. Read compatible identity at `0x0F`, a complete safe word at `0x04` and the full profile. Vary changed/unchanged settings, EUN/BUSY and transport failure independently. | No command on TMP116/N, without verified stable input or before startup/guard. No replay of flags or transient one-shot MOD, no resend after ambiguous completion, no postwait write on old proof or success inferred from bit 1 reading zero. |
| Recovery | Inject ambiguous CONFIG, second limit or managed offset writes. An explicit recovery establishes evidence again and verifies replay of nonfactory limits such as THIGH `0x1280` (+37 °C) and TLOW `0xFB00` (−10 °C). On supported parts, exercise OFFSET `0x0040` (+0.5 °C) as an owned setting and as an observed unmanaged value. Inject failed CONFIG/TEMP reads and possible flag loss. | No hidden reset, rollback or blind replay after partial failure. No unmanaged calibration write or fresh result from a diagnostic. |
| Interference after the guard | Start with locked/idle evidence, then report an external power cycle, general call or write before the next dependent transfer. Separately report external ARA with the target winning, losing or unknown. | No write or fresh result using the invalidated guard. No use of old profile or conversion proof after reset. ARA cannot supply a fresh sample or erase retained historical alerts. |
| Shared bus exclusions | Across ordinary typed, diagnostic, recovery, job and CLI paths, including bind-only boot, check callback counts and addresses. Each operation that requires a guard must obtain its own passing word, including consecutive operations on one owner. | Zero sensor callbacks at `0x00` (including `W(0x00, [0x06])`), zero ARA callbacks at `0x0C`, zero broadcast sync and no unapproved route traffic. Zero sensor callbacks from bind, job admission/cancel/result consumption or teardown. |

These are research inputs. The host tests own the guard, trust, acquisition,
EEPROM, reset, diagnostic, cooperative, adversarial and CLI dispatch traces.
Physical fixture evidence is retained separately. The
[register ledger](registers/tmp11x.json) and [feature coverage](feature-coverage.md)
record current evidence and consumer ownership.
