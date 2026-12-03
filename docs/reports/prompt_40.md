# 40 — Read-only hardware qualification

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

| BOM model | Physical identity / TEMP / flags / shadows | Physical transcript |
| --- | --- | --- |
| TMP116 | NOT RUN | None |
| TMP116N | NOT RUN | None |
| TMP117 | NOT RUN | None |
| TMP117M | NOT RUN | None |
| TMP117N | NOT RUN | None |
| TMP119 | NOT RUN | None |

## Phase b verification

Input `main` was `76c011c3753e99122cc2b6dfad5e439343771809`. The stage 53 closure has the requested subject and five documentation paths directly on `cab6b38`. The wrapper recorded equality with `origin/main` at 10:06:24 Prague time on December 3. Its clean acceptance receipt covers all 40 native tests on `cab6b38`. Stage 40 consumes the stage 39 [runner](../../tools/hil_tmp11x_runner.py), the [firmware handoff](../firmware-cli-handoff.md) and [audit 53](prompt_53.md#phase-d-acceptance). The TMP1x2 runner at clean sibling revision `0791429f8fce1170e2082f1b011456fc461318b8` provides precedent for dry-run and transcript capture. This recipe uses the audited TMP11x protocol and model map.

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
