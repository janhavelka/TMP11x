# Read-only rerun with the stock runner, 2026-12-07

Fixture: the same Likal_coils head as the [2026-12-05 session](../2026-12-05-likal-coils-u2-com3/README.md)
([fixture](../2026-12-05-likal-coils-u2-com3/bench/fixture.json)). It is an
owner-confirmed TMP117AIDRVR at 0x4B, wired directly to an ESP32-S3 test board
(4 MB flash) on COM3 at 100 kHz.

Authority: the owner's stage 40 read-only grant from 2026-12-05 (original
SHA-256 `791a3ef3ca48648bf75379484900a911f973b4040e26c668561fdcb92bdce305`).
The owner reaffirmed it in a message on 2026-12-07 for COM3 once the port
was free. Before opening COM3, no process or Claude session on the PC had it
open; COM13, COM15 and COM18 were in use by other sessions and were not
opened. The [reviewed interpretation](grant-interpretation.json) limits the
scope to `observe` with read-only polling. No register write, one-shot,
reset, general call or EEPROM write was sent, and no address other than 0x4B
was addressed. Stage 41 is not granted.

Runner: `tools/hil_tmp11x_runner.py serial ... --poll-ready` at `c563ed1`,
with stage 66's image admission and grant interpretation. These are the
first physical runs of the stock runner; stage 40 used a bench driver.

| Run | Image | Result |
| --- | --- | --- |
| [114723-92c8bec98841](114723-92c8bec98841/manifest.json) | Native ESP-IDF 5.5.5, source `0e3db4c`, profile `address`, mask 8, BIN `de140fd3…` (stage 40 image) | PASS: observe and poll-ready |
| [115205-196461388600](115205-196461388600/manifest.json) | Arduino 3.3.11, source `c563ed1`, profile `address`, mask 8, BIN `d70c19e8…` | FAIL before any sensor request: the board was boot-looping (see below) |
| [115308-da9d2490df43](115308-da9d2490df43/manifest.json) | Same Arduino BIN after a 4 MB partition table | PASS: observe and poll-ready |

Results in both passing runs:

- DEVICE_ID `0x0117` (TMP117 group, revision 0), EEPROM_UL locked and not
  busy.
- Continuous mode, cycle code 4 and AVG 8 (1 s nominal); THIGH `0x6000`,
  TLOW `0x8000`, OFFSET 0. This matches the profile observed on 2026-12-05.
- TEMP 2930–2936 counts (22.89–22.94 °C, room-temperature plausibility
  only).
- READY spacing was 1049 and 1035 ms (IDF) and 1066 and 1067 ms (Arduino),
  within the runner window. The largest CONFIG poll gap was 164 ms and
  168 ms.
- Consecutive CONFIG reads returned READY=1 then 0. After TEMP, CONFIG
  returned READY=0. Passive `latest` reported `MEASUREMENT_NOT_READY`.
- Zero sensor data writes in the final counters (43 and 48 pointer writes
  and reads).

The Arduino run also confirms on hardware that the S3 console carries only
protocol records: the HAL logs are compiled out, the ROM print channel is
rerouted and `TMP11X_ADDRESS=0x4B` is selected at build time.

## Arduino image on a 4 MB board

The Arduino profile builds for `esp32-s3-devkitc-1`, whose headers declare
8 MB flash and the `default_8MB.csv` partition table. Flashing the merged
image with `--flash_size 4MB` patched only the bootloader header. The
bootloader then rejected the 8 MB table (`partition 3 invalid - offset
0x340000 size 0x330000 exceeds flash chip size 0x400000`) and reset in a
loop, so run 115205 received the ROM banner and stopped on the first reply
checksum. Writing Arduino's standard 4 MB `default.csv` table, generated
with ESP-IDF 5.5.5 `gen_esp32part.py --flash-size 4MB` (SHA-256
`148b959cbff1c38aa8e1d5c0ba9d612c54997b945e56a63f41223eef650653a1`), at
0x8000 fixed the boot. The admitted application BIN was unchanged. The
[flash logs](flash/) record all three writes. The board was left running
this Arduino image.

## Read-only soak, 400 kHz main and 100 kHz

Later that day the owner set 400 kHz as the main rate ("test mainly that
one and test others just to have complete list for HIL testing") and wrote
"You can run the soak test now". That came after the proposed stage 41 soak
defaults. The soak stays inside the stage 40 read-only grant. It polls CONFIG
and reads TEMP at 0x4B in the unchanged power-on continuous profile (1 s,
AVG 8), takes counter snapshots and writes no register. The managed
one-shot soak needs CONFIG writes and is NOT RUN. The LDC161x session, the
previous user of this board, released COM3 and allowed reflashing. COM13,
COM15 and COM18 were not opened. The [reviewed interpretations](soak/)
bind each run's rate and sample count to the same grant digest.

Image: Arduino 3.3.11, source `74fb5da`, profile `address` at 400 kHz,
mask 8, ELF `4de308a5…`, BIN `75f1c200…`, flashed with the 4 MB table
([logs](flash/)). Runner: `--poll-ready --soak-ready <N> --archive-raw`;
each summary records its runner revision (`6be7873` for 135922, `7f610ca`
for 142758 and 142829). Raw transcripts and per-sample rows stay in
`C:\Users\Honza\Documents\Projects\_archive\TMP11x-soak-20261207\`; each
run's manifest records their SHA-256 and size.

The sample counts below come from TEMP records. Missing-indication counts
are estimates from READY intervals. The runner classifies a gap by the
spacing of host polls during that interval.

| Run | Rate | Samples | Result |
| --- | --- | --- | --- |
| [134823-06d78384f59d](134823-06d78384f59d/manifest.json) | 400 kHz | 600 (10 min smoke) | PASS: observe, poll-ready and soak |
| [135922-d490c7e566b4](135922-d490c7e566b4/manifest.json) | 400 kHz | 1421 of 28,800 | FAIL under the first criterion: one unobserved READY indication (see below) |
| [142758-d590d4b77188](142758-d590d4b77188/manifest.json) | 400 kHz | 0 | Polling was INCONCLUSIVE and the soak did not start. TEMP was read at tick 2508024 and CONFIG returned READY=1 at 2508040. The conversion end time was unobserved. |
| [142829-7b6e5bbdad6b](142829-7b6e5bbdad6b/manifest.json) | 400 kHz | 28,800 (8 h 12 min) | PASS: observe, poll-ready and soak. 11 unobserved READY indications on the sensor side (0.038% of 28,811 conversions), none on the host side |
| [224049-fc1b94f08f63](224049-fc1b94f08f63/manifest.json) | 400 kHz | 900 (15 min, diagnostic), CONFIG polls back to back about 3 ms apart (`--soak-poll-ms 0`) | PASS: 8 unobserved READY indications on the sensor side (0.88% of 908 conversions) |
| [225722-cdeaee6f63ce](225722-cdeaee6f63ce/manifest.json) | 100 kHz | 3600 (1 h), CONFIG polls about 47 ms apart (`--soak-poll-ms 44`) | PASS: observe, poll-ready and soak. 9 unobserved READY indications on the sensor side (0.25% of 3609 conversions) |
| [235906-6e419693e55b](235906-6e419693e55b/manifest.json) | 100 kHz | 900 (15 min, diagnostic), CONFIG polls back to back about 3 ms apart | FAIL by design: 33 unobserved READY indications on the sensor side (3.5% of 933 conversions) exceed the 1% criterion |

Smoke run: TEMP 23.02–23.07 °C (mean 23.05 °C), largest step between
samples 0.016 °C, READY intervals 977–1069 ms against the 1000 ms nominal
cycle, 1099 CONFIG polls, the largest poll gap 49 ms. The final counters
show 1744 pointer writes and reads and zero data writes. The runner was
uncommitted at `74fb5da` for this run; its file digests equal `6be7873`.

8 h run: TEMP 19.15–23.09 °C as the room cooled, largest step between
samples 0.086 °C. READY intervals were 970–1072 ms, apart from 11 intervals
of 2017–2067 ms with contiguous polls. 53,447 CONFIG polls, the largest poll
gap 58 ms. All 50 counter checkpoints matched the requested words with zero
data writes (88,097 pointer writes and reads at the end). This run predates
the 1 ms host timer request, so CONFIG polls were about 46 ms apart.

Diagnostic runs (runner `8af483f` files, 1 ms host timer): the 100 kHz runs
use the c563ed1 Arduino image (BIN `d70c19e8…`, the image the board ran
before the soak), reflashed with the 4 MB table ([logs](flash/)). The 1 h
run read 21.16–21.20 °C with READY intervals 978–1069 ms apart from its 9
double intervals and 8 matching counter checkpoints. In the dense runs the
READY-to-TEMP delay was 3 ms (median). One 100 kHz interval of 3075 ms
accounted for two inferred missing indications. At each available counter
checkpoint, reads equaled pointer writes and data writes were zero. The
final diagnostics ran on the c563ed1 image.

### Unobserved READY indication

The first 8 h run stopped after 24 min and 1421 samples, all at
23.00–23.05 °C. Sample 1420 followed sample 1419 by 2051 ms, consistent
with one unobserved READY indication. The host polled CONFIG every 47 ms
through the gap. At device ticks 2249825 to 2250911, every reply read
Data_Ready 0 until the last one. The interval spanned about two of the
usual ~1025 ms periods. The largest
poll gap in that window was 48 ms. The last counter snapshot, about 4 min
earlier, matched the requested words with zero writes; the run stopped
before the next one. TMP117 SNOSD82D Table 7-6 (p.27) says each CONFIG or
TEMP read clears Data_Ready and that the flag sets when TEMP updates. TI
does not specify a read that coincides with the flag being set.

<a id="cause-a-config-read-coinciding-with-the-end-of-conversion"></a>

### CONFIG reads near the predicted end of conversion

Long READY intervals were more frequent with denser CONFIG polling and at
the lower SCL rate on this TMP117AIDRVR (revision 0). That pattern and the
timing analysis below support a missed indication during a CONFIG read.
The fixture recorded register reads. It had no independent conversion count,
ALERT edge or wire trace to identify the cause of an individual gap. [TI E2E thread 1019457](https://e2e.ti.com/support/sensors-group/sensors/f/sensors-forum/1019457/tmp117-data_ready-flag-cleared-incorrectly-if-data-becomes-ready-during-read-of-configuration-register)
reports the same effect on TMP117; only its title and search excerpts were
readable.

Method: [ready_race.py](analysis/ready_race.py) reads the archived raw
transcripts; its output is [ready_race.json](analysis/ready_race.json).
The fit brackets an observed READY assertion between the previous read and
the READY=1 poll using device completion ticks rounded down to milliseconds.
A linear conversion grid fitted to the 40 such brackets on each side
estimates a 0.1–9 ms window for a putative conversion in a gap where the
data constrain the fit. A read is coincident when its completion
tick falls in that window, allowing 0.3 ms between the register sample and
the tick. The model assumes a uniformly distributed poll phase and a
window w in which a read can hide a READY indication. For read spacing g
it gives a probability w/g. The table estimates w from the inferred missing
indications divided by the sum of 1/g.

| Run | SCL | Median spacing before READY | Estimated conversions | Inferred missing indications | With a read in the predicted window | w, 95% interval |
| --- | --- | --- | --- | --- | --- | --- |
| 134823 | 400 kHz | 47 ms | 600 | 0 | — | 0 (0–397 µs) |
| 135922 | 400 kHz | 47 ms | 1422 | 1 | 1 of 1 | 47 µs (1–262) |
| 142829 | 400 kHz | 47 ms | 28,811 | 11 | 11 of 11 | 23 µs (12–41) |
| 224049 | 400 kHz | 3 ms | 908 | 8 | 6 of 7 predicted | 25 µs (11–48) |
| 225722 | 100 kHz | 48 ms | 3609 | 9 | 9 of 9 | 119 µs (54–225) |
| 235906 | 100 kHz | 3 ms | 933 | 33 | 23 of 26 predicted | 110 µs (76–155) |

- **Coincidence.** At 47–48 ms spacing, all 21 inferred missing indications had a
  CONFIG read in the predicted window. Across all six runs, the fit overlapped
  the observed bracket in 3547 of 3549 controls, each fitted with that bracket
  left out. A read fell in the predicted window for 264 of 2870 controls in
  the long 400 kHz run. At 3 ms spacing it fell in 50 of 73 controls at 400 kHz
  and 39 of 67 at 100 kHz. Coincidence was common even in these controls.
- **Poll density.** With back-to-back polls the inferred missing-indication
  rate rose from about 0.04% to 0.88% at 400 kHz and from 0.25% to 3.5% at
  100 kHz. At each rate the two fitted window estimates overlapped within
  their reported intervals.
- **SCL rate.** The inferred missing fraction at 100 kHz was 6.53 times
  the 400 kHz fraction in runs 225722 and 142829 (9/3609 versus 11/28,811).
  At 3 ms the ratio was 4.01 (33/933 versus 8/908). These comparisons
  apply only to those runs. Pooled, w is 24 µs (15–37) at 400 kHz and
  112 µs (81–152) at 100 kHz, about 10 and 11 SCL periods. These fitted
  windows are each about one byte plus ACK at the configured rate. One
  possible mechanism is a conversion ending between sampling CONFIG and
  clearing Data_Ready. The fixture did not time either edge.

Other observations relevant to the gaps:

- **Device reset:** TEMP never read `0x8000` (−256 °C) and stayed continuous
  across each long interval.
- **Host stall:** the polls through each long interval were at most 58 ms
  apart.
- **Extra or misdirected reads:** the adapter recorded matching pointer and word-read counts
  and zero data writes at the checkpoints. No independent wire trace was taken.
- **A skipped conversion or oscillator jump:** the fitted period was 1024.2–1024.7 ms.
  Gaps spanned two or occasionally three periods. Conversion count and
  instantaneous oscillator behavior inside a gap were unobserved.

| Item | TMP117 SNOSD82D | These runs |
| --- | --- | --- |
| Data_Ready | Set when TEMP updates at the end of conversion; cleared by every CONFIG or TEMP read (Table 7-6, p.27; section 7.4.1, p.14). A coinciding read is not specified | Fitted window for a possible read/set race, about 24 µs at 400 kHz and 112 µs at 100 kHz |
| Conversion time | 13 / 15.5 / 17.5 ms per conversion (p.6); 124 ms typical at AVG 8 (p.12); varies with temperature (Figure 6-11, p.9) | Not observable in continuous mode without the ALERT pin |
| Cycle | CONV 4 at AVG 8: 1 s nominal, no tolerance given | 1024.2–1024.7 ms |
| SCL and bus free time | 1–400 kHz, t(BUF) at least 1.3 µs (p.7) | Configured at 400 or 100 kHz. STOP-to-START timing was unmeasured. |
| Serial-bus timeout | 20–40 ms with SCL held low by the host or SDA held low by the TMP117 (p.7, section 7.5.3.1.7, p.22) | A two-byte register read uses 45 clock periods, nominally 0.113 ms at 400 kHz or 0.450 ms at 100 kHz. Continuous line-low duration was unmeasured. |
| Poll spacing and READY-to-TEMP delay | Not specified | Under the 15.6 ms Windows timer: polls 46 ms apart, TEMP 16 ms after READY. With the 1 ms timer: polls 47 ms or 3 ms apart, TEMP 3 ms after READY |

For applications, see [conversion behavior](../../device-behavior.md). With
uniformly distributed poll phase, the model estimates the probability of a
missed indication as w/g. One poll per nominal cycle gives about 2·10⁻⁵ at
400 kHz. Back-to-back polls across the expected end gave
about 1% (400 kHz) to 4% (100 kHz).

The first criterion required every READY interval inside the one-cycle
window. The 2051 ms interval stopped run 135922. From `7f610ca`
the soak counts an interval of two or three cycles as unobserved
indications. It attributes them to the sensor side when polls were
contiguous and to the host side otherwise. It fails above 1% of expected
conversions and on any other interval. These labels describe poll spacing.
They cannot identify the cause of an individual gap. See the
[soak summary limits](../../testing.md#serial-acquisition-and-dry-run).

## Still NOT RUN

Volatile trials, recovery, the managed one-shot soak, the ALERT pin (not
connected on this head), and everything nonvolatile or bus-wide.
