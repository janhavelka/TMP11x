# CLI and HIL contract

The diagnostic processor is example-only and framework-neutral, shared between
Arduino and native ESP-IDF. Adapt TMP1x2's bounded line buffer and result
correlation; do not introduce an independent direct-I2C path that bypasses
managed driver state. CLI and Python runners are not dependencies of the core.

Stage 73 checks each documented feature against the shared parser,
driver dispatch, tests, runner and matching protocol/image class. Prefer
existing typed routes. Exercise restricted commands offline in isolated
profiles. Keep finite observation and test commands across stages 76–78.
Do not add product scripts, an autonomous scheduler or a second driver.

## Canonical command names and effects

Use these names in help, parser, documentation and runner tests. Stage 37
freezes arguments and output fields; do not create competing `average`,
`threshold`, `temp` or `fresh` spellings without an explicit alias contract.

| Command | Required semantics |
|---|---|
| `wait-hint`, `take-events` (v2) | Observe the retained job and earliest tick passively. Consume event history explicitly with zero transfers. Preserve separate CONFIG and ARA evidence. |
| `probe`, `verify`, `read-limits`, `read-offset`, `forget-pointer` (v2) | Check identity, verify the live profile including destructive CONFIG effects, read signed limits or supported offset, or discard pointer ownership. Use the [typed checks](../cli-protocol.md#implemented-command-grammar) and keep the verified retention guard. |
| `help`, `version`, `model`, `addr`, `caps`, `health`, `settings`, `jobs`, `bus` | Query cached/software state without I2C. `settings` reports desired/trusted state; observed CONFIG uses `config`. `model` and `addr` are query-only: change them through explicit `bind`, rejected while a job/result owns the instance. |
| `latest` | Return the cached sample with validity and acquisition provenance; no I2C and no new-conversion claim. |
| `bind <model> <addr>`, `unbind`, `end` | Bus-silent lifecycle actions; bind validates the full available profile and preserves the instance on rejection. Stage 37 freezes omitted/default arguments; stage 38 wires final routes. |
| `begin` | Explicit guarded initialization; never run implicitly when connecting or issuing observation commands. |
| `power-on-image`, `compare-defaults` (v2) | Require [explicit witnessed reload and ownership assertions](../cli-protocol.md#witnessed-power-on-capture). Check identity and guard before CONFIG. Preserve partial words and flag evidence. Compare only a qualified capture by request number with no I2C. Serial requires exclusive observation scope. Reload needs separate authority. |
| `adopt`, `job start adopt` (v2) | Under observation authority, [verify the explicit profile](../cli-protocol.md#verify-only-adoption) with no data writes. Report partial evidence and possible CONFIG flag loss on failure. Only a complete live match installs the candidate. No stored-default claim. |
| `read` | Read the latest TEMP register through the driver; clears DATA_READY and does not by itself establish freshness. |
| `read-retained` (v2) | [Two-byte TEMP receive](../cli-protocol.md#retained-temp) under uninterrupted ownership after verified managed acquisition. No pointer write, fallback or freshness claim. A failed transfer preserves cache and loses selection. |
| `read --fresh` | Bounded continuous-mode try-fresh acquisition using owned hardware evidence; no conversion trigger or mode change. Return not-ready when unproven. |
| `identity`, `config`, `status`, `dump`, `eeprom` | Explicit register reads. Report CONFIG/TEMP flag consumption and retained alert evidence; multi-register dumps first verify family identity, stopping on error/mismatch. Sequential observations are not atomic snapshots; EEPROM reads observe shadows. |
| `unique-id` (v2) | Under observation authority, return the [raw shadow rows](../cli-observations.md#raw-unique-id-words) in model order with unknown provenance. Use the same identity and lock reads as `eeprom`. Never derive the ledger key or unit continuity from these words. |
| `scratch-write SHADOW RAW acknowledge-traceability-loss` (dedicated v2) | [Locked scratch](../cli-protocol.md#locked-scratch-write) requires an explicit model index, raw value and consent. The runner needs exclusive observation, volatile and traceability-loss scope for the named physical unit, word and value, a saved preimage and the dedicated image classes. Check a separate readback after a possible write. No programming debit. |
| `discover` | Read identity only at application-authorized candidates within 0x48–0x4B. Those addresses may contain unrelated devices; require fixture/bus ownership, never run discovery implicitly. Do not infer TMP119 or grade from revision bits. |
| `mode`, `cycle`, `avg`, `limits`, `alert`, `offset` | Explicit volatile-register changes that remain the desired profile, never NVM writes. `mode` accepts continuous/shutdown; one-shot is separate. Offset management is opt-in on TMP117/TMP119 and defaults off, preserving observed calibration. No implicit restoration after an intentional setter. |
| `oneshot`, `recover`, `reset` | Explicit typed guarded mutation. `reset` is TMP117/TMP119 only, with unknown reset effects followed by safe-state/full readback; no general-call fallback. Report resulting trust. |
| `shutdown` | Exact alias for `mode shutdown`, including desired-mode update and guards; defined at stage 37, wired at 38 over stage 20's typed setter. |
| `reset-unverified` (v2) | [One addressed reset](../cli-protocol.md#unverified-addressed-reset) from a bound uninitialized TMP117/M/N or TMP119 with UNKNOWN trust and no unresolved dirty fields. Report complete preflight words, flags, attempted command and acknowledgement. No readback, replay or fallback. Both serial reset paths need observation, volatile, named addressed-reset and exclusive scope. |
| `trigger-only` (v2) | [Guarded issuance](../cli-protocol.md#trigger-only-one-shot) from verified shutdown. Preserve physical acknowledgement and tick on timeout. A subsequent `config` or `status` reports the driver's attribution. The runner requires quiescence at adoption and exclusive volatile and observation scope. |
| `invalidate`, `job cancel`, `job result` | Bus-silent state/result actions under the owner/result contract. Cancellation cannot undo an earlier hardware effect. |
| `job start init/configure/recover/read/tryfresh/oneshot`, `job step` | Explicit operation kind and bounded timeout; read/try-fresh/one-shot are distinct. Stage 37 freezes profile arguments and framing; stage 38 implements all kinds. No low-level I2C bypass. |
| `job auto [0/1]` | Default automatic owner-loop polling with a fixed per-turn transfer budget. Manual steps require a finite explicit deadline that includes host delay. |
| `job start program`, `job program-step` (dedicated v2 PROGRAM) | [PROGRAM](../cli-protocol.md#host-program-job) requires manual mode, explicit nonvolatile consent on admission and each token-bound step, and traceability acknowledgement for selected data. Ordinary polls cannot advance it. Take the original scan, status, masks, idle and reload evidence even after cancellation. The [native rehearsal](../testing.md#programming-rehearsal) must reserve both sessions before admission and recheck scope before each step. Save each possible write before sending the poll. A missing reply retains the hold. The S3 PROGRAM images require a separate owner. The [serial double](../testing.md#serial-program-dispatch) checks manual polls through retrieval. The [operator commands](../testing.md#program-operator-commands) separate paired dispatch from pending verification and retain raw witness evidence. Ordinary serial campaigns refuse PROGRAM images. |
| `program-idle`, `fixture-power-cycle`, `program-reload` (PROGRAM simulator only) | [Finish](../cli-protocol.md#host-program-verification) under exclusive ownership of the sole alias. Require the retrieved token, timely idle proof, explicit simulated power cycle and matching witness request. Keep the original result, checked prefix and mismatches. Recheck scope and both reservations before restoring. |
| `program-idle`, `program-reload` (direct native and S3 PROGRAM) | [Require owner history](../cli-protocol.md#direct-program-verification) at boot and a qualified preimage before admission. Persist the [dispatch marker](../architecture.md#direct-program-journal) before polling and the typed plan before reporting retrieval. [S3 storage](../architecture.md#s3-program-storage) requires explicit enrollment and an independent generation at boot. The [direct boot exchange](../cli-protocol.md#direct-program-boot) must admit the binding before Q2. Wait for the matching R2 session. The [S3 adapter](../firmware-cli-handoff.md#protocol-2-receipts) requires the same exclusive stream and one LF-terminated request at a time. A [failed port](../../examples/common/CliConsole.h) ends the stream. [Serial boot and reservation](../testing.md#serial-program-boot) require the full PROGRAM archive and an independent unit checkpoint. Require a fresh witnessed capture before reserving both debits. Only the power-cycle profile permits verification of a resumed pending result. The [external owner](../architecture.md#external-program-owner) saves each possible advance before sending and checks the session, request and generation on acknowledgement. Correlate an [external power-cycle witness](../testing.md#serial-program-reload) with fresh idle proof. After complete locked readback, capture the full image and save ID and shadow words for each issued write. A mismatch releases the controller, keeps both charges and blocks restoration. Incomplete readback leaves the session pending without another scan. [Restoration](../testing.md#serial-program-restoration) needs a fresh matching preimage and a distinct job on the original boot. Require a separate witness after another possible unlock. Exclude both simulation commands, scratch and standalone segment routes. |
| `program-reset`, `program-reload` (native reset fixture and S3 `program-reset`) | [Require separate exclusive reset scope](../cli-protocol.md#native-program-general-call-reload) on the single listed participant. Match fresh idle to a result retrieved on this boot. Honor the power-cycle veto. Count one physical attempt separately. Only an independent witness tied to the reset request permits locked readback. The [protected host test](../testing.md#protected-program-reset-rehearsal) must persist intent before sending and retain PENDING until full locked verification. Use the [separate profile](../firmware-cli-handoff.md#protocol-2-receipts) with the exact general-call and session permissions. The [operator](../testing.md#independent-reset-evidence) requires `--participants 75` and `--confirm-general-call-reset` for reset dispatch. Archive each nonce and received witness separately from checked releases. Never resend after dispatch. |
| `fixture-restart` (fixed-clock PROGRAM fixture only) | [Replace the controller](../cli-protocol.md#host-controller-restart) once on the same powered fake. Correlate the token and result request. Restore typed history before bus use. Start a new session, invalidate prior idle evidence and keep incomplete history blocked. |
| `general-call-reset`, `alert-response` (v2 segment profiles) | Require [explicit participants and separate confirmations](../cli-protocol.md#host-segment-commands). Check every alias. Each [direct S3 image](../cli-protocol.md#direct-s3-segment-commands) requires a fresh identity check and participant 75. Preserve the aggregate ACK or bounded responder prefix and termination evidence. Count attempts separately in `xfer`. Require observation, exclusive ownership and the named action with its parameters. The [serial runner](../testing.md#direct-serial-segment) rechecks the grant and image before dispatch and compares adapter attempts with the reported prefix. |
| `watch` | Finite register-read acquisition by default. One-shot or configuration changes require an explicit option/campaign with declared effects. |
| `trace-ready N INTERVAL_US DEADLINE_US` | Acquire ownership without I2C. The serial owner schedules one checked CONFIG read per due turn, including while output stalls. Every read clears DATA_READY and can clear alert latches. |
| `trace-page ID PAGE`, `trace-release ID` | Pull an immutable bounded page or release the held result without I2C. The boot nonce and admission request identify a trace. Capture status survives a successful retrieval. |
| `stop` | Bus-silent stop/cancel of watch or campaign scheduling; record partial hardware effects. Any restoration uses a separately declared guarded operation, never hidden inside stop. |
| `xfer` | Bus-silent adapter attempt counters since boot: pointer-write, sensor data-write, read and authorized mux-route attempts, session ID and overflow/saturation. V2 separates `retained_reads` from combined `reads`. Include health-neutral traffic and never reset invisibly. |

`jobs` renders the driver's passive operation snapshot. In protocol 2 a
`FREE` slot reports `null` for `token`, `kind`, `read_kind` and `op_status`.
The runner rejects a conflicting snapshot before proceeding. Repeated queries
show the stored slot state and identity even when an active deadline has
elapsed between owner turns. Only an explicit or automatic owner poll
services the deadline. A pending terminal status remains available for
`job result`.

A running or held trace owns the CLI device until release. Passive queries
remain available. Parsing `stop` during capture publishes CANCELLED with
completed reads. Parsing it after publication discards the held result and
returns its original capture status. The owner processes input before its
next service step. [Trace wire contract](../cli-protocol.md#firmware-timed-ready-trace)

For stock runner traces, match the capture count, schedule, bus, clock and
traffic budgets against the reviewed plan. Confirm the image class and live
capability before guarded settings changes. Archive the publication and the
independently scoped transfer counts. Re-establish the AVG 64 abort phase
from a fresh cleared-to-READY bracket after release. [Runner selections](../testing.md#ready-trace-and-restoration-evidence)

Register-read-only means no data-register writes, not no side effects: pointer
writes select the register and CONFIG/TEMP reads can consume flags. Bind a
read-only session without `begin`/recovery/configuration writes, including at
firmware boot. These ordinary routes never write `04` or a data shadow
and never address `00` or `0C`. Stage 61 owns distinct opted-in commands,
image capability checks, per-action grant intersections and cycle reservations.
Use the bound-only diagnostic route when managed initialization is absent;
return unknown startup/configuration/freshness rather than auto-initializing.
Continuous `read --fresh` requires the known mode/evidence preconditions from
the API contract; observation-only sessions may refuse it while allowing raw
`read`, `config` and `identity`.
`oneshot` and one-shot watch obey the same shutdown-only API precondition:
desired continuous mode rejects without I2C, and the caller explicitly invokes
shutdown first. CLI commands must not silently change or restore desired mode.
The explicit one-shot engine then establishes its guarded shutdown/baseline
boundary; it does not infer shutdown from undocumented MOD readback. All
unrelated I2C commands return BUSY while a job/result owns the instance.
Stage 37 freezes a bounded request-ID envelope; responses echo that ID and
session. No additional marker/alias command is needed solely for correlation.

There is no startup timestamp/seed argument or `--startup` option. Stage 37
defines `invalidate` as stage 19's bus-silent `invalidateDeviceState()`;
stage 38 wires it. Begin/recover reuse valid internal startup proof or establish
missing proof with FIRST_ACK in the current operation. After external power
loss stop using stale state, cancel/take any result, invalidate, restore stable
power and explicitly recover. End keeps binding/desired settings but clears
startup proof; unbind also removes binding. The firmware clock hook timestamps
the first successful compatible read, requiring stable power/no outside reset
from that read through dependent operations. Host timestamps are never inputs.

Temporary test campaigns snapshot restorable settings and verify restoration
or report failure. Restore only writable stable fields, with reset commands
masked and mode normalization handled; flags, conversion phase, consumed
readiness and prior temperature cannot be restored. Do not replay a captured
one-shot command or raw CONFIG word. The user must select safe fixture
conditions for mutating campaigns; no such campaign runs on connection alone.
Snapshot offset management separately from observed offset so restoration never
silently acquires ownership of an unmanaged calibration. MOD=11 snapshots
cannot be replayed; restorable shutdown uses the explicit owned mode policy.
An offset-changing campaign on an unmanaged sensor must capture a valid original
raw offset first. Restore that exact raw value through an authorized guarded
write/readback, then restore unmanaged ownership; merely clearing manageOffset
would leave the temporary calibration in hardware. If the original value is
unknown, refuse the campaign; if restoration cannot complete, report failure
and remaining state instead of reporting a clean restore.

Per COMMON, a message-only fixture grant applies while the user message is
visible. To persist it, the user writes the grant into the authorization record
at a path they name. Agents never create or modify that record. Read the grant
itself, including board/port, exact part/address, bus/mux participants, upload
and campaign scope. Agent reports, summaries and prior-session paraphrases
cannot substitute for the grant. If neither source can be read directly,
physical work is BLOCKED. A valid record persists across sessions within scope;
no expiry or repeated confirmation is added. Stage 39 validates resolved inputs;
verify target/route/address/compatible identity before mutation and after
reconnect/reset/rebind/mismatch. Port enumeration and ID alone are insufficient.
No mandatory user-written JSON file is needed. Default
campaigns omit discovery; each candidate must be an authorized pointer-safe
device. Named mux routing is permitted and counted separately from sensor writes.
Observation campaigns retain boot-to-end data-write counters (including attempts
that failed). These are software instrumentation evidence, not independent
proof of wire traffic; a logic trace is a separate evidence layer.

## Tooling and evidence

Stage 37 produces `docs/cli-protocol.md` and golden transcripts under `test/cli/`;
stage 38 completes commands/help and firmware integration, and stage 39 consumes
that same protocol/compiled fixture. Freeze the full grammar in 37 while only
advertising implemented capabilities as operational. All three stages register
their executing tests in the standard host entrypoint; stage 43 runs them.

The protocol distinguishes library version, application firmware source/build
identity, protocol version and per-boot session identity. Application adapters
from 34/35 supply firmware/session metadata without sensor access; 38 wires it
into final images and records them in `docs/firmware-cli-handoff.md`. Unknown
device ID/observations are explicit null/unknown fields, never a reason for an
implicit probe during `version`, `help` or other bus-silent commands.
Stages 34/35 initially provide fixed demos and bounded byte-I/O hooks.
Stage 37 owns line assembly, overflow handling and parsing in the shared
processor/host protocol; stage 38 attaches
it. If a backend resumes later, that backend owner integrates the current CLI
and refreshes its build record and firmware handoff.

Define restart/session detection and request-versus-operation terminal records
before the Python runner is written. An accepted `job start` response is not a
completed operation; request IDs, tokens, progress and terminal operation results
have distinct roles. The runner must detect incompatible schema, old boot/session
records and unavailable firmware identity instead of mistaking a matching core
library version for a matching image.

Use strict bounded UTF-8/ASCII line parsing and finite output buffers; no
hidden device access on help. JSONL record or equivalent must include
session/nonce, firmware version and device selected model, reported ID,
command/request ID, operation token where applicable, observation timestamp,
status, side effects and captured raw words. Async progress is not completion;
every accepted request must have a correlated terminal result.
Immutable firmware/model metadata may live in a session header, referenced by
session ID on each record. Mutable observations, request IDs, tokens and status
remain on the relevant records; no undocumented omission of required provenance.
Python must reject stale, out-of-order, mixed-session, truncated and malformed
responses and record exact source/firmware/fixture identity, raw transcripts
and terminal verdicts. No absent board is a passing HIL run.
Count host requests/results and observed ready indications, not unknowable
missed or duplicate physical conversions. Repeated temperatures are valid.
Stage 39's `tools/hil_tmp11x_runner.py` needs pyserial only in physical mode;
host parser/subprocess tests remain standard-library-only. Stage 40/41 evidence
belongs in `docs/hil/<date>-<fixture>/`, or a committed summary/hash inventory
of externally retained raw logs. Ignored local logs alone are not durable evidence.
