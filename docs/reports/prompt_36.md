# Prompt 36 — ESP32-P4 shared-bus consumer

## Phase a — Consumer brief, 2026-12-01

Phase b can build an optional native ESP32-P4 application and run the same shared-bus consumer on the host. The installed SDK supports the target. Stage 35 supplies the transfer code, but its compile guard and timing analysis cover only S2/S3. Stage 36 has no consumer executable or firmware image at entry. [Prompt 36](../prompts/36_p4-consumer.md), [handoff inventory](../prompts/HANDOFFS.md).

### Baseline and inputs

`main` and `origin/main` both resolve to `11767db065840c164013260f628f870bb1c147c3`. Its parent is `f0b5cc8b656cb1e0509e8f6fa16987fdaddf51b6`. The commit subject and diff match `commit_20261201-145705.json` exactly. The changes are confined to `docs/prompts/PROGRESS.md`, `docs/reports/index.md` and `docs/reports/prompt_35.md`. The wrapper recorded the commit at 15:12:09 and upstream equality at 15:12:14 Prague time. The existing untracked `.claude/settings.local.json` was present at entry.

| Consumed artifact | Verified evidence |
| --- | --- |
| `board-guide` | ADD0 at GND, V+, SDA and SCL selects seven-bit addresses 0x48–0x4B respectively. All six BOM variants specify 1–400 kHz. The 20–40 ms held-line timeout is a sensor interface characteristic. The controller must meet the separate software deadline. See the timing and addressing tables in SBOS740A pp. 6, 20, SNOSD82D pp. 7, 21 and SNIS236 pp. 8, 23. [Board integration](../board-integration.md), [pinned sources](../reference/manifest.json). |
| `native-qualification` | Stage 33 accepted `b37db67434fb2dac776668c1cbc3f9bae67dbf7e`. The retained `build/p33d/ubsan-tests.log` records 30/30. The tests-off export consumer printed `0.1.0` in `consumer-run.log`, and the separately linked six-model fixture remains under `build/p33d-consumer/`. [Acceptance](prompt_33.md#phase-d-acceptance), [consumer](../../examples/native_consumer). |
| `idf-adapter-source` | The [transfer adapter](../../examples/esp_idf/basic/main/IdfTransport.h), [bus setup](../../examples/esp_idf/basic/main/main.cpp) and [host regression](../../test/test_idf_adapter.cpp) match the stage 35 tested parent. Its clean-source receipt `local-checks/20261201-145705-acceptance-80844/receipt.json` records 32/32. The five S2/S3 links in `build/p35d/images.json` and `verify_images.log` cover basic, minimal and two-address profiles. Hard callback wall time and complete controller quiescence after faults remain BLOCKED. [Stage 35 acceptance](prompt_35.md#phase-d-acceptance). |

### Source decisions

- **FieldCore-node.** The clean local `rodtester` branch, its tracking ref and the GitHub branch all resolve to `b5ab02a9a0246bd258a9c61031bf96f216e3163e`. `platformio.profiles.generated.ini:7–8` selects ESP32-S3 Arduino. Reuse its separation of the physical bus owner from per-device bindings. In `src/i2c/I2cTask.cpp:189–241`, an exclusive owner selects a channel, checks the mask, invalidates an uncertain route and defers downstream traffic. `src/devices/coil_head/Tca9548aRouteAdapter.cpp` clips each mux transfer to the remaining deadline. The routing test covers collisions, cancellation and invalidation. The product scheduler, board pins and recovery policy stay in FieldCore. [Owner and routing source](https://github.com/janhavelka/FieldCore-node/blob/b5ab02a9a0246bd258a9c61031bf96f216e3163e/src/i2c/I2cTask.cpp).
- **TMP1x2.** Clean local `main`, its tracking ref and GitHub `main` agree at `0791429f8fce1170e2082f1b011456fc461318b8`. `include/TMP1x2/Config.h:8–33` and `src/TMP1x2.cpp:140–158` show terminal callbacks, one pointer plus a two-byte repeated-START read, and a three-byte write. Use an optional, explicitly selected TMP102 for coexistence. Its address can collide with TMP117. TMP1x2 has its own status, command policy and sample format. Keep typed callback shims over one bus owner. Pin the optional application dependency to the full Git SHA above and resolve it into the build directory. Its root CMake supports both IDF and host builds with its tests off. The default consumer and TMP11x package must build independently of that dependency and of any sibling checkout. [Callback contract](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/include/TMP1x2/Config.h), [component definition](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/CMakeLists.txt).
- **Board evidence.** The identified `janhavelka/p4_mainboard` repository on `main` at `949f266ea2f2bd4e58fd7a8e4994d5aab51fadb5` describes a starter hardware project. Its workflow records `repository_setup` and a null active project. Neither source establishes a populated TMP117, production GPIOs, chip revision or a fixture grant. [README](https://github.com/janhavelka/p4_mainboard/blob/949f266ea2f2bd4e58fd7a8e4994d5aab51fadb5/README.md), [workflow](https://github.com/janhavelka/p4_mainboard/blob/949f266ea2f2bd4e58fd7a8e4994d5aab51fadb5/workflow.json).

### P4 target and transport

The versioned installation at `C:/esp/v5.5.5/esp-idf` is at `b774170ff46c393eeb5e495ea37936038d3f4f4f` with local modifications. The inspected HP I2C driver, P4 HAL/SoC, P4 hardware-support and P4 toolchain paths have no tracked diff. The activated `idf.py --list-targets` includes `esp32p4`. Its compiler is `riscv32-esp-elf-g++` 14.2.0 (crosstool-NG `esp-14.2.0_20260121`), with CMake 3.30.2 and Ninja 1.12.1. The separate managed `scripts/pio.cmd --version` reports Core 6.2.0.

| Installed SDK path under `components/` | Consequence for phase b |
| --- | --- |
| `esp_hw_support/port/esp32p4/Kconfig.hw_support:1–51` | The default minimum is v3.1 (301). Pre-v3 and v3.x are separate build families. Use the SDK default for the link profile and record the actual `CONFIG_ESP32P4_REV_MIN_FULL` and image header. Physical silicon revision is unknown. |
| `soc/esp32p4/include/soc/{soc_caps,clk_tree_defs}.h`, `hal/esp32p4/include/hal/i2c_ll.h:93–123,179–208` | Select a high-power master with a 32-byte FIFO and default XTAL source (40 MHz in this SDK). LP I2C has a different FIFO and clock. At a requested 100 kHz the HP equations give divider 1 and half-cycle 200. Verify field widths, realized rates and controller timeouts for every admitted profile and reachable device. Measure rise time and SCL on a fixture when available. |
| `esp_driver_i2c/i2c_master.c:89–153,533–613,679–737,743–815,1007–1038,1125–1158,1316–1338` | Queue depth zero selects synchronous transfers. The SDK programs SCL per handle and reuses a timeout across lock, command and event waits. Hardware bus-clear can run on a busy bus or fault. The RX ISR writes through stored pointers. Audit P4 tick conversion, FIFO/STOP path, CPU/IRQ affinity, logging, bus clear and error return before extending admission. Preserve private transfer buffers, an absolute deadline and bus-wide retirement on ambiguous failures. |

The stage 35 adapter validates TMP117 frames and takes only an address in its route hook. Two devices behind different mux channels can have the same address. Give each callback a stable application-owned device/route context and share the transport, buffers, counters and retirement state across devices. Keep the existing S2/S3 clock and kernel guards. Any P4 admission needs its own evidence. Do not copy the S2/S3 pin constants or treat the configured SDK waits as a hard wall-time guarantee.

### Implementation and verification brief

Use one portable application source for stage 36 and subsequent stage 42 package qualification. There is no tracked stage 42 coexistence sample at this baseline. Proposed locations are `examples/shared_bus/` for the consumer and `examples/esp_idf/p4/` for board configuration, IDF component setup and the owner task. Reuse the stage 35 adapter. Keep P4, mux, CLI and optional TMP1x2 dependencies out of the core. Publish the board inputs in the [board guide](../board-integration.md) alongside the source change.

The application supplies the HP port, SDA/SCL GPIOs, SCL rate, pullups and voltage, ADD0 strap, selected model, route and all visible addresses. For an optional TCA9548A, select one channel at a time and invalidate the cached mask after a failed or uncertain selection. Refuse missing or conflicting settings before touching the bus. A single owner serializes route selection and the addressed transfer. Release ownership between conversion polls. Budget and count selector writes separately, clip the remaining sensor grant, and reject collisions including root devices visible on a selected channel. Check the most restrictive clock, rise-time, voltage and timeout limits of every visible participant, including during other-device transfers and bus clear.

Run these checks when the planned targets exist. The profile names below define the intended phase-b entry points. Run host commands in PowerShell with MinGW on PATH before activating the IDF environment. The wrapper supplies the standard full native receipt.

```powershell
cmake -S . -B build/p36/host -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON
cmake --build build/p36/host --parallel 4 --target tmp11x_shared_bus_test tmp11x_idf_adapter_test tmp11x_measurement_jobs_test
ctest --test-dir build/p36/host -C Release -R '^(shared_bus|idf_adapter|measurement_jobs)_cpp$' --no-tests=error --output-on-failure
cmake -S examples/shared_bus -B build/p36/coexist -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_WITH_TMP1X2=ON
cmake --build build/p36/coexist --parallel 4
& ./build/p36/coexist/tmp11x_shared_bus_consumer.exe
```

Expect three focused tests and a zero exit from the independent two-library executable. Drive actual driver instances. Trace alternating jobs on two routes, equal addresses behind isolated channels, a direct-address collision, route NACK/timeout with zero sensor dispatch, and a late sensor callback followed by an attempt at the other device. Cancel after route selection and after a volatile write. Check that cancellation is bus-silent, physical effects and uncertainty survive, token consumption stays per instance, and borrowed buffers remain isolated. Record the owner's monotonic time and each result's freshness evidence. Sequential one-shots have separate acquisition windows. Exclude general-call synchronization, ARA and EEPROM writes.

```powershell
. C:/esp/activate.ps1 5.5.5
$idfPython = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts/python.exe'
$env:IDF_COMPONENT_CACHE_PATH = Join-Path $PWD 'build/p36/component-cache'
foreach ($peer in 'OFF','ON') {
    $out = Join-Path $PWD "build/p36/p4-$peer"
    & $idfPython "$env:IDF_PATH/tools/idf.py" -C examples/esp_idf/p4 -B $out -D IDF_TARGET=esp32p4 -D "TMP11X_WITH_TMP1X2=$peer" build
    if ($LASTEXITCODE) { throw "P4 link failed for TMP1x2=$peer" }
}
```

Use per-build `sdkconfig` and dependency locks as in stage 35. Keep the configure/build/test logs under `build/p36/`. Compare both ELF/BIN pairs, hashes, chip ID, minimum revision, SDK/compiler, app/source stamp, compile inventory and map symbols for the real owner/SDK calls. Verify the pinned peer code links only in the enabled image. If the common adapter changes, relink affected S2/S3 profiles. If dependency acquisition fails, record the exact failure and continue the independent TMP117 build. At acceptance repeat the target and portable checks on the exact source revision and use its wrapper receipt.

**Intake checks.** `python scripts/check_references.py` verified all 14 pinned PDFs. `python scripts/check_promptset.py` passed all 55 stages. Stage 36's `p4-consumer-source` and `p4-build-record` remain pending. Hardware and upload are NOT RUN. F16, F20 and X05 retain their electrical, target-link and routing evidence gates. Stage 52 owns the independent firmware audit, stage 38 attaches the shared CLI and relinks its firmware, and stage 43 owns deliberate remote CI.
