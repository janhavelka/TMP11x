# Stage 41 volatile campaigns, 2026-12-08

Fixture: the same Likal_coils head as the
[2026-12-07 record](../2026-12-07-likal-coils-u2-com3/README.md): an
owner-confirmed TMP117AIDRVR at 0x4B (ID `0x0117`), wired directly to an
ESP32-S3 test board (4 MB flash) on COM3. The bus also carries 0x2A, 0x3C,
0x50, 0x51 and 0x54; none was addressed. ALERT is not connected.

Authority: the owner's visible message of 2026-12-08, "you have my permission
for volatile writes (and also for all others too if these are not tested) /
No alert and no other hardware at the bench, defer these". It answered the
request for volatile CONFIG, limit and offset writes on this board, restored
to the initial values. The stage 40 restrictions stayed in force: COM3 only,
address 0x4B only, 400 kHz or below, no general call, no EEPROM write. The
[reviewed interpretations](interpretations/) bind each run to the original
digest (`21b82b6c…`) and to its exact selection. The LDC161x session
confirmed it did not use COM3, so the bus had one master and one session.

Runner: stage 67's `--campaign`, `--soak-oneshot` and `--trial-cycle`, with
`--archive-raw`. Raw transcripts and per-sample rows stay in
`C:\Users\Honza\Documents\Projects\_archive\TMP11x-stage41-20261208\`; each
manifest records their SHA-256 and size. Runs 123019, 123104 and 123159 ran
at `35af3ec` plus a dry-run wording change later committed in `7fa1f6d`;
their summaries record the runner file digests. Images: the Arduino S3
`address` profile at 400 kHz from `74fb5da` (BIN `75f1c200…`) and at
100 kHz from `c563ed1` (BIN `d70c19e8…`), each with the 4 MB partition table
([flash logs](flash/)).

| Run (UTC) | Rate | Selection | Result |
| --- | --- | --- | --- |
| [123019-3b88e4ea1901](123019-3b88e4ea1901/manifest.json) | 400 kHz | observe, poll-ready, cycle trial, `mode,avg,limits,offset,recover` | PASS, every restoration verified |
| [123104-57bace6c76f3](123104-57bace6c76f3/manifest.json) | 400 kHz | one-shot soak | FAIL before any write: the observation requires zero sensor writes since firmware boot, and the board had not rebooted after run 123019 |
| [123159-85f9678e9ba2](123159-85f9678e9ba2/manifest.json) | 400 kHz | observe, one-shot soak 3600 × 1 s | PASS, continuous mode restored |
| [134206-14a3a1b4ba31](134206-14a3a1b4ba31/manifest.json) | 100 kHz | observe, poll-ready, cycle trial, `mode,avg,limits,offset,recover` | PASS, every restoration verified |
| [134901-c617155765f7](134901-c617155765f7/manifest.json) | 100 kHz | observe, `limits,reset` | PASS |
| [134953-405f3b6f5d8e](134953-405f3b6f5d8e/manifest.json), [135013-010d4ae9a3ed](135013-010d4ae9a3ed/manifest.json) | 400 kHz | observe, `limits,reset` | FAIL before any sensor request: flashing the merged image also wrote its 8 MB partition table, and the board boot-looped until the 4 MB table was written again |
| [135133-9809d1125e01](135133-9809d1125e01/manifest.json) | 400 kHz | observe, `limits,reset` | PASS |

Each run with a write started from a fresh firmware boot, and each ended with
the sensor bound-only at its observed initial profile: CONFIG `0x0220` (continuous,
1 s cycle, AVG 8), THIGH `0x6000`, TLOW `0x8000`, OFFSET 0. Every data write
was attributed to a typed command by the transfer counters, and EEPROM_UL read
locked and idle at each snapshot. After the last sensor readback, esptool
verified the original `c563ed1` image and the 4 MB partition table in flash.
Both resets reported a serial exception. A follow-up serial read returned
zero bytes, leaving the final boot identity unverified.
[Image flash](flash/flash-100k-final.log) · [Partition table flash](flash/flash-100k-final-partitions.log)

## Results

Both bus rates gave the same results within noise.

| Campaign | 400 kHz | 100 kHz |
| --- | --- | --- |
| Polling | READY 1030 and 1023 ms apart; CONFIG and TEMP read-to-clear PASS | 1042 and 1031 ms; PASS |
| Cycle trial | CONV 5 written, read back and restored | Same |
| Conversion time per conversion at CONV 0 (bounds from bracketed READY ticks) | AVG 1: 15.95–16.18 ms; AVG 8: 15.72–15.85; AVG 32: 15.64–15.80; AVG 64: 15.62–15.79 | AVG 1: 15.86–16.14; AVG 8: 15.63–15.80; AVG 32: 15.62–15.76; AVG 64: 15.60–15.77 |
| Abort at AVG 64 (block 1005 ms) | Shutdown 510–522 ms after READY: no READY and the same TEMP word for 1.5 blocks. First READY after resume at 1007–1017 ms, consistent with a fresh block. | Shutdown 514–531 ms after READY; first READY after resume at 1003–1020 ms |
| Managed one-shot | Three shots, each with two writes and a fresh sample; CONFIG read MOD=11 after each completed shot | Same |
| Alert mode | HIGH latched at READY, the next read acknowledged it, the next block re-armed it; LOW latched below TLOW | Same |
| Therm mode | HIGH kept through CONFIG reads and inside the hysteresis band after the guarded limit write, then released below TLOW | Same |
| Polarity and routing | CONFIG `0x0228`, `0x0224` and `0x022C` for high/threshold, low/ready and high/ready, each read back | Same |
| Offset | +128 counts managed: TEMP rose by 125 counts; the exact raw 0 was restored and read back before management was released | 124 counts |
| Invalidate and recover | No transfer during invalidate; initialization and trust cleared; recover replayed the profile with four writes | Same |
| Addressed reset | One write. The profile matched the initial registers. The driver reported `CONFIG_MISMATCH` and DIRTY for the deliberately changed routing. EEPROM_UL read locked and idle. Stored defaults and relock remain unverified. | Same |

One-shot soak at 400 kHz: 3600 managed one-shots in 60 guarded windows of 60,
shots 1143–1161 ms apart, TEMP 21.83–22.13 °C with a largest step of
0.016 °C. Each 60-shot window recorded 120 writes and 300 reads, for
7200 writes and 18 000 reads overall. Continuous mode was restored and verified.

Observations on this part (one TMP117AIDRVR, revision 0), not TI statements:

- The measured conversion time is 15.6–16.2 ms per conversion, inside the
  13–17.5 ms range and 0.6–4% above the 15.5 ms typical value. This is
  consistent with the 1024 ms READY period at the nominal 1 s cycle in the
  2026-12-07 soak.
- CONFIG reads MOD=11 after a completed one-shot, while the part is idle.
- One-shot samples read about 0.08 °C below continuous samples from the same
  run (2796 against 2806 counts at 400 kHz, 2834 against 2845 at 100 kHz),
  consistent with less self-heating in shutdown.

## Still NOT RUN

- The ALERT pin level and electrical routing: ALERT is not wired (deferred by
  the owner).
- MOD during an active one-shot: the CLI owns the instance for the whole shot.
- Power loss and reconnect: no controlled power method at the bench.
- Other models (TMP116/N, TMP117M/N, TMP119): no hardware (deferred by the
  owner).
- Nonvolatile EEPROM programming, general-call reset and SMBus alert
  response: no runner route yet (stages 57–61 and 64).
