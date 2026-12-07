# 60 — Implement EEPROM programming, power-on defaults and general-purpose words

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [59](59_bus-level-commands.md), [24](24_readonly-eeprom.md), [25](25_per-device-reset.md).
Produces: `eeprom-programming`.
Consumes: `bus-commands`, `readonly-eeprom`, `device-reset`, `adopt-api`, `full-feature-contract`, `variant-fixtures`, `register-fake`.

## Objective and boundaries

Let an application store its configuration as power-on defaults and write
the general-purpose EEPROM words, through one explicit programming session
and an independently guarded scratch path, exactly as the stage 56 contract
freezes them. The main use is program once, then adopt with zero writes at
every later boot. Ordinary initialization, settings and recovery never write
`0x04` or an EEPROM data word, and nothing programs implicitly or on every
boot.

## Source audit

Use the stage 56 contract and recheck the flow on TMP116 SBOS740A pp.6,
17–18, 24–31; TMP117 SNOSD82D pp.7, 18–19, 25–32; TMP119 SNIS236 pp.8,
20–21, 32–39. Read the EEPROM-unsafe latch and guard code listed in
[prompt_56](../reports/prompt_56.md), the read-only EEPROM API from stage 24,
`SensorSettings::managedOffsetCounts` and the register fake.

## Complete implementation work

- Register fake: nonvolatile cells per model, unlock state, busy duration,
  ignored writes during reload per model, reload on power-on and general-call
  reset, endurance counting, and power-loss injection where the scenario
  chooses the outcome (old, new or unknown word; EUN state) and the driver
  must report it as unknown. Writes to `0x04` and the data words fail the
  fixture unless a test enables the session gate (inside an EUN=1 window the
  session opened) or the scratch gate (locked and idle); a scratch-gated
  write at EUN=1 or BUSY=1 fails the fixture. Ordinary-route EEPROM writes
  still fail it.
- Private write purposes for unlock and program bound to a session token,
  and a separate typed purpose for scratch writes. Outside the owned window
  keep the sticky EEPROM-unsafe behavior.
- Adapters: separate session and scratch write classes in the Arduino,
  native IDF and shared-bus allowlists, each behind its own enable that is
  off by default, with adapter tests for each setting.
- Ledger: switch the stage 56 operation records from `planned` to
  `enforced` for exactly the paths the code admits; the ordinary `policy`
  values and their regressions stay unchanged.
- Session: the stage 56 locked shutdown entry, unlock with readback, one
  location per write, the documented wait then `0x04` busy polling under an
  owner deadline and the three persistent states. Program CONFIG with
  MOD=01 unless stage 56 recorded evidence permitting a continuous start for
  this model; then program it last. Offer the general-call finish only from
  *idle awaiting reload*, never after a busy timeout or an ambiguous program
  write. If BUSY never clears within the deadline, report an unresolved
  state, offer no reset and leave a power cycle to the application with an
  unknown outcome. Never start a session from a foreign EUN=1 and never
  retry an ambiguous write.
- `programPowerOnDefaults(settings, fields, ...)`: plan only the selected
  fields (CONFIG bits 10:2, THIGH, TLOW, and OFFSET only when
  `managedOffsetCounts` is engaged on TMP117/M/N or TMP119). Compare a
  same-target power-on image, read after a documented reload under
  uninterrupted ownership, before the locked shutdown write; if every
  selected word matches, finish with no write and no unlock. Without such an
  image program every selected word; an absent image never adds OFFSET or
  data words. Report programmed, skipped and failed words. After the reload,
  read back and compare every programmed word individually.
- `readPowerOnImage(...)`: after a caller-asserted reload with no write
  since, read `0x04`, `0x01`–`0x03` and `0x05`–`0x08` once each,
  interpreting `0x07` by the model map, and leave the instance
  uninitialized. It never emits bus-wide traffic. Add a bus-silent
  comparison of an image with desired defaults.
- General-purpose words: persistent writes inside a session and locked
  scratch writes, each with an explicit traceability-loss acknowledgement and
  a prior read of the original words returned to the caller. Each scratch
  write takes its own operation-local `0x04` guard immediately before the
  write. Reuse the existing EEPROM word readers for the raw unique-ID words
  with the conservative per-model protection mask.
- Capability flags for the storable CONFIG mask, programming and the
  traceability protection mask per model, as stage 56 decided.
- A cooperative job kind for the session; seven programmed words take at
  least about 49 ms plus the reload.
- Update Doxygen, the EEPROM and reset policy, README, troubleshooting and
  the endurance guidance. Record CLI routes for stage 61.

## Verification and exit criteria

Literal traces on all six models: full and partial programming; no image;
all equal with no unlock; target replacement; unmanaged OFFSET preserved;
continuous-start refusal without evidence; busy timeout leaving state 1; an
ambiguous transport failure at each write including the last, with no retry;
power loss at each step; EUN already set; guard failures; traceability
acknowledgement refusal; scratch writes and their reload; a general call
refused for a possibly busy participant; finishing after result consumption
and after a simulated MCU restart; job cancellation with possible unlocked
state. Prove that ordinary routes still write nothing to `0x04` or an EEPROM
data word: traces pass with `0x04` guard and shadow reads and fail on an
injected unlock or program frame. Run the full native suite, the UBSan trap
build and the affected firmware links.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md). Have an independent reviewer challenge the
session state machine before closing.

## Checkpoint and report

Write `docs/reports/prompt_60.md`. Update `docs/prompts/PROGRESS.md`, the
report index and coverage rows X01, R13–R16 and F05, commit and sync on the
existing branch, and verify synchronization.
