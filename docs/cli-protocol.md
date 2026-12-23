# TMP11x diagnostic protocol

The host fixture and the Arduino and native ESP-IDF consoles run the same
C++17 command processor. At startup the owner supplies a boot identifier
and image metadata. A successful observation setup binds the device
without I²C traffic. If setup leaves the console unbound, inspect `bus`
before selecting a route. The processor emits a session header once per
boot. On reconnect use the [version bootstrap](#request-framing).
The first sensor transfer requires an explicit command.

[Firmware images](firmware-cli-handoff.md) · [Observation fields](cli-observations.md) · [Host tests](testing.md)

## Runner protocol selection

The Python runner uses the admitted image's protocol for bootstrap, later
commands and reconnects. It checks [v2 image declarations](firmware-cli-handoff.md#protocol-2-receipts)
before opening the port. An explicit `--protocol` must match the selected
application. A dry plan without an image or a protocol-specific route
leaves the wire version unresolved. The Python
framing functions default to v1 for existing callers and accept an explicit
integer `protocol=2` for offline v2 testing.

V2 uses `Q2` requests and `R2` replies with the same envelope order, byte
limits and checksum algorithm described below. The prefix is part of the
checksum. Session announcements and successful version replies must carry
`protocol=2`. The runner ends the connection on a reply prefix or version
mismatch without retrying. The v2 session-zero bootstrap for request 1 is
`Q2 0 1 version *fb403649`.

The shared CLI fixes `Platform::protocol` at construction. New Arduino and
native ESP-IDF CLI builds use v2. The host fixture defaults to v1 and
accepts `--protocol 2` before boot. Both versions support the common
commands below. V2 also offers [typed checks](#implemented-command-grammar),
[`unique-id`](cli-observations.md#raw-unique-id-words),
[verify-only adoption](#verify-only-adoption),
[retained TEMP](#retained-temp), [trigger-only one-shot](#trigger-only-one-shot),
[unverified addressed reset](#unverified-addressed-reset) and
[witnessed power-on capture](#witnessed-power-on-capture). The dedicated
scratch profile adds [locked scratch](#locked-scratch-write). Only the
native and S3 PROGRAM builds support [programming](#host-program-job).
A checksummed request with
the other version's prefix produces an `envelope` error in the selected
format before any command runs or the request watermark advances.
See the [requests](../test/cli/protocol2.in) and [expected replies](../test/cli/protocol2.golden).

## Request framing

For v2 use `Q2`, expect `R2` and compute checksums with those prefixes.
After a v2 bootstrap reporting
session 42 and `last_req=0`, these requests inspect counters and read TEMP.

```text
Q2 42 1 xfer *36956f70
Q2 42 2 read *76055d66
```

Send an ASCII line of the form `Q2 SESSION REQ COMMAND [ARG ...] *CHECKSUM` (use `Q1` for v1). Use one space between tokens. The maximum is 256 bytes before the delimiter and 24 tokens before the checksum. Terminate with CR, LF or CRLF. Empty lines are ignored. Input outside printable ASCII, including tab, NUL or backspace, invalidates the whole line. A partial input chunk is retained. An unterminated request at stream EOF, an overlength line or an announced receive gap cannot execute a prefix or suffix. After an overrun the processor discards input through the next delimiter.

The checksum is eight lowercase hexadecimal digits. Start with the unsigned 32-bit value 2166136261. For each ASCII byte from the initial `Q` through the final byte of COMMAND or its last argument, XOR it into the accumulator, then multiply by 16777619 modulo 2³². Exclude the space before the asterisk, the checksum and the delimiter. Replies use the same checksum starting at `R`. This check detects accidental corruption. Fixture access and authorization are the application owner's responsibility.

SESSION is the supplied unsigned 64-bit nonzero boot nonce in decimal. REQ is a nonzero unsigned 32-bit decimal number. Each session-qualified request must exceed the previous accepted ID. A valid envelope consumes its ID even if the command fails validation or the driver returns an error. Repeating an ID cannot execute the command again. All decimal arguments use their shortest representation, including zero and signed counts. Leading plus, leading zeroes, fractions and negative zero are invalid.

A listener that missed the initial header can send the passive `version` bootstrap for its image. Only this exact command accepts session zero. Its response echoes the chosen request ID, carries the actual session and returns the last accepted ID in `last_req`. Bootstrap preserves the watermark. For a live campaign require a nonzero session, matching protocol, selected model/address and identified firmware. A changed boot nonce invalidates pending requests and operation tokens. After an uncertain transport outcome, re-establish identity and inspect state before considering further commands.

The equivalent v1 bootstrap and session 42 requests follow.

```text
Q1 0 1 version *2eb86a90
Q1 42 1 xfer *47abf8a5
Q1 42 2 read *383390c7
```

## Reply framing

The optional firmware-timed CONFIG trace uses the session's request and
reply framing. Its commands, effects and page fields are specified below.

Each output line begins at column zero and ends with ` *CHECKSUM\n`. The limit is 1,024 bytes including LF. There is no echo, prompt, color or unsolicited periodic output. Fields are space-separated `key=value` pairs. Keys are unique within a record. Values are printable ASCII tokens. A literal `null` marks unavailable evidence. A valid zero tick, zero ID word or false flag has its own numeric value.

Both versions use the same envelope order. The prefix identifies the version.

```text
R1 session=S seq=K req=R cmd=C type=T index=I model=M addr=A id=D
R2 session=S seq=K req=R cmd=C type=T index=I model=M addr=A id=D
```

- `seq` counts emitted records from 1 within the boot. `req` echoes the request. Session headers and uncorrelated framing errors use 0. `cmd` is the canonical command, or null for a header, framing error or unknown command. `model` is the selected BOM model, `addr` its decimal seven-bit address and `id` the last complete observed ID or null. Reading these fields never probes the sensor.
- `type=session` announces the boot. It and the terminal response to `version` carry `protocol`, `library`, `firmware`, `build`, `target` and `last_req`. Require `protocol=1` for `R1` and `protocol=2` for `R2`. The library value comes from the linked core. The application supplies the firmware source revision and build/image identity (up to 96 bytes each) and target (up to 64 bytes). Each uses printable non-space ASCII excluding `=` and `*`. Missing or unrepresentable application metadata is null. A matching library version alone does not identify a firmware image.
- `type=row` carries a command-specific observation. `index` starts at zero. `type=end` is the **terminal request result**. Its index and `rows` equal the number of preceding rows for this request. It includes `status` (the symbolic driver error name), signed `detail`, then command fields. Failed multiword commands may have useful preceding rows. Accept success only after all indexed rows and the matching complete OK terminal. A request has at most ten buffered rows.
- `type=error` reports an uncorrelated framing or transport failure in `reason`, with index zero. Reasons are `invalid_byte`, `line_too_long`, `rx_loss`, `unterminated`, `envelope`, `checksum`, `session`, `request_order`, `invalid_write_count` and `output_loss`. A detected field overflow after command execution produces a correlated WORK_LIMIT terminal with `reason=output_loss`. Failure to deliver evidence leaves the request unresolved.
- A successful `job start` request terminal carries the accepted `token` and `kind`. It acknowledges admission only. A `job result TOKEN` request delivering a retained result emits a distinct `type=operation` record with its index, `token`, `kind`, `op_status`, `write_possible`, `last_physical_status` (or null) and any captured sample/observation fields. The following request terminal counts that record. Its status describes retrieval. Only `op_status` gives the operation outcome. A `jobs` snapshot, a poll in progress and an admission acknowledgement cannot deliver an operation result. A token denotes the issuing device and serial within this boot.
- A successful `watch` terminal admits a finite schedule. Each subsequent `type=watch` record repeats its originating session, request and command. Its zero-based index counts attempted samples in this watch, independently of other requests. Fields include `status`, `detail`, `remaining` (unattempted samples), `done` and cumulative `campaign_write_possible`. The last sample or first failed acquisition ends the schedule with `done=1`. A successful `stop` terminal with `active=1` also closes that watch, identifies `watch_req` and reports the number of published samples and any possible write. Stopping an in-flight watch one-shot also returns its operation evidence before the terminal. Serialize requests, and continue routing watch records by their originating request while awaiting another reply.
- Reject a partial line, checksum error, duplicate field, missing required field, skipped or duplicate sequence/index, foreign request/boot, unknown record type or incompatible schema. A listener joining mid-boot takes its first validated bootstrap reply as its sequence baseline. Additional named fields within v1 can be ignored. Preserve raw transcripts, including failures.

The owner calls `feed` with received bytes, retains its unconsumed suffix, and calls `drain` with a writer that returns the number of bytes accepted. Each call processes at most 64 bytes. One response can be outstanding. While it drains, `feed` returns zero. The processor captures model, address and reported ID once after dispatch so a later rebind cannot relabel queued words. The sender retains a short-write suffix, including across zero-progress turns. A dropped input span must be reported with `inputLost()` at its position in the stream. At true EOF, drain outstanding output, feed any remaining bytes, call `endInput()` and drain again. Keep owner-loop polling and console flow control outside driver callbacks. [Bounded interface](../examples/common/Tmp11xCli.h)

## Implemented command grammar

Commands and arguments are case-sensitive. Each line in this table is exhaustive. Invalid syntax or an unknown command returns INVALID_PARAM before device I/O. Unsupported model operations return UNSUPPORTED. Passive `help` lists forms in comma-separated `commands` fields, with colon-separated argument positions. The terminal lists the common forms and `job_kinds` lists the common job selectors. V2 sends an additional `commands` row before the terminal for v2-only forms. The PROGRAM builds add a second row for their respective finish commands.

| Command | Effect and bound |
| --- | --- |
| `help`, `version`, `model`, `addr`, `caps`, `health`, `settings`, `jobs`, `bus`, `latest`, `xfer` | Passive, zero sensor transfers. Settings describes the desired profile and its trust. Latest preserves the cached acquisition evidence. Jobs observes the driver's last serviced slot even after its deadline. Xfer reports software attempts since boot, including failures. |
| `read` | One TEMP observation. A bound-only register read consumes DATA_READY and leaves the managed cache untouched. A successful managed latest acquisition publishes its sample with no proof of a new conversion. |
| `wait-hint` (v2) | Passive `jobs` fields plus `next_poll_ms`, the absolute earliest service tick in the owner's wrapping millisecond clock. Null while ACTIVE means service now. No poll, time read or result take. |
| `take-events` (v2) | Return and consume retained HIGH, LOW, loss, origin and matching ARA evidence without a sensor read. Inspect `ara_raw` separately from the flags, with `ara_ok` and `ara_listed` when present. `last_clear_mask`, last CONFIG time and therm level describe the last complete observation. A lost reply can lose events. |
| `probe` (v2) | Health-neutral ID compatibility check at the bound address. One combined read, cached identity in the envelope. Accept the group and revision only on a complete observation. |
| `verify` (v2) | Initialized profile. Read CONFIG, TLOW, THIGH and supported OFFSET in order, stopping on transport failure. Returns `route_may_clear=57344` and the settings snapshot while bound. Check terminal status even if prior trust survives. `verified_fields` records progress after admission. |
| `read-limits`, `read-offset` (v2) | Initialized profile. Read signed TLOW and THIGH together or the hardware offset. Output `low_counts` and `high_counts` only for a complete pair. TMP116/N reject `read-offset` without accessing 07. Other models return `offset_counts` on success. |
| `forget-pointer` (v2) | Bus-silent ownership loss. Requires a free slot. Prime TEMP again with a successful managed read before using retention. |
| `read-retained` (v2 only) | One two-byte receive at the bound address with no pointer write. Requires a verified managed acquisition that still owns TEMP. No arguments. |
| `read --fresh` | One bounded synchronous continuous-mode try through the driver. Requires managed mode and readiness evidence. No implicit trigger, wait loop or profile change. |
| `identity`, `config`, `status` | One addressed ID or CONFIG read. CONFIG acknowledges DATA_READY and, in alert mode, comparator flags. Retained software alert evidence is available alongside the observation. |
| `dump` | One sequential identity-first register snapshot, up to ten words. A failure stops acquisition and retains earlier evidence. |
| `eeprom` | Identity, lock/busy and up to four model-mapped volatile shadows. Each word has its own observation time. No register-data writes. |
| `unique-id` (v2 only) | Read the same raw shadows once with `provenance=UNKNOWN`. No arguments. V1 treats the command as unknown and returns `cmd=null status=INVALID_PARAM` before any transfer. |
| `discover` | At most four explicitly authorized candidate ID reads through application-supplied bindings. Never implicit. Active/pending ownership prevents discovery. A compatible response alone cannot establish the exact part. |

## Lifecycle, settings and owner commands

In the table, `model` is exactly TMP116, TMP116N, TMP117, TMP117M, TMP117N or TMP119. `addr` is 72–75 in decimal or one of `0x48 0x49 0x4A 0x4B`. `ms` is 1–2147483647 milliseconds. `counts` is a signed 16-bit integer in units of 1/128 °C. `offset-value` is `unmanaged` or `counts`. Selectors and arity have no implicit defaults except the explicit query and watch forms below.

| Command | Operation |
| --- | --- |
| `bind model addr`, `unbind`, `end` | Bus-silent binding or teardown, guarded by slot ownership. Bind requires both arguments and uses the board binding hooks and default SensorSettings. End retains binding and desired profile. Unbind removes them. |
| `begin`, `recover`, `invalidate` | Begin or recover the owned profile under guarded operations. Invalidate calls the bus-silent `invalidateDeviceState()`. FIRST_ACK is internal. After external power loss cancel/take any job, invalidate, restore stable power and take any witnessed power-on image before explicitly recovering. All startup seed/time arguments are invalid. |
| `mode continuous\|shutdown`, `shutdown` | Guarded persistent desired-mode change. Standalone shutdown is an exact alias for mode shutdown. |
| `cycle code`, `avg samples`, `limits low-counts high-counts` | CONV code 0–7, averaging 1/8/32/64, or both limit words in low/high order. The driver validates the complete profile, including therm hysteresis order. |
| `alert comparator polarity pin` | Comparator is alert/therm, polarity low/high, pin threshold/ready. |
| `offset offset-value` | Opt into a guarded hardware offset where supported, or release management without overwriting calibration. |
| `oneshot ms`, `reset` | Explicit bounded guarded one-shot, or typed model-gated addressed reset. One-shot requires desired shutdown and its own guarded baseline. |
| `reset-unverified` (v2) | Issue one addressed reset on a bound, uninitialized TMP117/M/N or TMP119 with UNKNOWN trust and no unresolved dirty fields. No arguments. |
| `trigger-only` (v2) | Issue one guarded one-shot in verified shutdown. No arguments, automatic mode change, wait for conversion or sample transfer. |
| `scratch-write SHADOW RAW acknowledge-traceability-loss` (v2 scratch profile only) | One volatile data word under exclusive ownership. Use a one-based shadow index and an unsigned decimal word from 0 to 65535. |
| `job start program`, `job program-step` (v2 PROGRAM builds) | [Select settings and data](#host-program-job), confirm the nonvolatile operation and advance one bounded poll at a time. |
| `program-idle`, `program-reload` (v2 PROGRAM builds) | Check idle and verify readback. Correlate the [simulated cycle](#host-program-verification), [direct owner's idle request](#direct-program-verification) or [separate reset request](#native-program-general-call-reload). |
| `program-reset` (v2 native reset fixture and S3 `program-reset` only) | Confirm one general-call attempt on the isolated segment after a matching idle check. A separate witness and locked verification are required. |
| `fixture-power-cycle` (PROGRAM simulator only) | After idle, simulate power loss and reload on the same fake. |
| `fixture-restart` (fixed-clock PROGRAM fixture only) | [Replace the controller](#host-controller-restart) while the same fake stays powered. Supply the selected history and both correlations. |
| `general-call-reset`, `alert-response` (v2 segment profiles) | Name every participant on the [host fixture](#host-segment-commands) or [direct S3](#direct-s3-segment-commands) and confirm the armed command. Give a receive limit for alert response. |
| `job start kind ms` | Kind is init/recover/read/tryfresh/oneshot. The finite operation deadline starts at admission and includes time spent waiting for the host. |
| `job start configure ms mode code samples low-counts high-counts comparator polarity pin offset-value` | Full desired profile in the same units and domains as the individual settings commands, using the existing binding. |
| `power-on-image witnessed-reload same-target stable-power exclusive no-writes` (v2) | Capture the reloaded words before initialization. All five assertions are required literally. |
| `compare-defaults image-req fields mode code samples low-counts high-counts comparator polarity pin offset-value` (v2) | Compare selected settings with the qualified capture for this request number in this boot. No bus traffic. |
| `adopt mode code samples low-counts high-counts comparator polarity pin offset-value` (v2) | Verify the candidate against the live device. A complete timely match installs it without register writes. |
| `job start adopt ms mode code samples low-counts high-counts comparator polarity pin offset-value` (v2) | Copy the same candidate into an ADOPT job. Admission is bus-silent. Poll and retrieve the result by token. |
| `job auto`, `job auto 0\|1`, `job step` | Query/set automatic polling. Default is 1. One automatic owner turn or one manual step has a one-transfer budget. Manual mode preserves the admission deadline. |
| `job cancel`, `job result token` | Bus-silent cancellation or take of the matching retained operation. Token is a decimal serial from 1–4294967295. Report any earlier possible hardware effect. |
| `watch n ms`, `watch n ms --oneshot timeout-ms`, `stop` | Finite count 1–65535 and positive interval in milliseconds. Default observes TEMP. Explicit one-shot uses the supplied positive deadline for each sample. Stop cancels scheduling without I/O and reports partial effects. |

Each owner turn feeds available input, calls `service()` once and offers bounded output to the console. An active automatic job can progress during a stalled reply. `job step` consumes that turn's poll budget. In manual mode a host delay consumes the original timeout. The next step checks expiry before transfer. A cancel request reports CANCELLED when it cancels an active job and reports its token and `write_possible`. The result remains available through `job result token`. Job admission and retrieval use OK for successful request completion. A failed operation can have a successful retrieval.

A watch starts its first sample as soon as the owner can service it. Subsequent samples are spaced from the preceding completion. Delayed output throttles scheduling. A one-shot already in progress keeps its own deadline. A watch holds the route until it ends or is stopped. Passive observations, including `jobs`, remain available. Register commands, lifecycle changes and explicit job control during a watch return BUSY. Default watch uses the same TEMP semantics as `read`. Read, write and callback evidence retain their validity and timestamps from the operation. An explicit bind requires the board to enable that address in its bind mask. The default mask is empty. Discovery has its own authorization mask.

Operation records report the driver callback count, flag masks, last physical status and detail. A complete last read has its own `last_ptr`, `last_raw`, `last_at`, cleared flags, trust, startup proof and profile generation. A late successful TEMP can appear here even when the operation timed out and `valid=0`. A published sample has the same raw/count/time, acquisition and calibration fields as `read`. Begin, recover, reset, settings and one-shot can read CONFIG during guards or verification. Their `route_may_clear` mask covers DATA_READY and both alert flags, even when preflight rejects the change before the first data write. For example, CONFIG can acknowledge DATA_READY before a low-limit read reveals profile drift. It describes the route's potential effects. The mode and actual reads determine the flags acknowledged. Volatile setting commands report resulting `profile_trust`. Where available, `write_possible` on a synchronous command comes from the adapter data-write attempt counters. A missing or saturated counter can leave that value unknown. The symbol and numeric detail describe a failure. New operation routes also expose the diagnostic message in `reason`, with spaces encoded as underscores.

A proven pre-START write refusal adds `write_refused_detail` and
`target_attempts` to the operation record, even on `OPERATION_TIMEOUT`.
Otherwise the refusal returns `I2C_NOT_STARTED`. It counts in `callbacks`
only, so `target_attempts` is one less. `last_physical_status` describes
the preceding target attempt, `last_raw` is null and `write_possible`
reflects earlier writes. A failed read would have ended the job before
the refusal, so `possible_cleared` must be zero. Combined reads count as
attempts even if routing failed. Selector traffic has separate board
counters. TEMP watch reads and CONFIG traces cannot report a write refusal.

A continuous-fresh operation record includes `ready_at_admission`. A successful result requires a verified generation, startup proof and a final TEMP read. When the job uses a retained READY indication, its two callbacks are the EEPROM guard and TEMP. Otherwise its callback history must include a CONFIG read that observed DATA_READY.

Synchronous begin, recover, reset, setting and one-shot replies include `write_attempts` when the adapter supplies unsaturated counters across the driver call. The count includes failed attempts. Missing or saturated evidence yields null. The cycle trial compares this count with the change in since-boot counters, including when a command returns a logical failure.

Protocol-v1 EEPROM routes observe volatile shadows. The
[v1.0.0 release](https://github.com/janhavelka/TMP11x/tree/v1.0.0)
has no commissioning, raw write, general-call reset or alert-response
route. The [reviewed v2 images](firmware-cli-handoff.md#reviewed-v2-applications)
also report `library=1.0.0`. New builds linked against 1.1.0 report
`library=1.1.0`. Use the exact image and its route classes to determine
which operations are available.

The runner's opt-in cycle trial restores the original cycle through the
guarded settings API and verifies the stable profile, including any
unmanaged offset. [Trial and restoration](testing.md#serial-acquisition-and-dry-run) · [Lifecycle and campaign contract](prompts/CLI_CONTRACT.md)

### Unverified addressed reset

Use `reset-unverified` only with stable power and exclusive ownership.
The CLI rejects the command before I2C on v1 or TMP116/N, with extra
arguments, while the device is busy or when the profile is ineligible.
The verified `reset` route remains separate.
Neither command falls back to the other or to a broadcast.

The [driver](api-contracts.md#stage-57-adoption-trigger-and-reset-contract)
honors any pending reset interval, reads DEVICE_ID and stops on a mismatch
or changed compatible revision. After the rounded startup wait it checks
EEPROM_UL. EUN blocks the command. BUSY requires a paced guard renewal,
including when CONFIG reports BUSY. A single write to CONFIG carries
`(config_raw & 0x07FC) | 2` from the last idle observation.

Once the CLI calls the driver it emits one preflight row, even on a
driver refusal. An earlier ownership refusal has no row.

| Fields | Meaning |
| --- | --- |
| `id_at` | Completion tick for this ID read. If null, the envelope may still carry an earlier ID. |
| `guard_reads guard_raw guard_at`, `config_reads config_raw config_at` | Complete read counts, last complete words and their completion ticks. Absent words and ticks are null. Late complete reads count. |
| `failed_read observed_flags` | Pointer of an incomplete read or null, and the union of HIGH, LOW and READY across complete CONFIG reads. A failed CONFIG read can consume flags. |
| [Alert history](cli-observations.md#retained-alert-history) | Source 7 identifies this preflight. Historical events survive loss of live trust. |

The terminal includes `route_may_clear=57344`, `write_possible`,
`write_attempts`, `profile_trust`, `initialized` and `startup_proven`.
`command_word` and `completed_at` are null without an attempted write.
`acknowledged=1` means the callback succeeded, even if the operation
timed out. An attempt clears startup and initialization, marks possible
alert loss, leaves trust UNKNOWN and retains the rounded 2 ms reset wait
for the next managed operation. The command performs no readback or
replay. Acknowledgement cannot establish reload or relock.
[Requests](../test/cli/reset-unverified.in) and [fixture replies](../test/cli/reset-unverified.golden).

### Trigger-only one-shot

On all six models, initialize or adopt a verified shutdown profile under
exclusive ownership. When adopting, independently exclude a shot already
in progress. MOD readback cannot establish that boundary. An active or held
job, watch or trace blocks issuance. V1 rejects the command before I/O.

`trigger-only` uses the binding's operation deadline. It reads EEPROM_UL
once and writes CONFIG with MOD=11 once if locked, idle and still in time.
It reads neither CONFIG nor TEMP, so `route_may_clear=0`. The result
leaves the cached sample and desired shutdown profile in place.

| Write outcome | `acknowledged` | `completed_at` and `generation` |
| --- | --- | --- |
| No attempt, including a busy guard | 0 | Both null |
| Failed after possible dispatch | 0 | Completion tick and generation at the attempted write. Profile trust becomes DIRTY. |
| Acknowledged, including a late return | 1 | Completion tick and generation. A late return still reports `status=OPERATION_TIMEOUT`. |

These are physical write results. A tick of zero is valid. An uncertain
write can leave a conversion running. Never retry automatically. See the
[request sequence](../test/cli/trigger-only.in) and [fixture replies](../test/cli/trigger-only.golden).

On v2 a successful `config` or `status` includes `trigger_ready` from that
single diagnostic CONFIG read. Only `trigger_ready=1` attributes the
consumed READY to an owned trigger. It can occur just once per qualified
shot. A premature retrigger, intervening TEMP read, uncertain destructive
read or lost trust can leave `ready=1 trigger_ready=0`. A failed read
omits attribution. These commands never publish a sample. Use the existing
managed `oneshot ms` for a new guarded acquisition with a conversion wait.

### Locked scratch write

**A scratch write can hide a factory ID word until reload.** Save the
[raw shadow words](cli-observations.md#raw-unique-id-words) before dispatch.
Hold exclusive access to the same powered sensor through readback.
Only [dedicated builds](firmware-cli-handoff.md#protocol-2-receipts) include
the command. Check `caps scratch_write=1` for the bound callback.
Ordinary and retained builds return `cmd=null status=INVALID_PARAM`.
The literal final argument is mandatory on every request.

On TMP116/N, indices 1–4 select 05, 06, 07 and 08 hex. On TMP117/M/N
and TMP119, indices 1–3 select 05, 06 and 08. Index 4 fails locally.
The [driver](api-contracts.md#locked-scratch) reads DEVICE_ID, establishes
startup readiness, reads every data shadow and finally reads EEPROM_UL.
Only a locked, idle guard permits one write via `i2cScratchWrite`.
The command never writes 04, reads CONFIG or TEMP, retries or reloads.

The reply uses the `unique-id` row fields in **transfer order**, with
EEPROM_UL last. Keep the completed prefix, `shadows`, `failed_ptr` and
`provenance=UNKNOWN` even on failure. A failed pointer can have a row
when a complete word arrived late or blocked the write. The terminal
echoes `selected_shadow` and `requested_raw`. The write callback's
`transfer_status` and `transfer_detail` are null before dispatch.
`attempted=1` means a write may have reached the sensor. A proven
`I2C_NOT_STARTED` leaves it zero. Check the separate operation status,
adapter counters and `route_may_clear=0`. A late OK callback can accompany
`OPERATION_TIMEOUT`. A matching readback cannot erase that failure.

The [runner](testing.md#locked-scratch-campaign) uses separate `unique-id`
requests before dispatch and after a possible write. Compare all words
and retain partial evidence. No automatic restore or endurance debit.
See the [successful exchange](../test/cli/scratch.golden) and
[failed guard](../test/cli/scratch-fault.golden).

### Host PROGRAM job

**Programming a data word can permanently erase factory traceability.**
The [host fixture](testing.md#programming-fixture) and [direct builds](#direct-program-verification)
share the job commands. They exclude scratch and standalone segment commands.
Use the [runner rehearsal](testing.md#programming-rehearsal) to check a
complete preimage and simulated reservations before admission.
The rehearsal exercises a fake device. On an enrolled S3 these commands
can change real EEPROM. They require separate programming authority.

```text
job auto 0
job start program MS MASK MODE CYCLE AVG LOW HIGH ALERT POL PIN OFFSET DATA1 DATA2 DATA3 DATA4 confirm-nonvolatile LOSS
job program-step TOKEN confirm-nonvolatile
job result TOKEN
```

Use the full `job start configure` profile and its units, even for
data-only requests. The decimal settings mask selects CONFIG (1), TLOW
(2), THIGH (4) and OFFSET (8). CONFIG requires shutdown. OFFSET requires
a managed value and a model with hardware offset. Zero selects no
settings. At least one setting or data word must be selected.

Each DATA slot is `keep` or an unsigned decimal raw word from 0 to 65535.
TMP116/N slots map to pointers 5, 6, 7 and 8. On TMP117/M/N and TMP119
use 5, 6 and 8 and leave the fourth slot at `keep`. Use the literal
`acknowledge-traceability-loss` for LOSS if any data word is selected,
otherwise use `preserve`.

Check `caps program=1` for the bound session callback. Set manual mode
before admission. The start reply gives the token without any transfer.
Only a confirmed `program-step` with that token can poll PROGRAM. It permits
at most one transfer, including shutdown, unlock or a single location
write. Automatic service cannot advance it. The original MS deadline
includes host delays. Check `write_possible` and nullable `next_poll_at`
on step replies. Send another confirmed step only while IN_PROGRESS.
Cancellation stops further steps and preserves the result.

Take the result once, including on failure. The first record gives the
operation outcome, callback count, last physical status and CONFIG read
effects. Subsequent rows contain the observed prefix of DEVICE_ID, all
original SHADOW words for data requests and the pre-shutdown EEPROM_UL
guard. The terminal includes `shadows`, `failed_ptr` for this scan,
`provenance=UNKNOWN`, and the selected raw `target_P` words by pointer P.
The following masks use **one bit shifted by the register pointer**.

| Mask | Meaning |
| --- | --- |
| `selected`, `skipped` | Requested locations and those matching a qualified power-on image. |
| `issued`, `ambiguous` | Possible location writes and the subset whose callbacks failed. Charge every issued bit. |
| `completed`, `failed` | Acknowledged words with timely idle proof, and refused or interrupted locations. Unvisited words are neither. |

Keep `unlock_status`, `unlock_detail` and `last_possible_write_ms` even
on error. Null means unavailable. Any possible unlock retains the session
lockout. With `awaiting_reload=0` after a possible unlock, idle proof
is still required before considering a segment reset. A set
`power_cycle_required` forbids that reset. Even with `awaiting_reload=1`,
verify stored contents after a witnessed reload. Compare the [completed polls](../test/cli/program.golden)
with a [short final idle read](../test/cli/program-fault.golden).

### Host PROGRAM verification

Use the token from the retrieved job. Only a possible unlock leaves a
session. The native fixture owns one fake and has exactly one bound alias.
Keep exclusive control of that target. The following requests are separate
actions. The fixture never sends a reset command.

```text
program-idle TOKEN same-target exclusive sole-alias
fixture-power-cycle TOKEN confirm-power-cycle
program-reload TOKEN ID witnessed-power-cycle same-target stable-power exclusive no-writes
```

1. `program-idle` waits through the driver's programming interval and reads
   EEPROM_UL once. Require OK and `idle_verified=1`. BUSY or a failed read
   stops the sequence. Idle leaves the lockout and any power-cycle
   requirement intact.
2. The fixture reloads its simulated cells and invalidates live driver
   evidence without I2C. Require OK, `simulated=1` and `cycle_req` equal
   to this request's ID. This is the only supported reload source here.
3. Use that ID and the same finish token for `program-reload`. Row zero
   repeats the session's original ID, masks, targets, unlock status and
   last possible write time. The new idle proof sets `awaiting_reload=1`.
   Preserve the earlier job result for its original idle state, observed
   words and callback outcomes. Row one reports alert history. CONFIG
   source 9 denotes PROGRAM, including the earlier shutdown check.

The terminal reports the new ID as `raw`, latest complete `guard_raw` and
`guard_at`, and `failed_ptr` for an incomplete scan. Only `checked` bits
have `readback_P` values. `mismatched` covers differences under the stored
masks, including differences found before a later failure. CONFIG readback
can acknowledge flags when `route_may_clear` is nonzero.
Complete readback sets `reloaded_locked=1` and releases the session even on
CONFIG_MISMATCH. A [short read at pointer 8](../test/cli/program-partial.golden)
keeps `eeprom_unsafe=1` with only pointer 2 checked. Verification never
changes issued charges or retries a write. No command here broadcasts.
While a retrieved or restored session still needs verification, both
PROGRAM builds reject `discover` even after unbind. A temporary reader
would lose the owner's programming lockout.

### Direct PROGRAM boot

The native direct PROGRAM fixture uses private pipes to the exclusive
owner. All [S3 PROGRAM builds](firmware-cli-handoff.md#protocol-2-receipts)
use one USB Serial/JTAG stream. The reader must be ready at startup.
Ordinary v1/v2 sessions have no such prefix.
The [exchange](../examples/esp32/S3ProgramExchange.h) sends B2 once.
One five-second deadline covers partial writes, one A2 line and the
[boot gate's](../examples/esp32/S3ProgramBoot.cpp) storage validation.
Expiry at the boundary fails. A late storage call may already have
provisioned flash. Keep the owner intent until reconciled.

```text
B2 NONCE UNIT MODEL 75 100000 *hhhhhhhh
A2 NONCE UNIT MODEL 75 100000 SESSION provision 1 CLEAN *hhhhhhhh
A2 NONCE UNIT MODEL 75 100000 SESSION open GENERATION CLEAN *hhhhhhhh
A2 NONCE UNIT MODEL 75 100000 SESSION open GENERATION PENDING ORIGINAL TOKEN FIRST RESULT *hhhhhhhh
```

Send exactly one of the three replies. Use ASCII, single spaces, shortest
unsigned decimal, the normal FNV-1a checksum over the bytes before
` *`, eight lowercase hex digits and LF. The complete challenge fits
in 128 bytes and the reply in 257. NONCE and SESSION are independently
chosen nonzero 64-bit values. The controller supplies NONCE. The owner
checks the label, exact BOM, address and rate against its grant, records
the fresh pair and supplies SESSION and its trusted generation.
Reusing a challenge or session from the unit ledger fails.

First use requires separate authorization on both sides. The S3
[local assignment and permission](firmware-cli-handoff.md#program-flash-layout)
select exactly one allowed action. The direct USB adapter requires LF
alone on every request and one outstanding request at a time.
Opening compares the supplied state and generation with the entire
partition history.
PENDING also requires the original session, token, first poll request
and result request in that order. Never send an open reply for DISPATCH
or an unresolved intent. A partial, invalid or unexpected first line
ends the attempt. A Q2 bootstrap cannot substitute for A2. Require the
matching R2 session before issuing any command. A suffix in the same
packet or queued at the next read after LF ends the exchange before
storage access. That check cannot exclude later arrivals. Use an
exclusive stream and send only one request at a time. The checksum
detects corruption and supplies no authentication.

The [serial boot verifier](testing.md#serial-program-boot) accepts
only `open`. It validates the original session against recorded boots
and requires positive 32-bit token and request fields in a pending
history before opening the port. It rejects queued bytes after B2
or R2, a changed grant or archive, and a session carrying unexpected
fields. A missing or invalid acknowledgement leaves the open claim
outstanding. The boot-only check closes here without sending Q2.

The separate [reservation test](testing.md#serial-program-boot) keeps
the exclusive stream after a CLEAN announcement. It sends `caps`,
`job auto 0`, `xfer`, the witnessed `power-on-image` and `xfer`.
Require the direct counter fields and zero attempts before the capture.
The first ID row must report `startup_proven=0`. Verify the startup
interval and nine combined reads, with no writes to sensor data.
The owner saves the raw words with both charges before any job start.

The [serial dispatch test](testing.md#serial-program-dispatch) continues
with request 6 for `job start program`. Expect token 1 on this fresh
boot. Query `xfer` after admission, each confirmed step and the one
`job result`. Only a step can add a read or a data write. An active
poll with no transfer must repeat a pending wake tick, including zero.
An elapsed wait can already have disappeared from the reply.
Repeated shutdown checks and BUSY reads change the number of polls.
Keep the original command deadline. Never send another confirmed
step after a terminal outcome, including a failed callback or timeout.

### Direct PROGRAM verification

The [native direct test](testing.md#direct-program-test) and S3 `program`
firmware use one target at address 75 and 100 kHz. Its model must match
the owner's binding. Neither offers a power control, controller restart
command or general-call route. Ordinary serial campaigns exclude PROGRAM.
The [operator commands](testing.md#program-operator-commands) select
`program-dispatch` for a new pair or `program-finish` for verification
of a saved PENDING result. The host exchanges a fresh nonce and power
observations with the external owner outside the wire protocol.

Before any transfer the CLI opens the owner's [PROGRAM journal](architecture.md#direct-program-journal).
It requires a clean record or a complete
[same-unit history](api-contracts.md#commissioning-job-evidence)
with the original result request ID. The session reports `program_blocked`.
Missing, conflicting or invalid history blocks live observations and
operations. A restoration attempt also reports `restore_status`,
`result_req` and `eeprom_unsafe`. Require OK and use `result_req` as the
finish token on this new controller. No earlier idle proof survives.

An unblocked direct session also reports `physical_unit`, `log_generation`
and `log_state`. Match all three to the [external owner](architecture.md#external-program-owner)
and check the exact model and fresh session before sending commands.
Only this direct profile adds the two log fields to these terminal replies.

| Request | Expected durable record |
| --- | --- |
| First confirmed `job program-step` | Advance once to DISPATCH before polling. Subsequent confirmed polls echo the same generation. |
| `job result` after dispatch | Advance once to PENDING for a possible unlock, otherwise CLEAN. Cancellation before the first poll leaves CLEAN unchanged. |
| `program-reload` with complete locked verification | Advance once to CLEAN even on a checked mismatch. Require the matching idle request and full readback. |

Save each possible advance before sending. A lost or contradictory
reply leaves the intent unresolved. Never infer the latest generation
from an old reply or use a bootstrap query to clear the hold.

For a new job, select manual mode and capture a qualified `power-on-image`
before the confirmed start. For verification, use the retrieved job token
or the restored finish token.

1. Send `program-idle TOKEN same-target exclusive sole-alias`. Require OK
   and `idle_verified=1`. Record the request ID.
2. The owner must independently witness a power cycle of that unit and
   maintain stable power and exclusive access without writes.
3. Send `program-reload TOKEN ID witnessed-power-cycle same-target stable-power exclusive no-writes`
   with the successful idle request ID. The reply returns `idle_req` in
   place of `cycle_req`. A matching verification consumes the proof even
   on failure. In the [negative test](../test/cli/program-direct.golden),
   the fake stays powered. EEPROM_UL still reports unlocked and the
   session remains unsafe.

Passive `xfer` queries preserve either proof. Framing errors, bootstrap,
live observations and intervening operations invalidate the preimage
or idle correlation. A rejected token or ID on `program-reload` cannot
initiate verification. Record the original plan, checked prefix and
mismatches as for the host fixture. No readback refunds a write.

The [serial reload test](testing.md#serial-program-reload) checks one
additional combined read for idle and unchanged counters across the
external witness. On a fresh PENDING boot the first `xfer` must show
zero attempts and the cached ID remains null through idle. In either
case reload needs the same raw ID, a locked idle guard and one read per
issued location. Additional BUSY checks consume time and reads. A CONFIG
read can acknowledge flags. Check `route_may_clear` against the issued
mask and retain the alert history across the following power-on scan.
Never use a tick saved on another controller to time a new wait.

The [paired serial test](testing.md#serial-program-restoration) uses
token 1 for programming and token 2 for restoration on the same boot.
After verified programming, repeat `power-on-image` and `xfer` before
admitting restoration. Compare the new capture with the verified image.
Counters span both jobs. The write mask and `write_possible` belong to
one job. A possible second unlock requires its own idle request and
external witness. A complete skip requires only a fresh postimage.

A failed journal check returns `EEPROM_UNSAFE` with `program_blocked=1`
and blocks further bus traffic for the rest of the boot. On a failed
poll confirmation the CLI cancels the job before the transfer. Take
`job result TOKEN` once for the operation row, original observations
and masks. Its terminal still reports the storage failure. If storage
fails after complete locked verification, `verification_status` reports
the driver's outcome. `eeprom_unsafe=0` then describes the driver alone.
Keep the owner's hold. Never retry a write to compensate for a lost reply.

### Native PROGRAM general-call reload

The [separate native fixture](testing.md#native-program-general-call-reload)
and [S3 `program-reset` builds](firmware-cli-handoff.md#protocol-2-receipts)
advertise `program_reset=1` in `caps`. They use the direct PROGRAM
boot, journal and manual polls. The native launch options select the
sole participant. Firmware fixes the address at 75 and SCL at 100 kHz.
Before programming, verify sole participation and exclusive ownership
and obtain a grant naming the reset. A skip without unlock needs no reset. A result requiring
a power cycle vetoes the broadcast even after a successful idle check.

Use the retrieved token on the original boot. Only successful `xfer`
requests may intervene between these commands.

```text
program-idle TOKEN same-target exclusive sole-alias
program-reset TOKEN ID 75 same-target exclusive sole-alias confirm-general-call-reset
program-reload TOKEN ID witnessed-general-call same-target stable-power exclusive no-writes
```

1. Require `idle_verified=1`. Use the idle request ID for `program-reset`.
   The reset request must leave at least three IDs for `xfer`, witnessed
   verification and the final `xfer`. The inclusive write and general-call
   counters must allow one more attempt. The pointer and read counters
   must allow 256 more attempts each without saturation. Insufficient
   capacity returns WORK_LIMIT before the callback.
2. Check `participants`, `idle_req`, `attempted`, `aggregate_ack`,
   `transfer_status` and `transfer_detail`. A driver veto has no transfer
   status. A late ACK can coexist with an operation timeout. Require OK,
   one new `general_calls` attempt, no other counter change and the same
   PENDING generation. Never resend a reset after dispatch.
3. An aggregate ACK cannot identify a responder. Independently witness
   reload of this unit before sending `program-reload` with the **reset**
   request ID. Check `reset_req`, identity, locked idle guard, every issued
   location and CONFIG effects. Partial readback leaves PENDING. A full
   locked mismatch releases the controller with `CONFIG_MISMATCH` and
   cannot establish successful programming or restoration.

The controller loses reset permission and ACK correlation on reboot.
The [operator](testing.md#independent-reset-evidence) selects
`program-dispatch --reload general-call-reset --participants 75 --confirm-general-call-reset`.
The observer must monitor the original boot and correlate each actual
reload with a fresh request file. The file appears after the attempt.
The [protected host rehearsal](testing.md#protected-program-reset-rehearsal)
saves the reset intent before dispatch and requires counter snapshots
on both sides of the reset. It reserves two additional request IDs for
a full postimage and counters after locked readback. The host retains
the evidence and blocks restart of any open reset visit. Neither reset
build accepts a power-cycle command or alternative witness.

### Host controller restart

The fixed-clock fixture can replace the controller once, after retrieving
a possible unlock and before power cycling. The fixture process must stay
alive and keep exclusive control of the same powered chip and bus.

```text
fixture-restart TOKEN ID same-target exclusive sole-alias HISTORY
```

Supply the PROGRAM token and the request ID of its successful `job result`
retrieval. The binding must still match the supervisor's model and address.
Select `complete` to restore the saved typed plan or `unknown` to simulate
loss of history. An OK terminal acknowledges the request in the old
session. Check the new boot record separately.

The fixture increments its 64-bit session number, wrapping to 1. The
new controller starts in manual mode with sequence 1, `last_req=0`,
zero counters, a fresh clock and `id=null`. Require `restore_status=OK`,
`eeprom_unsafe=1`, the expected `result_req` and the matching `restart_req`.
Unknown or invalid history reports EEPROM_UNSAFE and keeps the veto.
The host cannot replace a restored session or resume the old job.

Use **`restart_req` as TOKEN** for the three [finish commands](#host-program-verification)
in this new session. The old operation token and any earlier idle proof
have expired. The [example exchange](../test/cli/program-restart.golden)
rejects an early cycle and the old token. It repeats the timed idle check
before the confirmed cycle. The old write tick remains reportable only
in its original epoch. Alert history starts over. A reload without a CONFIG
read has no current CONFIG source or timestamp.

### Host segment commands

The [native segment fixture](testing.md#segment-rehearsal) arms one
callback at launch. Check `caps` for `general_call_reset` and
`alert_response`. Each command also requires its own confirmation.

```text
general-call-reset 72,72,73 exclusive confirm-general-call-reset
alert-response 72,72,73 CAPACITY exclusive confirm-alert-response
```

In `help`, PARTICIPANTS stands for the single token `72,72,73`.
It identifies the primary at 0x48, a second instance bound to that
chip and the peer at 0x49. All three must match the selected model.
Active jobs and unconsumed results on any instance block both commands.
The [driver](api-contracts.md#stage-59-bus-operations) checks programming
hazards. Neither command starts an idle check, retry or recovery.

- [Reset](../test/cli/general-call-reset.golden) writes one byte `06`
  to address `00`. Inspect `attempted`, `aggregate_ack` and the callback's
  `transfer_status` and `transfer_detail` separately from the terminal
  status. A late ACK can accompany OPERATION_TIMEOUT. Even a failed
  attempt invalidates live state across the list. An ACK identifies
  no individual responder and proves no reload.
- [Alert response](../test/cli/alert-response.golden) takes a CAPACITY
  of 1–5 one-byte receives at address `0C`, including termination.
  Each delivered byte has a row with `raw`, `responder`, `high`, `listed`,
  `transfer_ok` and `pin_effect`. Keep late, repeated, unknown and failed
  observations. Direction supplies no CONFIG flags. The terminal reports
  `capacity`, `callbacks`, `stop`, `last_received` and the last callback
  status and detail. Only ADDRESS_NACK with zero bytes terminates normally.
  REFUSED, INDETERMINATE, DEADLINE, REPEATED_ADDRESS and WORK_LIMIT leave
  the scan incomplete.

On this fixture `xfer` counts attempted broadcasts in `general_calls` and
receives in `alert_responses`, including the final NACK. A proven
pre-START write refusal adds zero. Both totals exclude register traffic.

### Direct S3 segment commands

These [dedicated builds](firmware-cli-handoff.md#protocol-2-receipts)
support one directly connected sensor at `0x4B`, 100 kHz. The owner
must exclude any other reachable device or alias and verify the exact
board, route, BOM model and action grant. The only PARTICIPANTS token
is decimal `75`. Each image includes one form.

| Profile | Confirmed command |
| --- | --- |
| `broadcast` | `general-call-reset 75 exclusive confirm-general-call-reset` |
| `ara` | `alert-response 75 CAPACITY exclusive confirm-alert-response` |

Check `bus` for mask 8 and `caps` for the one enabled callback.
Select the BOM model with `bind` and obtain a successful `identity`
before **each** operation. Passive checks such as `xfer` can follow
that read. Another live observation, a dispatched operation, a frame
error or a new version bootstrap cancels the check. A cached ID alone
cannot satisfy it. Recheck the target after any reconnect or change.

Use the [same result fields and capacity of 1–5](#host-segment-commands).
Only actual adapter dispatch increments `general_calls` or
`alert_responses`. A pre-dispatch failure may count as a driver callback
without an adapter attempt. Both SDKs can report an unclassified I²C
error when no sensor responds. Preserve the observed prefix and report
INDETERMINATE. Never infer an address NACK, a known response sequence
or a successful reload. The [serial runner](testing.md#direct-serial-segment)
accepts these profiles only for their named action. During bootstrap it
accepts the S3 boot default TMP117 or the selected BOM model at address
75 and pins the reported model through the passive checks. Every reply
from `bind` onward must report the selected model and address.

### Retained TEMP

Select the [S3 retained profile](firmware-cli-handoff.md#protocol-2-receipts)
for the direct `0x4B`, 100 kHz board route. The ordinary `address`
profile uses the same bus settings and has the receive callback disabled.

On v2, `caps retained_temp=1` means the binding supports a two-byte
receive. It says nothing about the current pointer. With uninterrupted
exclusive access, first acquire a managed sample using `read` or a
successful read job. Take the job result before issuing `read-retained`.
The CLI requires initialization and VERIFIED settings on all six models.
A bound-only diagnostic TEMP read cannot qualify. A watch, held trace,
active job or unclaimed result blocks the command.

Each success publishes a LATEST sample with `fresh=0 cleared=8192`.
A later conversion may change the raw word between the two acquisitions.
A short receive preserves the previous cache and reports `valid=0`,
`raw=null at=null possible_cleared=8192`. No retry or pointer write
follows. Another retained receive requires an uninterrupted selection.
A failed transfer, diagnostic, write, reset or route change ends it.
Report route changes with `invalidateRetainedPointer()` and outside access
or power loss with `invalidate`. Never reuse a previous connection's
pointer assumption.

V2 `xfer` separates `reads` (combined reads) and `retained_reads`
(receive-only TEMP attempts). A successful retained read increments only
the latter. V1 has neither this field nor the command. The
[transcript](../test/cli/retained-temp.golden) includes a short receive,
a local refusal and a new TEMP selection by a job.
[Fixture and runner checks](testing.md#run-the-compiled-cli-fixture)

### Witnessed power-on capture

Use `power-on-image` only if you witnessed the reload of this target
and have maintained stable power and exclusive ownership with no sensor
data writes since then. A host boot, ID match, ordinary dump, addressed
reset or live adoption cannot supply that evidence. Authorize the reload
separately. Neither command initiates one. After a power cycle or outside
access, explicitly `invalidate` a retained binding before capture.
Keep the device bound, uninitialized and at UNKNOWN trust. A watch, held
trace, active job or unclaimed result blocks both commands. V1 rejects
both before I/O.

The [driver](api-contracts.md#power-on-image) checks ID, startup and the
lock before reading CONFIG. It reads pointers 15, 4, 1, 2, 3, 5, 6, 7, 8
once each, stopping on failure, EUN or BUSY. A timely idle CONFIG with
`MOD=11` ends capture at pointer 1 with `INVALID_CONFIG` and `qualified=0`.
The host checks that prefix before allowing comparison. The reply uses `dump` rows
with timestamps and clear masks. Pointer 7 is EEPROM3 on TMP116/N and
OFFSET elsewhere. There is no TEMP read. The terminal includes alert
history, `failed_ptr`, `possible_cleared` and `qualified`. Only a complete
timely scan returns `qualified=1`. A late word remains in the prefix.
An incomplete CONFIG attempt reports possible loss of mask 57344.

For `compare-defaults`, use the successful capture's nonzero request
number and a decimal mask from 1 to 15. Add 1 for CONFIG bits 10–2,
2 for TLOW, 4 for THIGH and 8 for OFFSET. Supply the entire configure
profile. OFFSET selection requires a capable model and a managed count.
The comparison uses all 16 bits of each selected limit and offset.
The terminal reports `image_req`, `selected_fields` and `matching_fields`.
With OK, only equal masks mean every selected field matched. Comparison
errors report a zero match mask. A missing, superseded or invalidated
image returns RESULT_NOT_AVAILABLE for a valid comparison. A new capture
that reaches the driver retires the previous request even on failure.
Neither operation installs settings or authenticates a physical unit.

[Partial match and short CONFIG read](../test/cli/power-on-image.golden)

### Verify-only adoption

Use the complete `job start configure` profile in either v2 form. The
driver must be bound, uninitialized and free with UNKNOWN trust and no
unresolved dirty state. Maintain stable power and ownership through the
comparison. Neither form invalidates, rebinds, calls `begin` or repairs a
mismatch. V1 rejects both forms before any transfer.

The [driver](api-contracts.md#stage-57-adoption-trigger-and-reset-contract)
checks identity, startup and EEPROM_UL before reading CONFIG, THIGH, TLOW
and any supported OFFSET. With an idle guard that takes five combined reads
on TMP116/N and six on other models. BUSY can require another guard and
CONFIG read within the deadline. CONFIG can consume flags. Select
`unmanaged` to leave calibration with its owner. TMP116/N requires this
selection and skips pointer 7.

The synchronous terminal and the terminal after a retrieved ADOPT
operation carry the following evidence. For a job use the operation's
`op_status` to decide success. Retrieval itself can succeed after a
cancellation or fault. A syntax or ownership refusal can precede any
attempt and omit these fields.

| Fields | Interpretation |
| --- | --- |
| `config_raw high_raw low_raw offset_raw` and corresponding `config_at high_at low_at offset_at` | Unsigned complete words and millisecond completion ticks, null where absent. A mismatched or late complete word remains visible. |
| `failed_ptr` | First failed transfer or comparison when known. Expiry between steps or cancellation can leave it null. |
| `observed_flags possible_loss` | Union of HIGH, LOW and READY across completed CONFIG reads, including BUSY words, and possible acknowledgement on an incomplete CONFIG read. |
| `live_match defaults_match` | Only a timely match installs a VERIFIED generation with `verified_at=config_at`. These commands provide no reload evidence, so `defaults_match` stays 0. |

[Example transcript](../test/cli/adopt.golden) · [Runner checks](testing.md#run-the-compiled-cli-fixture)

## Firmware-timed READY trace

`caps` reports `trace=1` and positive `clock_us` on a trace-capable board.
`trace-ready N INTERVAL_US DEADLINE_US` admits 1–65,535 CONFIG polls. The
two time arguments are positive integers through 2,147,483,647. The interval
must meet the clock resolution. The final nominal start plus the 45-clock
wire time (rounded up in µs at the declared SCL rate) must precede the
deadline. Admission takes no bus action. Its request number becomes
`trace_req` within this boot. The capture can progress before that reply
drains.

The first slot starts at admission, when the complete admission reply
is ready to send. Transmission shares the running deadline. A stalled
writer or another request cannot reset that clock. Earlier firmware
through `b62529f` also charged reply formatting to slot zero.
Slot `k` starts at elapsed `k * INTERVAL_US`. On each due owner turn, firmware services the current
slot once and counts skipped slots. A start after the current slot boundary
increments `late_starts`. Relative unsigned microsecond differences survive
clock wrap within the bounded acquisition. Dispatch stops at
`deadline_us - wire_time_us`. A read finishing at or after the deadline
is retained. A failed transfer ends capture with its read status and signed
detail. At 100 kHz the wire time alone is 450 µs, so a 500 µs schedule can
exceed what the owner and adapter can achieve.

Each poll uses the bound diagnostic CONFIG route. A complete read clears
DATA_READY and, in alert mode, HIGH/LOW. A failed read can still consume
flags. Every row describing a poll reports its read status, raw word and
clear mask when available, or null raw and a possible-clear mask on failure.
Neither capture nor paging writes sensor data.

`trace-page ID PAGE` returns IN_PROGRESS while running. After publication,
request status OK delivers one page even for a failed or cancelled capture.
Read `capture_status` separately. Pages start at zero and carry up to eight
rows. Verify the terminal's `trace_req`, `page`, `pages`, and `records`,
plus every row's global `record` index. Repeating a page is bus-silent.
A same-boot bootstrap can retrieve a known ID again. A new boot invalidates
it. `trace-release ID` frees the published result. With the trace active,
the first parsed `stop` freezes completed reads as CANCELLED. If completion
won the race, `stop` reports that outcome and frees the held result.
While either state owns the device, only passive queries and trace controls
are available.

| Row kind | Evidence |
| --- | --- |
| `capture` | Requested count, attempted polls, observed READYs, retained bracket and window counts, interval, deadline, dispatch cutoff, clock resolution and bus rate. |
| `schedule` | Skipped slots before dispatched polls, late starts, minimum and maximum start spacing and read duration, and largest previous-start to next-completion gap over adjacent successful polls. An empty range reports zero. |
| `transfers` | Adapter read, pointer-write, sensor data-write and mux-write deltas from admission through termination. Missing or saturated counters yield null. |
| `last` | The last attempted poll, including an over-deadline read or transfer failure. Absent for an empty capture. |
| `ready` | READY poll index, raw CONFIG, start and completion. For index greater than zero, `prev_start_us`, `prev_end_us` and `prev_raw` describe the immediately preceding poll. A READY at index zero has no onset bracket. The 97th indication terminates with WORK_LIMIT, 96 retained brackets and the final read. |
| `window` | Every attempted poll in the first eight slots of four windows starting at slots 0, S, 2S and 3S. S is `max(8, ceil(N/4))`. The start time selects the window independently of READY. Time outside the windows is censored. Skipped slots contain no observation. |

The stock runner checks CONFIG immediately before capture and after release.
Its bracketing `xfer` queries exclude those two flag-consuming reads.
Published capture deltas must agree with the independent counters and show
one pointer write and read per poll with zero sensor data or mux writes.
Guarded trial setters and restoration carry their own write attribution.
[Dry-run plans and evidence](testing.md#ready-trace-and-restoration-evidence)
