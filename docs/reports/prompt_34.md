# Prompt 34 — Arduino adapters and observation example

**Current status — PARTIAL.** See the [latest review and verification](#checks-before-and-after-dispatch)
for the CLI builds, host tests and outstanding timing evidence.
Build paths and versions below belong to their dated checkpoints. Use
the [Arduino guide](../board-integration.md#arduino-observation-example)
and [current image selection](../firmware-cli-handoff.md#matching-an-image)
for a new build.

## Phase a — Brief and baseline

**PARTIAL, 2026-12-01.** The inputs for implementation are present. Both board profiles have local toolchains. The two full firmware links and the proof that a Wire callback finishes within its caller's budget remain open. [Stage requirements](../prompts/deferred/34_arduino-examples.md), [handoffs](../prompts/HANDOFFS.md).

At dispatch, `main` and `origin/main` both resolved to `198ce25158bf3793e6e768328abe86dd910b64bb`. The diff from parent `411a99ca8281ed59b30be8e138c0e207dc517cc4` matches `commit_20261201-115435.json` in subject (“Close cooperative operations and native qualification audit”) and all three paths. It closes row 51 in PROGRESS, adds its report-index entry and appends acceptance to the [stage 51 report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_51.md). In the external `local-checks/` directory, `20261201-115435-acceptance-54704/receipt.json` records four passes including 30 Release tests on the parent. The separate `20261201-120020-docs-68904/receipt.json` records four passing checks for the documentation edits. The wrapper logged the commit at 12:00:22 Prague, upstream equality at 12:00:26 and completion of 51 at 12:00:27. The tracked tree was clean. The owner's untracked `.claude/settings.local.json` was present.

### Inputs checked at this revision

| Consumed artifact | Evidence used for the example |
| --- | --- |
| `tooling-plan`, `board-guide`, `version-tools` | Checked the [toolchain plan](../toolchain-and-package-plan.md), [managed launcher](../../scripts/pio.cmd), [board guide](../board-integration.md), [manifest](../../library.json), [generator](../../scripts/generate_version.py) and [generated header](../../include/TMP11x/Version.h). The manifest version is 0.1.0. Firmware and boot identities belong to the application. |
| `sync-api` (27) | The [callback contract](../../include/TMP11x/Config.h) requires complete, synchronous transfers. The [public API](../../include/TMP11x/TMP11x.h) and [diagnostic implementation](../../src/Diagnostics.cpp) support bus-silent bind, health-neutral identity and individual register observations before initialization. The [native consumer helper](../../examples/native_consumer/read_temperature.h) calls the writing initializer. Use it only as a managed-mode reference. [Public fixture](../../test/test_sync_api.cpp), [acceptance](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_27.md#phase-d-acceptance). |
| `measurement-jobs` (30) | The [job implementation](../../src/Operations.cpp) and [shared-bus test](../../test/test_measurement_jobs.cpp) exercise interleaved sensors and retain read evidence at expiry. The bus can serve another address between conversion polls. The adapter owns serialization for each transfer. [Acceptance](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_30.md#phase-d-acceptance). |
| `native-qualification` (33), `audit-28-33` (51) | Inspected the [source consumer](../../examples/native_consumer/CMakeLists.txt), its retained 0.1.0 output and the released audit. Rehashed the audit's 45-file `build/p51d-source.tar` to `8d09dd29a3f9fa568d5b50e2670daf3fe7fee267cd1ff627fe0ceba3e8ea885d`. The audit records 30/30 Release and UBSan trap tests, the exported six-model fixture, deadline-before-dispatch and forbidden-pointer regressions. [Stage 33](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_33.md#phase-d-acceptance), [stage 51](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_51.md#phase-d-acceptance). |

### Target and transport source

`scripts/pio.cmd --version` selected `C:/pio/penv/Scripts/pio.exe` via `PLATFORMIO_CORE_DIR` and reported Core 6.2.0. The installed platform's `.piopm` identifies the [pioarduino 55.03.311 release archive](https://github.com/pioarduino/platform-espressif32/releases/download/55.03.311/platform-espressif32.zip). Its board manifests include `esp32-s2-saola-1` and `esp32-s3-devkitc-1`. Its framework manifest selects Arduino-ESP32 3.3.11 and the matching 3.3.11 core-libs archive. Both installed target directories under `C:/pio/packages/framework-arduinoespressif32-libs/` contain `lib/libesp_driver_i2c.a` and identify ESP-IDF v5.5.5 `b774170ff46`. Each target compiler reported Xtensa GCC 14.2.0, crosstool-NG `esp-14.2.0_20260121`. Recheck the resolved packages in the build logs because this cache also contains target packages for 3.3.12.

Two read-only sibling checkouts matched their local tracking refs. TMP1x2 `0791429f8fce1170e2082f1b011456fc461318b8` provides the board/profile split in `examples/common/BoardConfig.h` and `platformio.ini`, and bounded console patterns in `examples/01_basic_bringup_cli/main.cpp`. Its Wire callbacks are inline at lines 21–60. Its `examples/common/I2cTransport.h` is absent. Its short-write cleanup can transmit the accepted prefix, and its status mapping assumes a NACK phase. Neither is suitable here. Keep this repository's launcher, which honors the managed Core override. TCA9548A `63b356afd6cb90642628e407548cacea3851aa96`, `src/TCA9548A.cpp:134`, selects a route by writing a control byte. Use an optional second, separately strapped sensor on the same bus for the demo. This avoids a mux dependency. Preserve MIT notices for any adapted code.

| Pinned source | Consequence for phase b |
| --- | --- |
| Arduino 3.3.11 `libraries/Wire/src/Wire.cpp:404–574,603–609` | `setTimeOut` takes uint16_t. `endTransmission(false)` stages the pointer. Same-address `requestFrom` dispatches the combined transfer and exposes the received count. Check every accepted TX byte before dispatch. A short buffered write must neither send the prefix nor probe the address. `flush()` clears lengths but leaves lock ownership intact. Establish terminal cleanup or prove a short impossible under checked buffer and ownership invariants, with an explicit failure path. Code 2 combines errors of uncertain phase. Preserve a short count and never publish an incomplete word. |
| Arduino `cores/esp32/esp32-hal-i2c-ng.c:214–292,341–388` | These targets select the IDF ≥5.4 backend. A nonempty write reaches `i2c_master_transmit`. A combined read reaches `i2c_master_transmit_receive`. HAL reports zero received bytes on SDK failure. Wire and HAL take internal locks with `portMAX_DELAY`, and first use of an address adds an SDK device. Include first-use, error logging, cleanup and task scheduling in the bound. A shared application lock alone cannot bound an unrelated Wire/HAL caller. |
| IDF commit `b774170ff46c393eeb5e495ea37936038d3f4f4f`, `components/esp_driver_i2c/i2c_master.c:95–98,533–617,679–725,1007–1039,1177–1200,1316–1336` | The HAL zero-initializes the bus config. The synchronous combined operation emits START, write, repeated START, read with ACK, final byte with NACK, STOP. Count the bus lock, each command-semaphore take, event wait and strict-`>` NACK wait. Device addition has its own indefinite lock. Both target capability headers enable hardware clear. A pre-transfer clear at 687 may precede a second clear at 554 or 602. Cleanup at 1036 requests reset with clear disabled. These are SDK recovery steps. The driver issues no retry. |

Both packaged `sdkconfig` files set `CONFIG_FREERTOS_HZ=1000`, leave `CONFIG_FREERTOS_SMP` unset and enable HAL locks. The installed default-kernel `projdefs.h` multiplies in TickType_t before dividing. With 32-bit ticks the multiplication ceiling is 4,294,967 ms, above Wire's 65,535 ms ceiling. One tick is 1 ms. The admission calculation reserves 51 ticks per possible clear, exceeding the core's default 50 ms callback cap. The [target check](#clear-and-completion-evidence) shows S2 and S3 skip the generic polling loop. Choose and document an application budget only after accounting for the whole path.

### Implementation and acceptance plan

1. **Bound each dispatch.** Before route I/O and again after lock/route time, clip the SDK argument in wide arithmetic to the remaining budget, uint16_t and the multiplication ceiling. Use actual truncated ticks `t` and period `P`. Require `t >= 2`, `(t-1)*P >= Ttransfer` and `t*P <= remaining`. Derive `Ttransfer` from 36 write or 45 combined-read clocks, the configured *maximum* SCL period, START/STOP, controller and interrupt-service allowances. For each reachable path, sum the maximum count of each wait times its bound, including the additional NACK tick and repeated clears. Add numerical setup, recovery, schedule and cleanup reserves and require the worst total to fit. Establish exclusive access to both HAL and Wire and check post-callback elapsed time and caller-buffer lifetime on failure. If finite bounds or terminal cleanup cannot be shown, record adapter qualification **BLOCKED** and continue independent source and link work.
2. **Demonstrate observation.** Put Arduino-only setup, Wire and bounded byte input/output in `examples/arduino/`, with explicit pin and 1–400 kHz clock configuration. Bind a BOM-selected TMP117 at 0x48, read identity first, and stop on incompatibility. Report raw ID, revision, selected model and the order, values and possible flag acknowledgement of CONFIG/TEMP reads. A stored temperature supplies no independent fresh-conversion proof. Keep initialization, reset and one-shot out of observation startup. Serialize the optional second instance at 0x49 per transfer and release ownership before a conversion wait.
3. **Retain application evidence.** Start counters before any bus access. Count attempted pointer phases, sensor data writes, reads and separate route/other-device traffic at dispatch, including health-neutral and failed transfers. A later admission refusal can leave a completed route count with zero sensor attempts. Provide a passive snapshot including saturation/lost continuity and boot identity. Supply firmware revision (or explicit unknown/dirty state), target, build ID and per-boot session without sensor I/O. Stage 37 owns line assembly, overflow, parsing and protocol fields. Stage 38 attaches the processor, relinks and records the HIL image. Stage 52 reviews the adapters.
4. **Document actual wiring.** Extend the [board guide](../board-integration.md) and reconcile coverage F02–F04 and F16. ADD0 to GND/V+/SDA/SCL selects 0x48/49/4A/4B. Show DRV/YBG pins, compatible rail and logic levels, external bus/ALERT pullups, open-drain active-high ALERT and 100 nF at the sensor. Distinguish the silicon's 20–40 ms line-held timeout from the caller budget. Preserve the TMP116 grounding conflict and keep a used ALERT pulled up. Tie precision to exact grade, supply, averaging/cadence, traffic, thermal contact, settling, DRV pad and assembly strain. Intake checked pinned SBOS740A pp. 3, 5, 20, 34, 36, SNOSD82D pp. 4, 6, 21, 34, 36 and SNIS236 pp. 5, 7, 23, 29–30. [Reference manifest](../reference/manifest.json).
5. **Test and link.** Register `arduino_adapter_cpp` in the existing CMake/CTest suite. Cover 0/1/2 ticks, tick-phase edges, slow SCL, 65,535/65,536 ms, wrap and elapsed lock/route budget, repeated clears and a late failure. Cover a short TX at each prefix, short RX, ambiguous NACK, terminal cleanup and the next transfer. Trace boot through observation on two addresses, input/output byte limits, saturation and loss of continuity. Require zero sensor data writes. The wrapper owns standard native configure/build/test and phase-d acceptance. Run the focused filter against its tests-on MinGW Release build after registration.

```powershell
ctest --test-dir build/agent-loop/local-verification/host -C Release -R '^(arduino_adapter|diagnostics|measurement_jobs|register_transport)_cpp$' --no-tests=error --output-on-failure
scripts/pio.cmd run -e esp32s2dev
scripts/pio.cmd run -e esp32s3dev
```

In the planned root `platformio.ini`, use the pinned platform URL, `framework = arduino`, the board IDs above, C++17 and `workspace_dir = build/p34-pio`. Compile the portable library and Arduino example only. For `arduino-adapter-source`, inspect the final diff, board guide and focused traces. For `arduino-build-record`, retain each link log, resolved versions, target, source revision/dirty identity, build ID and hashes of `build/p34-pio/build/<env>/firmware.{elf,bin}`. Require both link steps and both image pairs. At acceptance, match the wrapper receipt to the final source revision, repeat affected target checks and verify promptset, reference hashes, version sync, links and whitespace. The wrapper checks the staged diff and commits the checked paths.

**Phase-a checks.** Python 3.12.10 verified all 14 pinned PDFs, the six-model ledger and version sync. Managed Core and both cross-compilers returned their versions. The initial tree contained the native consumer and no root PlatformIO profile or tracked workflow. MCU links are pending implementation. Physical uploads and sensor readings require the original scoped grant and remain unperformed. Stage 43 owns the first deliberate remote CI checkpoint.

## Phase b implementation and target links

**PARTIAL, 2026-12-01.** Both fixed observation firmwares linked from working-tree changes on `6846a0a5af64462512b409f638a08a40a79eda18`. That base matches the two paths and subject in `commit_20261201-121203.json` on parent `198ce25158bf3793e6e768328abe86dd910b64bb`. The diff introduced the brief and split the progress row. The wrapper logged commit at 12:20:35 Prague and `main`/upstream equality at 12:20:38. No new local-check receipt was logged between phase a and dispatch.

### Observation and transfer evidence

The `arduino-adapter-source` artifact comprises the [build profiles](../../platformio.ini), [Wire callbacks](../../examples/arduino/WireTransport.h), [fixed observation](../../examples/arduino/Observation.h), [USB byte hooks](../../examples/arduino/Console.h), [source stamp](../../examples/arduino/firmware_revision.py) and [application](../../examples/arduino/main.cpp). One task owns both addresses. Boot reads ID, CONFIG and TEMP with an explicit TMP117 BOM selection. A short or incompatible ID stops further transfers to that address. The application stores partial observations and the first output until USB transmit space is available. The [board guide](../board-integration.md#arduino-observation-example) gives actual pins, straps, electrical and thermal conditions and the S2/S3 console choices.

The transfer counter increments at physical dispatch, after Wire accepts the entire TX buffer. A combined read counts one pointer-write attempt and one read attempt even on failure. A three-byte sensor write increments only the data-write count. The direct shared bus has zero mux/other traffic. Counts start at boot, saturate visibly and have no reset command. A new boot nonce starts a new counter history. A passive snapshot, build revision, target and image digest are available for the stage 38 integration. The fixed output has no command parser.

Wire 3.3.11 releases the lock on a staged, mismatched-address repeated START before calling HAL (`Wire.cpp:517–527`). The short-TX or expired-staging cleanup uses that branch with a zero-length request and then clears the staging buffers. It dispatches neither the accepted prefix nor a probe. Every subsequent transaction begins with a fresh `beginTransmission`. The caller lends TX only until Wire copies it. The SDK receives Wire's buffers, and a complete RX word is copied to the caller only after the terminal check. Wire code 2 aliases multiple errors. The adapter reports a generic transport failure with the native code, timeout on code 5 and a short-transfer status with byte count for incomplete reads.

### Timing calculation and remaining gate

For S2/S3 on this version, one RTOS tick is 1 ms. The longest synchronous path has one bus-lock wait, at most three command semaphore takes for write or six for combined read, one event wait and a NACK wait. At seven-bit addressing a three-byte write fits the FIFO. Both individual read operations fit with one byte each. The command paths in `i2c_master.c:180–617,743–785,1270–1337` advance each short operation without a second FIFO chunk. A pre-clear followed by a NACK clear gives two 51-tick terms. The hardware-timeout branch at 554 returns early. The strict comparison in the NACK loop costs one additional tick. The final reset at 1036 requests no clear.

Example allowances are 4 ms for setup including first address registration, 3 ms for reset work outside the clear loops, 8 ms cumulative for scheduling, lock overhead and logs, and 2 ms for cleanup and clock quantization. The longest-path total including cleanup is therefore **120 + 6t ms for write** and **120 + 9t ms for read**, where `t` is the actual SDK timeout in ticks. Each shorter branch is covered by that upper envelope. Admission clips before the SDK conversion. The uint16_t ceiling binds before the 32-bit multiplication cap. The minimum transfer window uses 36 or 45 clocks, a maximum period of `ceil(1,250,000/SCL_Hz)` µs, 30 µs for START/STOP, 100 µs for the controller and 200 µs for interrupt service. These are explicit example assumptions. At 1 kHz SCL the read needs at least 58 ticks. At 400 kHz SCL two ticks meet the transfer window and the entire read needs at least 138 ms under the policy. Elapsed time is checked before Wire ownership and again after staging. An expired callback reports timeout after cleanup.

**Hard wall-time qualification — BLOCKED.** The pinned HAL adds a device on first use and the stack includes indefinite internal lock acquisitions, error logging and scheduler delays. Exclusive single-task bus ownership excludes competing application users. The installed binaries supply no finite maximum for allocation, logging and cumulative preemption on an arbitrary application/board. The numerical policy and late-return checks are executable. Neither establishes that the assumptions always hold. Stage c should examine these paths and their tests. This gate stays open unless finite bounds and terminal failure behavior are established for the supported environment.

### Phase-b checks

The managed Core was 6.2.0, pioarduino 55.03.311, Arduino 3.3.11, core libs 5.5.5+`b774170ff46`, Xtensa GCC 14.2.0 (20260121), SCons 4.11.1 and esptool 5.3.0. PlatformIO initially failed to create `C:/pio/platforms.lock`. A project-local cache provided writable platform/package storage, the matching cached SCons archive and piohome 3.4.4. The relocated Xtensa launcher failed with Windows error 5. The successful verification config adds only a PlatformIO package-location override pointing to the installed compiler at `C:/pio/packages/toolchain-xtensa-esp-elf`. Logs, generated configs and host executable are under `build/p34-logs/`. The managed launcher and pinned framework sources were used throughout.

```powershell
$cache = (Resolve-Path build/p34-cache).Path
$env:PLATFORMIO_PLATFORMS_DIR = "$cache/platforms"
$env:PLATFORMIO_PACKAGES_DIR = "$cache/packages"
$env:PLATFORMIO_CACHE_DIR = "$cache/cache"
$env:PYTHONPATH = "$cache/packages/tool-esptoolpy"
scripts/pio.cmd run -c build/p34-logs/managed.ini -e esp32s2dev -e esp32s3dev
scripts/pio.cmd run -c build/p34-logs/second.ini -e esp32s3dev
```

The `arduino-build-record` below covers the phase-b source. The build IDs are the SHA-256 digests of the linked ELFs. For both default targets the digest bytes at offset 0xB0 in the application BIN matched the actual ELF SHA-256, and the BIN contained the exact base SHA with `-dirty`. The library version remains 0.1.0.

| Environment | Result and artifacts | SHA-256 (ELF / application BIN) |
| --- | --- | --- |
| `esp32s2dev` | PASS, 16.98 s. `build/p34-pio/build/esp32s2dev/firmware.{elf,bin}`. BIN 343,216 bytes. | `5ae57a09c6a91a56927407fe541e0a74b46b90f01cb93dafed47ff142a3e8aa7` / `155ac160dd39f812458f9a073a5a6821173eb39d06c0bc8058a338a6ee819daa` |
| `esp32s3dev` | PASS, 19.43 s. `build/p34-pio/build/esp32s3dev/firmware.{elf,bin}`. BIN 350,880 bytes. | `34b6875706375ce45c2c4c92eda9b34c5eed1fad2167b0292c90064ee4e4e4dd` / `c8d9aa93b51f8a68729684b551ba3fc13502a94dd0d7a8af2975ba0994c5cbeb` |
| S3 with `TMP11X_SECOND_SENSOR=1` | PASS, 18.93 s. `build/p34-second/build/esp32s3dev/`. Target `nm -C` found both sensor instances. | `651bbc3b5489d90854795897b24e2e8f175549bcf197e4e0ae1eaeb64b8c6563` / `9831af7b036e792f90789b9fedfd7115c9e7393d02b2f3e35ba82d53c4243517` |

The [new host suite](../../test/test_arduino_adapter.cpp) and [Wire cases](../../test/test_arduino_wire.cpp) passed with MinGW GCC 15.1.0. The test executable was built and run with the following commands. The wrapper's portable library was unchanged. Tests cover two-address observation and identity mismatch, partial TEMP, actual startup counters through Wire, tick phase and slow SCL, uint16_t saturation, exhausted lock/staging time, short TX/RX, ambiguous errors, late success/failure, bus reuse, counter saturation and bounded byte I/O.

```powershell
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Werror -fsanitize=undefined -fsanitize-undefined-trap-on-error -Iinclude test/test_arduino_adapter.cpp test/test_arduino_wire.cpp test/support/FakeTmp11xDevice.cpp build/agent-loop/local-verification/host/libTMP11x.a -o build/p34-logs/adapter.exe
./build/p34-logs/adapter.exe
ctest --test-dir build/agent-loop/local-verification/host -C Release -R '^(diagnostics|measurement_jobs|register_transport)_cpp$' --no-tests=error --output-on-failure
```

All three existing focused CTest suites passed in 0.23 s. Offline checks passed for 14 pinned PDF hashes, six register maps, version sync and the 55-stage promptset. The wrapper owns the full registered native run and exact-revision acceptance. Stage 38 owns the CLI image. Physical uploads, readings and deliberate remote CI were not run.

## Phase c review

**PARTIAL, 2026-12-01.** The 16 paths and subject in `commit_20261201-122040.json` match commit `29d5cb973db969d5cc4cec2def961f1e312c6320` on parent `6846a0a5af64462512b409f638a08a40a79eda18`. Reviewed the diff from that parent. The wrapper receipt `20261201-124236-native-38212` covers the phase-b working tree on the parent, including 31/31 registered tests. At 12:42:45 Prague the wrapper logged that PASS and commit, then verified upstream equality at 12:42:49. The local branch and upstream ref still matched at dispatch.

### Findings and fixes

- **S2 clock configuration.** Wire selects the default 80 MHz APB source. The S2 HAL writes `floor(80000000 / SCL / 2)` into 10-bit repeated-START and STOP setup fields. At 39,062 Hz the result is 1024 and truncates to zero. At 39,063 Hz it is 1023. Both the firmware configuration and callback admission now enforce the S2 minimum. S3 has its own divider and supports the 1 kHz example. Source locations in IDF v5.5.5 are `components/hal/{esp32s2,esp32s3}/include/hal/i2c_ll.h` (S2 lines 87–130, S3 lines 93–121 and 180–205) and the target `soc/clk_tree_defs.h` and `soc/i2c_struct.h`. The S2 link map resolves the timing function to `libhal.a(i2c_hal.c.obj)`.
- **Slow-clock timeout.** The pinned HAL derives START/STOP setup and hold from the half-cycle. The phase-b fixed 30 µs allowance did not cover those intervals at low SCL. Admission now adds one bounded clock period per bus condition to the 36 or 45 data clocks. At 1 kHz S3, a write requires 47,800 µs and a read 60,300 µs under the example assumptions. With adverse tick phase they need 49 and 62 SDK ticks respectively. Tests exercise each minimum and the tick below it. The 400 kHz read still requires at least 138 ms of caller budget.
- **Console wiring and output.** Corrected the Saola-1 guide to identify the native D−/D+ header pins and the onboard UART bridge. S3 uses the USB connector. Checked the ADD0, pin, thermal and read-provenance guidance against the archived TI pages cited above. Added a registered regression for USB writes that accept fewer bytes than the space advertised, including zero. [Board guide](../board-integration.md#arduino-observation-example).

### Transfer and observation review

The cached Wire, HAL, USBCDC and HWCDC source hashes match the installed Arduino 3.3.11 sources. HAL uses seven-bit addresses and a zero-depth transaction queue. In the pinned IDF command loop, START, each FIFO-sized payload command and STOP each consume one entry. A three-byte write fits with its address in the 32-byte FIFO. The two-byte read has separate one-byte ACK/NACK operations. This bounds command semaphore takes at three or six. One timed bus-lock take, one event wait and a strict-`>` NACK wait give six or nine timeout terms. A pre-clear can precede a hardware-timeout or NACK clear. Each clear carries a 51-tick admission reserve. See the [S2/S3 source and ELF check](#clear-and-completion-evidence) for actual polling. The hardware-timeout branch returns, and the final error reset disables clearing. With the example reserves the conditional envelopes remain `120 + 6t` and `120 + 9t` ms.

**Hard wall-time qualification remains BLOCKED on both linked profiles.** First use at each address calls `heap_caps_calloc` twice, then takes the SDK bus lock with `portMAX_DELAY` (`i2c_master.c:1188–1200`). Cleanup after a failed addition can take the same lock at line 1220. Wire/HAL also wait indefinitely for ownership. Exclusive application access removes competing bus clients. The allocator and logger remain shared. Both sdkconfigs enable error logging, and the IDF v1 logger calls its configured print function, initially `vprintf` (`components/log/src/log.c:40–43`, `src/os/log_write.c:17` under that component). Arduino creates its loop task at priority 1. Neither target profile establishes maxima for first-use setup, cumulative preemption, logging or cleanup. Pre-registering a sensor alone would leave the latter costs open. The 4/3/8/2 ms setup/recovery/scheduling/cleanup reserves are assumptions pending a supported environment with bounds for all four.

Rechecked the mismatch exit in `Wire.cpp:517–527`: it releases ownership before any HAL transfer, including when a short three-byte TX has a buffered prefix. The next `beginTransmission` resets the staged state. Caller TX bytes are copied into Wire storage. The SDK uses Wire-owned RX memory, disables transaction interrupts on synchronous completion and resets the FSM on transfer error. The adapter publishes a complete word only after its elapsed-time check. Equality at that check produces timeout, including when cleanup consumes the last tick. The final two-byte copy and return still depend on the cleanup and scheduling reserves. Counters count attempted dispatches to Wire, including failures before a complete bus frame. Rejected staging, snapshot reads and discarded prefixes add zero. Saturation is sticky and the boot nonce identifies counter continuity.

Exercised the actual `setup()` and `loop()` on the host using a two-address Wire double and a USB sink accepting three of seven advertised bytes. The two transcripts in `build/p34c/boot/{full,short}.log` contain the injected descriptor, boot nonce and version. Both retain output until attach and emit the complete counter line. A short TEMP retains the earlier ID/CONFIG and flags possible acknowledgement. The mismatched second ID stops at pointer 0x0F. The trace in each run is 0x48 ID/CONFIG/TEMP, then 0x49 ID, with four pointer attempts, four read attempts and zero data writes.

### Checked revision and target artifacts

The incoming revision passed the four-test CTest filter in the phase-a plan. For the edited tree, the phase-b strict GCC 15.1.0/UBSan command with output `build/p34c/adapter.exe` and that executable both exited zero. Managed Core 6.2.0 used the same pinned packages and cache environment as phase b. Ran `scripts/pio.cmd run -c build/p34c/default.ini -e esp32s2dev -e esp32s3dev`, then the same command with `edges.ini`. The latter selects the minimum supported rate on each target and enables the second sensor on S3. A separate `invalid.ini` build for S2 at 39,062 Hz failed at the intended static assertion. No fixture was accessed.

| Linked profile | Application bytes | ELF SHA-256 | Application BIN SHA-256 |
| --- | ---: | --- | --- |
| S2 default | 343216 | `c06ad165dc1f2ded3fa7818320f133612c197c37b6f8c68961c5db328329bb3a` | `86cc3ffe17a193913348d232162855526fa0d6d3de701e242a582f6302e59882` |
| S3 default | 350880 | `cd086429a382b7215cf8275362b10c48f8550254809444809db80a1eb5f3ff67` | `bf41de6d68f949d50505a28a4d6ebd53a121a182f004923ea553902644a0aba7` |
| S2 39,063 Hz | 343216 | `f7582c1572c200c62806890da049547c045170827b34a4a04f2d1d1a7a6a267c` | `cae1e41c2b6d4644dacbaa7fa66975718f6c932ddf7420a645541100297e9371` |
| S3 1,000 Hz, two sensors | 351504 | `edcc6d6085cddb57f8a9cddc454226b0b7807bc3fb9915d4c089f4d5b3869a7b` | `29d833ff36f5519edbb2d87d6489f23418c8468c5495ca515b782a25436efb3a` |

Verified the three phase-b image pairs against their recorded hashes and source stamp before building into separate `build/p34c/{default,edges}/build/<env>/` directories. Each new BIN contains the reviewed base SHA with `-dirty`, the target chip ID (2 or 9), application descriptor magic, and the actual ELF digest at offset 0xB0. Target `nm -C` confirms the secondary instance only in the two-sensor image. Phase d owns wrapper acceptance and final-revision links. Stage 38 owns CLI integration and stage 52 owns the independent firmware audit. Deliberate remote CI remains at stage 43.

Offline checks passed with Python 3.12.10: the 55-stage promptset, all 14 pinned PDF hashes, six register maps, 31 ledger regressions, version sync and 194 relative link paths in the four edited documents. `git diff --check` passed. The wrapper owns the full native run for these eight paths.

## Phase d acceptance

**PARTIAL, 2026-12-01.** Native and target build acceptance passed for source revision `7952d5c1d595e3f97922847dd26e5101b9761438`. Hard callback wall-time qualification is **BLOCKED**.

The eight-path phase-c request `commit_20261201-125704.json` matches the paths, subject and parent `29d5cb973db969d5cc4cec2def961f1e312c6320` of the resulting commit. The wrapper's `runs.log` records the commit at 13:16:42 and `main` matching `origin/main` at 13:16:47 Prague time. Both refs still matched at acceptance. The clean-source wrapper receipt `local-checks/20261201-132704-acceptance-88140/receipt.json` names the same SHA and records PASS for whitespace, native configure/build and all 31 native tests. Acceptance left the firmware sources unchanged.

Managed PlatformIO Core 6.2.0 used the phase-b cache and the installed Xtensa package at `C:/pio/packages/toolchain-xtensa-esp-elf`. Logs confirm pioarduino 55.03.311, Arduino 3.3.11, core libs 5.5.5+`b774170ff46`, Xtensa GCC 14.2.0 (20260121) and esptool 5.3.0. The phase-c INIs were copied with fresh workspace paths. Both commands exited zero.

```powershell
scripts/pio.cmd run -c build/p34d/default.ini -e esp32s2dev -e esp32s3dev
scripts/pio.cmd run -c build/p34d/edges.ini -e esp32s2dev -e esp32s3dev
python build/p34d/verify_images.py
```

Logs are in `build/p34d/{default,edges}.log` and artifacts in `build/p34d/<profile>/build/<environment>/firmware.{elf,bin}`. All four BINs contain the exact source SHA without a dirty suffix, the application descriptor magic, the correct chip ID and a descriptor digest at `0xB0` that matches the actual ELF SHA-256. Target `nm -C` found `(anonymous namespace)::secondary` only in the S3 boundary ELF. The artifact verifier and its output are retained under `build/p34d/`.

| Profile and environment | Chip ID | BIN bytes | ELF SHA-256 | BIN SHA-256 |
| --- | ---: | ---: | --- | --- |
| Default S2 at 100 kHz | 2 | 343216 | `c45352f3425cb480ee111d4830c6c684edc6605649ad3c5db1868a61647371de` | `e398c32028a50c7e2d9fdda72c9ee388ef521dd1f208c98c2eff1f428dcf9f64` |
| Default S3 at 100 kHz | 9 | 350880 | `fc9e180ef683a889ddf418f46badcd7222b3e2d6c841daa8c083703a22dd6947` | `5b91cb8a78abf463e858ed3b86070d3f67974bb548e9699fffb0e3da82f39095` |
| Boundary S2 at 39,063 Hz | 2 | 343216 | `fdbbb72f55a26726e4e48536a39c94cc558595f4eee73c92fda52a0a6144f7e7` | `c1f2f54ea89965644126b005adaf739bf688a77336f1a19365c96ca0c0613402` |
| Boundary S3 at 1,000 Hz, two sensors | 9 | 351504 | `b53189311da4906d7f6715da5934528f97c5a5972e2c46d32f63200efb63697f` | `dc20856ec0937a0adffcdb61e555e6adecef9ced2474c872717ff1d438d60019` |

Python 3.12.10 passed `scripts/check_promptset.py` (55 stages), `scripts/check_references.py` (14 pinned PDFs) and `scripts/generate_version.py check`. `git diff --check` passed for the evidence update.

Both pinned profiles still allocate twice on first use of each address, use indefinite Wire/HAL ownership locks, log errors through the shared `vprintf` path and run the Arduino loop at priority 1. Exclusive bus ownership and elapsed-time detection leave setup, cumulative preemption, logger and cleanup/return bounds unestablished. Closing the gate requires a supported environment with finite bounds for those paths. The `arduino-adapter-source` and `arduino-build-record` artifacts support the available source and link layers.

Prompt 35 can proceed independently. Stage 38 owns CLI integration and relinking, stage 52 owns the mandatory parallel firmware audit, and stage 43 owns the first deliberate remote CI checkpoint. Upload and physical observation were not run.

## Protocol 2 recheck

**PARTIAL, 2026-12-19.** The current CLI supersedes the phase-d boot
transcript. Hard callback wall time and controller quiescence after
faults remain **BLOCKED**. No fixture access or fault injection was
authorized. The owner previously declined a logic analyzer. No upload,
sensor reading or hardware timing result is claimed here.

### Inputs and scope

The checkout was clean on `main` at
`68badeec43752c68d6a53d0df4e0ddcdee9e8218`, equal to the cached
`origin/main`. The sandbox denied `git fetch origin` access to
`.git/FETCH_HEAD` and blocked GitHub for `git ls-remote` on this project
and both siblings. Escalation requests failed. Live upstream equality is
unknown. AgentCore owns the commit and push. All results below refer to
the working tree on that base. No remote CI dispatch or polling for 34.

Rechecked `tooling-plan`, `board-guide`, `version-tools`, `sync-api`,
`measurement-jobs`, `native-qualification` and `audit-28-33` at the
[paths and report permalinks above](#inputs-checked-at-this-revision).
The library version at this checkpoint was 1.0.0. The synchronous diagnostics in
`src/Diagnostics.cpp` retain the bind-only path. The cooperative tests
in `test/test_measurement_jobs.cpp` exercise another address during
conversion. The [stage 52 correction](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_52.md#phase-c--independent-review)
already retired Wire after a dispatched register fault. Kept the shared
processor in `examples/common/`, its bounded console, the fixed
[observation helper](../../examples/arduino/Observation.h) and the separate
explicit opt-in profiles. No change to the portable API, register policies
or accepted firmware inventory.

Both read-only sibling trees were clean and matched their cached upstreams.
TMP1x2 `0d5b1ab0858db48cb7ce5210097498e2b95461ca` still puts Wire in
`examples/01_basic_bringup_cli/main.cpp`. Checked `examples/common/BoardConfig.h`,
`platformio.ini` and `scripts/pio.cmd`. Kept single-task ownership and explicit
board settings. Rejected its short-TX STOP, NACK phase inference and default
50 ms timeout. There is no `examples/common/I2cTransport.h`. TCA9548A
`373a75dde44a6db441fac439d12174623de5263f`, `src/TCA9548A.cpp`,
`selectChannel` writes a control byte. The example uses direct straps,
so route time and mux transfers are zero. No sibling code imported.

Reviewed the original TI pin, accuracy, timing, pointer and flag material
against the [board guide](../board-integration.md#arduino-observation-example)
and [coverage](../feature-coverage.md) F02–F04, F16 and X05. Sources were
SBOS740A pp. 3, 5–6, 19–21, 24, 34, 36, SNOSD82D pp. 4, 6–7, 20–22, 25,
27, 34, 36 and SNIS236 pp. 5, 7–8, 22–24, 32, 34, 39. The TMP116 ALERT
wiring conflict and TMP119 revision discrepancy remain open. No silicon
fact changed.

### Arduino adapter source

* PlatformIO Core 6.2.0 starts `fs.match_src_files` with an empty set.
  Removed the leading `-<*>` from [the profiles](../../platformio.ini).
  It recursively enumerated even ignored build output to subtract from
  that empty set. The explicit source patterns and PROGRAM extension remain.
* `arduino-adapter-source` includes [setup](../../examples/arduino/main.cpp)
  and [WireTransport](../../examples/arduino/WireTransport.h).
  Arduino 3.3.11 `Wire.cpp` master `begin` returns success for an existing
  controller before pin and rate setup. Both startup paths now refuse
  that state and check the HAL setting via `getClock` (`esp32-hal-i2c-ng.c`
  lines 445–455). A failed observation open leaves no binding, route mask,
  reported bus rate or counter hook. This prevents a false zero-write history.
* Subtracting two floored `millis()` readings could charge zero for a
  fraction of a millisecond of staging. The adapter now subtracts elapsed
  `esp_timer_get_time()` microseconds with 64-bit arithmetic before flooring
  each remaining SDK grant. The completion check uses the unrounded
  remainder. Equality is late. After dispatch a late write remains
  ambiguous and a late word never reaches the caller.
* Rechecked Wire lines 404–609 and the HAL's synchronous queue-depth-zero
  setup, address registration and transfers at lines 111–160, 214–388.
  Same-address `requestFrom` completes the staged pointer through
  `i2c_master_transmit_receive`. A rejected prefix uses the mismatched
  address exit, which releases the lock before HAL. Wire copies TX and
  supplies its own RX storage. The two optional receive-only routes use
  separate persistent adapter bytes. No SDK call borrows driver buffers.
  Code 2 remains ambiguous and incomplete RX retains its count.
* The installed core libs identify IDF v5.5.5 `b774170ff46`.
  Checked `components/esp_driver_i2c/i2c_master.c` at
  `b774170ff46c393eeb5e495ea37936038d3f4f4f` against the local SDK
  copy ignoring line endings. Unrelated HAL edits in the reference checkout
  were excluded. Both packaged configurations use 1,000 Hz, non-SMP,
  HAL locks and a 32-byte FIFO with hardware clear. Both builds check the
  actual default-kernel macro at 4,294,967 and 4,294,968 ms. The latter
  wraps to zero ticks. Wire clips at 65,535 ms before invoking it.
  The alternate SMP kernel has a wider product and is outside this profile.

### Admission and remaining qualification

IDF lines 533–613, 679–737 and 1007–1038 give the following path bounds
in 1 ms ticks. The maximum row for each frame includes the optional
pre-clear. The single-chunk command counts follow lines 180–529 and
1274–1336. Each strict `>` loop adds a tick. The two clear opportunities
at 554 and 602 are mutually exclusive. Either can follow 687. Reserve
the fixed 50 ms setting at lines 51 and 95–103 plus one tick per clear.
The [target-specific check](#controller-state-after-dispatch) below
corrects the earlier assumption that both boards poll for completion.
The final error reset uses `clear_bus=false`. The driver performs no retry.

| Synchronous path | Timed waits including clear reserves, before other costs |
|---|---|
| Lock timeout | `t` |
| Command timeout including possible hardware reset | `(1 + commands)t + 2 × 51` |
| Completion or event timeout | `(1 + commands + 1)t + 51` |
| NACK and busy through reset | `(1 + commands + 1)t + (t + 1) + 2 × 51` |

There are three commands for write and six for combined read. Adding
4 ms setup, 3 ms reset work, 8 ms cumulative scheduling and 2 ms cleanup
gives `120 + 6t` or `120 + 9t` ms. The adapter checks this total after
conversion. One tick alone has no guaranteed duration. Require at least
two ticks and `(t - 1) × 1000` µs to cover 36 or 45 clocks plus two or
three START/STOP periods at `ceil(1250000 / SCL_Hz)` µs per period,
100 µs controller and 200 µs interrupt service. These are policy inputs.
The maximum total must fit at entry and again after Wire staging.

The current image compiles out Arduino HAL logs and suppresses IDF output
at setup. The earlier logging discussion describes the original builds.
The SDK still makes two first-address allocations, can wait indefinitely
on ownership locks and gives no maximum for cumulative preemption of the
priority-1 loop or final return. IDF masks transaction interrupts and
resets the peripheral on failure. Its ISR can write via saved operation
pointers (lines 743–779). Retirement prevents reuse after a register fault
but does not demonstrate when the last controller edge occurs.
Closing this gate requires bounded execution costs on a supported system
plus authorized S2/S3 timing and fault captures. Correlate callback entry
and return with SDA/SCL for first and repeated transfers, NACK, timeout
and busy-bus clears under load. Check the full grant including cleanup,
final STOP or recovery, no post-return activity and no further dispatch
after retirement. An elapsed-time check cannot preempt a stalled SDK.

### Local link commands and results

The [firmware handoff](../firmware-cli-handoff.md#local-arduino-links-on-2026-12-19)
is the refreshed `arduino-build-record`. All five links passed. Managed
`scripts/pio.cmd --version` selected `C:/pio/penv/Scripts/pio.exe` 6.2.0.
Logs confirm pioarduino 55.03.311, Arduino and Wire 3.3.11, core libs
`5.5.5+sha.b774170ff46`, Xtensa GCC 14.2.0+20260121 and esptool 5.3.0.
The first attempt could not write `C:/pio/.cache/uv`. Escalation failed.
The supported offline mode used the existing packages. The first S2 link
then succeeded and the final runs below include the source filter change.

`build/p34r/final.ini` equals the tracked INI plus
`platform_packages = toolchain-xtensa-esp-elf @ symlink://C:/pio/packages/toolchain-xtensa-esp-elf`
under `[env]`. Each invocation started with a nonexistent build directory.
`--disable-auto-clean` avoids a redundant whole-checkout checksum walk
in Core's `compute_project_checksum`. Use a fresh shell per row
and set `$kind` and `$target` from the table.

```powershell
$env:PLATFORMIO_OFFLINE = "1"
$env:PYTHONUNBUFFERED = "1"
$env:PLATFORMIO_PLATFORMS_DIR = "$PWD/build/p34-cache/platforms"
$env:PLATFORMIO_PACKAGES_DIR = "$PWD/build/p34-cache/packages"
$env:PLATFORMIO_CACHE_DIR = "$PWD/build/p34-cache/cache"
$env:PYTHONPATH = "$PWD/build/p34-cache/packages/tool-esptoolpy"
$env:PLATFORMIO_BUILD_CACHE_DIR = "$PWD/build/p34r/cache"
$env:PLATFORMIO_BUILD_DIR = "$PWD/build/p34r/$kind-$target"
# Set PLATFORMIO_BUILD_SRC_FLAGS only for the two boundary rows.
.\scripts\pio.cmd run -c build/p34r/final.ini --disable-auto-clean -e $target -j 6 2>&1 | Tee-Object -FilePath build/p34r/$kind-$target.log
```

| kind | target | Extra source flags | Result |
|---|---|---|---|
| standard | esp32s2dev | none | PASS, 33.93 s |
| standard | esp32s3dev | none | PASS, 44.47 s |
| boundary | esp32s2dev | `-DTMP11X_CLI_PROFILE=boundary -DTMP11X_SCL_HZ=39063 -DTMP11X_ADDRESS=0x4B -DTMP11X_SECOND_SENSOR=0` | PASS, 34.04 s |
| boundary | esp32s3dev | `-DTMP11X_CLI_PROFILE=boundary -DTMP11X_SCL_HZ=1000 -DTMP11X_ADDRESS=0x48 -DTMP11X_SECOND_SENSOR=1` | PASS, 42.42 s |
| program | esp32s3program | environment defaults | PASS, 67.57 s |

Logs are under `build/p34r/<kind>-<target>.log`, with
`<target>/firmware.{elf,bin,map}` under the corresponding build directory.
`python -B build/p34r/check.py` verified the local output against the
source list (28 project objects or 30 with PROGRAM), chip ID, descriptor,
ELF digest, BIN trailer and exact dirty revision. It used
`verify_build_profile` and `_check_linked_profile` in
`tools/hil_tmp11x_images.py` for the expected protocol 2 settings and
checked trace and CLI fields. All ten digests match the handoff.
Stage 38 integration is present. These inputs are uncommitted. Image
admission requires an independently checked clean build.

### Native checks

```powershell
cmake -S . -B build/host -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/host --config Release --parallel 4
ctest --test-dir build/host -C Release -R '^(arduino_adapter|diagnostics|measurement_jobs|register_transport|sync_api|cli_direct_program|cli_program_reset|cli_operations|cli_parser)_cpp$' --no-tests=error --output-on-failure
```

**PASS, 9/9.** CMake/CTest 4.0.1 and MinGW GCC 15.1.0.
[Wire cases](../../test/test_arduino_wire.cpp) include `exclusiveStartup`,
`timingEdges`, `fractionalBudget`, `elapsedBudgetAndCleanup`,
`shortAndErrorCases`, `frameAndCounterCases`, `diagnosticAttemptsFromBoot`
and `receiveFailures`. They cover zero/one/two ticks, slow clocks, both
caps, wrap, lock exhaustion, a 1 µs staging cost at the admission threshold,
cleanup at equality, preserved failed-word output, late write detail,
attempt saturation and refusal after retirement. The
[fixed sequence and byte hooks](../../test/test_arduino_adapter.cpp)
cover identity mismatch, partial observations and USB backpressure.

An additional host check used the current Arduino entry point with two
simulated addresses and a USB sink accepting three of seven advertised
bytes. Built with `g++ -std=c++17 -Wall -Wextra -Werror -Ibuild/p34r/boot -I. -Iinclude -Itest -Iexamples/common build/p34r/boot/check.cpp build/host/libtmp11x_cli.a build/host/libTMP11x.a -o build/p34r/boot/check.exe`.
Ran `build/p34r/boot/check.exe` separately with `normal`, `short`,
`busy` and `wrong`. All passed. Boot and passive commands issued zero
sensor transfers. ID, CONFIG, TEMP and two discovery IDs gave five pointer
and read attempts, zero data writes, revision 13, READY at CONFIG and
`fresh=null` at TEMP. A short TEMP stopped dispatch at three attempts
and preserved possible READY loss. A pre-owned bus or wrong rate yielded
`NOT_BOUND`, unavailable counters and no I²C.

A separate build of the adapter tests with undefined-behavior traps and
warnings as errors also passed. The linked portable library used its
ordinary Release build.

```powershell
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -fsanitize=undefined -fsanitize-undefined-trap-on-error -Iinclude test/test_arduino_adapter.cpp test/test_arduino_wire.cpp test/support/FakeTmp11xDevice.cpp build/host/libTMP11x.a -o build/p34r/adapter.exe
build/p34r/adapter.exe
```

### Full host run

`ctest --test-dir build/host -C Release --output-on-failure --no-tests=error`
passed 55/83 with Python 3.12.10. Windows denied access to temporary
directories and subprocess pipes. A second build used an installed
Python 3.11.5 interpreter and a writable temporary directory.

```powershell
cmake -S . -B build/h34 -G "MinGW Makefiles" -DTMP11X_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release "-DPython3_EXECUTABLE=C:/Program Files/KiCad/10.0/bin/python.exe"
cmake --build build/h34 --config Release --parallel 6
$env:TEMP="$PWD/build/h34"
$env:TMP=$env:TEMP
ctest --test-dir build/h34 -C Release --output-on-failure --no-tests=error
```

**FAIL, 68/83.** All C++ tests passed, as did the register ledger,
version, Doxygen, firmware image, package and consumer checks. The
remaining 15 host fixture tests were **BLOCKED**. Windows denied
`asyncio` access to named pipes in `windows_utils.pipe` before the
compiled CLI fixture could start. The log in
`build/h34/Testing/Temporary/LastTest.log` shows `WinError 5`, missing
fixture replies and unexpected process exits. Both the full rerun outside
the sandbox and the subsequent `--rerun-failed` approval requests failed.
No change to the runner or test conditions.

Affected CTest names, all with prefix `hil_runner_`, were
`segment`, `scratch`, `fixture`, `owner`, `boot`, `program_serial`,
`program_restore`, `program_reset`, `program_cli`, `program_reset_cli`,
`program`, `program_pair`, `program_restart`, `trial` and `campaigns`.

### Checkpoint

The [Wire example](../../examples/arduino/main.cpp) and refreshed
[linked images](../firmware-cli-handoff.md#local-arduino-links-on-2026-12-19)
are available for software integration. Keep stage 34 **PARTIAL**.
No new physical grant or timing evidence was available. The next
qualification step is the bounded timing and post-fault verification
[described above](#admission-and-remaining-qualification).

| Local command | Result |
|---|---|
| `python -B scripts/check_references.py` | PASS, 14 pinned PDFs |
| `python -B tools/check_register_ledger.py` | PASS, six models |
| `python -B scripts/generate_version.py check` | PASS |
| `python -B tools/check_version_sync.py` | PASS |
| `python -B scripts/check_promptset.py` | PASS |
| `& 'C:/Program Files/KiCad/10.0/bin/python.exe' -B scripts/test_check_promptset.py` | PASS, 42 tests |
| `& 'C:/Program Files/KiCad/10.0/bin/python.exe' -B scripts/test_check_references.py` | PASS, 9 tests |
| `& 'C:/Program Files/KiCad/10.0/bin/python.exe' -B tools/test_check_register_ledger.py` | PASS, 35 tests |
| `git diff --check`, `git diff --cached --check` | PASS, Git 2.52.0.windows.1 |

The default Python was 3.12.10. Reviewed the working diff and the empty
staged diff. No staged files, commit or push in this session.

## Session and USB pin review

**PARTIAL, 2026-12-19.** Reviewed the changes from `68badee` to
`86d07cfb81115d5894b4de351861beec3c355ed8` and the existing stage 34
integration. The checkout was clean on entry. Local `main` was one commit
ahead of cached `origin/main`. The sandbox denied the fetch write to
`.git/FETCH_HEAD` and blocked GitHub access for all three remote HEAD
checks. The approval service could not start the retries. Live upstream
state is unknown. AgentCore owns Git updates.

The [input artifacts](#inputs-checked-at-this-revision) and
[source review](#protocol-2-recheck) still apply. Rechecked the archived
27, 30, 33, 51 and 52 reports, the clean TMP1x2 and TCA9548A checkouts
at the same revisions, the three pinned TI datasheets and the packaged
Wire/HAL paths. Used the committed v5.5.5 IDF sources at `b774170ff46`
for target definitions because the external SDK checkout has local edits.
Neither sibling was changed or built.

### Findings and corrections

* GPIO19 and GPIO20 are output-capable but the native USB console owns
  them. Both targets define D− and D+ in `soc/usb_pins.h`. Arduino
  3.3.11 registers the pads in `esp32-hal-tinyusb.c:105–108` and
  `HWCDC.cpp:433–444`. I²C startup clears the selected pin owners in
  `esp32-hal-i2c-ng.c`. S2 refuses the detach and S3 can disconnect USB.
  The original S3 image linked with `-DTMP11X_SCL=20`. Both this setting
  and S2 `-DTMP11X_SDA=19` now fail at the intended
  [compile-time guard](../../examples/arduino/main.cpp).
* [WireTransport](../../examples/arduino/WireTransport.h) ignored the
  session passed by the PROGRAM owner. Empty counts could satisfy
  `freshSession` for a different boot. Each passive snapshot now includes
  the 64-bit session. Both PROGRAM modes check the nonzero session before
  binding. The ordinary CLI takes its session from the same snapshot.
  [sessionFrames](../../test/test_arduino_wire.cpp) checks zero, different
  upper bits and previous writes. [`refuse<Wire>`](../../test/cli/s3_console.cpp)
  now injects the wrong session into each PROGRAM mode and verifies zero
  sensor traffic. The second observation test also rebuilds its binding
  for address 0x49.

### Firmware verification

The [six full links](../firmware-cli-handoff.md#local-arduino-links-on-2026-12-19)
refresh `arduino-build-record` for the updated `arduino-adapter-source`.
All six passed with the managed Core 6.2.0, pioarduino 55.03.311, Arduino
and Wire 3.3.11, IDF 5.5.5, Xtensa GCC 14.2.0 and esptool 5.3.0.
Used the [offline settings and source flags](#local-link-commands-and-results)
above with the same compiler override in `build/r34/check.ini`. Each
command ran separately with a new output directory. Added
`program-reset` on `esp32s3programreset` with its environment defaults.
The pin checks used kind `before` on S3 and `usb` on both targets with
only the indicated pin flag.

```powershell
$env:PLATFORMIO_BUILD_DIR = "$PWD/build/r34/$kind-$target"
.\scripts\pio.cmd run -c build/r34/check.ini --disable-auto-clean -e $target -j 6 2>&1 | Tee-Object -FilePath build/r34/$kind-$target.log
python -B build/r34/verify.py --handoff
```

The local verifier checks the project object list, chip, map, embedded
ELF digest, BIN trailer, dirty source stamp, protocol 2 profile and CLI
fields. The two PROGRAM modes have different command tables. No accepted
image changed. No remote CI, upload or physical access was attempted.

## Flash pin and observation review

**PARTIAL, 2026-12-19.** Reviewed the two commits since `68badee` and
the existing stage 34 code. Input HEAD was
`bf521dda6ff51fee852d50a34d6910cd4d979b25` on clean `main`, two commits
ahead of cached `origin/main`. The sandbox denied the fetch write and
blocked GitHub for all three repositories. Approval requests failed.
Live upstream equality is unknown. AgentCore owns the commit and push.

Rechecked the [inputs](#inputs-checked-at-this-revision), archived
acceptance records, [sibling revisions and TI sources](#protocol-2-recheck).
Both siblings were clean and matched their cached upstreams. The packaged
Wire and HAL sources match the managed installation byte for byte. Used
the committed IDF `b774170ff46` sources to exclude edits in the external
SDK tree. The [admission analysis](#admission-and-remaining-qualification)
still applies. Both profiles select the 1 kHz default kernel and hardware
clear. This direct example has no mux traffic.

### Changes to the Arduino example

- Both PlatformIO board manifests select quad SPI flash. IDF
  `components/spi_flash/flash_ops.c:222–228` and each target's
  `soc/spi_pins.h` assign the six default signals to GPIO27–32. Those
  pads pass the output-capable GPIO test. An S3 build with SCL on the
  flash clock, GPIO30, linked before the fix. Removed the test image
  without uploading it. [Startup](../../examples/arduino/main.cpp) now
  rejects those pins for either line. A zero boot nonce leaves Wire and
  the CLI closed instead of looping on the random source.
- The [fixed observation](../../examples/arduino/Observation.h) retains
  completed words and exposes `possibleReadClearMask` for the failed
  step, consistent with `readRegisterSnapshot` and the CLI. The
  [fixedObservation test](../../test/test_arduino_adapter.cpp) injects a
  one-byte CONFIG read that clears all three simulated flags. It checks
  `0xE000`, no TEMP dispatch, and a separate failed TEMP with `0x2000`
  and intact CONFIG. Success and incompatible ID leave the mask zero.
  See SBOS740A p. 26, SNOSD82D p. 27 and SNIS236 p. 34. The exact
  hardware clear edge on a partial read remains unknown.

### Link and host results

The refreshed [firmware handoff](../firmware-cli-handoff.md#local-arduino-links-on-2026-12-19)
records `arduino-build-record` for this `arduino-adapter-source`.
All six builds used managed PlatformIO 6.2.0, pioarduino 55.03.311,
Arduino and Wire 3.3.11, IDF 5.5.5, Xtensa GCC 14.2.0 and esptool 5.3.0.
Used the [offline settings and boundary flags](#local-link-commands-and-results)
and the [same compiler override](#firmware-verification). Ran each
target separately with fresh output directories. Both standard and
boundary builds passed on S2 and S3. Both S3 PROGRAM variants passed
with their environment defaults. Negative builds with S2 SDA 27 or 19
and S3 SCL 30 or 20 stopped at the expected flash or USB assertion.
The local verifier checked project objects, protocol 2 settings, chip,
ELF and BIN integrity, the dirty source stamp and all 12 handoff digests.

```powershell
$env:PLATFORMIO_BUILD_DIR = "$PWD/build/v34/$kind-$target"
.\scripts\pio.cmd run -c build/r34/check.ini --disable-auto-clean -e $target -j 6 2>&1 | Tee-Object -FilePath build/v34/$kind-$target.log
python -B build/v34/verify.py --handoff
```

Reused the [MinGW Release configuration](#full-host-run) in `build/h34`
with CMake/CTest 4.0.1, GCC 15.1.0, Python 3.11.5 and Doxygen 1.13.2.
Configure, build and the [nine focused cases](#native-checks) passed.
The adapter also passed with warnings as errors and UBSan traps.

```powershell
cmake --build build/h34 --config Release --parallel 6
ctest --test-dir build/h34 -C Release --output-on-failure --no-tests=error -R '^(arduino_adapter|diagnostics|measurement_jobs|register_transport|sync_api|cli_direct_program|cli_program_reset|cli_operations|cli_parser)_cpp$'
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -fsanitize=undefined -fsanitize-undefined-trap-on-error -Iinclude test/test_arduino_adapter.cpp test/test_arduino_wire.cpp test/support/FakeTmp11xDevice.cpp build/h34/libTMP11x.a -o build/v34/adapter.exe
.\build\v34\adapter.exe
```

The local Arduino entry point simulation passed `normal`, `short`,
`busy`, `wrong` and `zero` separately. The zero case made one random
draw, no Wire open and no CLI output. A second simulation used two
compatible IDs with revisions 13 and 3. Explicit `bind TMP117 0x49`
issued no traffic. Two ID/CONFIG/TEMP sequences gave six pointer and
read attempts, zero data writes and `fresh=null` for each temperature.

```powershell
g++ -std=c++17 -Wall -Wextra -Werror -Ibuild/v34 -Ibuild/p34r/boot -Ibuild/p34-cache/packages/framework-arduinoespressif32-libs/esp32s3/include/soc/esp32s3/include -I. -Iinclude -Itest -Iexamples/common build/v34/boot.cpp build/h34/libtmp11x_cli.a build/h34/libTMP11x.a -o build/v34/boot.exe
.\build\v34\boot.exe $mode
g++ -std=c++17 -Wall -Wextra -Werror -Ibuild/v34/pair -Ibuild/v34 -Ibuild/p34r/boot -Ibuild/p34-cache/packages/framework-arduinoespressif32-libs/esp32s3/include/soc/esp32s3/include -I. -Iinclude -Itest -Iexamples/common build/v34/two.cpp build/h34/libtmp11x_cli.a build/h34/libTMP11x.a -o build/v34/two.exe
.\build\v34\two.exe two
```

**Full CTest — FAIL, 68/83.** Repeated the [full host command](#full-host-run).
The same 15 named suites encountered `WinError 5` in
`asyncio/windows_utils.py` during subprocess pipe setup. The isolated
`hil_runner_fixture` and `--rerun-failed` escalation requests failed.
See `build/h34/Testing/Temporary/LastTest.log`. All C++ suites, Doxygen,
package consumers and firmware image checks passed.

All commands in the [local checkpoint table](#checkpoint) passed again
with the same versions. This includes 42 promptset, 9 reference and
35 register ledger regressions. Reviewed the working diff and empty
staged diff. `git diff --check 68badee` also passed across both incoming
commits and the working changes.

**Adapter qualification — BLOCKED.** The SDK does not establish a finite
maximum for allocation and scheduling. No scoped fixture grant or
analyzer capture was available for S2/S3 timing and controller activity
after a fault. The [remaining verification](#admission-and-remaining-qualification)
belongs to stage 34. No upload, physical I/O, accepted inventory change
or deliberate remote CI run.

## Controller state after dispatch

**PARTIAL, 2026-12-20.** Reviewed the four commits from `68badee` to
`8a7a425d65b4bcc226b0e79313f11ecfa3dab993` and the existing CLI.
The checkout was clean on entry. Local `main` was four commits ahead
of cached `origin/main`. The sandbox denied the fetch write and blocked
GitHub access for this project and both siblings. The escalation service
rejected the requests. Live upstream status is unknown. AgentCore owns
the commit and push.

Rechecked the [inputs](#inputs-checked-at-this-revision) and archived
27, 30, 33, 51 and 52 reports. The [December 19 source list](#inputs-and-scope)
still applies. TMP1x2 and TCA9548A were clean at the same two revisions.
Used the pinned TI PDFs for the cited pin, bus timing and read-clear
sections, including SNIS236 p. 9. The local IDF checkout contains
unrelated edits. Used its Git objects at `b774170ff46` and the actual
Arduino 3.3.11 packaged target headers, libraries and linked ELFs.

### Clear and completion evidence

IDF `i2c_master.c:91–105` requests nine SCL pulses, reads the tick
counter and tests `i2c_ll_master_is_bus_clear_done`. In the packaged
`hal/i2c_ll.h` this predicate returns constant false on S2 (line 700)
and S3 (824). The generic strict-`>` loop therefore executes zero times.
The two default ELFs confirm this with the target `objdump -dC`. In
`s_i2c_hw_fsm_reset` the tick call at `0x400badea` on S2 leads directly
to return. On S3 the call at `0x42032bba` leads to a controller update
and return. Neither polls clear completion. The
[admission policy](#admission-and-remaining-qualification) still charges
both possible clears at 51 ms each. A reserved interval gives no
evidence that the final recovery pulse or STOP has occurred.

The [Arduino board owner](../../examples/arduino/main.cpp) now checks
I²C0 BUS_BUSY and the SCL and SDA inputs after each dispatch. See
`i2c_ll.h:494` on S2 and `:575` on S3 and `i2c_common.c:336,350` for
input enable. Both linked `WireTransport::finish` functions include
the two GPIO reads before the final clock check. No extra bus traffic,
retry or polling delay. [WireTransport](../../examples/arduino/WireTransport.h)
rejects an apparent success on a busy bus, preserves failed-register
detail and retires the controller for both addresses. An ambiguous
alert-response failure also retires it if the bus is visibly busy.
Receive-only calls still report their actual byte count.

**Qualification remains BLOCKED.** The checks detect observed activity.
An idle sample cannot exclude later activity. The pinned runtime still
lacks hard bounds for first-use allocation, lock delay, scheduling and
return. No original fixture grant or S2/S3 timing captures were available.
The [remaining measurements](#admission-and-remaining-qualification)
are unchanged. No physical I/O, upload or deliberate remote CI run.

### Firmware verification on December 20

The [earlier firmware handoff](https://github.com/janhavelka/TMP11x/blob/aa1737fe5aa5ed75d1f53fd79a71bc8ab37a4174/docs/firmware-cli-handoff.md#local-arduino-links-on-2026-12-20)
records all 13 full links for the updated `arduino-adapter-source`.
Managed PlatformIO Core 6.2.0 selected pioarduino 55.03.311, Arduino and
Wire 3.3.11, core libs 5.5.5+`b774170ff46`, Xtensa GCC 14.2.0+20260121
and esptool 5.3.0. Used [the offline environment and compiler override](#local-link-commands-and-results)
with a fresh directory per build and the same default, boundary and
PROGRAM options. The remaining profiles used the Arduino
[workflow](../../.github/workflows/ci.yml) source flags. Each invocation
ran separately. The default profile uses `standard` as its directory prefix.

```powershell
$env:PLATFORMIO_BUILD_DIR = "$PWD/build/w34/$kind-$target"
.\scripts\pio.cmd run -c build/w34/check.ini --disable-auto-clean -e $target -j 6 2>&1 | Tee-Object -FilePath build/w34/$kind-$target.log
python -B build/w34/verify.py --handoff
```

**PASS.** The local verifier checked 28 project objects per build
(30 for PROGRAM), target, profile, route classes, CLI markers, dirty
revision, linked descriptor, ELF and BIN hashes, trailer and all
26 handoff digests. These local links refresh `arduino-build-record`.
No image was admitted for fixture use.

### Host verification on December 20

The incoming `8a7a425` changes the [compiled fixture runner](../../tools/hil_tmp11x_runner.py)
on Windows to use anonymous subprocess pipes. Retained it and its
[binary, backpressure, overlong line and exit tests](../../test/test_hil_runner.py).
This removes the named-pipe dependency that blocked 15 suites on
December 19. The serial path and fixture deadlines are unchanged.
The [MinGW Release configuration and temporary paths](#full-host-run)
in `build/h34` used CMake/CTest 4.0.1, GCC 15.1.0, Python 3.11.5 and
Doxygen 1.13.2. The first full run passed 83/83. Rebuilt the affected
targets and ran these checks after adding the bus sample.

```powershell
cmake --build build/h34 --config Release --parallel 6
ctest --test-dir build/h34 -C Release --output-on-failure --no-tests=error -R '^(arduino_adapter|diagnostics|measurement_jobs|register_transport|sync_api|cli_direct_program|cli_program_reset|cli_operations|cli_parser|cli_ara|cli_broadcast|cli_scratch)_cpp$'
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -fsanitize=undefined -fsanitize-undefined-trap-on-error -Iinclude test/test_arduino_adapter.cpp test/test_arduino_wire.cpp test/support/FakeTmp11xDevice.cpp build/h34/libTMP11x.a -o build/w34/adapter.exe
.\build\w34\adapter.exe
g++ -std=c++17 -Wall -Wextra -Werror -Ibuild/w34 -Ibuild/v34/pair -Ibuild/v34 -Ibuild/p34r/boot -Ibuild/p34-cache/packages/framework-arduinoespressif32-libs/esp32s3/include/soc/esp32s3/include -I. -Iinclude -Itest -Iexamples/common build/w34/boot.cpp build/h34/libtmp11x_cli.a build/h34/libTMP11x.a -o build/w34/boot.exe
.\build\w34\boot.exe $mode
ctest --test-dir build/h34 -C Release --output-on-failure --no-tests=error -j 2
```

**PASS, 12/12 focused cases and adapter UBSan traps.** The
[Wire tests](../../test/test_arduino_wire.cpp) cover late writes to
private receive storage, shared retirement across optional frames and
the new `checkBusAfterDispatch` cases. They check apparent success,
preserved error detail, no sample on rejected staging, a late sample
and a busy bus on the alert path.

The local entry point simulation passed `normal`, `short`, `busy`,
`wrong`, `zero`, `two`, `controller`, `scl` and `sda` separately.
Simulating BUS_BUSY or either low input at CONFIG gave `I2C_BUS`,
possible flag loss `0xE000`, two pointer/read attempts, zero data
writes and no further dispatch after the fault cleared. The two
compatible sensors produced six reads with zero data writes.

**Final Release run — PASS, 83/83 in 347.43 s.** This includes all
15 formerly blocked host fixtures, package consumers, Doxygen, firmware
image checks, version checks and the register ledger. The separate
`ctest --test-dir build/h34 -C Release --output-on-failure --no-tests=error -R '^doxygen_public$'`
also passed after the board guide update.

All commands in the [local checkpoint table](#checkpoint) passed
again with Python 3.12.10, Python 3.11.5 for the regression scripts
and Git 2.52.0.windows.1. Results include 14 PDF hashes, six register
maps, 70 stages, 42 promptset tests, nine reference tests and 35
ledger tests. Reviewed the working diff and empty staged diff.
`git diff --check 68badee` passed across the complete change.
No commit or push in this session.

## Checks before and after dispatch

**PARTIAL, 2026-12-20.** Reviewed the six commits after `68badee` through
`aa1737fe5aa5ed75d1f53fd79a71bc8ab37a4174`. The tree was clean at entry.
The [source and prerequisite records](#inputs-and-scope) still apply.
Rechecked the clean TMP1x2 and TCA9548A trees at `0d5b1ab` and `373a75d`,
the archived acceptance reports and the TI pages listed there, including
SBOS740A p. 26 and SNIS236 p. 9 for flag clearing and bus timeout.
Kept the Windows host fixture changes from `8a7a425` separate from the
Arduino work. No changes to the portable API, serial runner or accepted
firmware inventory.

The [last source change](../../examples/arduino/main.cpp) checks
I²C0 before dispatch as well as on return. IDF `b774170ff46`
`i2c_master.c:715–731` enables master events for the transfer and
masks them after synchronous processing. The packaged S2 and S3
`hal/i2c_ll.h` set `scl_rst_slv_en` to request recovery pulses.
The S3 `soc/i2c_reg.h` describes a self-clearing bit. S2 documents
read/write access only. Both targets reject an asserted request,
enabled transaction interrupts, BUS_BUSY, low SDA or low SCL.
The [adapter](../../examples/arduino/WireTransport.h) charges the first
sample before selecting the SDK timeout. It discards staged bytes on
refusal and counts an attempt only at dispatch.

**Qualification BLOCKED.** The [SDK wait calculation](#admission-and-remaining-qualification)
and [clear-loop finding](#controller-state-after-dispatch) still apply.
The SDK supplies no hard upper bound for allocation, lock delay,
scheduling and final return. The samples cannot establish the last bus
edge. No original authorization or analyzer captures for fault injection
on both targets were available. Upload, physical I/O, timing measurements
and deliberate remote CI were not run.

### Host and linked-code checks

In [slowClockAdmission](../../test/test_arduino_wire.cpp), 750 µs
of locking plus a 250 µs sample fits exactly in the extra millisecond.
One more microsecond rejects both writes and reads without dispatch.
S2 at 39,063 Hz admits three SDK ticks for either frame. S3 at 1 kHz
requires 49 for a write and 62 for a read. In `checkBusBeforeDispatch`,
an unsafe sample cancels a staged general call. With all attempt counters
still zero, the retired controller fails the PROGRAM session check.
The [coverage table](../feature-coverage.md#behavior-and-integration)
now separates these local tests from earlier remote results.

A separate host sweep compared `timeoutFor` with independently rounded
period and tick minima at every integer SCL rate. It checked the
millisecond below admission, the exact threshold, the next tick boundary,
the Wire cap at `UINT64_MAX` and both out-of-range clock edges.
Both rate selections passed under UBSan traps, 721,876 read/write cases
for S2 and 798,002 for S3. These check arithmetic only. See the
[physical verification procedure](../testing.md#arduino-callback-qualification).

```powershell
g++ -std=c++17 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fsanitize-undefined-trap-on-error -I. -Iinclude build/y34/rates.cpp -DCONFIG_IDF_TARGET_ESP32S2=1 -o build/y34/rates-s2.exe
.\build\y34\rates-s2.exe
g++ -std=c++17 -Wall -Wextra -Werror -O2 -fsanitize=undefined -fsanitize-undefined-trap-on-error -I. -Iinclude build/y34/rates.cpp -o build/y34/rates-s3.exe
.\build\y34\rates-s3.exe
```

Used the [MinGW build and temporary paths](#full-host-run) with CMake
and CTest 4.0.1, GCC 15.1.0, Python 3.11.5 and Doxygen 1.13.2. The
incoming tree passed all 83 tests in 386.46 s. Rebuilt after adding the
tests. The 12 focused cases and the adapter UBSan trap run passed.

```powershell
cmake --build build/h34 --config Release --parallel 6
ctest --test-dir build/h34 -C Release --output-on-failure --no-tests=error -R '^(arduino_adapter|diagnostics|measurement_jobs|register_transport|sync_api|cli_direct_program|cli_program_reset|cli_operations|cli_parser|cli_ara|cli_broadcast|cli_scratch)_cpp$'
g++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -fsanitize=undefined -fsanitize-undefined-trap-on-error -Iinclude test/test_arduino_adapter.cpp test/test_arduino_wire.cpp test/support/FakeTmp11xDevice.cpp build/h34/libTMP11x.a -o build/y34/adapter.exe
.\build\y34\adapter.exe
```

Two supplemental host checks used local doubles under `build/`.

* Compiled the unmodified managed Arduino 3.3.11 `Wire.cpp` and
  `Wire.h` with the adapter, a simulated HAL, clock and mutex. The
  Wire and HAL source hashes matched the installed packages. Ran each
  of `unsafe`, `late`, `nack` and `timeout` separately. All passed with
  ten lock takes and ten releases per run including setup. Forced TX
  capacities of zero, one and two bytes sent no prefix or probe.
  A subsequent complete word write and combined read each called the
  expected HAL entry once. After a fault, changing the saved HAL RX
  buffer left the caller's word intact and both addresses refused reuse.
* Compiled the Arduino entry point against the local USB, Wire
  and register doubles. All 16 cases passed. Ran `normal`, `short`,
  `busy`, `wrong`, `zero`, `two` and both `pre` and `post` prefixes for
  `irq`, `clear`, `controller`, `scl` and `sda`. Before CONFIG dispatch
  only the ID counted. After CONFIG dispatch two reads counted. Clearing
  the simulated fault allowed no further transfer. The two-sensor case
  recorded six pointer writes, six reads and zero data writes.

```powershell
g++ -std=c++17 -Wall -Wextra -Werror -Wno-unused-parameter -fsanitize=undefined -fsanitize-undefined-trap-on-error -Ibuild/y34/wire -Ibuild/p34-cache/packages/framework-arduinoespressif32/libraries/Wire/src -I. -Iinclude build/y34/wire/test.cpp build/p34-cache/packages/framework-arduinoespressif32/libraries/Wire/src/Wire.cpp build/h34/libTMP11x.a -o build/y34/wire/test.exe
.\build\y34\wire\test.exe $mode
g++ -std=c++17 -Wall -Wextra -Werror -Ibuild/x34 -Ibuild/w34 -Ibuild/v34 -Ibuild/p34r/boot -Ibuild/p34-cache/packages/framework-arduinoespressif32-libs/esp32s3/include/soc/esp32s3/include -I. -Iinclude -Itest -Iexamples/common build/x34/boot.cpp build/h34/libtmp11x_cli.a build/h34/libTMP11x.a -o build/y34/boot.exe
.\build\y34\boot.exe $mode
```

The default ELFs disassembled with `xtensa-<chip>-elf-objdump -dC`
show calls to `WireBoard::busIdle` from both `admitDispatch` and
`finish`. At `0x400837f0` on S2 and `0x420038ac` on S3, the code checks
the master interrupt mask `0x5a8`, clear-request bit 0, busy bit 4
and GPIO9 and GPIO8. After asking for nine recovery pulses, the tick
call at `0x400baeba` on S2 returns immediately. The S3 call at
`0x42032c66` leads to a controller update and return. Neither waits
for the last pulse.

`ctest --test-dir build/h34 -C Release --output-on-failure --no-tests=error -j 2`
passed all 83 suites in 456.62 s with the new regression cases. This
includes the compiled Windows fixtures, package consumers and image tests.

Local `main` was six commits ahead of cached `origin/main` at
`68badeec43752c68d6a53d0df4e0ddcdee9e8218`. The sandbox denied the
`git fetch origin` write to `.git/FETCH_HEAD` and blocked `git ls-remote`
for this project and both siblings. Approval requests failed.
Live upstream status is unknown. AgentCore owns Git updates.

### Firmware and checkpoint at aa1737f

The [link record](../firmware-cli-handoff.md#local-arduino-links-on-2026-12-20)
covers `arduino-adapter-source` at `aa1737f`. All 13 firmware images
had the clean source stamp. This review changed tests and documentation
only. Managed Core 6.2.0 used pioarduino 55.03.311, Arduino and Wire
3.3.11, core libs 5.5.5+`b774170ff46`, Xtensa GCC 14.2.0+20260121
and esptool 5.3.0. Used the [offline package settings](#local-link-commands-and-results),
with the same compiler override in `build/y34/check.ini`. Used the
[workflow's Arduino matrix](../../.github/workflows/ci.yml) for
`PLATFORMIO_BUILD_SRC_FLAGS`, the target, mask, rate and route arguments.
Each invocation ran separately. The first PROGRAM build failed at
bootloader creation when Windows could not find
`C:/pio/penv/Scripts/esptool.exe`. The executable was present on
inspection. Repeated the same build with a fresh `retry-esp32s3-program`
directory. No tool or configuration change was required.

```powershell
$env:PLATFORMIO_BUILD_DIR = "$PWD/build/y34/$chip-$variant"
.\scripts\pio.cmd run -c build/y34/check.ini --disable-auto-clean -e $target -j 6
$out = "$env:PLATFORMIO_BUILD_DIR/$target"
# Only for the eight S3 fixture and PROGRAM profiles
Copy-Item -LiteralPath build/p34-cache/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin -Destination "$out/boot_app0.bin"
# Each of the 13 profiles, with the corresponding route classes
python -B tools/check_firmware_image.py "$out/firmware.bin" --cli --protocol 2 --target $chip --revision $sha --backend Arduino --profile $variant --bus-hz $hz --address-mask $mask @routes --record "$out/image-receipt.json"
# Only for the eight S3 fixture and PROGRAM profiles
python -B tools/check_fixture_flash.py $out Arduino $variant $sha --record
```

**PASS.** Verified all 13 protocol 2 receipts and all eight 4 MiB S3
flash sets. Matched each image to its source stamp, chip, bus settings,
route classes, embedded ELF digest, BIN trailer and project objects
(28 per build, 30 for PROGRAM). The 26 ELF and BIN hashes match the
refreshed `arduino-build-record`. The builds and local receipts are
under `build/y34/`. No image was admitted for fixture use.

The [local checkpoint commands](#checkpoint) passed with Python
3.12.10, Python 3.11.5 for the regression scripts and Git 2.52.0.windows.1.
Verified 14 PDFs, six register maps, version sync, all 70 stages and
42 promptset, nine reference and 35 ledger regressions. Repeated
`ctest --test-dir build/h34 -C Release --output-on-failure --no-tests=error -R '^doxygen_public$'`
after the guide and handoff updates. It passed. Reviewed the working
diff and empty staged diff. Whitespace checks also passed across
`git diff --check 68badee`. No staging, commit or push.
