# Unattended runs on the second unit (COM18), 2026-12-09 and 2026-12-10

Fixture: the second Likal-coils head and its TMP117-compatible sensor at 0x4B
([record](../2026-12-09-likal-coils-com18/README.md)). ALERT is not connected.
The COM3 unit's unattended runs have their own
[record](../2026-12-10-likal-coils-u2-com3/README.md).

Authority: the owner's message of 2026-12-09, "ok, do the rest of unattended
testing, use both com ports, you can do the small runner changes and
everything else you need / You can start now, You can use subagents". It
followed the list of remaining unattended tests: long soaks, 100 kHz
campaigns, endurance loops and MCU reboot recovery. The stage 40 restrictions
stay: 400 kHz or below, only 0x4B, no general call and no EEPROM write. The
[interpretations](interpretations/) bind each run to the grant digest
(`3f9cfc79…`) and its selection, including the repeat count, the soak counts
and the exact reset command.

Images, all from the inventory: the Arduino S3 `address` profiles `74fb5da`
(400 kHz) and `c563ed1` (100 kHz), each with the 4 MB partition table, and the
native IDF `d104df5` `address` application (100 kHz) with the stage 40
bootloader and partition table ([flash logs](flash/)). Raw transcripts and
sample rows stay in
`C:\Users\Honza\Documents\Projects\_archive\TMP11x-unattended-20261209\`.

| Run (UTC) | Image | Selection | Result |
| --- | --- | --- | --- |
| [09 170353-e69e628ce69e](../2026-12-09-likal-coils-com18/170353-e69e628ce69e/manifest.json) | Arduino 100 kHz | poll-ready, cycle trial, all seven campaigns | FAIL before sensor traffic: the factory image write failed on a busy port ([log](../2026-12-09-likal-coils-com18/flash/unattended-arduino-100k.log)), and the runner refused the firmware still on the board |
| [09 170420-835210cae276](../2026-12-09-likal-coils-com18/170420-835210cae276/manifest.json) | IDF 100 kHz | poll-ready, cycle trial, all seven campaigns | PASS |
| [09 170540-8cfd3e2036f1](../2026-12-09-likal-coils-com18/170540-8cfd3e2036f1/manifest.json) | Arduino 400 kHz | poll-ready, READY soak 28800 | PASS |
| [012034-3932da21bdc2](012034-3932da21bdc2/manifest.json) | Arduino 100 kHz | rerun of 170353 | PASS |
| [012149-a01ce95d76f2](012149-a01ce95d76f2/manifest.json) | Arduino 400 kHz | all seven campaigns, 20 iterations | INCONCLUSIVE: averaging timing in iteration 7; the other 139 campaign runs PASS, every restoration PASS |
| [013154-22c0ab55bd78](013154-22c0ab55bd78/manifest.json) | Arduino 400 kHz | watch soak 28800 × 1 s | PASS |
| [093250-bef95f806322](093250-bef95f806322/manifest.json) | Arduino 400 kHz | reboot recovery | FAIL from a runner defect (below); CYCLE stayed changed |
| [093338-faa39826b481](093338-faa39826b481/manifest.json) | Arduino 100 kHz | reboot recovery | BLOCKED before any write: the baseline still held the changed cycle |
| [restore-093538](restore-093538/summary.json) | Arduino 100 kHz | guarded `begin`, then `end` | PASS: power-on profile restored |
| [093856-dc0fdb4a9d3b](093856-dc0fdb4a9d3b/manifest.json) | Arduino 100 kHz | reboot recovery, fixed runner | PASS |
| [093959-abe0d7eaf616](093959-abe0d7eaf616/manifest.json) | Arduino 400 kHz | reboot recovery, fixed runner | PASS |

Every write was attributed to a typed command. Each run that wrote ended with
the sensor bound-only at its power-on profile (CONFIG `0x0220`, THIGH
`0x6000`, TLOW `0x8000`, OFFSET 0), verified by readback; the soaks wrote
nothing. The exception is run 093250, which left CYCLE 5 until the restore
step; the blocked run 093338 found it there and wrote nothing.
The board was left with the Arduino `74fb5da` 400 kHz image
([flash log](flash/arduino-400k-c.log)).

## Results

| Campaign | Arduino 100 kHz (012034) | IDF 100 kHz (170420) |
| --- | --- | --- |
| Conversion time per conversion (AVG 1, 8, 32, 64) | 15.88–16.07, 15.69–15.85, 15.65–15.82, 15.64–15.81 ms | 15.89–16.22, 15.69–15.93, 15.71–15.91, 15.60–15.76 ms |
| Abort at AVG 64 | Shutdown 520–539 ms into a 1006 ms block: no READY; first block after resume 976–1024 ms | Shutdown 534–567 ms into 1004 ms; 1005–1035 ms |
| Offset | +128 counts managed: TEMP +125 | +125 |
| Mode, limits, recover, reset, jobs | PASS | PASS |

Endurance (012149): 20 iterations of mode, averaging, limits, offset,
recover, reset and jobs. Each campaign restored the baseline every time. One
averaging run, iteration 7, was INCONCLUSIVE. That runner revision kept only
the verdict for earlier iterations, so the reason is not recorded; the runner
now records it (`79b3a7f`). The last iteration gave 15.92–16.14, 15.68–15.83,
15.71–15.81 and 15.69–15.82 ms per conversion and shutdown 518–531 ms into a
1008 ms block.

Soaks:

- READY (170540) collected 28,800 samples. Of the 28,799 intervals, 28,764
  were 1,006–1,047 ms and 35 were 2,039–2,067 ms. The runner inferred 35
  missed indications (0.12% relative to the sample count). The run recorded
  126,074 polls and zero data writes. TEMP ranged from 22.47 to 23.61 °C
  with a largest step of 0.023 °C.
- Watch (013154) collected 28,800 successful register samples 1,000–1,014 ms
  apart, all with unknown freshness. The counters recorded 28,800 reads
  and zero writes. TEMP ranged from 18.02 to 22.79 °C as the room cooled
  overnight, with a largest step of 0.125 °C.

Reboot recovery, at 400 kHz and 100 kHz: the runner changed CYCLE to 5 after
`begin`, reset the MCU with the sensor powered and joined the new boot. That
boot showed no write since boot, the original bus, the same ID and EEPROM
words, and the instance bound-only with unknown trust and the default desired
profile. CYCLE was still 5: the sensor keeps volatile settings across an MCU
reset. `begin` then wrote four words, `end` returned to bound-only and the
readback matched the power-on profile.

## Reset-command defect

**Historical runner defect, open verification hold.** On 26 December,
the [interrupted run](093250-bef95f806322/summary.json) still recorded
blocked restoration. The [helper](restore-093538/summary.json) and
[later run](093959-abe0d7eaf616/summary.json) both recorded passes.
These records support a remaining verification hold on the original run.
They do not establish an ongoing sensor fault or the present device state.
No new physical operation was performed during this review.

The reset command is `esptool --chip esp32s3 -p COM18 --before default_reset
--after watchdog_reset read_mac`. Its watchdog reset works, but the ESP32-S3
USB-Serial/JTAG port then disappears and pySerial fails to reconfigure it
("A device attached to the system is not functioning"). esptool exits 1. In
run 093250 the runner took that exit status as a failed reset and stopped with
the port closed, so the sensor kept CYCLE 5. The chain then flashed the
100 kHz image, and run 093338 refused the changed baseline before any write.

A helper built on the runner's trial guards restored the sensor. It checked
the boot, bus, ID, EEPROM words and transfer counters, confirmed that only
CYCLE differed, then ran `begin` and `end` with readback
([summary](restore-093538/summary.json); its transcript and script are in the
archive). Since `79b3a7f` the runner records the command's exit status and
output tail without acting on them, and the new boot's session decides. If the
old boot still answers, the primary result fails and the cycle is restored in
that boot. Runs 093856 and 093959 used that runner and recorded the same
esptool exit 1 after a successful reset.

The helper verified CYCLE 4 on the 100 kHz image. The original 400 kHz
run 093250 still has restoration BLOCKED. The [runner](../../../tools/hil_tmp11x_restoration.py) accepts either
[093856](093856-dc0fdb4a9d3b/summary.json) or [093959](093959-abe0d7eaf616/summary.json)
as a matching restoration witness. Releasing the hold still requires
an authorized live readback on a boot with zero writes. [Restoration procedure](../../testing.md#ready-trace-and-restoration-evidence)
