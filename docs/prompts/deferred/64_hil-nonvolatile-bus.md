# 64 — Qualify adoption, EEPROM programming and bus-wide commands on hardware

Apply [COMMON.md](../COMMON.md) and root [AGENTS.md](../../../AGENTS.md). Phase: **Physical fixture qualification**. Type: **physical**.
Prerequisites: [41](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/41_hil-volatile-soak.md), [61](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/61_cli-runner-full-features.md), [63](https://github.com/janhavelka/TMP11x/blob/2ca7a78ebc9e7c13f5f3ef69a141ab384b603cc8/docs/prompts/63_audit-59-61.md), [73](https://github.com/janhavelka/TMP11x/blob/efc2c93d7e374715e096249751cdb623d669e75d/docs/prompts/73_chip-test-routes.md).
Produces: `nonvolatile-hil-record`.
Consumes: `volatile-hil-record`, `cli-full-features`, `hil-runner-v2`, `eeprom-programming`, `bus-commands`, `audit-59-61`, `chip-test-routes`.

## Objective and boundaries

Qualify the new operations on an authorized fixture and gather fixture
observations for the silicon unknowns that stage 56 left open. EEPROM
programming consumes endurance and can overwrite the factory traceability
ID; general-call reset reaches every device on the segment. Run each action
only under an owner grant that names it for the exact unit, fixture, bus
participants and reload path, and use each grant only for its named action.
Without such a grant the campaign is NOT RUN.

The [December 22 COM3 trials](../../hil/2026-12-22-likal-coils-u2-com3/stress.md)
covered warm adoption, retained TEMP, comparator reset and reset issuance.
Check the [unperformed cases](../../hil/2026-12-22-likal-coils-u2-com3/stress.md#unperformed-cases)
and [new runner checks](../../reports/audit-corrections.md#independent-recheck)
before planning additional work. Historical comparator results cannot
establish a witnessed THIGH reload.

## Source audit

Read the stage 56 unknowns, the stage 40 and 41 fixture records, the stage
61 runner entry points and the original grant. Identify every device on the
segment and whether it reacts to general call; behind a mux record the
selected channels. The [serial segment route](../../testing.md#direct-serial-segment)
admits one direct ESP32-S3 target at 0x4B and 100 kHz with no peers.
The [host rehearsal](../../testing.md#segment-rehearsal) models two devices
and an alias. Physical routed, mux and multi-responder cases stay NOT RUN
until a reviewed route, wiring, participant evidence and grants cover them.

## Complete implementation work

- Recheck the [stage 73](https://github.com/janhavelka/TMP11x/blob/efc2c93d7e374715e096249751cdb623d669e75d/docs/prompts/73_chip-test-routes.md) route and image
  evidence against the current tree, including any later scope changes.
  Apply the [review and CI gate](../HANDOFFS.md#physical-retests) before access.
  Name each campaign's stock runner entry point from 61, 67 or 73. A campaign
  without one is NOT RUN; do not use a hand-written bench driver.
- Before any volatile change, after a documented reload under its own grant,
  capture the power-on image as the original stored defaults. Record the
  participants, the CONFIG and TEMP read order and any flags those reads may
  consume.
- Adoption with zero writes after a power cycle and after a warm MCU restart.
- On a separately authorized quiescent shutdown fixture, verify v2
  trigger-only issuance after adoption. Require exclusive observation and
  volatile scope. Check CONFIG once after timely acknowledgement. No
  polling to completion, retry or restoration write. Leave managed shots
  separate. Do not assume quiescence from MOD alone.
- For all three addressed reset trials require exclusive `observe`,
  `volatile` and `addressed-reset` scope on a supported model.
  Run `--reset-unverified`
  alone only if loss of volatile settings is authorized. Verify preflight,
  issuance and passive evidence only. No restoration or automatic retry.
  Resolve uncertainty independently before any further operation.
  For the verified comparator trial use `--campaign reset` on its own
  qualified baseline. Check the routing change, match to the initial
  register values after reset, loss of trust and verified restoration.
  The comparison alone establishes neither stored defaults nor relock.
- For the THIGH-marker addressed reset trial, the standard comparator
  trial and issuance-only path cannot substitute. Require the dedicated
  offline-tested route or record NOT RUN. On the qualified route,
  write a THIGH marker distinct from the captured stored THIGH, reset, read
  back, then restore and verify the original live THIGH.
- With a nonvolatile grant that states the per-location budget and names the
  reload path, reserve both program and restore cycles before unlocking.
  Keep the protected pair uninterrupted. After programming and again after
  restoring the original stored defaults, require a witnessed reload and
  locked power-on image readback with zero-write profile checks. The
  protected stream cannot adopt. Record separate zero-write adoption
  only with continuity to the same image, otherwise mark it NOT RUN.
  For BUSY record the last-busy and first-clear
  timestamps and their resolution; a clear first poll after the 7 ms wait is
  only an upper bound.
- The `0x0000` relock and the unlocked-CONFIG live-effect experiments have
  no stage 60 or 61 route. Require a dedicated grant, an independently
  reviewed stock runner route with offline tests and an admitted image.
  A grant alone cannot enable a bench script. The route must unlock,
  make one test write, read back and finish with a documented reload
  as cleanup, with the cycle reserved. Otherwise
  record them NOT RUN and keep the stage 56 uncertainty, including the
  refusal of continuous-start defaults.
- Run [locked scratch](../../testing.md#locked-scratch-campaign) alone
  on a dedicated admitted image. Require exclusive `observe`, `volatile`
  and `traceability-loss` scope binding the stable physical unit, exact
  index and raw value. Preserve the preimage before dispatch. Confirm
  lock, shadow readback and subsequent authorized reload independently.
  Writes to the general-purpose words only under a separate
  `traceability-loss` grant, after backing up the original words.
- With named `general-call-reset` and `alert-response` grants: general-call
  reset with every listed instance invalidated; ARA with zero, one and
  several responders where ALERT is wired. For ARA, identify every
  participant, obtain volatile scope for limit, mode or routing changes,
  observe the physical pin and record the read order.
- Retained TEMP reads against the ordinary read path.
- Stop on ambiguous outcomes, changed identity or lost continuity. Keep
  preimages, charges and outstanding holds. Never retry a write or assume
  restoration. Resolve state independently under the applicable guards.
  Preserve separate primary and restoration outcomes, raw transcripts,
  JSON and counter snapshots per the HIL conventions.

### Recommended defaults (proposed 2026-12-07)

The owner's grants override these.

- **Unit and fixture.** A sacrificial TMP117 on its own breakout and bus, not
  a production head. Wire ALERT to a GPIO and switch the supply from a GPIO
  or a controllable USB port, so each reload is a scripted power cycle.
  Several-responder ARA and general call need at least one more TMP11x at
  another address on that bus and no other devices. On the stage 40 head
  (peers `0x2A`, `0x3C`, `0x50`, `0x51`, `0x54`; ALERT not connected) run
  only adoption, addressed reset and retained reads; general call and ARA
  stay NOT RUN there.
- **Budget.** At most four program writes per location for the whole
  stage, including the relock and unlocked-CONFIG experiments, each
  reserved before unlock. Zero on a production unit.
- **Order.** Power cycle and capture the power-on image; adoption after a
  power cycle and after a warm MCU restart; addressed reset; retained reads;
  then programming of THIGH and TLOW with power-cycle reloads, restoration
  of their captured values and verification after a second reload. CONFIG
  programming and restoration stay NOT RUN by default: a captured
  continuous-start CONFIG such as `0x0220` needs the evidence stage 56
  requires. The relock and unlocked-CONFIG experiments come last, only on a
  sacrificial unit whose stored CONFIG need not be restored, each with one
  reserved cycle.
- **Traceability.** Back up the general-purpose words first. Scratch and
  persistent writes to those words both need a `traceability-loss` grant
  naming the unit (stage 61); scratch writes cost no cycle and a reload
  restores them. Without that grant both stay NOT RUN.
- **Stops.** If BUSY is not clear within the 100 ms deadline, keep polling
  `0x04` read-only for up to 1 s before any power cycle. Stop on that
  expiry, a readback mismatch after reload, an unexpected identity or any
  unexpected reaction to general call: record the unknown outcome and spend
  no further cycles.

## Verification and exit criteria

Report separate verdicts for power-on capture, adoption, trigger-only,
comparator reset, THIGH-marker reset, unverified reset issuance, retained
reads, locked scratch, each programming and reload experiment, general
call and ARA, each scoped to unit, revision and
fixture, with actual runner transcripts. Record each campaign without a
grant or entry point as NOT RUN. Any unexpected device reaction to general
call stops bus-wide work. Record results as ledger fixture observations;
they do not resolve TI conflicts, and a new library path they enable needs a
follow-up stage.

## Documentation and delegation

Follow [COMMON.md](../COMMON.md), [VERIFICATION.md](../VERIFICATION.md) and
[DELEGATION.md](../DELEGATION.md).

## Checkpoint and report

Write `docs/reports/prompt_64.md` with the fixture, grant scope, cycles
used, results and remaining unknowns. Update `docs/prompts/PROGRESS.md`,
the coverage rows and the ledger fixture observations, commit and sync on
the existing branch, and verify synchronization.
