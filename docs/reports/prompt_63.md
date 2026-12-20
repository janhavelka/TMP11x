# Stage 63 — Audit of bus commands, EEPROM programming and the runner

**PARTIAL · 2026-12-20.** Exact-commit CI is blocked. Keep stage 64 closed
to physical trials. [Stage 68](../prompts/HANDOFFS.md) owns release preparation.

## Inputs and scope

Reviewed clean `main` at `ec59ccc35d2863eff03224c533dc17bbb15ba37f`,
equal to cached `origin/main`. Read the original
[59](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/59_bus-level-commands.md),
[60](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/60_eeprom-programming.md)
and [61](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/61_cli-runner-full-features.md)
prompts at `2b07501` and checked the intervening Wire and Windows fixture
changes. Applied the [commissioning states](../eeprom-and-reset-policy.md#commissioning-and-power-on-defaults)
and [bus contract](../api-contracts.md#stage-59-bus-operations).

| Input | Checked implementation |
|---|---|
| `bus-commands` | `src/GeneralCall.cpp`, `AlertResponse.cpp`, `RegisterTransport.cpp`, `DeviceEvidence.cpp` and the Wire, IDF and shared bus adapters |
| `eeprom-programming` | `src/Programming.cpp`, `PowerOnImage.cpp`, `Scratch.cpp`, register fake and six-model traces |
| `cli-full-features` | `examples/common/Tmp11xCli.cpp`, CLI operations and observations, `ProgramJournal.cpp`, S3 profiles and golden transcripts |
| `hil-runner-v2` | `tools/hil_tmp11x_*.py` grant, budget, owner, PROGRAM, segment and image checks against compiled fixtures and serial doubles |

Rechecked the [pinned TI PDFs](../reference/manifest.json) at SBOS740A
pp. 6, 15–31, 35, SNOSD82D pp. 7, 16–32, 34 and SNIS236 pp. 8, 18–26,
29, 32–39. Preserve the TMP116 startup BUSY conflict and independent
startup wait. Use the register maps for 07, EEPROM3 on TMP116/N and
OFFSET on TMP117/M/N and TMP119. Protect all mapped data words. The
7 ms wait precedes BUSY polling. TI gives no programming maximum and
does not assign the 1,000-write minimum to each location.

Clean read-only siblings were TMP1x2 `0d5b1ab` and 24Cxx `104dd7e`.
Kept the bounded callback and firmware identity checks. Neither the
TMP1x2 standalone broadcast nor external EEPROM write timing supplies
this driver's segment admission or completion evidence.

## Independent review and fixes

Three parallel read-only reviews covered separate paths. Rechecked the
findings against source and tests on the working tree.

1. **Programming trace.** The CLI requires explicit nonvolatile consent
   and traceability acknowledgement for data. The runner matches the
   physical unit, exclusive grant, words, budget, reload and restoration.
   It captures the preimage and reserves both sessions under lock before
   dispatch. Flushed atomic replacement and the independent checkpoint
   preserve both charges. A crash with an outstanding intent or DISPATCH
   blocks replay. Only a committed PENDING power-cycle result can finish
   on a fresh boot. A lost ACK at 08 keeps bit 256 issued, failed and
   ambiguous. Timed idle cannot lift the reset veto. After a witnessed
   cycle, ID, startup and locked idle precede each issued word's readback.
   Both runners stopped too early on a complete mismatch. They now capture
   the nine-word image and attach ID and all shadows to each issued write.
   Matching or differing ambiguous readback leaves both holds and no
   restoration. Partial readback still stops without another scan.
2. **Bus and image trace.** ARA ends normally only on an identified
   address NACK at 0x0C with zero bytes. Data with a NACK, a mux failure
   or an opaque error leaves the scan indeterminate. Repeat, capacity and
   deadline preserve the prefix. Unclassified empty receives leave the
   adapter available. Identified timeouts and bus faults retire it.
   General call checks every listed slot, alias and session before 00:06.
   Any possible dispatch invalidates all listed instances, including TEMP
   selection. Aggregate ACK proves no individual reload. Retained reads
   require owned TEMP publication and use the normal read-clear path.
   Ordinary profiles exclude destructive commands. Receipt validation
   missed scratch markers in v1 and ordinary v2 ELFs. It now checks both
   BIN and ELF outside the dedicated v2 profile. The 52 accepted v1 rows
   remain unchanged, including four with historical trace support.
3. **Core and fake.** Partial requests could combine valid input settings
   with omitted defaults to invert THERM limits. Admission now checks the
   signed merged target against a qualified image before I²C. A BUSY final
   guard now requires another locked guard, shutdown readback and final
   guard. Invalid restart records retain the veto for impossible unlock
   results and fully selected inverted THERM targets. The six-model tests
   cover equality, crossed ALERT limits, changed mode and lost completion.

## Verification

Local verification is in progress under `build/63`.

## Handoff

`audit-59-61` is this report. Git fetch could not write `.git/FETCH_HEAD`.
GitHub refused the sandbox connection for this repository and both
siblings. Escalation requests failed. Live upstream status is unknown.
AgentCore owns commit and push. Check all eight jobs of the
[workflow](../../.github/workflows/ci.yml) on its exact final SHA, including
clean image receipts, flash sets and the pinned package sketch. Earlier
green runs do not cover the edits. No physical fixture access, uploads,
programming, bus commands, inventory promotion or release work occurred.
