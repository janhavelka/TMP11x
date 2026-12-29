# 40 — Read-only hardware qualification

The commands, grant and firmware identities below belong to their dated
sessions. For another run, check [current coverage](../prompts/PROGRESS.md#open-work),
[image selection](../firmware-cli-handoff.md#matching-an-image) and
[runner requirements](../testing.md#serial-acquisition-and-dry-run).
The earlier grant supplies no authority for a new session.

**PARTIAL · read-only physical PASS on one TMP117 · 2026-12-05.** One Likal_coils sensor head answered at `0x4B` with DEVICE_ID `0x0117` and passed the complete read-only campaign. It reported identity, CONFIG, TEMP, DATA_READY read-to-clear, limits, offset and EEPROM shadows with zero sensor data writes. The owner confirmed the fitted part is a TMP117, ordered as TMP117AIDRVR. [Model confirmation](#model-confirmation) The TMP116/N, TMP117M/N and TMP119 rows, the alert-latch acknowledgement and all electrical, timing and accuracy checks remain NOT RUN. Stage 41 was not granted. On 2026-12-07 the stock runner repeated the read-only campaign with read-only polling on the same head and passed with both the native IDF and the Arduino image. [Rerun](#stock-runner-rerun-2026-12-07)

## Physical session 2026-12-05

### Authorization and scope

The grant is a message-only grant in the user's visible message of this session. No authorization record exists and none was created. The stage 39 runner accepts only flat JSON or `key=value` grants for automatic validation, so the prose was interpreted directly as [testing.md](../testing.md#serial-acquisition-and-dry-run) requires.

| Grant item | Scope as interpreted |
| --- | --- |
| Port and board | COM3 only. Do not open COM18, COM13 or COM15. ESP32-S3 test board with a native USB Serial/JTAG console. Upload authorized, no flash backup needed. |
| Target | Likal_coils sensor head U2 at `0x4B`, wired directly with no mux. Bus peers `0x2A`, `0x3C`, `0x4B`, `0x50`, `0x51`, `0x54`. |
| Actions | Identity first by a read-only DEVICE_ID read. Stop if the part is not TMP116/117/119. One bus scan. Apart from the scan, address only `0x4B`. SCL 100 or 400 kHz. |
| Campaign | Stage 40 read-only: identity, repeated TEMP with freshness and DATA_READY, CONFIG, EEPROM shadows, status-flag read-to-clear and passive health. |
| Excluded | Every register write, including CONFIG, limits, one-shot, soft reset and general-call reset. No nonvolatile EEPROM write. Stage 41 volatile trials and soak need a separate grant. |

### Fixture

| Item | Record |
| --- | --- |
| Controller | ESP32-S3 (QFN56) revision v0.2, 4 MB embedded flash, 2 MB PSRAM, MAC `1c:db:d4:80:dc:2c` as reported by esptool. COM3 is USB VID `303A` PID `1001`. |
| Sensor head | Likal_coils Rod-QC curved flex sensor head, U2. Strap, bypass and ALERT details come from the grant. |
| Part identity | TMP117, orderable TMP117AIDRVR (WSON-6 DRV, marking T117 per [SNOSD82D p.46](../reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=46)), confirmed by the owner. DEVICE_ID `0x0117` matches the [TMP117-like group](../variants.md), REV 0. TMP117, TMP117M, TMP117N and TMP119 share this base ID. Package marking and lot were not read. |
| Address | `0x4B`, ADD0 tied directly to SCL |
| Supply and bypass | `+3V3_HEAD_SW` at 3.3 V, operator-confirmed and not measured. A single 1 µF C6. |
| I²C | SDA GPIO8, SCL GPIO9, direct wiring, configured at 100 kHz. Pull-ups not inspected. No logic analyzer. The product uses a TCA9548A over about 150 mm harnesses at 400 kHz. That route was not tested. |
| ALERT | Not connected. Flags are visible only through CONFIG. |
| Thermal | Bench ambient with no reference thermometer. Room-temperature plausibility only. |

### Firmware and tools

The probe is a small ESP-IDF 5.5.5 application stored with its source under [`probe/`](../hil/2026-12-05-likal-coils-u2-com3/probe/). It stays silent on I²C until a host line command, and each command runs at most once per boot. `id` sends pointer `0x0F` and reads two bytes at `0x4B`. `scan` probes `0x08`–`0x77` with START, address and write bit, then STOP, at 100 kHz.

The observation image is the native IDF S3 basic app at clean source `0e3db4c`. That commit adds the `TMP11X_ADDRESS` CMake option, so the app binds `0x4B` without bus traffic at boot. Its bind and discovery mask is 8 and its SCL is 100 kHz. The application ELF SHA-256 is `945c1d89…22fb74` and the BIN SHA-256 is `de140fd3…8e725d`. `tools/check_firmware_image.py --cli` verified the target, source stamp and embedded digest. [Image record](../firmware-cli-handoff.md#stage-40-bench-image)

Both images were written with esptool 4.13.0 from the IDF 5.5.5 environment, using `--before default_reset --after watchdog_reset`. On this board a USB reset enters ROM download mode, and the watchdog reset starts the application. The probe was flashed at 15:40:33 UTC and the observation image at 15:45:21 UTC.

The runner's serial mode could not be used unchanged for two reasons. It returns BLOCKED for a prose grant, and its image gate accepts only the stage 55 profiles at `0x48`/`0x49`. The [bench driver](../hil/2026-12-05-likal-coils-u2-com3/bench/stage40_bench.py) imports the stage 39 `ObservationSession`, `SerialWire`, `publish` and observation checks unchanged. It runs the runner's standard campaign, then the read-to-clear and polling steps below. It sends only passive and register-read commands. It fails on any sensor data-write or mux attempt, a counter discontinuity or an unexpected status. The port opens with DTR and RTS deasserted.

```powershell
python -B build/p40/bench/stage40_bench.py --root . --port COM3 --fixture likal-coils-u2-com3 --image build/p40/basic-esp32s3-4b/tmp11x_observation.bin --firmware 0e3db4c7796a0e5312c30718352111b4325f0252 --build 945c1d895de3c2689cd91bc0aa60cf3fefe555b792d859665d235a579922fb74 --bin-sha256 de140fd39ef63183a647ed055840f63ae1f909b954e745309daa6ae8998e725d --grant-note "<manual interpretation>" --fixture-json build/p40/bench/fixture.json --output build/p40/acquisitions --poll-seconds 10
```

### Evidence

All files are in [`docs/hil/2026-12-05-likal-coils-u2-com3/`](../hil/2026-12-05-likal-coils-u2-com3/README.md), whose index lists their hashes.

| Run | UTC | Result |
| --- | --- | --- |
| Probe `id` | 15:40:51 | `err=ESP_OK raw=0x0117` |
| Probe `scan` | 15:40:55 | ACK at `0x2A`, `0x3C`, `0x4B`, `0x50`, `0x51`, `0x54`. 106 NACKs and no other errors. This matches the expected peers. |
| `154542-73049c4f9ee6` | 15:45:42 | FAIL in the driver. A local variable shadowed the campaign function after the port opened. No bytes were exchanged. |
| `154556-7737f03b8f2b` | 15:45:56 | All device observations OK. The driver then failed because it expected passive `latest` to return OK. In bound-only mode the library correctly returns MEASUREMENT_NOT_READY. No final counter snapshot followed, but the `after-C` snapshot covers every sensor transfer. |
| `154646-202106fd601b` | 15:46:46 | **PASS.** Corrected driver on the same boot. Manifest hashes are `cc1ef36e…` for `summary.json` and `baeefd59…` for `transcript.jsonl`. |

### Results

**Identity.** The probe's raw word was `0x0117`. The library's `identity` reported `group=TMP117_LIKE compatible=1 revision=0`, and `caps` reported offset, addressed reset and three shadows.

**Configuration.** CONFIG read `0x0220`, and `0x2220` while DATA_READY was set. This is MOD 00 (continuous), CONV 4, AVG 01 (8 samples), T/nA 0 (alert mode), POL 0 and DR/Alert 0. HIGH, LOW and EEPROM_Busy were 0. THIGH was `0x6000` (+192 °C), TLOW `0x8000` (−256 °C) and OFFSET `0x0000`. These match the TMP117 factory defaults, which give a 1 s cycle. [SNOSD82D pp. 25–28](../reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=25)

**Temperature.** In the passing run, all 11 individual TEMP reads and the dump's TEMP row returned `0x0C86` (25.047 °C). The earlier run's individual reads returned `0x0C88` or `0x0C89` (25.063–25.070 °C), and its dump returned `0x0C89`. The bound-only reads reported `source=REGISTER fresh=null trust=UNKNOWN startup_proven=0`. During polling each TEMP read followed a CONFIG read that showed DATA_READY by 15–18 ms. DATA_READY reasserted between samples even when successive TEMP words were equal. No reference thermometer was used.

**DATA_READY and read-to-clear.** After waiting more than one cycle, CONFIG showed READY=1 and a second CONFIG 16 ms later showed READY=0. After another wait, a TEMP read was followed 15 ms later by a CONFIG read with READY=0. The CONFIG pair records the asserted flag followed by a clear flag. The TEMP sequence agrees with the specified clear-on-read behavior. READY immediately before TEMP was unobserved. The [bench script](../hil/2026-12-05-likal-coils-u2-com3/bench/stage40_bench.py) requested 125 ms sleeps. The [66 poll timestamps](../hil/2026-12-05-likal-coils-u2-com3/154646-202106fd601b/summary.json) were 135–168 ms apart (median 150 ms). Nine READY indications were spaced 915–1069 ms apart. The earlier run saw ten. This agrees with the 1 s cycle within the poll granularity. HIGH and LOW never set under the factory limits, so alert-latch acknowledgement is NOT RUN.

**EEPROM shadows.** EEPROM_UL was `0x0000`: locked and not busy. EEPROM1 at `0x05` read `0xD02D`, EEPROM2 at `0x06` read `0x0F46` and EEPROM3 at `0x08` read `0x263D`. Both complete runs and both routes (`eeprom` and `dump`) returned the same words. They are arbitrary values with no serial-number or NIST interpretation.

**Health and transfers.** Passive `health` reported state 0, `initialized=0`, `online=0` and zero successes and failures before and after the campaign. This is expected: public diagnostics are health-neutral and nothing was initialized. [API contract](../api-contracts.md) Both complete runs used boot session `381186403198255901`, so opening the port did not reset the board. Counters started at zero on that boot. The earlier run's last snapshot was 98 pointer selections and 98 reads, and the final snapshot was 195 each. Data writes, mux writes and saturation were zero at every snapshot. The standard campaign added 1, 0, 1, 1, 5 and 10 reads for identity, caps, config, read, eeprom and dump. No I²C error, NACK, checksum error or lost line occurred. The boot announcement, sequence 1, was emitted before the first port open and not received. The bootstrap joined at sequence 2 as the protocol allows.

### Model confirmation

On 2026-12-05, after the session, the owner stated in this conversation that
the board carries a TMP117. FieldCore-node's head documentation at `a23d833a`
lists U2 as TMP117AIDRVR with ADD0 to SCL at `0x4B`
(`docs/guidelines/rodtester.md` line 116). The read ID `0x0117` agrees. The ID
also matches TMP117M, TMP117N and TMP119. The owner's statement and
the BOM identify the fitted part. The retained `bench/fixture.json`
and run summaries keep the wording they had when captured.

### Per-model rows

| BOM model | Physical identity / TEMP / flags / shadows | Physical transcript |
| --- | --- | --- |
| TMP116 | NOT RUN — no hardware | None |
| TMP116N | NOT RUN — no hardware | None |
| TMP117 | PASS (read-only, room temperature) — one owner-confirmed TMP117AIDRVR with ID `0x0117` passed the campaign. Marking and lot not read; no accuracy claim. | [`154646-202106fd601b`](../hil/2026-12-05-likal-coils-u2-com3/154646-202106fd601b/manifest.json) |
| TMP117M | NOT RUN — no hardware. The fitted part is a plain TMP117. | None |
| TMP117N | NOT RUN — no hardware. The fitted part is a plain TMP117. | None |
| TMP119 | NOT RUN — no hardware | None |

### Not run and open gates

- **Marking.** The U2 marking (T117 expected) and lot were not read.
- **Alert latches.** Acknowledgement of HIGH/LOW needs a controlled limit change in stage 41.
- **Writes and managed acquisition.** The read-only grant excluded `begin`, configuration writes, one-shot triggers and reset. `settings` and `latest` are passive queries. `read --fresh` requires a verified continuous profile and makes no data writes. This session stayed bound only. The later [v2 adoption route](../cli-protocol.md) was outside this campaign.
- **Startup.** TEMP `0x8000` and POR BUSY need a power cycle, which was outside this grant.
- **Bus and electrical.** 400 kHz was not run. The product's TCA9548A route and harness, measured VDD, pull-ups, SCL waveform, ACK/NACK and repeated START on the wire were not checked. Hard callback time and post-fault quiescence were not exercised because no fault occurred.
- **Accuracy.** Accuracy, thermal settling, self-heating and TEMP byte coherence (F08) were not assessed. No reference thermometer was used.

### Software checks

`python -B scripts/check_promptset.py` passed before the `0e3db4c` commit. The 0x4B profile linked with IDF 5.5.5 before and after that commit. The image checker passed on the flashed BIN. The automatic CI run for the push was not polled, as COMMON requires for stages before 43.

## Stock-runner rerun 2026-12-07

The owner reaffirmed the stage 40 grant on 2026-12-07 once COM3 was free.
Before the port was opened, no process or Claude session held it. The stock
runner at `c563ed1` admitted both images through the stage 66 inventory and
the digest-bound interpretation of the original grant. It then ran the
standard observation and `--poll-ready` with zero sensor data writes.

| Run | Image | Result |
| --- | --- | --- |
| [`114723-92c8bec98841`](../hil/2026-12-07-likal-coils-u2-com3/114723-92c8bec98841/manifest.json) | Native IDF, `0e3db4c`, stage 40 BIN | PASS. TEMP 22.90 °C. READY spacing 1049 and 1035 ms. |
| [`115205-196461388600`](../hil/2026-12-07-likal-coils-u2-com3/115205-196461388600/manifest.json) | Arduino, `c563ed1`, profile `address`, mask 8 | FAIL before any sensor request. The 8 MB partition table of the devkitc-1 build made the 4 MB board boot-loop. |
| [`115308-da9d2490df43`](../hil/2026-12-07-likal-coils-u2-com3/115308-da9d2490df43/manifest.json) | Same Arduino BIN, 4 MB partition table at 0x8000 | PASS. TEMP 22.94 °C. READY spacing 1066 and 1067 ms. The console carried only protocol records. |

Identity, the observed profile and the EEPROM_UL state matched the
2026-12-05 session. The Arduino BIN was added to the
[image inventory](../accepted-images.json) through the documented receipt
import. [Session record](../hil/2026-12-07-likal-coils-u2-com3/README.md)

## Blocked record of 2026-12-03

**BLOCKED · physical NOT RUN · 2026-12-03.** The current user instructions supply neither a fixture grant nor a path to the user's authorization record. The assembled board, BOM and installed image are unknown. No serial port was enumerated or opened and no upload, power cycle or sensor transaction occurred. The phase-b deliverable is the checked observation recipe below. Stage 41 still needs an actual qualified session on its fixture and separate volatile scope. Audit 54 needs physical evidence from both stages.

## Before opening the specified port

Read the original visible user instruction or the record at the path the user named. Match the board/revision, USB port, exact BOM model and seven-bit address, route, mux and all bus participants, including other masters. Verify that observation and its CONFIG/TEMP read effects are within scope. Record upload and power-cycle permissions separately. This recipe assumes an already installed observation image. The runner requests DTR and RTS deasserted, but the USB adapter may reset the board on open. Establish that any such boot returns to bus-silent binding. Requalify the session after a reconnect, reboot, rebind or target mismatch. [Fixture grant contract](../prompts/COMMON.md#blocked-tasks-and-the-final-verdict)

Record the following alongside the transcript. All physical entries are currently **unknown**.

| Fixture record | Evidence to collect |
| --- | --- |
| Part and ownership | Board serial/revision, ordering code, package and grade from the BOM, actual marking, lot if legible, granted route and participants. On a TMP117EVM document the separated sensor section or verified MSP430 isolation/reset. Record prior GUI programming or unknown EEPROM provenance. The EVM GUI can program nonvolatile settings. [TI SNOU161 pp. 3, 22](../reference/source/TMP117-Evaluation-Module-User-Guide-SNOU161.pdf) |
| Electrical setup (F02–F04, F16) | Record package orientation/pinout, ADD0 connection and derived address, common ground, SDA/SCL GPIOs, pullup resistances and rail, local bypass, measured VDD at the sensor, ALERT route/pullup or unconnected state, bus loading and configured clock. Compare VDD and temperature against the exact grade. Record measured SCL and ACK/NACK, repeated START, two-byte read and STOP only if captured on an analyzer. [Board integration](../board-integration.md) |
| Measurement conditions (F16–F17) | UTC date/time, mounting and thermal contact, heat sources, settling interval, ambient/reference temperature, probe placement, instrument identity and calibration if available. Compare signed TEMP to that reference for plausibility. Full-range accuracy, thermal settling, TEMP byte coherence and traceability remain unqualified. [Exact-grade measurement conditions](../board-integration.md#guaranteed-accuracy) |

## Run one bounded observation

From the repository root, preview the exact observation plan offline.

```powershell
python -B tools/hil_tmp11x_runner.py dry-run --model TMP117 --address 0x48
```

The following PowerShell command is for **one specific profile**. Use it only when the verified fixture matches the default Arduino ESP32-S3 image, TMP117 already bound at 0x48, ADD0 at GND, direct bus on GPIO8/GPIO9 and 100 kHz. Set the seven variables in the first array from the original grant and actual setup. `$grantPath` is the user-named record. A message-only grant instead uses the original visible message verbatim on stdin with `--grant -` as described in the runner guide. An alternate profile needs its own accepted BIN, ELF digest, target, binding and matching wiring. The address mask alone does not establish the active binding. [Accepted images](../firmware-cli-handoff.md#accepted-firmware-builds) · [Serial runner](../testing.md#serial-acquisition-and-dry-run)

```powershell
$required = @($grantPath, $fixtureName, $portName, $busPeers, $package, $measuredVdd, $alertWiring)
foreach ($value in $required) {
    if ([string]::IsNullOrWhiteSpace($value)) { throw 'Missing grant or fixture measurement' }
}
$observeArgs = @(
    'serial', '--grant', $grantPath, '--fixture', $fixtureName, '--port', $portName,
    '--peers', $busPeers, '--route', 'direct', '--baud', '115200',
    '--model', 'TMP117', '--address', '0x48', '--package', $package,
    '--supply', $measuredVdd, '--add0', 'GND', '--alert', $alertWiring, '--bus-hz', '100000',
    '--library', '0.1.0', '--target', 'esp32s3',
    '--firmware', 'cab6b38db9a05fada412c651a8921442f0e2c1c0',
    '--build', '678662ea2a6684178845e1ae6ae258e5367b814196415dc1607132c35330dcd2',
    '--image', 'build/p53/default/build/esp32s3dev/firmware.bin',
    '--timeout', '10', '--output', 'build/p40/acquisitions'
)
python -B tools/hil_tmp11x_runner.py @observeArgs
if ($LASTEXITCODE -ne 0) { throw "Observation stopped with runner exit $LASTEXITCODE" }
```

The runner checks the original grant and BIN before opening the port. The example BIN SHA-256 is `9309a27267b8961c3619401554238f17cb5aae8eeaf8267c457732ddd630c19f`. It sends a session-zero `version` request with a random nonzero request ID and requires the matching reply, even if a boot announcement arrives first. It checks the protocol, boot session, library, firmware source, ELF identity, target, model and address. The next request, `bus`, checks the reported clock and address mask. Both requests are sensor-bus-silent. The bootstrap, the bus check and the full observation sequence below each have a separate 10-second deadline. Discovery, initialization, configuration writes, one-shot, reset, EEPROM unlock/program and volatile trials are outside this recipe.

## Read the evidence in acquisition order

| Runner step | What to retain and how to interpret it |
| --- | --- |
| Initial `version` and `xfer` | Preserve boot/session, request and sequence IDs, model/address, source and build. Require continuous unsaturated counters, zero sensor data-write attempts since boot and zero mux attempts on this direct route, including every later checkpoint. Each combined read selects a register pointer and reads one word. Independent wire traffic and other masters require separate evidence. |
| `identity`, `caps` | Record the complete raw ID, compatible group and reported revision, then compare the capabilities to the independently identified BOM. Stop on mismatch. The grade and lot come from the physical record. |
| `config`, `read` | Keep raw CONFIG before acknowledgement, mode bits, cycle, averaging, HIGH/LOW, READY, BUSY, therm mode and retained flags. Record the first TEMP word, signed counts divided by 128 for °C, tick, source, freshness, trust and startup proof. A bound-only register read has `fresh=null`. Report shutdown or absent readiness as unknown freshness. Record `0x8000` with its startup context. Equal successive words cannot determine whether a conversion intervened. |
| `eeprom`, `dump` | Keep the ordered ID, lock/busy and volatile shadow rows with arbitrary original values. On TMP116/N the shadow pointers are 5, 6, 7, 8. On TMP117/M/N and TMP119 they are 5, 6, 8 and pointer 7 is the signed offset. Preserve both TEMP observations, limits, offset where applicable and both CONFIG observations. The dump reads TEMP before CONFIG. These sequential words have individual timestamps. |
| Read-to-clear cases | Record the initial CONFIG bits, the later dump CONFIG and the retained history. The scalar CONFIG and both TEMP reads can clear DATA_READY before the dump samples CONFIG. A later zero cannot identify which read cleared it, and a new conversion can reassert it. In alert mode CONFIG acknowledges latched HIGH/LOW. TEMP leaves those latches intact. In therm mode HIGH follows hysteresis and LOW stays zero. Record a clear event as NOT RUN if the initial flag was clear, or inconclusive if intervening activity prevents attribution. The acknowledgement mask describes the read effect even when the flag was clear. Consumed events cannot be restored. Controlled threshold trials belong to stage 41. |
| Final `xfer` | Compare each post-command snapshot to the preceding one on the same boot. The sixth, immediately after `dump`, is the final snapshot. On a successful TMP117 run, both the pointer and read counters increase by 18 from the initial snapshot. Preserve partial rows, failed pointer, possible clear mask and counter/session discontinuities on failure. A nonzero data-write count fails the instrumented check. Missing or saturated counts leave the no-write claim unverified. Retain mismatched IDs or unstable values and investigate before further access. |

Retain the exact expanded command, UTC time, `summary.json` and unmodified directional `transcript.jsonl`. A run that opened the port also produces a review copy and SHA-256 `manifest.json` under `docs/hil/<date>-<fixture>/<run>/`. Verify the hashes of both files and attach setup notes and any independent instrument traces to that run. Report a pass only for the identified unit, package and conditions after reviewing raw framing, both counter snapshots and all suite verdicts. Runner exit 2 denotes a blocked run and exit 1 denotes failure. [Field definitions and failed-read evidence](../cli-observations.md)

The 2026-12-03 per-model table listed all six rows as NOT RUN. The [2026-12-05 rows](#per-model-rows) supersede it.

## Phase b verification

Input `main` was `76c011c3753e99122cc2b6dfad5e439343771809`. The stage 53 closure has the requested subject and five documentation paths directly on `cab6b38`. The wrapper recorded equality with `origin/main` at 10:06:24 Prague time on December 3. Its clean acceptance receipt covers all 40 native tests on `cab6b38`. Stage 40 consumes the stage 39 [runner](../../tools/hil_tmp11x_runner.py), the [firmware handoff](../firmware-cli-handoff.md) and [audit 53](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_53.md#phase-d-acceptance). The TMP1x2 runner at clean sibling revision `0791429f8fce1170e2082f1b011456fc461318b8` provides precedent for dry-run and transcript capture. This recipe uses the audited TMP11x protocol and model map.

On Python 3.12.10 the offline command above returned 16 planned requests, a null port, null trial cycle and physical NOT RUN. The command below drove the wrapper-built native fixture through stdin/stdout. Both commands finished within a 30-second subprocess limit.

```powershell
python -B tools/hil_tmp11x_runner.py --fixture build/agent-loop/local-verification/host/tmp11x_cli_fixture.exe --library 0.1.0 --model TMP117
```

The compiled fixture's initial counters were zero. Cumulative reads after identity, caps, CONFIG, TEMP, EEPROM and dump were 1, 1, 2, 3, 8 and 18. The final snapshot on the same session had 18 pointer selections, zero sensor data or mux writes and no saturation. TEMP reported `source=REGISTER fresh=null`. Both JSON outputs are retained under `build/p40/` as host evidence. The runner's `accepted_image` check passed on the actual S3 BIN, and the digest of the ELF matched the embedded 32 bytes at BIN offset 0xB0.

The documented PowerShell serial block stopped on missing inputs. With the Python invocation intercepted, its argument array passed the runner's serial parser and image check, including the 10-second timeout and absent volatile trial. The report links, six host checkpoints and shadow pointers passed direct checks. `python -B scripts/check_promptset.py` verified all 55 stages and `git diff --check` passed.

`python -B scripts/check_references.py` verified all 14 pinned PDFs. The source review covered address, temperature, CONFIG and accuracy in SBOS740A pp. 5, 20, 25–26, SNOSD82D pp. 6, 21, 26–27 and SNIS236 pp. 7, 23, 33–34, plus the EVM guide above. Managed `scripts/pio.cmd --version` reported PlatformIO Core 6.2.0. Stage 43 owns deliberate remote CI. [Pinned references](../reference/manifest.json)

## Phase c review

Two independent reviews checked the runner and firmware against the captured host results, and the fixture recipe against the pinned TI sources. The reviewed documentation commit was `099ddae55a6ea0f8758a6e74cb5177dcff495f2c`. The wrapper recorded equality with `origin/main` at 10:36:27 Prague time. The review corrected the serial bootstrap, timeout boundaries, final counter snapshot and interpretation of DATA_READY. The register maps confirm pointer 7 is EEPROM3 on TMP116/N and offset on TMP117/M/N and TMP119. [SBOS740A p. 24](../reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=24) · [SNOSD82D p. 25](../reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=25) · [SNIS236 p. 32](../reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=32)

The offline commands in this report reproduced the 16-request serial plan and the compiled fixture's six counter checkpoints. In the retained host trace, scalar CONFIG was `0xe000`, both TEMP reads returned −128 counts (−1 °C), and dump CONFIG was zero with HIGH/LOW still pending in software. The actual S3 BIN and its embedded ELF digest matched the accepted build. This report is the blocked `readonly-hil-record`. All six physical rows remain NOT RUN.

## Phase d acceptance

**Host acceptance PASS · physical qualification BLOCKED.** On December 3 the wrapper verified `main` and `origin/main` at `ab7489864c670afd970d7173a8c37e51fcba2f60` at 11:00:39 Prague time. The clean acceptance receipt for that revision records successful Git whitespace, native configure, native build and 40/40 native tests, including the compiled CLI fixture and all four HIL runner suites. The receipt is `local-checks/20261203-110041-acceptance-94132/receipt.json` in the external run directory.

The documented dry-run reproduced all 16 requests. The serial parser accepted the retained recipe arguments, and the default S3 BIN and embedded ELF digest matched the accepted profile. The retained host trace showed 18 pointer/read attempts each, zero sensor-data or mux writes, and unknown TEMP freshness. A byte-verified copy of the three offline JSON files is in `local-checks/20261203-110041-stage40-host/stage40-host.zip`, SHA-256 `1f9ab273e30c306bb8a8b86d259671b527df82de3e95ee2822c2388bc513c036`.

No original fixture grant or user-named authorization path was supplied. No port was opened. To resume, match the grant, assembled board and installed image to the recipe and retain the unmodified physical transcript with its counter snapshots. All six physical rows remain NOT RUN. Stage 41 requires that fixture qualification and separate volatile permission. Audit 54 requires physical evidence from both stages. Stage 42 is the next independent prompt.
