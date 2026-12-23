# TMP11x architecture and register ownership

One `TMP11x::TMP11x` instance owns the observations, desired profile and
operation slot for one bound sensor. The board owns access to that sensor
and its bus. Synchronous calls drive the same resumable register steps as
cooperative jobs. The application can service another target while a
conversion or startup interval runs. The operation snapshot projects the
remaining wait from the same deadline budget used by `poll`. The
[shared-bus example](../examples/shared_bus/Consumer.h) schedules one
eligible job per turn and owns the mux cache outside the driver.
[Public API and operation gates](api-contracts.md).

## Code and package boundaries

The Arduino, native IDF basic and host consoles use the same command table and
processor under `examples/common/`. The board supplies the binding template,
authorized addresses, counters, boot session and image identity. A firmware
owner turn feeds buffered input, services the driver once and drains a
bounded amount of output. The [S3 USB owner](firmware-cli-handoff.md#s3-timing-builds)
can send several packets in one turn. The driver retains each job result
across console backpressure.
A finite watch owns its schedule and consumes only its own one-shot result.
[CLI protocol](cli-protocol.md)

The native IDF project registers the root library as a component. Its app
component owns the I2C controller, device handles, transfer buffers, USB
console and boot identity. The minimal IDF consumer links the same root
component. [Native observation app](../examples/esp_idf/basic/main/main.cpp),
[minimal consumer](../examples/esp_idf/minimal/main/main.cpp).

| Public header under `include/TMP11x/` | Contents |
| --- | --- |
| `Status.h` | SDK-independent errors, static messages, status predicates and passive transport states. |
| `Config.h` | Value types, model and capability queries, callback types, binding and desired sensor settings including optional managed offset counts. |
| `CommandTable.h` | Register pointers, positioned field masks and `command::accessFor(model, pointer)`. The lookup distinguishes a protected shadow from a managed offset at `0x07`. |
| `Temperature.h` | Pure signed count, Celsius and register-word conversions for TEMP and thresholds. |
| `Configuration.h` | Bus-silent profile validation, CONFIG encoding and observation, and expected-register comparison for CONFIG, THIGH, TLOW and managed OFFSET. |
| `Timing.h` | Bus-silent conversion timing for the selected model, cycle and averaging. |
| `TMP11x.h` | The device class and its sample, identity, health, settings, register and alert evidence. Public operations include binding, initialization and recovery, addressed reset, identity checks, read-only diagnostics, guarded settings changes, CONFIG and limit readback, alert event consumption, GPIO sampling and temperature acquisition. |
| `Version.h` | Checked-in generated package version from `library.json`. Its constants describe the header, and the out-of-line `version()` describes the linked library. |

Implementation belongs in `src/`. Each public header must compile on its
own as standard C++17. Installed consumers need only the public headers and
library. Keep SDK handles, GPIO setup, FreeRTOS, heap allocation, logging,
tasks, sleeps, retry loops and bus recovery outside the core.

The [PlatformIO archive](../library.json) includes the portable library,
build metadata, license, README, changelog and one
[native consumer](../examples/native_consumer). The example builds separately.
Use the development checkout for the MCU applications, test doubles, host
scripts and vendor references. The [package checker](../tools/check_package.py)
compares the archive with an independent file list. See the
[consumer checks](testing.md#protected-consumers).

The [image checker and serial runner](firmware-cli-handoff.md#protocol-2-receipts)
share the build profile table and BIN validation. V2 admission requires a
linked board declaration because the CLI command table includes disabled
routes. The [ordinary board profile](../examples/common/ObservationProfile.h)
supplies the linked declaration, protocol, transport permissions and bus
settings. Binding must succeed before the CLI advertises any addresses.
The runner checks image classes and fixture authorization separately.
Only the dedicated build compiles the [scratch grammar and dispatch](cli-protocol.md#locked-scratch-write).
The driver captures originals and checks the lock immediately before the
write. The [runner](../tools/hil_tmp11x_scratch.py) also captures its own
preimage before dispatch and compares a separate readback in the same session.

The native PROGRAM builds use `TMP11X_CLI_DEDICATED` and `TMP11X_CLI_PROGRAM`.
They bind a separate session write callback to the register fake and
exclude the scratch and standalone segment commands. Only the admitting CLI instance
can advance the job with a confirmed token.
The [driver](../src/Programming.cpp) owns the phase, deadline, shutdown
verification and programming history. The [S3 PROGRAM builds](firmware-cli-handoff.md#protocol-2-receipts)
use the same flags and install the adapter's session write callback
only after the boot exchange. The separate `program-reset` build also
requires the general-call callback. Both reject retained TEMP, scratch
and ARA permissions on the new adapter. Ordinary profiles exclude PROGRAM.

Only the [host simulator](testing.md#programming-fixture) sets
`TMP11X_CLI_PROGRAM_FIXTURE`. This selects the simulated power and restart
hooks. The [direct test](testing.md#direct-program-test) supplies boot
history through the platform and witnesses power changes outside the CLI.
Both profiles call the same idle and reload checks.

The [fixture runner](../tools/hil_tmp11x_program.py) translates granted
register words into this typed command. It derives expected skips from a
fresh boot capture and checks the read and write counts after each step.
Its transfer order assumes the fixed-clock fake. It stores both charges
in a new simulated ledger before admission and never reopens a visit.
With explicit restoration, the runner requests an independent idle check
and simulated power cycle. Only the fake supplies the power control hook.
The [verification command](cli-protocol.md#host-program-verification)
binds the cycle request to the finish token. The runner compares each
issued word and the complete startup image, takes a fresh restoration
preimage and repeats the checks under the same reservation.

For a [controller restart](cli-protocol.md#host-controller-restart), the
fixture keeps the powered chip, bus and write gates alive. It unbinds
the old owner and constructs a new driver and CLI. Its typed handoff
keeps the original observations, targets, masks and unlock code and
detail. The new owner restores the plan with static status text before
I2C. No operation issuer or idle permission crosses boots. The runner
checks the exact journal before requesting the restart and opens a new
decoder only on the same pipes after the correlated reply.

The [native segment fixture](testing.md#segment-rehearsal) combines
`TMP11X_CLI_DEDICATED` and `TMP11X_CLI_SEGMENT`. This variant excludes
scratch and PROGRAM. The fixture supplies one bus-wide callback on a
separate transport. The CLI checks the primary, alias and peer bindings
before passing all three to the driver. The [runner](../tools/hil_tmp11x_segment.py)
rechecks the named action and participant scope before a single command.
It matches the response and transfer counts to the simulated scenario.

The [direct S3 profiles](cli-protocol.md#direct-s3-segment-commands)
compile only one segment command each. They use the board's single
bound instance and transport. A recent explicit identity check gates
one operation because the driver retains historical ID across reset.
Both adapters retain inclusive totals for existing users. The CLI
subtracts segment attempts before reporting register counts.
The [serial runner](testing.md#direct-serial-segment) checks aggregate
counter headroom and the per-command differences. It verifies one
compatible ID read between bind and dispatch. On a scan it compares
callbacks with adapter attempts and the actual response prefix.

The [programming ledger](../tools/hil_tmp11x_budget.py) belongs to the host.
It keys each visit by an owner-assigned physical unit and charges register
pointers. A changed fixture, address or raw shadow cannot reset the count.
The [offline check](testing.md#programming-budget) reads the ledger.
The [protected reset rehearsal](testing.md#protected-program-reset-rehearsal)
also reserves a general-call plan for participant 75. Ordinary reservations
and the S3 `program` profile require a power-cycle plan. The S3
`program-reset` profile requires its own reset plan and witness.
Writers hold an exclusive file lock through the budget check, file flush,
sync and atomic replacement. A pending visit prevents a second reservation
after the file lock is released. Ownership, reload and power-on capture
qualification remain separate campaign responsibilities.

### Direct PROGRAM journal

The [direct console](cli-protocol.md#direct-program-verification) keeps
one [record](../examples/common/ProgramJournal.cpp) per physical unit.
The owner supplies exclusive access, the same label as the host ledger,
the exact model and a trusted current generation. Each update compares
the previous generation, commits the next generation and record together,
then reads both back. Reserve room for three updates before the first
poll. Storage calls are synchronous and bus-silent. Their latency counts
against the active job's deadline.

| Record | When written | Behavior on boot |
| --- | --- | --- |
| CLEAN | The owner provisions a known clean unit, retrieval rules out an unlock, or locked readback covers every issued word. | Permit normal commands. A new PROGRAM job still requires manual mode and a qualified image. |
| DISPATCH | Before the first confirmed poll. Check the same bytes and generation before each subsequent poll. | Block all bus access. The record cannot establish how far the job progressed. Retain the host reservation. |
| PENDING | Before acknowledging retrieval after a possible unlock. | Restore the typed plan through the driver. Require fresh idle and a separately witnessed power cycle. Never resume writes. |

Format 1 uses 208 bytes. Integers are little-endian. The record binds
the unit label, model, address and generation. DISPATCH adds the original
boot session, job serial and first poll request. PENDING adds the result
request and plan, including original observations, targets, masks,
optional timestamps, power-cycle requirement and unlock code and detail.
Rebuild static status text locally. Unused trailing bytes must be zero.
The final four bytes hold an FNV-1a checksum over the preceding bytes.
The checksum detects corruption. The [storage owner](../examples/common/ProgramJournal.h)
must reject rollback independently, including loss of the latest generation.
Never infer clean enrollment from erased media or a matching chip ID.

The journal controls the next boot. The host ledger must still reserve
endurance, retain per-write evidence and track restoration even after
a complete readback reports a mismatch.

#### S3 PROGRAM storage

The [S3 owner](../examples/esp32/S3ProgramStorage.h) uses three
[dedicated partitions](firmware-cli-handoff.md#program-flash-layout).
Only the S3 PROGRAM entry points select it. Keep the instance alive for the
whole console lifetime. One instance claims the journal. The caller
must serialize every call and exclude other flash writers and uploaders.

The console takes its label and exact model from the read-only local
assignment before B2. It also checks a separate first-use record.
Missing or damaged records suppress the challenge. The storage owner
checks both again when claiming the journal. A compatible sensor ID,
a grant on the host or a journal page alone cannot select this unit.

Only the fixture owner can establish that a unit has never been
enrolled and has no possible pending session. First use needs a
matching unused local permission, a separate external intent and the
explicit `provision` response. After checking every journal byte for
erased flash, `S3ProgramStorage::provision` spends the permission and
verifies it before writing generation one. A consumed permission
allows only `open` on later boots. A partial marker blocks both paths.
Power loss before the first bit changes can leave permission unused.
Keep the external intent unresolved on any uncertain outcome. A failed
open or erased board requires owner reconciliation. Never use
provisioning for recovery.

On subsequent boots the owner must match the label and exact BOM and
supply the independently trusted latest generation before CLI startup.
Keep this evidence outside the controller. The owner must durably mark
an advance as possible before requesting a transition, resolve it against
the confirmed outcome and withhold the generation on uncertainty. A saved
previous acknowledgement alone cannot rule out a later lost reply.
Flash cannot detect rollback of the complete log together with the owner's
generation. The [native runner](#external-program-owner) exercises this
exchange over pipes. Both [board entry points](../examples/esp32/S3ProgramFirmware.h)
run it over exclusive USB Serial/JTAG. The host side has
[offline serial coverage](testing.md#serial-program-boot) through a
witnessed capture, paired reservation and manual result retrieval.
Physical programming remains unqualified.

The [S3 startup code](../examples/esp32/S3ProgramConsole.h) first drives
a [bounded exchange](../examples/esp32/S3ProgramExchange.h) with no I2C
controller. Only an admitted session can request an unused adapter at
100 kHz. The application opens one direct address without a probe.
Binding uses the original BOM and address 75. Rebinding retains those
same callbacks. The console owns the device, binding and storage until
teardown. Keep the adapter, handles, time source and exclusive port
alive throughout. Use the same port for every `start` and `turn`.
After transport loss discard the whole console.
Never construct another parser over the same boot or clear the log.

The [backend](../examples/esp32/S3ProgramStorage.cpp) scans 4096 slots
once on open. Generation N belongs in slot N − 1. Every preceding record
must be intact, the transitions must be legal and the remaining space
must be erased. PENDING must match the preceding DISPATCH session, token
and first poll. A final DISPATCH, a gap, a partial slot or a stale owner
generation blocks opening. There is no search for an earlier clean record.

Each append compares the previous generation, rereads the current page
and checks the next page is blank. It writes and checks the 208-byte
record, then programs the remaining 48 bytes to zero and checks all
256 bytes. A failed update disables that owner. The next boot still
requires independent evidence even if the last write reached flash.
Space for three pages is required before dispatch. There is no automatic
erase, compaction, wrap or reuse. Exhaustion stops new dispatches.

### External PROGRAM owner

The [owner](../tools/hil_tmp11x_owner.py) keeps the controller generation
in the [endurance ledger](testing.md#programming-budget) under the
physical label and BOM model. The ledger must survive controller
replacement and be protected against rollback. A checksum detects
damage but cannot prove freshness. The controller never supplies its
own starting generation.

First use needs an explicitly enrolled budget and separate permission
to provision the controller. Before launching the new fixture the owner
saves a generation-one intent. Before the first confirmed poll, retrieval
after dispatch and witnessed release, it saves the next possible
generation with the session, request, token, visit and phase. Each save
uses the budget lock and atomic publication. Reserve six free slots before
programming to leave space for the separate restoration job.

The [boot exchange](cli-protocol.md#direct-program-boot) binds the
controller challenge to the owner's session. The controller copies the
local unit label before sending its challenge. The owner records the
challenge and session pair under lock and marks an open as outstanding
before replying. A competing or restarted owner cannot consume that
claim. Only a matching unblocked session can clear it. A CLEAN boot
must carry no restoration fields. A PENDING boot must restore the
original plan through the driver before any transfer.

Only the live issuer may replace an intent with a matching
[acknowledgement](cli-protocol.md#direct-program-verification).
The runner checks the controller record with the reservation before
each poll. A new owner reconstructs the generation from the program
and restoration histories. An unresolved intent, interrupted dispatch
or inconsistent record withholds boot authority. A confirmed pending
result permits verification on a fresh boot. Its original result request
becomes the finish token. No poll resumes across that boundary.

A complete locked readback can release the controller even on a
mismatch. The owner checks each issued word against the saved targets.
The endurance reservation stays open until independent session and
restoration evidence passes reconciliation.

#### Serial boot checkpoint

The [serial verifier](../tools/hil_tmp11x_program_serial.py) opens only
an enrolled controller. The owner must supply a protected checkpoint
in a separate directory. It contains `physical_unit` and `sha256`, the
lowercase SHA-256 of the entire unit record under `units[physical_unit]`.
Use the [ledger encoding](../tools/hil_tmp11x_restoration.py) for both
the record and the checkpoint. Other units can advance independently.
The verifier requires `protected: true` in the independently enrolled
unit record. Unprotected owners and budget writers refuse that record.
The verifier never marks a unit or creates a first checkpoint from a
presented ledger. Keep simulated ledgers separate.

The owner locks the ledger then the checkpoint. It checks both before
claiming a boot, before each A2 or Q2 fragment, on acknowledgement and
on each reservation, journal or restoration change. A live issuer keeps
the last unit digest in memory as well. Normally the ledger is replaced
first. At verified closure the checkpoint goes first so a split update
leaves both debits in the ledger. Both locks cover both replacements.
If a Windows reader denies replacement, the [writer](testing.md#serial-program-boot)
can retry that rename with the same synced file under the same locks.
This never repeats a transaction or sends another request.
Failure between replacements leaves a mismatch. A stale
lock, an unresolved intent or a mismatch stops the next boot. Keep
both files for reconciliation. Never regenerate the checkpoint to
clear a hold. Protection against replacing both copies together is an
external owner responsibility. Separate paths alone cannot supply it.

Each protected visit records its session and flash manifest digest.
Before accepting a pending boot, reconstruct both debits and check the
issued locations against that phase's grant, original words and ordered
write intents. Even with zero issued locations, a possible unlock
requires recorded shutdown and unlock transfers. Never append a write
after retrieval. On a power-cycle plan a fresh boot may
finish the pending result with a witnessed release and supply missing
post-reload trace words. It cannot start a restoration job. A visit
interrupted before restoration stays open for owner reconciliation.

The [manual serial job](testing.md#serial-program-dispatch) keeps the
same owner and port through result retrieval. Each write intent covers
one possible pointer from the earliest eligible poll. The driver
can repeat guard reads before issuing that write. A pending wait can
also expire inside a poll. A wait hint never delays publication of
the intent. A write reported while a read is still due ends the run.
Only a correlated result and unchanged counters allow acknowledgement
of the next generation. A possible unlock leaves PENDING. Even CLEAN
after a fully skipped job leaves both debits in the open visit.

The [serial reload test](testing.md#serial-program-reload) separates
controller release from accounting. After timely idle, the owner holds
both file locks during a bounded external witness callback. The callback
receives the unit, model, address, live session, finish token and idle
request. It receives no serial handle. Keep the port and sensor under
exclusive control. A missing witness leaves PENDING. Save a matching
witness with the release intent before sending the reload request.
Recheck it when acknowledging the reply and rebuilding protected history.

Only a complete locked scan of every issued word can advance the
controller to CLEAN. Capture the full image and attach the ID and all data
words to each issued location even after a mismatch. A mismatch blocks
reconciliation and restoration regardless of the later image.
A failed job keeps its original outcome even if every word now matches.
Only a successful job and a verified image can satisfy that phase of the
reservation. A full skip uses the original power witness and a new scan.

On the original session, [restoration](testing.md#serial-program-restoration)
requires another complete capture. Compare the ID and every stable word
with the verified programming image before recording the restoration
preimage. Keep the original reservation and the first job's journal.
Start the write order again with the restoration targets while retaining
cumulative adapter counts. Validate the second token and request order
at admission and when rebuilding the protected history, even if both
jobs skipped every word. Only verified restoration closes the visit.
A fresh PENDING boot on a power-cycle plan may finish the saved job
but cannot start another.

The [operator commands](testing.md#program-operator-commands) check
outstanding volatile restoration records before and after exclusive
open. For a power-cycle plan the host writes a new correlation request
after each verified idle observation. The observer supplies the power
evidence separately.
The serial transport never carries a fixture control. Keep received
witness bytes separate from checked releases. The runner saves each
acknowledged controller transition and the retrieved jobs in the
acquisition summary. An interruption can leave an intent ahead of
that summary. Only the protected ledger and independent checkpoint
can authorize another boot.

The [native PROGRAM reset fixture and S3 reset builds](cli-protocol.md#native-program-general-call-reload)
use the same journal. Only retrieval after a possible unlock on this
boot arms a single reset. The CLI consumes permission before calling
`generalCallReset` with the sole bound participant. The driver enforces
the power-cycle veto and invalidates device state on any physical attempt.
An on-time aggregate ACK with consistent counters leaves a request ID
for a separate witnessed verification. The controller discards both
correlations on reboot. Its journal remains PENDING until complete
locked readback. No reset or write is replayed from the journal.

The [host owner](../tools/hil_tmp11x_owner.py) records a reset intent
in the protected unit ledger before the first request fragment. It
binds the original retrieval, idle check and counter snapshot to that
job. A matching ACK and a single new general call update the open
intent without consuming a flash slot. Both locks cover the separate
observer callback. The [operator exchange](testing.md#independent-reset-evidence)
publishes a fresh nonce and the unit, boot, token, participant, idle
and reset correlations after that counter check. The independent
observer must already be monitoring the unit. The runner archives
received bytes separately from validated evidence. The owner saves the
witness and reset evidence in the release intent before requesting
readback. It checks them
again on release and when reconstructing history. Compare cumulative
writes with the observed transfers in both jobs. Require the complete
postimage before reconciliation. An interrupted reset visit blocks
another boot even if the last controller record was CLEAN.

## Which code decides each register action

The private `src/ModelDescriptor.h` holds the two model profiles and declares
`findModelDescriptor` for transport, identity and shadow access. Use the table
to recognize a complete ID word independently of the selected BOM model.
`src/Config.cpp` implements the lookup and the public capability query.

The private word helpers in `src/RegisterTransport.h` borrow the owner's
`Config` for one call. The caller supplies the remaining budget and receives
a status plus an `attempted` flag. Only a local rejection or a write adapter's
`I2C_NOT_STARTED` guarantee leaves this flag clear. On a failed read the caller keeps the old
word, but TEMP or CONFIG may have consumed flags. A failed write may have
changed the device. The operation owner uses the pointer, direction and
attempt evidence to update observation history and configuration trust.

Managed engines pass `detail::RegisterTransport::tracked(device)` to the
word or identity helper. The frame helper records the normalized outcome
on callback return, before any register comparison. Jobs charge every
callback against the poll allowance and account elapsed time even on
pre-START refusal. Only target attempts affect health. Apply installs its
candidate on the first attempted write's return, before processing write
effects and timeout. Public `readIdentity` and `probe`
leave counters, fault history and clock untouched. Checked register
observations use neutral transport and carry one optional completion tick
for the word and its effects. Both full-map and EEPROM snapshots check
identity first and retain complete words through the first failed pointer.
The full-map scan reads TEMP before CONFIG. The EEPROM scan skips both.
A lock read can latch EUN or invalidate an acquisition guard on BUSY.

`detail::LatestRead` reuses the transport's completion tick for both the
sample timestamp and the timed owner's expiry check. Its result retains a
complete TEMP word even at expiry. A short read retains the physical fault
and possible loss of readiness. Only a timely success replaces the caller's
sample and the instance cache, including the acquisition kind and freshness
of a guarded result. [Latest-read engine](../src/LatestRead.cpp).

Tracked callbacks discard the previous TEMP selection. Diagnostics discard
it independently of health. Only `publishSample` establishes a selection,
after the last deadline check for jobs. The optional receive path shares
`LatestRead::finish` and `DeviceEvidence::observeTemperature` with ordinary
acquisition. Reset and teardown clear the selection with the live state.

`detail::Acquisition` drives latest reads, guarded continuous readiness and
the explicit one-shot sequence. Each step can issue one physical callback.
If a diagnostic CONFIG read observes BUSY between steps, the acquisition
keeps its completion tick even after a later clear CONFIG. Timed acquisition
renews the EEPROM guard before proceeding and repeats the applicable CONFIG
comparison before either one-shot write. An ambiguous diagnostic transfer
ends acquisition with its transport status.
Apply and acquisition share the floor-clock deadline, paced waits, callback
budget and finite work limits. Under exclusive ownership a completed
one-shot has a stable shutdown result. During a continuous update, the
datasheets leave byte latching within the combined TEMP read unspecified.
[Acquisition engine](../src/Acquisition.cpp), [operation budget](../src/OperationBudget.cpp).

`detail::DeviceEvidence` records each CONFIG, limit, OFFSET and TEMP outcome for
apply, managed observation, diagnostics and verification. It captures flags on complete
CONFIG reads, records possible loss after ambiguous reads and keeps each
register's observation time. The owner resolves its deadline separately,
so a late CONFIG word can record a mismatch and pending alerts even though
the operation returns a timeout. [Read and write bookkeeping](../src/DeviceEvidence.cpp).

The write path checks the selected model, the typed purpose, and the
operation owner's startup and locked-idle evidence before calling the adapter.
Stable CONFIG accepts only bits in `0x07FC`, including canonical continuous
and shutdown modes. The private apply engine reads EEPROM_UL before writing,
renews the guard after an observed BUSY, and verifies the final CONFIG before
publishing a generation. Managed acquisition uses a typed MOD=11 write
after explicit shutdown and its CONFIG baseline read. Trigger-only issuance
uses the same write permission with a new guard in verified shutdown.
The driver tracks permission to accept MOD=11 readback separately from
the clear boundary needed to attribute READY. Guarded
replay issues a managed OFFSET write only for an engaged target on a
capable model, then reads back the full word before the CONFIG baseline.

`detail::Reset` shares a guarded CONFIG command between two operations.
`resetUnverified()` takes its stable bits from a fresh BUSY-clear CONFIG
and ends at command return. `ResetEvidence` retains those observations
and the physical command outcome separately from live settings. A changed
compatible revision stops unverified preflight after the ID read.
`reset()` uses the verified settings encoder.
One operation budget spans preflight, the command and any readback.
The reset interval starts at command completion. The startup interval starts
at the subsequent compatible ID completion. Reset records the settings and
alert evidence observed under the new guard. Replay or eligible adoption
can establish the next verified generation. [Reset implementation](../src/Reset.cpp).

| Owner | Exclusive decision and callers |
| --- | --- |
| Model and transport | One pure model/capability table supplies family, ID policy, EEPROM index map, offset/reset support. One checked transport maps the requested function to a permitted single-word transfer and accounts its physical outcome once. Deny holes, aliases and writes to TEMP/ID. Ordinary routes also deny EEPROM_UL and shadow writes and command encodings on the settings path. Private typed commands have distinct permission. No transfer accepts an arbitrary caller-supplied bus address. |
| Identity | Managed and diagnostic reads pass each complete ID word through the same family decoder. The private `detail::readIdentity` returns both family status and the tracked transfer result to managed operations. A complete incompatible ID counts as a physical success there. Neutral diagnostics publish the complete ID and stop a dump on mismatch. [Identity interface](../src/Identity.h), [diagnostic implementation](../src/Diagnostics.cpp). |
| Configuration | One encoder/expected-state comparison for CONFIG. The configuration engine owns `0x04` safety decisions, stable CONFIG fields, THIGH/TLOW and supported managed OFFSET, including ordered apply and final verification. It supplies the guarded SD/command encoder to measurement and the explicit reset command. It also owns common observation bookkeeping for CONFIG/TEMP and generation/trust invalidation. Every reader calls it. It exposes retained alert events. |
| Measurement | One signed-word codec for TEMP, limits and offset. One acquisition engine owns the TEMP-to-Sample publication point, continuous-ready evidence, one-shot preflight/baseline/trigger sequence, and last-good sample. It asks configuration to compare CONFIG and enforce the guard. It never installs a new profile. |
| Diagnostics | Shadow access maps a one-based word index through the selected capability. Diagnostics own model-specific labels, signed count interpretation and ID-first traversal. A ten-entry array holds the full-map observations in wire order. Applications render its completed prefix and the first unsuccessful pointer. The checked read path reuses the managed decoders and evidence bookkeeping. |

Binding is bus-silent and transport health is tracked per target attempt.
Initialize and recover use a resumable full-profile apply with a single
physical callback per step, which also maintains trust, observation and
invalidation. Typed settings submit to that engine. It covers offset,
including unmanaged calibration provenance in the acquisition engine.
Synchronous and cooperative adoption share the reset wait, ID and guard phases.
Both compare the live profile without writes and commit the target after the
final deadline check.
The [power-on image reader](../src/PowerOnImage.cpp) shares the synchronous
reset wait and tracked identity check with addressed reset. It records
the scan in wire order and retains a private pointer-indexed copy in live
state only after complete, timely success. The evidence owner revokes that
copy on conflicting observations and attempted writes.
Both diagnostic and tracked ID reads discard live evidence on a changed
compatible revision. [Locked scratch](../src/Scratch.cpp) shares the
identity and startup rules, the mapped shadow scan and guard observation.
Only the private `LOCKED_SCRATCH` purpose can select `i2cScratchWrite`.
The scratch path excludes the lock register and OFFSET. A possible
write at TMP116/N pointer `07` affects image eligibility without dirtying
the managed profile.

[The programming job](../src/Programming.cpp) uses the same
timed original-word reader as scratch. Either path stops when a shadow
contradicts a qualified image, even if the ID still matches. The PROGRAM
job copies selected targets into the operation slot and shares encoding
and masked comparison with the image API. If any selected word needs
programming, the job writes volatile shutdown while locked and verifies
it under the job budget. A busy final guard requires another shutdown
verification before unlock. `SESSION_UNLOCK` and `SESSION_PROGRAM` require the active
token, expected phase, exact word and remaining transfer allowance.
The transport routes both to `i2cSessionWrite`. Each location needs a
complete unlocked idle read and consumes its selection once.

The instance retains the session separately from the slot. The result
copies dispatch evidence on every exit. `DeviceEvidence` checks the
segment veto and the original identity against known alias IDs.
The job stops at idle awaiting reload. `verifyProgrammingReload` uses a
new tracked budget and reads ID, lock and each issued location after
an owner-witnessed reload. Only the complete scan releases the session.
It returns the original dispatch history alongside the resulting words.
`programPowerOnDefaults` calls `startProgram`, polls under the same deadline
and consumes only its own terminal result.

The public `configure` checks the binding and
passes the candidate settings to that same apply engine. Cache inspection
copies the last published sample. Only an age query calls the bound clock.
The [native consumer](../examples/native_consumer/read_temperature.h) uses
public initialization and latest-read operations. Each device owns one
fixed-size slot and a lifetime admission serial. The slot keeps a copy of
the target and the last physical callback's evidence. A matching take
releases the retained result. Initialize, configure, recover and adopt store the
Apply phase and its budget in the slot. Their synchronous counterparts drive
the same phases with local storage. LATEST, CONTINUOUS_FRESH and ONE_SHOT
likewise drive the shared Acquisition phases. The read job stages its decoded
sample until poll checks the bound clock after the last callback. Pending
waits use the current operation's budget.
Polling is application-driven. Host tests exercise failures in those
engines. [Stage handoffs](prompts/HANDOFFS.md).

## Two packages on one bus

The [qualified application](../examples/shared_bus) runs a TMP117 and TMP102
on separate mux routes through one owner. It links the installed TMP11x
target and an independently pinned TMP1x2 source package. Its host channels
provide scripted conversion evidence. The board owner supplies controller
timing, power and physical routing. [Build and relocation evidence](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_42.md#package-and-consumer-qualification).

These adjacent consumer functions use application-provided adapter functions
over the **same** `BoardBus` object. The example BOM places a TMP112 at
`0x48` and a TMP117 at `0x49`. Both adapters borrow the bus through
`i2cUser` and map controller outcomes to their package's own `Status`.
`boardMillis` reads the board clock. Each sensor object and the bus outlive
the calls. Both bring-up functions bind first and then initialize the sensor.

```cpp
#include <TMP1x2/TMP1x2.h>
#include <TMP11x/TMP11x.h>

TMP1x2::Status bringUpTmp112(BoardBus& bus, TMP1x2::TMP1x2& sensor) {
    TMP1x2::Config cfg{};
    cfg.model = TMP1x2::Model::TMP112;
    cfg.i2cAddress = 0x48;
    cfg.i2cUser = &bus;
    cfg.i2cWrite = tmp1x2Write;
    cfg.i2cWriteRead = tmp1x2WriteRead;
    cfg.nowMs = boardMillis;
    cfg.timeUser = &bus;
    auto bound = sensor.bind(cfg);
    if (!bound.ok()) return bound;
    return sensor.begin();
}

TMP11x::Status bringUpTmp117(BoardBus& bus, TMP11x::TMP11x& sensor) {
    TMP11x::Config cfg{};
    cfg.model = TMP11x::Model::TMP117;
    cfg.i2cAddress = 0x49;
    cfg.i2cUser = &bus;
    cfg.i2cWrite = tmp11xWrite;
    cfg.i2cWriteRead = tmp11xWriteRead;
    cfg.nowMs = boardMillis;
    cfg.timeUser = &bus;
    auto bound = sensor.bind(cfg);
    if (!bound.ok()) return bound;
    return sensor.begin();
}
```

After successful bring-up the same owner calls `tmp112.readSample(a)` with a
`TMP1x2::Sample` and `tmp117.readLatest(b)` with a `TMP11x::Sample` and
handles each returned status. An observation-only TMP117 consumer stops
after bind and invokes `readIdentity` or a checked diagnostic. On a mux,
each target context carries its route and a reference to this bus. Inside
each adapter callback, acquire the application bus lock, select the route
through STOP, perform the sensor transaction and release the lock within
the supplied timeout. Count extra mux transactions separately. Serialize
ownership of the *same sensor* across dependent transfers and waits even
when the bus itself is released. Neither package depends on the other or inherits from
a common driver. [Peer sources and consumers](library-comparison.md).

## Register-to-interface map

Each row names the semantic owner and its public route. The job column gives
the cooperative job path. “Sync” denotes a bounded observation or explicit
command with a synchronous API. “Local” denotes memory-only work that needs
no transfer budget or job slot. A job reads the same hardware through the
same owners. The shared CLI exposes the commands in the last column.
For all rows, unsupported capability, address, pointer or index is rejected
before the callback. [Source pages and test owners](feature-coverage.md),
[CLI grammar and observation rules](prompts/CLI_CONTRACT.md).

| ID | Owner and public route | Job | CLI |
| --- | --- | --- | --- |
| R01 | Measurement decodes TEMP in `readLatest` and the explicit fresh APIs. Before begin, CLI `read` uses a bound TEMP diagnostic with unknown freshness and leaves the sample cache alone. `getLastSample` reads the cache. | READ (all kinds), cache local | `read`, `read --fresh`, `oneshot`, cached `latest` |
| R02 | Configuration captures HIGH/LOW on every live CONFIG read. `getAlertStatus` inspects the retained events and therm level. Only `takeAlertEvents` drains the event record. | Shared read effect in jobs, inspect/take local | `config` and `status` each read CONFIG and disclose its effects |
| R03 | Measurement consumes eligible DATA_READY once after the generation baseline. CONFIG/TEMP observation bookkeeping includes diagnostic reads. | READ continuous fresh/one-shot | `read --fresh`, `config`, `dump` |
| R04 | Configuration tests BUSY at `0x04` and in any CONFIG read. BUSY ends an untimed fresh attempt. Only a timed path can wait for a new safe `0x04` within budget. A transfer failure ends the attempt. | All apply and fresh jobs | `begin`, `recover`, `read --fresh`, `status` |
| R05 | Configuration owns the two replayable modes and canonical CC alias. Measurement owns managed one-shot and trigger-only issuance. | CONFIGURE or READ one-shot. Trigger-only is synchronous. | `mode`, `shutdown`, `oneshot`. V2 adds `trigger-only`. |
| R06 | Configuration `setCycle` selects one of eight CONV codes. Timing estimates combine cycle and averaging. | CONFIGURE, estimates local | `cycle`, `config` |
| R07 | Configuration `setAveraging` selects the block size. Measurement schedules the OS poll from the count and model-specific active-time bound. | CONFIGURE, READ | `avg`, `oneshot` |
| R08 | Configuration `setAlert` selects alert/therm. CONFIG observation decodes flags in their observed mode. | CONFIGURE, alert inspection local | `alert`, `config`, `status` |
| R09 | Configuration `setAlert` selects polarity. Optional GPIO reader reports the physical level of the open-drain pin. | CONFIGURE, GPIO sampled by owner | `alert`, `config` |
| R10 | Configuration `setAlert` routes threshold or DATA_READY to ALERT. Compare routing independently of the returned flags. | CONFIGURE | `alert`, `config` |
| R11 | `reset()` uses verified settings and `resetUnverified()` uses live CONFIG to issue addressed bit 1 on TMP117/M/N or TMP119. TMP116/N refuses both. Ordinary CONFIG writes zero the command. | Sync explicit commands, excluded from replay | `reset`, `config`. V2 adds `reset-unverified`. |
| R12 | Configuration `setLimits` and `readLimits` write/verify and observe both signed limits in THIGH/TLOW. | CONFIGURE, full replay | `limits`, `dump`, `recover` |
| R13 | Configuration owns EUN/BUSY policy. Diagnostics report the raw `0x04` word. Only the opt-in programming session can write this pointer. | Guard in apply/fresh jobs, diagnostic sync | `dump`, `eeprom`, v2 `unique-id`, guarded setters |
| R14 | Diagnostics `readEepromWord`, `readEepromSnapshot` on TMP116/N map indices 1–4 to `05/06/07/08` hex. | Sync bounded shadow reads | `eeprom`, `dump`, v2 `unique-id` |
| R15 | Same API maps 1–3 to `05/06/08` hex on TMP117/M/N and TMP119. Index 4 rejects. | Sync bounded shadow reads | `eeprom`, `dump`, v2 `unique-id` |
| R16 | Configuration `readTemperatureOffset`/`setTemperatureOffset` access `0x07` on supporting models. Diagnostic dump labels it by selected model. TMP116/N refuses typed offset even for zero. | CONFIGURE and full replay, observe-only when unmanaged | `offset`, `settings`, `dump` |
| R17 | Identity `readIdentity`/`probe` check a complete `0x0F` word. A failed identity-first composite stops there. | In apply jobs, explicit probe sync | `identity`, authorized `discover`, `dump` |
| R18 | Transport validates each mapped selector before framing. Refuse `0x09–0x0E` or upper pointer bits. Dump enumerates documented pointers only. | All jobs inherit, no extra operation | `dump` |

## Behavior and integration map

| ID | API or application responsibility | Job and CLI mapping |
| --- | --- | --- |
| F01 | `Config::model` selects the exact ordered part. `IdentityInfo` reports observed compatibility. Packaging and accuracy grade require BOM evidence. | Bind/capabilities local, identity sync. `bind`, `model`, `caps`, `identity`. |
| F02 | `i2cAddress` comes from ADD0 tied to GND/V+/SDA/SCL for `0x48/49/4A/4B`. Board owner resolves collisions and selects a known compatible route. | Binding local, discovery explicitly application-scoped. `addr`, `bind`, `discover`. |
| F03 | Ordinary reads send one pointer. Only `readRetainedTemperature` can omit it at the bound address. The controller ACKs the MSB, NACKs the LSB, then sends STOP. Data writes are pointer/MSB/LSB. | Jobs keep explicit pointers. V2 `read-retained` and `xfer` expose receives separately. |
| F04 | Board controls 1–400 kHz bus. Sensor does not drive SCL. The 20–40 ms held-line/no-clock timeout is independent of callback and job budgets. STOP/interface reset details differ for TMP116. | Job deadline clips each adapter call. `bus` and `xfer` report board state. |
| F05 | Begin/recover establishes missing FIRST_ACK proof under stable power, waits the 3 ms policy interval, checks lock/busy, then verifies actual writes. Initial TEMP validity is separate. | INITIALIZE/RECOVER. `begin`, `recover`, `invalidate`. |
| F06 | `setMode`/`setCycle`/`setAveraging` cover 32 CC combinations. Managed OS from desired SD uses one trigger and AVG-dependent timing. `triggerOneShot` records issuance only. Aborted partial blocks supply no result. | CONFIGURE, READ one-shot. `mode`, `cycle`, `avg`, `oneshot`. V2 separates `trigger-only` from `trigger_ready` on a later `config` or `status` read. |
| F07 | Apply establishes SD, an observed baseline and a verified mode for every profile change, including limit-only. Same-value CONFIG writes have undocumented conversion effects. | CONFIGURE/RECOVER. `mode`, `cycle`, `avg`, `recover`. |
| F08 | A single combined TEMP transfer preserves framing. Byte coherence at a concurrent CC update is unresolved. Completed owned OS under exclusive ownership yields stable TEMP. | All READ kinds. `read`, `read --fresh`, `oneshot`. |
| F09 | Alert-mode thresholds are strict excursions. CONFIG acknowledges the flags, and a later excursion can reassert. Therm HIGH holds at equality and in the band, LOW is zero. GPIO, CONFIG flags and SMBus response evidence are separate. TMP116 block-end comparison is inferred. | CONFIGURE, retained status local. `limits`, `alert`, `status`. [Host ARA](cli-protocol.md#host-segment-commands) preserves partial replies. |
| F10 | Supported chips saturate TEMP after offset. Observe raw counts without double correction. Offset/comparator ordering remains open. TMP116/N lacks hardware offset. | CONFIGURE and READ. `offset`, `limits`, `read`. |
| F11 | Desired, observed, verified and dirty settings cover CONFIG, both limits and opt-in supported offset. Recover verifies every owned field and observes supported unmanaged calibration. | INITIALIZE/CONFIGURE/RECOVER. `settings`, `config`, `recover`. |
| F12 | After power loss or outside reset/write/ARA, invalidate affected assumptions and preserve historical evidence. An attempted segment reset invalidates live proof across the list. Addressed reset has its own device gate, encoding, wait and observations. | Invalidation local, reset synchronous, RECOVER for explicit replay. [Host general call](cli-protocol.md#host-segment-commands) requires a separate grant. |
| F13 | Read current EEPROM shadows in index and byte order, accepting zero or arbitrary words. Owner retains the shipment lot and independently establishes provenance. | Sync bounded snapshot. `eeprom`, `dump`, v2 `unique-id`. |
| F14 | One slot for INITIALIZE, CONFIGURE, RECOVER, READ, ADOPT and PROGRAM. Each accepted start returns a token. `getOperationSnapshot()` exposes stored slot state and the earliest service tick. A request acknowledgement and a terminal job result have separate records. Observation firmware starts with bind only. | `job start init/configure/recover/read/tryfresh/oneshot`, `job step`, `job auto`, `jobs`, `job result`. V2 adds `job start adopt` and passive `wait-hint`. |
| F15 | ID-first dumps record order, incomplete prefixes and destructive read effects. A TMP116/N or TMP117-family mismatch stops after one ID callback. | Explicit bounded diagnostics sync. `identity`, `status`, `config`, `dump`. |
| F16 | Board integrator owns logic levels, pulls, local bypass, package mounting, thermal paths, strain, leakage and bus activity during conversion. | No sensor job. `bus` reports adapter configuration. [Board guide](board-integration.md). |
| F17 | Public value gives raw word, signed counts and °C. Accuracy depends on exact grade, supply, temperature range, averaging, timing and assembly. | READ. `read` reports observation. Physical accuracy needs an independent reference. |
| F18 | Each sensor callback has a finite transport timeout. Timed operations also clip it to the remaining whole-operation budget and recheck the clock on return. The exclusive owner retains physical health, uncertain effects and terminal job identity across cancellation. | `health`, `xfer`, `job cancel`, `job result`. Health/counter queries and result handling are local. |
| F19 | Host tests check all six BOM selections and TMP114/TMP118 negative responders. Mismatch ends the attempt with no alternate-family scan. | Identity in apply jobs, sync observation. `bind`, `identity`, authorized `discover`. |
| F20 | Host tests cover native consumers. CI links ESP32-S2/S3/P4 targets and exercises the installed package at the exact commit. Physical fixture qualification used ESP32-S3. ESP32-P4 hardware was not tested. | Application/build evidence, no sensor job. `version`, `bus`, `xfer` identify the run. |
| F21 | `adopt()` compares a live profile without writes. A timely match starts a verified generation. A stored-default claim additionally requires owner evidence of a known reload and uninterrupted ownership without writes since. | V2 [adoption](cli-protocol.md#verify-only-adoption) uses `adopt` or `job start adopt` and returns live evidence only. V2 [`power-on-image`](cli-protocol.md#witnessed-power-on-capture) records the request number. `compare-defaults` checks that number and the driver checks image validity. |

## Ordinary operation boundaries

| ID | Boundary across typed calls, jobs and shared CLI |
| --- | --- |
| X01 | Ordinary routes forbid unlock, programming and data-shadow writes. The separate `writeEepromScratch` requires all original words, traceability acknowledgement and an immediate guard. `verifyProgrammingReload` checks issued words after witnessed reload. V2 uses separate [scratch](cli-protocol.md#locked-scratch-write) and [programming](testing.md#program-operator-commands) profiles. |
| X02 | Only `generalCallReset` uses the optional segment write hook. `verifyGeneralCallIdle` checks a target and its aliases after observed EUN or BUSY. TEMP pointer `0x00` always goes to the bound unicast address. |
| X03 | Only `scanAlertResponses` receives at `0x0C`. Caller storage bounds work and preserves raw responses, including uncertain bytes. Only an identified address NACK with zero bytes finishes normally. `config` uses addressed CONFIG acknowledgement. |
| X04 | A retained TEMP receive requires continuous ownership since a successful acquisition. Diagnostics and snapshots always send a pointer and invalidate the selection. V2 [`read-retained`](cli-protocol.md#retained-temp) requires VERIFIED settings and reuses the LATEST sample and cache path. `xfer` separates receives from combined reads. The [S3 retained profile](firmware-cli-handoff.md#protocol-2-receipts) enables only the bound TEMP receive among optional frames. Arbitrary writes and multiword bursts remain excluded. |
| X05 | The application owns bus rate, pin pulls, mux, interrupt handling, controller recovery and retries. `bus` and `xfer` expose information. |
| X06 | EEPROM shadows cannot authenticate a factory ID or certificate. No API/job/CLI certifies calibrated system accuracy. |
| X07 | TMP114/N, TMP118, TMP102/112/1075/110 and speculative TMP119M are outside this map. Reject unsupported model selections and incompatible responses. No foreign UID procedure or alternate ID probing. |
| X08 | No CRC/PEC, fault queue, extended mode or conversion sample counter. `caps` reports supported capabilities only. |

The [register ledger](registers/tmp11x.json) and [literal behavior vectors](registers/behavior-vectors.json)
supply independent inputs to the implementation tests. The
[feature ledger](feature-coverage.md) records the source, host test, linked
image and any remaining CI or physical gate for each requirement.
