# TMP11x diagnostic protocol v1

The host fixture runs the same C++17 command processor intended for the two firmware consoles. On connection the owner supplies a boot identifier, image metadata and a bus-silently bound device. The processor emits a session header and waits for input. The first sensor transfer requires an explicit command. Stage 38 attaches the processor to firmware and implements the reserved commands below. [Observation fields](cli-observations.md) · [Host tests](testing.md)

## Request framing

Send an ASCII line of the form `Q1 SESSION REQ COMMAND [ARG ...] *CHECKSUM`. Use one space between tokens. The maximum is 256 bytes before the delimiter and 24 tokens before the checksum. Terminate with CR, LF or CRLF. Empty lines are ignored. Input outside printable ASCII, including tab, NUL or backspace, invalidates the whole line. A partial input chunk is retained. An unterminated request at stream EOF, an overlength line or an announced receive gap cannot execute a prefix or suffix. After an overrun the processor discards input through the next delimiter.

The checksum is eight lowercase hexadecimal digits. Start with the unsigned 32-bit value 2166136261. For each ASCII byte from the initial `Q` through the final byte of COMMAND or its last argument, XOR it into the accumulator, then multiply by 16777619 modulo 2³². Exclude the space before the asterisk, the checksum and the delimiter. Replies use the same checksum starting at `R`. This check detects accidental corruption. Fixture access and authorization are the application owner's responsibility.

SESSION is the supplied unsigned 64-bit nonzero boot nonce in decimal. REQ is a nonzero unsigned 32-bit decimal number. Each session-qualified request must exceed the previous accepted ID. A valid envelope consumes its ID even if the command fails validation or the driver returns an error. Repeating an ID cannot execute the command again. All decimal arguments use their shortest representation, including zero and signed counts. Leading plus, leading zeroes, fractions and negative zero are invalid.

A listener that missed the initial header can send the following passive bootstrap request. Only this exact command accepts session zero. Its response echoes the chosen request ID, carries the actual session and returns the last accepted ID in `last_req`. Bootstrap preserves the watermark. For a live campaign require a nonzero session, matching protocol, selected model/address and identified firmware. A changed boot nonce invalidates pending requests and operation tokens. After an uncertain transport outcome, re-establish identity and inspect state before considering further commands.

```text
Q1 0 1 version *2eb86a90
```

For example, the following two lines are complete requests for session 42. The first inspects attempt counters, the second explicitly reads TEMP.

```text
Q1 42 1 xfer *47abf8a5
Q1 42 2 read *383390c7
```

## Reply framing

Each output line begins at column zero and ends with ` *CHECKSUM\n`. The limit is 1,024 bytes including LF. There is no echo, prompt, color or unsolicited periodic output. Fields are space-separated `key=value` pairs. Keys are unique within a record. Values are printable ASCII tokens. A literal `null` marks unavailable evidence. A valid zero tick, zero ID word or false flag has its own numeric value.

The common envelope has this order:

```text
R1 session=S seq=K req=R cmd=C type=T index=I model=M addr=A id=D
```

- `seq` counts emitted records from 1 within the boot. `req` echoes the request. Session headers and uncorrelated framing errors use 0. `cmd` is the canonical command, or null for a header, framing error or unknown command. `model` is the selected BOM model, `addr` its decimal seven-bit address and `id` the last complete observed ID or null. Reading these fields never probes the sensor.
- `type=session` announces the boot. It and the terminal response to `version` carry `protocol=1 library=... firmware=... build=... target=... last_req=...`. The library value comes from the linked core. The application supplies the firmware source revision and build/image identity (up to 96 bytes each) and target (up to 64 bytes). Each uses printable non-space ASCII excluding `=` and `*`. Missing or unrepresentable application metadata is null. A matching library version alone does not identify a firmware image.
- `type=row` carries a command-specific observation. `index` starts at zero. `type=end` is the **terminal request result**. Its index and `rows` equal the number of preceding rows for this request. It includes `status` (the symbolic driver error name), signed `detail`, then command fields. Failed multiword commands may have useful preceding rows. Accept success only after all indexed rows and the matching complete OK terminal. Stage 37 emits at most ten rows per request.
- `type=error` reports an uncorrelated framing or transport failure in `reason`, with index zero. Reasons are `invalid_byte`, `line_too_long`, `rx_loss`, `unterminated`, `envelope`, `checksum`, `session`, `request_order`, `invalid_write_count` and `output_loss`. A detected field overflow after command execution produces a correlated WORK_LIMIT terminal with `reason=output_loss`. Failure to deliver evidence leaves the request unresolved.
- For stage 38, a successful `job start` request terminal carries the accepted `token` and `kind`. It acknowledges admission only. A `job result TOKEN` request delivering a retained result emits a distinct `type=operation` record with its index, `token`, `kind`, `op_status`, `write_possible`, `last_physical_status` (or null) and any captured sample/observation fields. The following request terminal counts that record. Its status describes retrieval. Only `op_status` gives the operation outcome. A `jobs` snapshot, a poll in progress and an admission acknowledgement cannot deliver an operation result. A token denotes the issuing device and serial within this boot.
- Reject a partial line, checksum error, duplicate field, missing required field, skipped or duplicate sequence/index, foreign request/boot, unknown record type or incompatible schema. A listener joining mid-boot takes its first validated bootstrap reply as its sequence baseline. Additional named fields within v1 can be ignored. Preserve raw transcripts, including failures.

The owner calls `feed` with received bytes, retains its unconsumed suffix, and calls `drain` with a writer that returns the number of bytes accepted. Each call processes at most 64 bytes. One response can be outstanding. While it drains, `feed` returns zero. The processor captures model, address and reported ID once after dispatch so a later rebind cannot relabel queued words. The sender retains a short-write suffix, including across zero-progress turns. A dropped input span must be reported with `inputLost()` at its position in the stream. At true EOF, drain outstanding output, feed any remaining bytes, call `endInput()` and drain again. Keep owner-loop polling and console flow control outside driver callbacks. [Bounded interface](../examples/common/Tmp11xCli.h)

## Implemented command grammar

Commands and arguments are case-sensitive. Each line in this table is exhaustive. Invalid syntax or an unknown command returns INVALID_PARAM before device I/O. Correct syntax for a reserved command returns UNSUPPORTED. Operational `help` lists the implemented forms.

| Command | Effect and bound |
| --- | --- |
| `help`, `version`, `model`, `addr`, `caps`, `health`, `settings`, `jobs`, `bus`, `latest`, `xfer` | Passive, zero sensor transfers. Settings describes the desired profile and its trust. Latest preserves the cached acquisition evidence. Jobs observes the driver's last serviced slot even after its deadline. Xfer reports software attempts since boot, including failures. |
| `read` | One TEMP observation. A bound-only register read consumes DATA_READY and leaves the managed cache untouched. A successful managed latest acquisition publishes its sample with no proof of a new conversion. |
| `read --fresh` | One bounded synchronous continuous-mode try through the driver. Requires managed mode and readiness evidence. No implicit trigger, wait loop or profile change. |
| `identity`, `config`, `status` | One addressed ID or CONFIG read. CONFIG acknowledges DATA_READY and, in alert mode, comparator flags. Retained software alert evidence is available alongside the observation. |
| `dump` | One sequential identity-first register snapshot, up to ten words. A failure stops acquisition and retains earlier evidence. |
| `eeprom` | Identity, lock/busy and up to four model-mapped volatile shadows. Each word has its own observation time. No register-data writes. |
| `discover` | At most four explicitly authorized candidate ID reads through application-supplied bindings. Never implicit. Active/pending ownership prevents discovery. A compatible response alone cannot establish the exact part. |

## Reserved command grammar

In the table, `model` is exactly TMP116, TMP116N, TMP117, TMP117M, TMP117N or TMP119. `addr` is 72–75 in decimal or one of `0x48 0x49 0x4A 0x4B`. `ms` is 1–2147483647 milliseconds. `counts` is a signed 16-bit integer in units of 1/128 °C. `offset-value` is `unmanaged` or `counts`. Selectors and arity have no implicit defaults except the explicit query and watch forms below.

| Command | Stage 38 operation |
| --- | --- |
| `bind model addr`, `unbind`, `end` | Bus-silent binding or teardown, guarded by slot ownership. Bind requires both arguments and uses the board binding hooks and default SensorSettings. End retains binding and desired profile. Unbind removes them. |
| `begin`, `recover`, `invalidate` | Begin or recover the owned profile under guarded operations. Invalidate calls the bus-silent `invalidateDeviceState()`. FIRST_ACK is internal. After external power loss cancel/take any job, invalidate, restore stable power, then explicitly recover. All startup seed/time arguments are invalid. |
| `mode continuous\|shutdown`, `shutdown` | Guarded persistent desired-mode change. Standalone shutdown is an exact alias for mode shutdown. |
| `cycle code`, `avg samples`, `limits low-counts high-counts` | CONV code 0–7, averaging 1/8/32/64, or both limit words in low/high order. The driver validates the complete profile, including therm hysteresis order. |
| `alert comparator polarity pin` | Comparator is alert/therm, polarity low/high, pin threshold/ready. |
| `offset offset-value` | Opt into a guarded hardware offset where supported, or release management without overwriting calibration. |
| `oneshot ms`, `reset` | Explicit bounded guarded one-shot, or typed model-gated addressed reset. One-shot requires desired shutdown and its own guarded baseline. |
| `job start kind ms` | Kind is init/recover/read/tryfresh/oneshot. The finite operation deadline starts at admission and includes time spent waiting for the host. |
| `job start configure ms mode code samples low-counts high-counts comparator polarity pin offset-value` | Full desired profile in the same units and domains as the individual settings commands, using the existing binding. |
| `job auto`, `job auto 0\|1`, `job step` | Query/set automatic polling. Default is 1. One automatic owner turn or one manual step has a one-transfer budget. Manual mode preserves the admission deadline. |
| `job cancel`, `job result token` | Bus-silent cancellation or take of the matching retained operation. Token is a decimal serial from 1–4294967295. Report any earlier possible hardware effect. |
| `watch n ms`, `watch n ms --oneshot timeout-ms`, `stop` | Finite count 1–65535 and positive interval in milliseconds. Default observes TEMP. Explicit one-shot uses the supplied positive deadline for each sample. Stop cancels scheduling without I/O and reports partial effects. |

EEPROM data and its volatile shadows remain read-only. There is no raw write, general-call reset or alert-response route. A future explicit restoration must use the authorized guarded settings paths and account for any original unmanaged offset. [Lifecycle and campaign contract](prompts/CLI_CONTRACT.md)
