# Likal_coils U2 on COM3, 21–22 December 2026

The TMP117 passed read-only checks and six reversible tests on all four
images. Arduino at 400 kHz passed all four averaging measurements. Native
ESP-IDF timing remains **inconclusive** on this fixture. Every run that
changed the sensor verified restoration.

## Setup and evidence

The owner identified the Likal_coils head on COM3 and approved exclusive
access, controller upload and restoration, flag-consuming reads, reversible
settings and an eight-hour watch. Direct GPIO8/9, ADD0 on SCL, TMP117AIDRVR
per the [fixture record](../2026-12-05-likal-coils-u2-com3/README.md),
nominal 3.3 V, no supply measurement, reference thermometer or analyzer.
The ESP32-S3 MAC matched 1C:DB:D4:80:DC:2C. U2 returned 0x0117 at 0x4B.
That ID identifies a compatible family. Peer identities were not probed.
The previous scan and board records put the coil interface at 0x2A and
Zetta memory at 0x54. The MCU was running `ldc161x_basic` before testing.

The [4 MiB backup digest and layout](controller/before.json) matched
[flash verification](controller/verify-before.log). The
[stage 69 sets](../../firmware-cli-handoff.md#stage-69-trace-images)
from 47de01b link 0.1.0. All four passed `tools/check_fixture_flash.py`
and matched the recorded CI manifest hashes. The [controller logs](controller/)
record the flash commands, verified pieces and controller-only restarts.
esptool reported a serial exception during watchdog disconnect after each
verified upload. The runner independently checked boot identity, address
mask and bus rate on reconnect.

Runner at 214dd67, Python serial mode with `--archive-raw`. Each linked
manifest records the SHA-256 digests and external paths under
`C:\Users\Honza\Documents\Projects\_archive\TMP11x-COM3-20261221`.
Each summary records the image receipt, exact plan and digest of the
adjacent `interpretation.json`. The original permission was session-only.
The [predeclared plan](plan.md) gives exposure, timing and stop rules.
Run IDs use UTC. Table entries link to the manifests.

| Stack and kHz | Observe + poll | Functional | Averaging | AVG 1 sweep | 1 s sweep |
| --- | --- | --- | --- | --- | --- |
| IDF 400 | [214646](214646-78d70c811c01/manifest.json) | [214841](214841-9c949828ee2e/manifest.json) | [214804](214804-003f0013e53f/manifest.json) | [214905](214905-ed88c598efa3/manifest.json) | [214932](214932-8d727693e9ac/manifest.json) |
| IDF 100 | [215044](215044-86ba0b81e54f/manifest.json) | [215209](215209-95933bb50c8b/manifest.json) | [215134](215134-2cfa79f90b0d/manifest.json) | [215232](215232-08445b22e2b8/manifest.json) | [215050](215050-5e733ae89826/manifest.json) |
| Arduino 100 | [215301](215301-c73305de2b79/manifest.json) | [215634](215634-3b33c5d2ffb6/manifest.json) | [215558](215558-e1ba0a35c788/manifest.json) | [215655](215655-f3b3cafabda1/manifest.json) | [215307](215307-1c5ee62c3a91/manifest.json) |
| Arduino 400 | [215758](215758-2514ad7aaf37/manifest.json) | [220142](220142-43ca594a2684/manifest.json) | [220105](220105-663abc126e44/manifest.json) | [220202](220202-ae4e838ec899/manifest.json) | [215805](215805-3fc2d372107e/manifest.json) |

The first IDF 400 kHz [averaging attempt](214723-21fa0415d498/manifest.json)
failed the initial zero-write check. The preceding primary capture had
restored the settings but its writes still appeared in the boot counters.
No new sensor write occurred in that attempt. Subsequent independent runs
after writes used an MCU restart with the sensor powered. The verified
sensor baseline was continuous conversion, CONFIG 0x0220 after masking
status, THIGH 0x6000, TLOW 0x8000 and OFFSET zero.

## Results

- Observation, read-to-clear and READY spacing passed on each stack and rate.
  Cycle change, shutdown and managed one-shots, limit flags, offset, recovery
  and jobs all passed. A +128 count offset moved TEMP by +127 counts on
  IDF and +125 on Arduino at both rates.
- The [primary 400 kHz IDF qualification](214717-72dfcd83e568/manifest.json)
  observed 49 READY indications in 789 polls. Maximum read duration was
  799 us against 500 us. The stock gate prevented all 20 repetitions.
  The [earlier console result](../2026-12-10-likal-coils-u2-com3/README.md)
  remains inconclusive. The other IDF traces also exceeded 500 us at
  400 kHz or 900 us at 100 kHz. Neither IDF averaging attempt established
  AVG 64 bounds for the shutdown test.
- On Arduino, the stock averaging campaign gave the following bounds in
  milliseconds per conversion. With CONV 0 and no standby, the runner uses
  the TMP117 one-shot range of 13 to 17.5 ms as a derived comparison.
  Both shutdown tests passed. No READY was observed during shutdown.
  The first READY after resume was consistent with a full AVG 64 block
  at 961–1035 ms for 100 kHz and 964–1030 ms for 400 kHz.

| Arduino kHz | AVG 1 | AVG 8 | AVG 32 | AVG 64 |
| --- | --- | --- | --- | --- |
| 100 | No feasible fit | 15.7090–15.7546 | 15.6759–15.7037 | 15.6863–15.7512 |
| 400 | 16.0427–16.0673 | 15.7482–15.7878 | 15.7071–15.7508 | 15.6866–15.7089 |

### READY gaps

[All 125 captures](trace.csv) include qualifications (rep 0), independent
repetitions and separate AVG captures. [Sweep results](sweeps.csv) include
poll counts, qualifications and descriptive Wilson bounds. The rate
denominator excludes qualification and counts fitted blocks between
usable brackets. Only fully resolved cells have rates. In each such
cell the minimum and maximum inferred missing counts agree. Independent
block sampling is an approximation, especially with periodic polling.

At AVG 1 and 400 kHz Arduino inferred 8/443 missing indications at 1 ms,
2/443 at 2 ms and 3/443 at 5 ms. At 100 kHz only 5 ms resolved all six
repetitions (10/442). At 1 and 2 ms some repetitions had no feasible
constant-period fit within the allowed count budget. At 10 ms the gap
between polls could conceal a conversion. One 400 kHz repetition also
exceeded the read limit. Neither Arduino 0.5 ms schedule qualified.

On the unchanged 1 s profile Arduino inferred 2/24 and 2/23 missing
indications at 1 and 2 ms polling at 100 kHz, and 1/24 at 1 ms polling
at 400 kHz. The other resolved cells had zero events in 25–27 cycles.
These short screens measure cycle spacing with standby. They cannot
establish a loss mechanism or a safe polling period. The seeded waits
do not establish the true conversion phase. The sparse all-poll windows
leave the overlap window unidentified. Earlier
[wait-then-poll tests](../2026-12-07-likal-coils-u2-com3/README.md)
also read TEMP and used different schedules.

## Eight-hour watch and controller restoration

[Run 220319](220319-67b56e1cfa4c/manifest.json) passed on ESP-IDF at
400 kHz. From 23:03:19 to 07:03:50 Prague time, the runner requested
28,801 TEMP readings at a nominal 1 s interval in 300-sample windows.
All samples returned OK. The first and last device timestamps were
28,830.598 seconds apart. Intervals ranged from 1,001 to 1,024 ms.

| Temperature metric | Degrees Celsius |
| --- | ---: |
| Minimum | 22.8672 |
| Mean | 23.3860 |
| Maximum | 23.9141 |
| Largest adjacent step | 0.0234 |

All 97 windows passed. The final unsaturated counters showed 28,819
pointer writes and reads including 18 observation reads, zero data writes
and zero mux writes. Each temperature came from the register with freshness
unknown. This test checks communication and sample continuity. It cannot
count conversions or measure absolute accuracy.

After the watch, the [full original image](controller/restore.log) was
restored and [verified against the backup](controller/verify-after.log)
before reset. esptool exited 1 on watchdog disconnect after the digest
matched. COM3 reappeared with the original USB serial. The restored
application was not exercised. The private backup stays in the external
archive as `as-found.bin`.

## Scope limits

ALERT is unwired. No other unit, model, route, power interruption or
reference-temperature test was available. No sensor reset, EEPROM write,
peer access or bus-wide operation was selected. All 52 admitted images
use protocol 1, so protocol 2 physical campaigns were unavailable.
