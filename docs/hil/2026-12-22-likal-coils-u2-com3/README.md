# COM3 follow-up on 22 December 2026

Later owner-requested [feature and reset trials](stress.md) and the
[12-hour run](../2026-12-23-likal-coils-u2-com3/README.md) have separate records.
The results below cover the original 53 invocations only.

**Reversible functions PASS · timing INCONCLUSIVE · sensor and controller restoration PASS.**
A single owner-confirmed TMP117AIDRVR at 0x4B on Likal_coils U2.
See the [original fixture record](../../reports/prompt_40.md#physical-session-2026-12-05)
and [follow-up plan](plan.md). This does not qualify another part or grade.

## Fixture and authorization

- [S3](controller/identify.txt) revision 0.2 with USB Serial/JTAG
  303a:1001 and MAC 1C:DB:D4:80:DC:2C. SDA 8, SCL 9 direct, ADD0
  on SCL, 3.3 V nominal, C6 1 µF, ALERT unwired. No additional PCB
  revision, markings, rail, bus waveform or calibrated reference measured.
  The controller was the sole test owner. No scan or access to peers
  0x2A, 0x3C, 0x50, 0x51 or 0x54 by these tests.
- The owner expressly requested COM3 tests and short stress during
  this session. Live text via stdin, no reusable grant. Each directory
  includes the reviewed interpretation with grant digest. Scope used
  here covers backup, qualified image loads, MCU-only restarts, flag
  consumption, warm observation and adoption, short soaks, reversible
  settings and restoration. Held the sensor powered throughout.
- [Controller preimage](controller/before.json) and
  [verification](controller/verify-before.txt) preceded uploads.
  The full 4 MiB matched the prior `ldc161x_basic` backup. Used
  esptool 4.13.0 at 460800, `--flash_mode keep --flash_freq keep
  --flash_size keep`. The [flash commands and logs](controller/)
  identify segment addresses, images and manifest digests. Source
  files and receipts are in the recorded archive paths. Every segment
  passed verification. Some USB watchdog resets ended with Windows
  serial error 31 after reset. Checked the preceding verification,
  re-enumerated the same MAC and checked a new session before each
  subsequent test. On final exit only USB re-enumeration was checked.
- Each `serial` invocation of [the runner](../../../tools/hil_tmp11x_runner.py)
  followed its `dry-run` and hold check with matching protocol 2,
  actual image, release 1.0.0, firmware revision, ELF and BIN hashes,
  direct route, COM3 at 115200 baud and `--archive-raw`. Preserve
  `../_archive/TMP11x-COM3-20261222/` beside this checkout. Each linked
  summary's neighboring `manifest.json` names the acquisition directory,
  file sizes and hashes for external transcripts, samples and traces.
  `dry/` holds the plans. [Controller digests](controller/logs.json)
  cover the original logs including the large backup and restore progress
  streams. The readable copies normalize progress line endings.

## Results

53 runs yielded 37 PASS, 15 INCONCLUSIVE and one FAIL. The corrected
firmware recorded 32 PASS and 14 INCONCLUSIVE.
Each table entry links the summary with selections,
read order, checkpoints and per-suite results. `INC` means INCONCLUSIVE.
Times give UTC start HHMMSS. Counts are protocol requests and response
lines including data rows. Reads and writes are increments between
observed transfer counters within each boot, with retained receives
separate. One pointer write per ordinary read, no saturation or mux
writes. These are software attempts. Wire-level timing and fault-induced
controller behavior require instruments.

- `a100` and `b100` used the earlier Arduino `address` application
  `675d8cb` with runner `7ce8148`. The exception is `b100-slow`,
  an exploratory passive capture while the campaigns, trial and
  restoration files differed from HEAD. Its recorded hashes stand.
  Exclude it from exact-source conclusions.
- `a100-ready` failed observation before either READY test. The prior
  adoption had initialized the device. TEMP returned `LATEST` with
  VERIFIED trust and `fresh=0`. Admission expected `REGISTER`.
  No data writes, hence no restoration. A new MCU boot isolated the
  follow-up `b100-ready`. Keep the failed attempt.
- `q` identifies [reviewed firmware](../../firmware-cli-handoff.md#reviewed-v2-applications)
  `b62529f080cd0f4656db17c29209ba3ba8eea0d5` with runner and inventory
  `d4868aa487ae239a1f2be788764f526355000500`. `a` denotes Arduino,
  `i` denotes native IDF. `100` selects `address` at 100 kHz,
  `400` selects `bench` at 400 kHz and `ret` selects `retained` at
  100 kHz.
- `observe` and `bind` include READY polling. Warm `adopt` checked
  continuous CONV 4, AVG 8, limits −32768 and 24576, alert active
  low on threshold, offset unmanaged. Both `retained` runs adopted
  before the ordinary/retained pair. Arduino read 3022 twice and
  IDF read 3024 twice. Each extra receive added no pointer or data
  write and returned `LATEST` with `fresh=0`.
- `cycle` changed CONV to 5 and ran mode, limits, offset, recover and
  jobs. Managed shots, latch, acknowledgment, re-arm and therm checks
  use register evidence. Cancellation used zero callbacks. Applying
  +128 counts shifted TEMP by +125 to +127 counts. `repeat` exercised the
  five campaigns twice per stack. `reboot` changed to cycle 5. The
  new session found 5 with UNKNOWN trust and an uninitialized driver,
  then restored and verified the original profile. MCU restart gives
  no evidence of sensor reload.

| Run | UTC | Status | Requests | Replies | Reads | Retained | Writes | Restore |
|---|---|---|---:|---:|---:|---:|---:|---|
| [a100-observe](132841-5cf2871ba78b/summary.json) | 132841 | PASS | 54 | 69 | 49 | 0 | 0 | NOT RUN |
| [a100-bind](132916-a7f51509bea4/summary.json) | 132916 | PASS | 55 | 70 | 44 | 0 | 0 | NOT RUN |
| [a100-adopt](132922-a2f1d6904143/summary.json) | 132922 | PASS | 20 | 35 | 24 | 0 | 0 | NOT RUN |
| [a100-ready](132923-bf9861cdff64/summary.json) | 132923 | FAIL | 12 | 12 | 3 | 0 | 0 | NOT RUN |
| [b100-ready](133252-6b23970f3218/summary.json) | 133252 | PASS | 258 | 273 | 248 | 0 | 0 | NOT RUN |
| [b100-watch](133329-15bb289a6cdb/summary.json) | 133329 | PASS | 38 | 354 | 319 | 0 | 0 | NOT RUN |
| [b100-slow](133401-4330958c929e/summary.json) | 133401 | INC | 216 | 755 | 36210 | 0 | 0 | NOT RUN |
| [qa400-observe](135431-48bdffa33650/summary.json) | 135431 | PASS | 51 | 66 | 46 | 0 | 0 | NOT RUN |
| [qa400-watch](135437-b4e205f79cd9/summary.json) | 135437 | PASS | 38 | 354 | 319 | 0 | 0 | NOT RUN |
| [qa400-cycle](135512-5ec8fc4930b4/summary.json) | 135512 | PASS | 860 | 1344 | 1054 | 0 | 135 | PASS |
| [qa400-avg](135531-f20e592e2f9c/summary.json) | 135531 | INC | 180 | 516 | 2897 | 0 | 32 | PASS |
| [qa400-console](135602-66e72cfc75d1/summary.json) | 135602 | PASS | 1225 | 1350 | 1329 | 0 | 40 | PASS |
| [qa400-shots](135631-e8abb18439a6/summary.json) | 135631 | PASS | 114 | 240 | 417 | 0 | 134 | PASS |
| [qa400-fast](135706-f0414f770156/summary.json) | 135706 | INC | 496 | 1360 | 5208 | 0 | 100 | PASS |
| [qa400-bind](135731-0e0c6168b8d5/summary.json) | 135731 | PASS | 55 | 70 | 44 | 0 | 0 | NOT RUN |
| [qa400-slow](135737-e68a7f904cbd/summary.json) | 135737 | INC | 141 | 484 | 38138 | 0 | 0 | NOT RUN |
| [qa400-adopt](135828-ed320a43e2b0/summary.json) | 135828 | PASS | 20 | 35 | 24 | 0 | 0 | NOT RUN |
| [qaret-observe](135847-22ee6c158c36/summary.json) | 135847 | PASS | 49 | 64 | 44 | 0 | 0 | NOT RUN |
| [qaret-retained](135854-3afcf11b59e4/summary.json) | 135854 | PASS | 30 | 45 | 25 | 1 | 0 | NOT RUN |
| [qiret-observe](135911-af668a143e78/summary.json) | 135911 | PASS | 52 | 67 | 47 | 0 | 0 | NOT RUN |
| [qiret-retained](135918-5df32d4d6330/summary.json) | 135918 | PASS | 30 | 45 | 25 | 1 | 0 | NOT RUN |
| [qi400-observe](135935-e06b04a72e70/summary.json) | 135935 | PASS | 47 | 62 | 42 | 0 | 0 | NOT RUN |
| [qi400-watch](135941-756698a13914/summary.json) | 135941 | PASS | 38 | 354 | 319 | 0 | 0 | NOT RUN |
| [qi400-cycle](140012-061ee6a0513d/summary.json) | 140012 | PASS | 802 | 1286 | 1008 | 0 | 135 | PASS |
| [qi400-avg](140035-fe11bf6ff749/summary.json) | 140035 | INC | 180 | 517 | 2897 | 0 | 32 | PASS |
| [qi400-console](140108-67d2e065d9b5/summary.json) | 140108 | INC | 807 | 932 | 911 | 0 | 40 | PASS |
| [qi400-shots](140139-63cb891fe4fc/summary.json) | 140139 | PASS | 114 | 240 | 417 | 0 | 134 | PASS |
| [qi400-fast](140215-156a259ebca9/summary.json) | 140215 | INC | 496 | 1360 | 5208 | 0 | 100 | PASS |
| [qi400-bind](140239-10693778b486/summary.json) | 140239 | PASS | 57 | 72 | 46 | 0 | 0 | NOT RUN |
| [qi400-slow](140246-839921511f19/summary.json) | 140246 | INC | 141 | 483 | 38138 | 0 | 0 | NOT RUN |
| [qi400-adopt](140339-1a46402d05a3/summary.json) | 140339 | PASS | 20 | 35 | 24 | 0 | 0 | NOT RUN |
| [qa100-observe](140357-07d45f917cba/summary.json) | 140357 | PASS | 52 | 67 | 47 | 0 | 0 | NOT RUN |
| [qa100-ready](140403-a956fb9fdc5b/summary.json) | 140403 | PASS | 263 | 278 | 253 | 0 | 0 | NOT RUN |
| [qa100-cycle](140440-8e8da350b303/summary.json) | 140440 | PASS | 856 | 1340 | 1049 | 0 | 135 | PASS |
| [qa100-avg](140500-074d6138b52c/summary.json) | 140500 | INC | 180 | 511 | 2897 | 0 | 32 | PASS |
| [qa100-console](140532-ebae81c0d8ad/summary.json) | 140532 | PASS | 1198 | 1323 | 1302 | 0 | 40 | PASS |
| [qa100-repeat](140601-0e7002fac1e2/summary.json) | 140601 | PASS | 1579 | 2432 | 1904 | 0 | 246 | PASS |
| [qa100-reboot](140628-12482e211730/summary.json) | 140628 | PASS | 77 | 152 | 117 | 0 | 12 | PASS |
| [qa100-fast](140646-394e9ff27c44/summary.json) | 140646 | INC | 399 | 1086 | 2682 | 0 | 80 | PASS |
| [qa100-bind](140704-b31413ac5ca8/summary.json) | 140704 | PASS | 60 | 75 | 49 | 0 | 0 | NOT RUN |
| [qa100-slow](140710-61c47c18fafe/summary.json) | 140710 | INC | 191 | 666 | 35186 | 0 | 0 | NOT RUN |
| [qa100-adopt](140823-b102aedcd5aa/summary.json) | 140823 | PASS | 20 | 35 | 24 | 0 | 0 | NOT RUN |
| [qi100-observe](140840-b760326bc582/summary.json) | 140840 | PASS | 54 | 69 | 49 | 0 | 0 | NOT RUN |
| [qi100-ready](140846-d3de2d152b9a/summary.json) | 140846 | PASS | 216 | 231 | 206 | 0 | 0 | NOT RUN |
| [qi100-cycle](140924-265dca5321ff/summary.json) | 140924 | PASS | 762 | 1246 | 1006 | 0 | 135 | PASS |
| [qi100-avg](140946-4ec34df127c9/summary.json) | 140946 | INC | 180 | 515 | 2897 | 0 | 32 | PASS |
| [qi100-console](141020-6e8c88a54673/summary.json) | 141020 | INC | 814 | 939 | 918 | 0 | 40 | PASS |
| [qi100-repeat](141050-bd59a9fed68e/summary.json) | 141050 | PASS | 1430 | 2283 | 1817 | 0 | 246 | PASS |
| [qi100-reboot](141123-d002e4cd4fbc/summary.json) | 141123 | PASS | 77 | 152 | 117 | 0 | 12 | PASS |
| [qi100-fast](141141-7b06e0d884a8/summary.json) | 141141 | INC | 400 | 1091 | 2682 | 0 | 80 | PASS |
| [qi100-bind](141203-5ec9386bb12a/summary.json) | 141203 | PASS | 58 | 73 | 47 | 0 | 0 | NOT RUN |
| [qi100-slow](141209-1480bc567802/summary.json) | 141209 | INC | 116 | 393 | 18114 | 0 | 0 | NOT RUN |
| [qi100-adopt](141252-73f379016a0f/summary.json) | 141252 | PASS | 20 | 35 | 24 | 0 | 0 | NOT RUN |

## Short stress runs

Eight successful runs yielded 1,118 samples over a combined 230.678 s
of first-to-last device timestamps. The 420 s per-process stop on six
follow-up soaks left room for the first two runs and the early failed
attempt within the one-hour cap. No timeout. TEMP resolution is 1/128 °C.
The 903 watch reads carry no freshness claim. No misses were inferred
in the three 31-sample READY runs. All 122 managed shots returned fresh
evidence. Each 61-shot window used 122 data writes plus setup and
restoration. A minimum 250 ms wait does not imply 4 Hz delivery.

| Run | Samples | Device span (ms) | Min counts | Max counts | Max step (counts) |
|---|---:|---:|---:|---:|---:|
| [b100-ready](133252-6b23970f3218/summary.json) | 31 | 30747 | 2999 | 3001 | 2 |
| [b100-watch](133329-15bb289a6cdb/summary.json) | 301 | 30334 | 2998 | 3001 | 2 |
| [qa400-watch](135437-b4e205f79cd9/summary.json) | 301 | 30044 | 3011 | 3014 | 1 |
| [qa400-shots](135631-e8abb18439a6/summary.json) | 61 | 23648 | 3021 | 3023 | 1 |
| [qi400-watch](135941-756698a13914/summary.json) | 301 | 30400 | 3024 | 3027 | 2 |
| [qi400-shots](140139-63cb891fe4fc/summary.json) | 61 | 24061 | 3031 | 3032 | 1 |
| [qa100-ready](140403-a956fb9fdc5b/summary.json) | 31 | 30726 | 3025 | 3027 | 1 |
| [qi100-ready](140846-d3de2d152b9a/summary.json) | 31 | 30718 | 3019 | 3021 | 1 |

## Trace captures

| Run | Captures | Schedule qualified | Polls | READY | Range of maximum read times (µs) | Skipped slots |
|---|---:|---:|---:|---:|---:|---:|
| [b100-slow](133401-4330958c929e/summary.json) | 8 | 8 | 36008 | 76 | 880–899 | 0 |
| [qa400-avg](135531-f20e592e2f9c/summary.json) | 4 | 0 | 2682 | 87 | 523–542 | 0 |
| [qa400-fast](135706-f0414f770156/summary.json) | 5 | 0 | 4565 | 369 | 521–553 | 0 |
| [qa400-slow](135737-e68a7f904cbd/summary.json) | 5 | 0 | 38005 | 48 | 514–528 | 0 |
| [qi400-avg](140035-fe11bf6ff749/summary.json) | 4 | 0 | 2682 | 88 | 885–901 | 0 |
| [qi400-fast](140215-156a259ebca9/summary.json) | 5 | 0 | 4565 | 371 | 881–891 | 2 |
| [qi400-slow](140246-839921511f19/summary.json) | 5 | 0 | 38005 | 49 | 847–859 | 2 |
| [qa100-avg](140500-074d6138b52c/summary.json) | 4 | 0 | 2682 | 82 | 914–920 | 0 |
| [qa100-fast](140646-394e9ff27c44/summary.json) | 4 | 0 | 2164 | 288 | 912–924 | 0 |
| [qa100-slow](140710-61c47c18fafe/summary.json) | 7 | 6 | 35007 | 68 | 884–906 | 0 |
| [qi100-avg](140946-4ec34df127c9/summary.json) | 4 | 0 | 2682 | 86 | 1243–1263 | 0 |
| [qi100-fast](141141-7b06e0d884a8/summary.json) | 4 | 0 | 2164 | 292 | 1250–1261 | 0 |
| [qi100-slow](141209-1480bc567802/summary.json) | 4 | 0 | 18004 | 38 | 1213–1219 | 0 |

See [all trace cells](trace.csv) for per-capture timing, bracket
counts, missing-event intervals by run directory and raw
filename. `avg` uses CONV 0 with AVG 1/8/32/64, `fast` uses CONV 0
with AVG 1 and `slow` observes unchanged CONV 4 with AVG 8. Completed
publication and release are separate from schedule admission. At
400 kHz every one of the 28 captures exceeded the 500 µs maximum
read. Both native 0.5 ms sweeps also skipped two slots each. At
100 kHz the limit is 900 µs. The current Arduino passive sweep met
the cadence criterion at 1, 2 and 5 ms, and failed admission at
10 ms. The 1 ms repeat and 5 ms qualification each inferred one missing
indication under the constant-period assumption. The other four
qualified captures inferred zero. IDF exceeded 900 µs in all twelve
captures at 100 kHz. No change to thresholds or repeat rules.

`console` uses separate serial polling. Arduino passed four averaging
cases at each rate. IDF passed AVG 8/32/64 but AVG 1 remained inconclusive. Only 18 of
41 indications followed a confirmed clear at each rate. The runner
requires at least 21. A passing cadence check does not
establish individual conversion time, physical phase or the loss
window. The [December 21 qualification](../2026-12-21-likal-coils-u2-com3/README.md)
and [frozen study](../../prompts/deferred/70_hil-ready-timing.md) stand.

## Integrity and restoration

- Verified 139 tracked and 114 external file hashes across 33 boots.
  Compared TX intent with emitted bytes, checked request and response
  checksums, verified successive response sequences by boot and
  checked target, identity and counters. No forbidden command. The
  runner's `xfer` fields separate ordinary and retained reads. Verified 15,698 requests and 27,941 replies.
  Total attempts comprised 208,911 ordinary reads, two retained
  receives and 1,972 sensor data writes.
  A second reader independently checked 23 runs, including the 400 kHz
  trials, 28 restored readbacks, both retained cases and the early
  admission failure.
- **Sensor PASS.** 22 writing runs recorded VERIFIED restoration.
  ID 0117, stable CONFIG 0220, THIGH 6000, TLOW 8000, OFFSET 0000,
  EEPROM_UL 0000 and shadows D02D/0F46/263D (hex). Checked stored
  preimages, final hardware, shadow words, desired settings and
  ownership, including changed-boot and guarded timing runs.
  No COM3 restoration hold. CONFIG and TEMP observations consume
  flags. Conversion history and consumed flags cannot be restored.
- **Controller PASS.** Wrote the original `as-found.bin` at address
  zero and [verified the full flash](controller/verify-after.txt)
  before returning control to the original firmware. SHA-256
  `1552772b976a3ef4a02f744d4c18228bd4b0d401ad5d2b31072d56bc1da854a6`.
  Sensor evidence ends before that firmware resumes.

## Unperformed cases

These cases remain NOT RUN here. [Restricted campaigns](../../prompts/deferred/64_hil-nonvolatile-bus.md)
require their named grants and fixture conditions. No EEPROM cycle spent.

| Operation | Missing condition |
|---|---|
| Power-on image, comparison and cold adoption | No witnessed sensor power transition or independent reload path. A controller reset leaves the chip running. |
| Trigger only | No independently quiescent shutdown fixture. The baseline was continuous. This trial leaves the chip in shutdown. |
| Comparator reset, issuance only, THIGH marker | No separate named addressed-reset scope. Issuance can lose settings. Marker additionally requires an independently established stored THIGH. |
| Locked scratch | No separate authorization naming unit, word and value for traceability loss, or independent reload for cleanup. |
| THIGH, TLOW, defaults, general-purpose programming and reload | No named per-location cycle budget, enrollment, witnessed reload or original stored image. Continuous-start programming remains denied. |
| Relock by zero and unlocked CONFIG behavior | No qualified stock route or experimental grant. |
| General call, ARA including zero and multiple responders | Five other devices share the segment. No separate grants, isolated segment or wired ALERT. Only one bound target. |
| Pin levels, BUSY at load, coherent update, offset ordering and saturation | No timed pin or power capture, controlled update alignment or thermal stimulus. No analyzer, controllable fault injector or reference thermometer. |
| Absent, other address, mux, loss, multi-target, other parts and P4 | No authorized matching fixture. COM18 was untouched. |

The manual work adds observations for stages 40, 64, 70 and 79.
It does not close their outstanding requirements.
