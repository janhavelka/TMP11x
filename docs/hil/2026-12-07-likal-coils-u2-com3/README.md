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
  TLOW `0x8000`, OFFSET 0. This matches the 2026-12-05 power-on profile.
- TEMP 2930–2936 counts (22.89–22.94 °C, room-temperature plausibility
  only).
- READY spacing was 1049 and 1035 ms (IDF) and 1066 and 1067 ms (Arduino),
  within the runner window. The largest CONFIG poll gap was 164 ms and
  168 ms.
- CONFIG and TEMP read-to-clear were observed. Passive `latest` reported
  `MEASUREMENT_NOT_READY`.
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
([logs](flash/)). Runner: `--poll-ready --soak-ready <N> --archive-raw` from
`6be7873`. Raw transcripts and per-sample rows stay in
`C:\Users\Honza\Documents\Projects\_archive\TMP11x-soak-20261207\`; each
run's manifest records their SHA-256 and size.

| Run | Rate | Samples | Result |
| --- | --- | --- | --- |
| [134823-06d78384f59d](134823-06d78384f59d/manifest.json) | 400 kHz | 600 (10 min smoke) | PASS: observe, poll-ready and soak |

Smoke run: TEMP 23.02–23.07 °C (mean 23.05 °C), largest step between
samples 0.016 °C, READY intervals 977–1069 ms against the 1000 ms nominal
cycle, 1099 CONFIG polls, the largest poll gap 49 ms. The final counters
show 1744 pointer writes and reads and zero data writes. The runner was
uncommitted at `74fb5da` for this run; its file digests equal `6be7873`.

## Still NOT RUN

Volatile trials, recovery, the managed one-shot soak, the ALERT pin (not
connected on this head), and everything nonvolatile or bus-wide.
