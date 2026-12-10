# Stage 41 — Volatile hardware qualification and soak

## Scope and authority

One owner-confirmed TMP117AIDRVR at 0x4B on the Likal_coils head, COM3,
direct bus with passive peers 0x2A, 0x3C, 0x50, 0x51 and 0x54, 400 kHz (main
rate) and 100 kHz. The owner granted volatile writes on 2026-12-08 ("you have
my permission for volatile writes (and also for all others too if these are
not tested) / No alert and no other hardware at the bench, defer these"). The
stage 40 restrictions stayed: COM3 only, 0x4B only, 400 kHz or below, no
general call, no EEPROM write. Each run's reviewed interpretation binds the
original digest to its exact selection. [Evidence record](../hil/2026-12-08-likal-coils-u2-com3/README.md)

The stage 41 read-only soaks ran on 2026-12-07 under the stage 40 grant: 8 h
at 400 kHz and 1 h at 100 kHz. In those two runs, a CONFIG read fell in the predicted conversion window for
all 20 inferred missing READY indications. The sensor exposes no conversion
counter, and the bench had no independent end-of-conversion trace.
[Soak record](../hil/2026-12-07-likal-coils-u2-com3/README.md#cause-a-config-read-coinciding-with-the-end-of-conversion)

## Results

| Recipe row | Evidence | Verdict |
| --- | --- | --- |
| Identity, EEPROM lock, baseline capture | Every mutating baseline: ID `0x0117`, EEPROM_UL locked and idle at every snapshot, baseline persisted before the first write | PASS |
| Mode and managed one-shot | Shutdown, three shots per rate with two attributed writes each; MOD reads 11 after a completed shot | PASS; MOD during a shot NOT RUN |
| Cycle and averaging | Cycle trial (CONV 5) at both rates; conversion time 15.6–16.2 ms per conversion at AVG 1–64 | PASS |
| Partial-block abort | Shutdown at mid-block published no READY and kept TEMP; the first block after resume was a full one | PASS |
| Limits and alert latches | Alert HIGH latch, acknowledgement and re-arm; LOW latch; therm HIGH through reads, the hysteresis band and release | PASS |
| Alert routing and polarity | Each register combination set and read back | PASS for registers; pin level NOT RUN (ALERT not wired) |
| Offset | Raw preimage 0 captured; managed +1 °C shifted TEMP by 124–125 counts; exact word restored, read back, management released | PASS |
| Recovery | Bus-silent invalidate, recover replayed the profile | PASS; power loss and reconnect NOT RUN |
| Addressed reset | One write; power-on reload; driver reported the deliberate drift as `CONFIG_MISMATCH` and DIRTY | PASS |
| One-shot soak, 1 s requested interval | 3600 shots at 400 kHz over 68 min 35 s, 120 writes and 300 reads per 60-shot window, TEMP 21.83–22.13 °C, largest step 0.016 °C | PASS |
| Continuous READY soak | 8 h at 400 kHz and 1 h at 100 kHz (2026-12-07) | PASS |
| Sensor end state | Bound-only at the captured profile (CONFIG `0x0220`, THIGH `0x6000`, TLOW `0x8000`, OFFSET 0) | PASS |
| Controller firmware after testing | esptool verified the original `c563ed1` image and partition table in flash. Both resets reported a serial exception and the follow-up read returned zero bytes. | Flash contents verified. Final boot identity unverified. |

Three runs failed before issuing a sensor write. One observation refused a
boot with earlier writes. Two attempts failed while the board boot-looped
after a merged flash replaced the 4 MB partition table. All passing runs restored
their changes and the restoration was verified by readback.

## Follow-up on 2026-12-09

Under the owner's message extending the work to both boards and the IDF
version, the native IDF image passed every campaign at 400 and 100 kHz on the
COM3 unit, with a 600-sample READY soak and a 600-shot one-shot soak at
400 kHz. A second TMP117-compatible unit on COM18 passed every campaign
on Arduino and IDF at 400 kHz, plus watch, READY and one-shot soaks. At
100 kHz it passed the Arduino jobs campaign and a 3,600-shot soak. New jobs
coverage: `read --fresh`, every cooperative job kind, cancellation and a
stopped watch. At an empty address both adapters failed the first transfer
visibly (IDF `I2C_ERROR`, Arduino `I2C_SHORT_TRANSFER`), then latched the
fault with `I2C_BUS` and wrote nothing. Two runner defects found on hardware
were fixed: the averaging estimator aliased at the IDF console's coarser
polling, and the empty-address criterion ignored the adapters' fault latch.
[COM3 record](../hil/2026-12-09-likal-coils-u2-com3/README.md) ·
[COM18 record](../hil/2026-12-09-likal-coils-com18/README.md)

## Unattended series, 2026-12-09 and 2026-12-10

Under the owner's message to finish the unattended testing on both boards:

- Each READY soak collected 28,800 samples with zero data writes. The runner
  inferred 32 missed indications on COM3 and 35 on COM18 from long intervals.
- The COM18 Arduino watch collected 28,800 register samples with unknown
  freshness and zero writes.
- The COM3 IDF one-shot soak collected 28,800 fresh shots in 33,083.717 s
  from first to last. Each 60-shot window accounted for 120 writes and 300 reads.
- The second unit's campaigns at 100 kHz on both stacks.
- 20 iterations of all seven campaigns on each board.
- MCU reboot recovery: on COM3 with IDF at 400 kHz, on COM18 with Arduino at
  400 and 100 kHz.

Both endurance runs reported successful restoration. In the three passing
reboot trials, the powered sensor kept CYCLE 5 across an MCU watchdog reset.
Each new boot started bound-only with unknown trust and zero writes.
Averaging timing at AVG 1 was INCONCLUSIVE in every COM3 iteration. The IDF
console polls READY only every 10–14 ms against 16 ms blocks. Fewer than half
of the indications followed a cleared poll, which the timing verdict
requires. The fitted 14.6–16.2 ms stayed inside the datasheet's 13–17.5 ms. On
COM18 one of 20 iterations was INCONCLUSIVE, for a reason that runner revision
did not keep.

One runner defect was found and fixed in `79b3a7f`. esptool exits 1 after a
successful watchdog reset because the USB-Serial/JTAG port vanishes. The
runner stopped on that exit status and left the COM18 sensor at CYCLE 5. A
guarded `begin`/`end` in a later 100 kHz session restored CYCLE 4 and
verified the profile. The original 400 kHz run 093250 remains FAIL with
restoration BLOCKED. Run 093959 matches its preimage as a witness. Closing
the runner hold requires a fresh authorized readback. The revised runner
uses the joined boot to judge reset and records inconclusive iteration details.
[COM3 unattended record](../hil/2026-12-10-likal-coils-u2-com3/README.md) ·
[COM18 unattended record](../hil/2026-12-10-likal-coils-com18/README.md)

## Remaining evidence

NOT RUN: the ALERT pin level and electrical routing (not wired), MOD during an
active one-shot (no CLI route), power loss and reconnect (no power method),
other models (no hardware). COM3 has the owner-confirmed TMP117 and the
TMP117AIDRVR BOM entry. COM18 returned the same compatible ID. Its package
marking and exact grade are unverified. The owner deferred the ALERT wiring
and other hardware. Nonvolatile and bus-wide operations belong to stages 57–61 and 64.
The stage 34–36 adapter timing gates stay NOT RUN without a logic analyzer.

## Verification

Runner `35af3ec`–`aa4ac77` with 46/46 native tests at `aa4ac77`
(`cmake -E chdir build/host ctest -C Release --output-on-failure --no-tests=error`).
Physical runs: COM3, Arduino S3 images `74fb5da` (400 kHz) and `c563ed1`
(100 kHz) from the inventory, each run's summary and manifest under
`docs/hil/2026-12-08-likal-coils-u2-com3/`. Remote CI is not part of this
physical stage.
