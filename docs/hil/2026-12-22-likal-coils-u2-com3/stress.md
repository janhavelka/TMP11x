# COM3 feature checks and first endurance attempt

**Functional trials passed on U2. Timing remains inconclusive. The first
long watch failed a cadence check.** See the [independent 12-hour run](../2026-12-23-likal-coils-u2-com3/README.md)
for its own result. These are separate owner-requested tests after
[stage 44](README.md), additional to the 53 earlier runs.

## Setup

Used the [predeclared plan](stress-plan.md) on the same Likal_coils U2
TMP117AIDRVR at 0x4B and [direct S3 wiring](README.md#fixture-and-authorization).
The owner requested all feasible features on COM3 and a separate
12-hour stress test. Scope included flag-consuming reads, controller
backup, uploads and restarts, reversible changes, addressed reset with
possible volatile loss and restoration. The owner confirmed no independent
sensor power control. No scan or peer access. Each run has an
`interpretation.json` with the live message digest and selection.
The original was supplied via stdin. The records grant no future access.

- Stock [runner](../../../tools/hil_tmp11x_runner.py) at
  `8ff6078529954b147ad019dadea54294774cbcbd`. Checked the runner file
  hashes and [accepted images](../../accepted-images.json) against that tree.
  [Firmware](../../firmware-cli-handoff.md#reviewed-v2-applications)
  `b62529f080cd0f4656db17c29209ba3ba8eea0d5`, library 1.0.0, protocol
  2. Followed each dry plan with the matching `serial` selection,
  `--timeout 60 --archive-raw` and live review on COM3 at 115200 baud.
  The letter `a` denotes Arduino and `i` denotes native IDF. `100` is
  `address` at 100 kHz, `400` is `bench` at 400 kHz, `ret` is `retained`
  at 100 kHz. Both `long` records used Arduino `bench`.
- [Controller identification](stress-controller/identify.txt) and
  [backup verification](stress-controller/verify-before.txt) preceded
  testing. All 21 programmed segments across the six flash sets passed
  digest verification. [Commands and receipts](stress-controller/)
  give addresses, ELF, BIN and manifest hashes. USB reset produced
  Windows error 31 after verification. Required the same S3 MAC again
  after re-enumeration and a new session before testing.
- Preserve `../_archive/TMP11x-COM3-20261222-stress/` beside this checkout.
  Each summary has an adjacent manifest for the raw acquisition path,
  file sizes and hashes. The archive includes the 4 MiB backup,
  `dry/` plans and `controller-logs/` with unnormalized controller logs,
  host timestamps, offline results and local review scripts.
  [Log inventory](stress-controller/logs.json) identifies the originals.
  All 16 selected offline CTest cases passed, covering serial, campaigns,
  cycle trial, marker, fixture, TMP117 exercise, trace sweep, unit,
  image checks, CLI parser and operations, both adapters, reset outcomes,
  scratch and power-on image. No physical credit for those tests.

## Functional results

57 invocations yielded 41 PASS, 14 INCONCLUSIVE and 2 FAIL.
Both failures are retained below. Including the three passing invocations
on 23 December gives **44 PASS, 14 INCONCLUSIVE and 2 FAIL** in this
follow-up. The failures were the first bind admission and the first
long watch. Each subsequent fresh run passed.

- Observation, READY polling, explicit binding and warm adoption passed
  on both stacks and rates. I first selected `na100-bind` after an
  observation on the same boot. The version query showed prior requests.
  The runner refused before binding or sensor traffic. A new MCU boot
  passed `ra100-bind`. Adoption matched continuous CONV 4 AVG 8, limits
  −32768 and 24576, active-low threshold and unmanaged offset with zero
  data writes. Both retained images returned 2981 counts on ordinary
  and retained reads, `fresh=0`. Each receive added no pointer write.
- `cycle` selected CONV 5 and ran `mode,limits,offset,recover,jobs` on all
  four profiles. `repeat` ran those five campaigns twice on Arduino
  400 kHz. Checked continuous and shutdown operation, managed shots,
  polarity and pin selection, latch and re-arm, therm hysteresis,
  invalidation and recovery. Cancellation used zero callbacks. Applying
  +128 counts shifted TEMP by +126 or +127 in the four cycle runs.
  These are register observations. Both `reboot` tests found cycle 5 on
  a new MCU boot with UNKNOWN trust and an uninitialized driver, then
  verified restoration.
- Arduino 400 kHz covered all CONV encodings at AVG 8. The `convN` trials
  used `--trial-cycle N` for 0, 1, 2, 3, 6 and 7. Combined with the
  baseline and cycle 5 trial, stable CONFIG in code order was 0020,
  00A0, 0120, 01A0, 0220, 02A0, 0320, 03A0 (hex). Verified each change
  and returned to 0220. This checks encoding and readback. The complete
  CONV × AVG timing grid remains unmeasured.
- At 400 kHz each `ready` run used `--poll-ready --soak-ready 31
  --soak-snapshot-s 10`. Neither inferred a missing host or sensor
  indication. Both `shots` runs returned 61 fresh managed results with
  two shot writes per sample and 12 other setup and restoration writes.
  With `--soak-oneshot 61 --soak-interval-ms 250 --soak-window 15` the
  gaps were 393–411 ms on Arduino and 398–446 ms on IDF.

## Addressed resets

- `--campaign reset` passed on each stack at each rate. In all four
  trials comparator routing changed stable CONFIG from 0220 to 022C
  with VERIFIED trust. One addressed reset yielded the expected
  `CONFIG_MISMATCH`, DIRTY trust and an uninitialized driver. Hardware
  showed 0220 and EEPROM_UL 0000. Recovery reproduced 022C, then
  restoration verified 0220 and original ownership. Each trial made
  147 reads and 17 data writes, including exactly one reset.
- [Issuance only](172848-f0dfaab18243/summary.json) ran last on
  Arduino 400 kHz. `--reset-unverified` made four reads including ID
  0117, lock/busy 0000 and CONFIG 2220, then issued 0222 once at
  device tick 6228. ACK, UNKNOWN trust and uninitialized state were
  followed only by passive checks. No automatic retry or restoration.
  The local launcher expected a restoration map after the runner
  reported PASS and raised `KeyError`. Checked the original evidence
  and corrected that local assumption without repeating the command.
- [Separate read-only check](172913-8f3a521c1bbc/summary.json) after
  controller restart matched the live preimage with zero data writes.
  None of these trials establishes stored defaults, EEPROM reload,
  reset duration or lock behavior during reset.

## Timing results

`console` used `--campaign avg`. Arduino passed AVG 1, 8, 32 and 64 at
both rates. IDF passed 8, 32 and 64. AVG 1 had only 17/41 confirmed
clear brackets at 100 kHz and 18/41 at 400 kHz, below 21.

`avg` used trace timing and seed 71. `fast` and `slow` used the
[original sweep settings](plan.md) and seeds 73 and 75 respectively.
All 16 trace AVG captures and all 18 guarded fast qualifications exceeded
the read limits of 900 µs at 100 kHz or 500 µs at 400 kHz. Three of
18 passive slow qualifications admitted one repeat each, all on
Arduino 100 kHz at 1, 5 and 10 ms. Those six captures met the schedule
criterion. The 1 and 10 ms repeats each inferred one missing indication
under the constant-period assumption. The other four inferred zero.
This establishes cadence evidence only. See [all 55 captures](stress-trace.csv).
The frozen [timing study](../../prompts/deferred/70_hil-ready-timing.md)
remains separate.

## First long watch

[FAIL](172930-e2add7db91f4/summary.json) on the first reading of window
414. At zero-based index 247800 the device clock advanced from 24807937
to 24808035 ms. The 98 ms gap fell below the stock 99 ms floor.
The runner collected each full window before checking gaps. It accepted
247,800 samples before the failure. The [full record](stress-controller/stress-stats.json)
contains 248,400 successful TEMP reads across 414 windows, spanning
24,845.055 device seconds and 24,845.422 host seconds. No data writes
or other short gaps. Values
ranged from 22.961 to 24.156 °C, with a largest step of 0.015625 °C.
The separate closing observation was skipped on failure.

An independent check confirmed 247,986 within-window gaps of 100 or
101 ms. The host schedules the next window. Between the counter reply
and the following watch request it logged 93 ms here, as at 32 other
boundaries. Python 3.12.10 reported 15.625 ms clock resolution on this
host. The timestamps cannot establish the exact sleep duration, OS
cause or any loss of conversions. Keep the failed attempt separate.

## Integrity and restoration

- Matched 157 tracked and 106 external file hashes, TX intent and
  transmitted bytes, checksums, reply sequence by session, identity,
  target and transfer counters. 51 sessions, 15,782 requests and
  274,781 reply lines. The counters added 415,307 ordinary reads with
  one pointer write each, two retained receives and 1,867 sensor data
  writes. No mux writes, saturation or forbidden commands. A second
  reader independently reviewed the 56 preceding runs and another
  checked the failed watch against its raw transcript.
- All 31 reversible writing runs verified sensor restoration including
  stable settings, original ownership and shadows. ID 0117,
  stable CONFIG 0220, THIGH 6000, TLOW 8000, OFFSET 0000, EEPROM_UL
  0000, words D02D/0F46/263D (hex). No outstanding COM3 restoration
  hold. No sensor data writes after the issuance-only command.
  CONFIG and TEMP observations can consume flags irreversibly.
- [Controller restored](stress-controller/watch-restored.json) and
  [verified](stress-controller/verify-after.txt) before the launcher
  reported the watch failure. The [full backup](stress-controller/before.json)
  matched the earlier `ldc161x_basic` image. SHA-256
  `1552772b976a3ef4a02f744d4c18228bd4b0d401ad5d2b31072d56bc1da854a6`.
  Sensor evidence ends before the original firmware resumes.

## Unperformed cases

EEPROM lock, busy and all three shadow words were read. **No EEPROM
unlock, scratch write or program cycle.** The following remain NOT RUN
on this head. See [restricted operations](../../prompts/deferred/64_hil-nonvolatile-bus.md)
and [instrumented measurements](../../prompts/deferred/79_hil-reversible.md).

| Case | Fixture or route constraint |
|---|---|
| Cold adoption, power-on image, comparison, THIGH reset marker | No independently witnessed sensor power transition or known stored preimage. MCU reset leaves the sensor powered. |
| Trigger only | The live baseline was continuous. This route needs independently quiescent shutdown and no outstanding conversion. Mode trials restore the live baseline. |
| Locked scratch and traceability overwrite | Owner excluded scratch without independent power control for cleanup. No specific word and value grant. |
| Defaults, limits and general-purpose programming, reload, restore | Stock PROGRAM requires an isolated segment, enrollment and a per-location budget. Five peers share this bus. No witnessed reload or stored preimage. Continuous-start programming remains refused. |
| Explicit zero relock and unlocked CONFIG behavior | No qualified runner route or cleanup path. |
| General call and SMBus alert response | Five peers, no isolated segment or named segment grants. ALERT unwired. One bound sensor. |
| Pin levels, BUSY during load, timing on the wire, coherent update, offset ordering and saturation, absolute accuracy | No timed pin or power capture, controlled thermal input, calibrated reference or synchronized bus instrumentation. |
| Alternate address, absent target, route loss, mux, multi-target, other parts, P4 | No corresponding fixture or fault injection. COM18 was untouched. |

## Run ledger

Linked summaries give each selection, read order and counter snapshots.
Times are UTC start HHMMSS on 22 December. `INC` means INCONCLUSIVE.
Counts give protocol requests, reply lines and increments in firmware
transfer attempts by boot. Retained receives are separate. `Restore`
concerns reversible sensor changes only.

| Run | UTC | Status | Requests | Replies | Reads | Retained | Writes | Restore |
|---|---|---|---:|---:|---:|---:|---:|---|
| [na100-observe](170756-73514c1d8587/summary.json) | 170756 | PASS | 53 | 68 | 48 | 0 | 0 | NOT RUN |
| [na100-bind](170803-24fd71c4ef0c/summary.json) | 170803 | FAIL | 1 | 1 | 0 | 0 | 0 | NOT RUN |
| [ra100-bind](170833-70bd2d59518e/summary.json) | 170833 | PASS | 61 | 76 | 50 | 0 | 0 | NOT RUN |
| [na100-adopt](170840-1d2732b2a9ab/summary.json) | 170840 | PASS | 20 | 35 | 24 | 0 | 0 | NOT RUN |
| [na100-reset](170851-f1cf2583d29e/summary.json) | 170851 | PASS | 96 | 181 | 147 | 0 | 17 | PASS |
| [na100-cycle](170903-b143a99edf8d/summary.json) | 170903 | PASS | 858 | 1342 | 1051 | 0 | 135 | PASS |
| [na100-console](170922-f82f13821081/summary.json) | 170922 | PASS | 1228 | 1353 | 1332 | 0 | 40 | PASS |
| [na100-avg](170952-90aa3d8c157f/summary.json) | 170952 | INC | 180 | 512 | 2897 | 0 | 32 | PASS |
| [na100-fast](171023-a5f4889de839/summary.json) | 171023 | INC | 400 | 1087 | 2682 | 0 | 80 | PASS |
| [na100-slow](171041-a64eaf258e7a/summary.json) | 171041 | INC | 191 | 665 | 31186 | 0 | 0 | NOT RUN |
| [naret-observe](171211-3964a7bc61ea/summary.json) | 171211 | PASS | 50 | 65 | 45 | 0 | 0 | NOT RUN |
| [naret-retained](171218-4467ee1e598c/summary.json) | 171218 | PASS | 30 | 45 | 25 | 1 | 0 | NOT RUN |
| [ni100-observe](171234-7377918e182c/summary.json) | 171234 | PASS | 53 | 68 | 48 | 0 | 0 | NOT RUN |
| [ni100-bind](171251-d400cd6db8ac/summary.json) | 171251 | PASS | 56 | 71 | 45 | 0 | 0 | NOT RUN |
| [ni100-adopt](171257-7cd091e8185d/summary.json) | 171257 | PASS | 20 | 35 | 24 | 0 | 0 | NOT RUN |
| [ni100-reset](171309-a481918228e5/summary.json) | 171309 | PASS | 96 | 181 | 147 | 0 | 17 | PASS |
| [ni100-cycle](171321-e514ef5083e9/summary.json) | 171321 | PASS | 801 | 1285 | 1007 | 0 | 135 | PASS |
| [ni100-console](171344-33b76408ed28/summary.json) | 171344 | INC | 805 | 930 | 909 | 0 | 40 | PASS |
| [ni100-avg](171415-48eb6e63b11e/summary.json) | 171415 | INC | 180 | 514 | 2897 | 0 | 32 | PASS |
| [ni100-fast](171449-56fd05fba7f2/summary.json) | 171449 | INC | 400 | 1094 | 2682 | 0 | 80 | PASS |
| [ni100-slow](171511-f88acb0e7316/summary.json) | 171511 | INC | 116 | 394 | 18114 | 0 | 0 | NOT RUN |
| [ni100-reboot](171604-9fc396d419c2/summary.json) | 171604 | PASS | 77 | 152 | 117 | 0 | 12 | PASS |
| [niret-observe](171629-366342e19bdc/summary.json) | 171629 | PASS | 53 | 68 | 48 | 0 | 0 | NOT RUN |
| [niret-retained](171635-a755d5e60bb1/summary.json) | 171635 | PASS | 30 | 45 | 25 | 1 | 0 | NOT RUN |
| [ni400-observe](171652-198affd8973a/summary.json) | 171652 | PASS | 52 | 67 | 47 | 0 | 0 | NOT RUN |
| [ni400-bind](171709-f034cb87c2b0/summary.json) | 171709 | PASS | 55 | 70 | 44 | 0 | 0 | NOT RUN |
| [ni400-adopt](171715-9df756544145/summary.json) | 171715 | PASS | 20 | 35 | 24 | 0 | 0 | NOT RUN |
| [ni400-reset](171726-93d72ce4a122/summary.json) | 171726 | PASS | 96 | 181 | 147 | 0 | 17 | PASS |
| [ni400-cycle](171739-fff566e01fdd/summary.json) | 171739 | PASS | 802 | 1286 | 1008 | 0 | 135 | PASS |
| [ni400-console](171801-3f3961184128/summary.json) | 171801 | INC | 808 | 933 | 912 | 0 | 40 | PASS |
| [ni400-avg](171832-3ce3ec51e35b/summary.json) | 171832 | INC | 180 | 518 | 2897 | 0 | 32 | PASS |
| [ni400-fast](171906-768860dbd5c6/summary.json) | 171906 | INC | 495 | 1351 | 5208 | 0 | 100 | PASS |
| [ni400-slow](171930-d69824febe48/summary.json) | 171930 | INC | 141 | 481 | 38138 | 0 | 0 | NOT RUN |
| [ni400-shots](172033-6caf91823116/summary.json) | 172033 | PASS | 114 | 240 | 417 | 0 | 134 | PASS |
| [ni400-ready](172109-63fcb423fe83/summary.json) | 172109 | PASS | 219 | 234 | 209 | 0 | 0 | NOT RUN |
| [na400-observe](172204-731f13780b00/summary.json) | 172204 | PASS | 51 | 66 | 46 | 0 | 0 | NOT RUN |
| [na400-bind](172220-bc4bcc2b6e45/summary.json) | 172220 | PASS | 58 | 73 | 47 | 0 | 0 | NOT RUN |
| [na400-adopt](172226-6bb5d55c17a6/summary.json) | 172226 | PASS | 20 | 35 | 24 | 0 | 0 | NOT RUN |
| [na400-reset](172238-0f80e66ee0aa/summary.json) | 172238 | PASS | 96 | 181 | 147 | 0 | 17 | PASS |
| [na400-cycle](172249-d06c509ad6c4/summary.json) | 172249 | PASS | 860 | 1344 | 1053 | 0 | 135 | PASS |
| [na400-conv0](172308-fededf0a837c/summary.json) | 172308 | PASS | 74 | 139 | 107 | 0 | 12 | PASS |
| [na400-conv1](172320-3c66c7c27ec3/summary.json) | 172320 | PASS | 74 | 139 | 107 | 0 | 12 | PASS |
| [na400-conv2](172331-a1904b795f83/summary.json) | 172331 | PASS | 74 | 139 | 107 | 0 | 12 | PASS |
| [na400-conv3](172343-48da71702147/summary.json) | 172343 | PASS | 74 | 139 | 107 | 0 | 12 | PASS |
| [na400-conv6](172354-c172c1380b26/summary.json) | 172354 | PASS | 74 | 139 | 107 | 0 | 12 | PASS |
| [na400-conv7](172406-54da0802afe9/summary.json) | 172406 | PASS | 74 | 139 | 107 | 0 | 12 | PASS |
| [na400-console](172417-e49828799d9e/summary.json) | 172417 | PASS | 1230 | 1355 | 1334 | 0 | 40 | PASS |
| [na400-avg](172447-b901e5748b8b/summary.json) | 172447 | INC | 180 | 517 | 2897 | 0 | 32 | PASS |
| [na400-fast](172519-53d18ae691ec/summary.json) | 172519 | INC | 496 | 1359 | 5208 | 0 | 100 | PASS |
| [na400-slow](172538-fc0c82d2da28/summary.json) | 172538 | INC | 141 | 485 | 38138 | 0 | 0 | NOT RUN |
| [na400-repeat](172640-dc2dd994a3eb/summary.json) | 172640 | PASS | 1586 | 2439 | 1910 | 0 | 246 | PASS |
| [na400-reboot](172707-136f476a314d/summary.json) | 172707 | PASS | 77 | 152 | 117 | 0 | 12 | PASS |
| [na400-shots](172725-5e1ece2547cd/summary.json) | 172725 | PASS | 114 | 240 | 417 | 0 | 134 | PASS |
| [na400-ready](172800-301840e428ed/summary.json) | 172800 | PASS | 265 | 280 | 255 | 0 | 0 | NOT RUN |
| [na400-issue](172848-f0dfaab18243/summary.json) | 172848 | PASS | 14 | 15 | 4 | 0 | 1 | NOT RUN |
| [long-observe](172913-8f3a521c1bbc/summary.json) | 172913 | PASS | 54 | 69 | 49 | 0 | 0 | NOT RUN |
| [long-overnight](172930-e2add7db91f4/summary.json) | 172930 | FAIL | 1259 | 249674 | 248418 | 0 | 0 | NOT RUN |

## Short stress runs

| Run | Samples | Device span (ms) | Min counts | Max counts | Max step (counts) |
|---|---:|---:|---:|---:|---:|
| [ni400-shots](172033-6caf91823116/summary.json) | 61 | 24065 | 2986 | 2989 | 1 |
| [ni400-ready](172109-63fcb423fe83/summary.json) | 31 | 30734 | 2983 | 2985 | 2 |
| [na400-shots](172725-5e1ece2547cd/summary.json) | 61 | 23648 | 2989 | 2991 | 1 |
| [na400-ready](172800-301840e428ed/summary.json) | 31 | 30735 | 2987 | 2989 | 1 |

## Trace captures

| Run | Captures | Schedule qualified | Polls | READY | Range of maximum read times (µs) | Skipped slots |
|---|---:|---:|---:|---:|---:|---:|
| [na100-avg](170952-90aa3d8c157f/summary.json) | 4 | 0 | 2682 | 83 | 911–921 | 0 |
| [na100-fast](171023-a5f4889de839/summary.json) | 4 | 0 | 2164 | 288 | 907–920 | 0 |
| [na100-slow](171041-a64eaf258e7a/summary.json) | 7 | 6 | 31007 | 67 | 889–905 | 0 |
| [ni100-avg](171415-48eb6e63b11e/summary.json) | 4 | 0 | 2682 | 85 | 1250–1272 | 0 |
| [ni100-fast](171449-56fd05fba7f2/summary.json) | 4 | 0 | 2164 | 295 | 1251–1261 | 0 |
| [ni100-slow](171511-f88acb0e7316/summary.json) | 4 | 0 | 18004 | 39 | 1206–1218 | 0 |
| [ni400-avg](171832-3ce3ec51e35b/summary.json) | 4 | 0 | 2682 | 89 | 887–904 | 0 |
| [ni400-fast](171906-768860dbd5c6/summary.json) | 5 | 0 | 4565 | 363 | 890–891 | 2 |
| [ni400-slow](171930-d69824febe48/summary.json) | 5 | 0 | 38005 | 47 | 838–860 | 2 |
| [na400-avg](172447-b901e5748b8b/summary.json) | 4 | 0 | 2682 | 88 | 527–545 | 0 |
| [na400-fast](172519-53d18ae691ec/summary.json) | 5 | 0 | 4565 | 368 | 534–542 | 0 |
| [na400-slow](172538-fc0c82d2da28/summary.json) | 5 | 0 | 38005 | 49 | 513–527 | 0 |
