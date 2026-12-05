# 60 — Implement EEPROM programming, power-on defaults and general-purpose words

Apply [COMMON.md](COMMON.md) and root [AGENTS.md](../../AGENTS.md). Phase: **Full chip-feature extension**. Type: **software**.
Prerequisites: [59](59_bus-level-commands.md), [24](24_readonly-eeprom.md), [25](25_per-device-reset.md).
Produces: `eeprom-programming`.
Consumes: `bus-commands`, `readonly-eeprom`, `device-reset`, `adopt-api`, `full-feature-contract`, `variant-fixtures`, `register-fake`.

## Objective and boundaries

Let an application store its configuration as power-on defaults and write
the general-purpose EEPROM words, through one explicit programming session.
The main use is program once, then adopt with zero writes at every later
boot. Ordinary initialization, settings and recovery never unlock or program
EEPROM, and nothing programs implicitly or on every boot.

## Source audit

Use the stage 56 contract and recheck the flow on TMP116 SBOS740A pp.6,
17–18, 24–31; TMP117 SNOSD82D pp.7, 18–19, 25–32; TMP119 SNIS236 pp.8,
20–21, 32–39. Read the EEPROM-unsafe latch and guard code listed in
[prompt_56](../reports/prompt_56.md) and the read-only EEPROM API from stage 24.

## Complete implementation work

- Extend the register fake with nonvolatile cells per model: unlock state,
  busy duration, writes ignored during reload, reload on power-on and
  general-call reset, endurance counting and power-loss injection during
  programming. Only an open session may write `0x04` or the EEPROM words;
  ordinary routes still fail the fixture.
- Add private write purposes for unlock and program bound to a session
  token, a separate typed purpose for scratch writes outside the session,
  and an owned unlocked window that ordinary operations cannot use. Outside
  the window keep the sticky EEPROM-unsafe behavior.
- Adapters: add a session write class to the Arduino, native IDF and
  shared-bus write allowlists behind an enable that is off by default, with
  adapter tests for both settings.
- Switch the ledger write policies for 0x04–0x08 from planned to opt-in,
  with checker regressions.
- Session: exclusive ownership, completed startup, `0x04` EUN=0/busy=0,
  volatile shutdown written while locked, unlock with readback, one location
  per write, the documented wait then busy polling of `0x04` under an owner
  deadline, no write while busy and no CONFIG reads that consume flags.
  Program CONFIG last. End in a "programmed, awaiting reload" state that
  refuses every write until the application asserts a reload through the
  stage 59 general-call reset or a power cycle, then read back. Use another
  reload path only with stage 56 or fixture evidence. A failure reports
  whether the device may still be unlocked and offers the documented finish.
  Never start a session from a foreign EUN=1.
- `programPowerOnDefaults(settings, ...)`: skip a storable word (CONFIG bits
  10:2 with MOD 00/01, THIGH, TLOW and OFFSET on TMP117/TMP119) only when it
  matches a power-on image read after a documented reload with no write
  since; otherwise program every storable word. Report programmed, skipped
  and failed words. After the reload, adoption from stage 57 verifies the
  result.
- General-purpose words: volatile scratch writes while locked and persistent
  writes inside a session, each requiring an explicit traceability-loss
  acknowledgement. Read and return the original words first. Reuse the
  existing EEPROM word readers for the raw unique-ID words with a per-model
  traceability word mask; do not decode the undocumented layout.
- `readPowerOnImage(...)`: after a reload the caller asserts (general-call
  reset or power cycle) with no write since, read `0x04`, CONFIG, THIGH,
  TLOW, OFFSET and the general-purpose words and leave the instance
  uninitialized. It never emits bus-wide traffic itself. Add a bus-silent
  comparison of an image with desired defaults.
- Never issue the addressed reset while EUN=1, because it is a CONFIG write
  and would program that location.
- Add capability flags for the storable CONFIG mask, programming and the
  traceability word mask per model, as stage 56 decided.
- Add a cooperative job kind for the session; seven programmed words take at
  least about 49 ms plus reload.
- Update Doxygen, the EEPROM and reset policy, README, troubleshooting and
  the endurance guidance. Record CLI routes for stage 61.

## Verification and exit criteria

Literal traces on all six models: full and partial programming, skip when
equal, busy timeout, power loss at each step, EUN already set, guard
failures, traceability acknowledgement refusal, scratch writes and reload,
job cancellation with possible unlocked state. Prove ordinary routes still
emit no EEPROM traffic. Run the full native suite, the UBSan trap build and
the affected firmware links.

## Documentation and delegation

Follow [COMMON.md](COMMON.md), [CONVENTIONS.md](CONVENTIONS.md),
[ENGINEERING.md](ENGINEERING.md), [VERIFICATION.md](VERIFICATION.md) and
[DELEGATION.md](DELEGATION.md). Have an independent reviewer challenge the
session state machine before closing.

## Checkpoint and report

Write `docs/reports/prompt_60.md`. Update `docs/prompts/PROGRESS.md`, the
report index and coverage rows X01, R13–R15, commit and sync on the
existing branch, and verify synchronization.
