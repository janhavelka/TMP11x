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

## Phase b implementation

The portable consumer completed all three sensor configurations. Two P4 firmware profiles and all five affected S2/S3 profiles linked. The source stamp for this implementation is `0eb32a5f0035f4d7135ef1e930e79a8840abbe0a-dirty`. The phase-a commit at that base matches the subject and three documentation paths in `commit_20261201-152704.json`, with parent `11767db0`. The wrapper recorded upstream equality at 15:39:12 Prague time on 2026-12-01.

### Shared-bus implementation

`p4-consumer-source` comprises the [portable consumer](../../examples/shared_bus/Consumer.h), [route bindings](../../examples/shared_bus/SharedBus.h), [host application](../../examples/shared_bus/main.cpp) and [P4 app](../../examples/esp_idf/p4). The board supplies its wiring through menuconfig. The default configuration leaves the controller unopened. A configured owner binds the selected devices, initializes shutdown profiles, then alternates one-transfer polls of their one-shot jobs. The result retains possible writes across initialization and acquisition, including cancellation between them.

TMP117 and optional TMP102 have independent pointer policies, error types, clocks attached to the same monotonic timebase, job tokens and sample evidence. The two bindings use the same stage 35 word-transfer engine, private TX/RX storage, lifetime and retirement state. A route change gets one selector write with a 250 ms maximum grant inside the outer callback deadline. The owner remembers a successfully selected mask and rechecks the remaining time before dispatching sensor traffic. A mux fault invalidates the mask and retires the bus for every binding. Returning to the root explicitly disables all channels. [Transfer code](../../examples/esp_idf/basic/main/IdfTransport.h), [board inputs and effects](../board-integration.md#esp32-p4-shared-bus-example).

The standby and conversion waits release the bus. A successful cancellation only stops future owner work. The native tests confirmed that a completed mux write persists, an already triggered conversion can finish, and a second job can still deliver its own result. Hostile late receive activity touched only the adapter's private storage. The optional TMP102 callback rejected the TMP117 identity pointer before I²C. An injected mux error retained its native detail and prevented later traffic from the TMP117 binding. [Regression cases](../../test/test_shared_bus.cpp).

### P4 timing and ownership evidence

The HP master uses the 40 MHz XTAL, fixed 100 kHz on all handles, external pullups, synchronous transactions and a 1000 Hz non-SMP kernel. CPU0 owns the bus and its interrupt. In the v5.5.5 P4 HAL, divider 1 and half-cycle 200 produce low register 199, high 102 and wait-high 98. These fit the rev-3 register fields (9, 9 and 7 bits). The default 2000 µs controller stretch setting converts 80,000 source ticks to exponent 17. This controller timer is distinct from the sensors' held-line timeout. [SDK paths and target](#p4-target-and-transport).

The P4 HP FIFO holds 32 bytes and has eight command slots. The SDK's three-command write handles either a selector byte or a sensor word. Its six-command read sends one pointer, a repeated START, ACK on the first byte, NACK on the second and STOP. The reviewed synchronous path includes a bus lock, command waits, event wait and possible strict-greater-than NACK poll. Up to two separate hardware clears carry fixed 50 ms settings. The adapter budgets these waits before calling the SDK. It recomputes the grant after a selector write and checks elapsed time after the sensor call. The fixed reserves for scheduling, interrupt service and return remain assumptions. A retired bus isolates caller buffers, but hard wall time and complete controller quiescence after faults remain BLOCKED. Physical rate, timing margins and thermal behavior remain unmeasured.

### Phase-b checks

| Case | Result on the edited source |
| --- | --- |
| Focused host suite | The MinGW Release commands in the phase-a brief passed `shared_bus_cpp`, `idf_adapter_cpp` and `measurement_jobs_cpp` (3/3). The tests cover initial and repeated root selection, isolated equal addresses, collision refusal, clock wrap, cancellation at three boundaries, insufficient remaining sensor time and an attempted second route after a fault. Logs are `build/p36/host-{configure,build,tests}.log`. |
| Independent portable application | Built and ran `tmp11x_shared_bus_consumer.exe` under `build/p36/coexist-off/` and `build/p36/coexist/`. The single direct TMP117 returned 25 °C at tick 164 with zero mux writes. Two TMP117s at 0x48 on isolated channels returned 25 °C and −1 °C at ticks 184 and 185. The TMP117/TMP102 pair returned these values at ticks 184 and 57. Each had one commanded shot and independent freshness evidence. Inputs and times are synthetic. Each directory retains its configure, build and run logs. |
| Optional dependency and fault path | The normal consumer URL names the full TMP1x2 commit. Direct HTTPS from this shell failed with WinError 10013. The GitHub connector supplied the CMake, IDF, license, headers and sources at that commit. Verified all 14 Git blob IDs against its tree and the bytes used for compilation. Both ON builds used `-DFETCHCONTENT_SOURCE_DIR_TMP1X2=<checkout>/build/p36/deps/TMP1x2`. No peer working-copy paths or peer suites entered either build. `build/p36/peer-fault.cpp` exercises both typed callbacks with this same pinned package. |
| Two P4 firmware links | Ran `build/p36/idf-profiles/link.ps1 OFF` and `ON`, then `python build/p36/idf-profiles/verify.py 0eb32a5f0035f4d7135ef1e930e79a8840abbe0a-dirty`. OFF selected one direct TMP117. ON selected two channels at the same strapped address. The retained `single.defaults` and `link-only.defaults` are synthetic link inputs. The verifier checked the real transfer and job symbols, source stamp, descriptor, embedded ELF digest, compile inventory and peer inclusion. Both BIN headers have chip ID 18 and minimum revision 301 (v3.1), agreeing with generated sdkconfig. Toolchain was ESP-IDF v5.5.5 and RISC-V GCC 14.2.0. |
| Stage 35 regression links | Ran `build/p36/s2s3/link.ps1` for basic and minimal on S2 and S3, plus `basic esp32s3 -second`. All five linked. `verify_images.py` in the same directory confirmed image identities, target settings, symbols and hashes on the edited source. The original stage 35 acceptance artifacts remain under `build/p35d/`. |

| P4 profile | BIN bytes | ELF SHA-256 | BIN SHA-256 |
| --- | ---: | --- | --- |
| TMP117, direct | 229024 | `aca4cc9cbcbe1a4f4ec33e1850f12c96f8d6a197f3c44d47d0d013cf321c8f58` | `c2647150520a87ee171fe393dd055116f0cfdfffd2fcc35bb0054a065a370bb9` |
| TMP117 and TMP102, mux | 241616 | `7a8eb1ab709dc64a3ab336a1374669f065dcbc81cccaef8f53e6465cbb9d051a` | `359e1a71ae9bf6993c05eb2b4bf7a7ff288cad62a3259eecd6dab41f8befd4a4` |

`p4-build-record` includes the table above, `build/p36/p4-images.json`, both target logs and each target directory's sdkconfig, dependency lock, compile commands, map, ELF and BIN. The wrapper owns the full native check and commit. Phase c reviews the integrated diff and phase d verifies the resulting source revision. Upload and hardware were NOT RUN. Stage 42 can reuse this consumer for independent package qualification. Stage 52 owns the independent firmware audit, stage 38 integrates the CLI, and stage 43 owns deliberate remote CI.

## Phase c review

Two independent read-only reviews examined the diff from `0eb32a5f0035f4d7135ef1e930e79a8840abbe0a` to `bb92cd7487444cfe69e8923118c2b31912d2f8f1`. Its subject and 26 paths match `commit_20261201-153915.json`. The wrapper passed 33/33 tests on the edited parent tree at 16:06:12 Prague, committed it one second later and verified upstream equality at 16:06:18. Receipt `local-checks/20261201-160601-native-64904/receipt.json` identifies that precommit check. Stage 36 awaits a clean-revision acceptance receipt.

### Findings and corrections

- **Mux deadline.** The transport sampled the remaining time before route lookup. The selector then used that old allowance to start a new timer. A 70,001 µs lookup in a 200 ms callback left too little time for a selector write, yet the original code issued it. The regression failed on the physical write count before the fix. The selector now recomputes its grant against the original callback deadline after lookup. A 50 ms lookup leaves 150 ms, which admits a 5 ms SDK timeout. A selector returning at expiry retires both routes, preserves native error detail and leaves the caller's RX buffer untouched. Refusal before dispatch preserves the bus for a later request. [Transport](../../examples/esp_idf/basic/main/IdfTransport.h), [route selector](../../examples/shared_bus/SharedBus.h), [regression](../../test/test_shared_bus.cpp).
- **TMP102 cancellation.** The implementation retained the peer's token, write evidence, sample time and freshness correctly. The tests cancelled only a TMP117. The new optional peer test cancels the real TMP102 driver after its first CONFIG read and after its trigger. It checks zero traffic during cancellation, the terminal result, possible writes and the primary TMP117's later fresh sample. It also checks address and register refusal and retirement across both typed callbacks after a mux error. The portable application and test share the same scripted channels. [Peer regressions](../../test/test_shared_bus_peer.cpp), [standalone test configuration](../testing.md).
- **First bus clear.** In ESP-IDF v5.5.5, `esp_driver_i2c/i2c_master.c:684–707` can clear a busy controller before applying the first handle's SCL timing. Bus initialization at lines 877–890 and `hal/i2c_hal.c:39–50` configures the master without setting a period. Every normal selector and sensor handle requests 100 kHz. Qualification of startup clear pulses on the visible segments remains open alongside the stage 35 hard wall-time and controller-quiescence gates. [Board integration](../board-integration.md#esp32-p4-shared-bus-example).

The lead traced binding through both real drivers and the repeated-START SDK read. TMP117 uses its command table and guarded write path. TMP102 admits reads at 0–3 and writes at 1–3. The route owner disables branches for a root transaction, permits equal strapped addresses only on distinct branches and shares persistent TX/RX storage and retirement across bindings. Each job consumes its own terminal result, and CONFIG/TEMP side effects and conversion evidence originate in its driver. The portable run reproduced 25 °C at tick 164 direct, and separate observations at ticks 184/185 (TMP117 pair) and 184/57 (TMP117/TMP102).

### Checks on the reviewed edits

The firmware stamp was `bb92cd7487444cfe69e8923118c2b31912d2f8f1-dirty`. Host checks used CMake 4.0.1, MinGW GCC 15.1.0 and Release mode. The managed PlatformIO launcher reported Core 6.2.0. All 14 peer source blobs used for the ON builds matched the recorded Git blob IDs at the pinned commit.

| Check | Command and evidence |
| --- | --- |
| Deadline regression and focused suite | `cmake --build build/p36/host --target tmp11x_idf_adapter_test tmp11x_shared_bus_test tmp11x_measurement_jobs_test`, then `ctest --test-dir build/p36/host -C Release -R '^(shared_bus\|idf_adapter\|measurement_jobs)_cpp$' --no-tests=error --output-on-failure`. The original failure is in `build/p36c/red-test.log`. The edits passed 3/3 in `focused-test.log`. |
| Portable consumer and optional peer | Configured `examples/shared_bus` into `build/p36c/host-OFF` and `host-ON` with MinGW Makefiles and the matching `TMP11X_WITH_TMP1X2` setting. ON also used `-DBUILD_TESTING=ON` and the verified `FETCHCONTENT_SOURCE_DIR_TMP1X2` from phase b. Both executables passed. `ctest --test-dir build/p36c/host-ON -R '^shared_bus_peer_cpp$' --no-tests=error --output-on-failure` passed 1/1. Logs are under `build/p36c/`. |
| P4 full links and startup | Ran `build/p36c/idf-profiles/link.ps1` with OFF and ON, plus `idf.py -C examples/esp_idf/p4 -B build/p36c/p4-default -D IDF_TARGET=esp32p4 build` without wiring overrides. `idf-profiles/verify.py` and `verify_boot.py` under `build/p36c/` checked the source stamp, image identity, embedded ELF digest, real job/transfer references and peer inclusion. All three use IDF 5.5.5, RISC-V GCC 14.2.0, chip ID 18 and minimum revision 301. The linked default board has port and pins −1, both addresses zero and both channels −1. Disassembly shows the pin/topology refusal returns before `Hardware::open()`. Default/direct/mux BINs were 229232/229232/241840 bytes. See `boot.log` and `p4-images.json`. |
| S2/S3 adapter regressions | Ran `build/p36c/s2s3/link.ps1` for basic and minimal on S2 and S3 and `basic esp32s3 -second`. All five linked. `verify_images.py` in the same directory passed the source stamps, target/type checks, console and transfer symbols, embedded ELF digests and two-device storage check. The image hashes and commands are retained in that directory. |

Phase d owns the exact-revision receipt and repeatable acceptance checks. Hardware and upload were NOT RUN. Stage 52 retains the independent firmware audit, and stage 43 owns deliberate remote CI.

## Phase d acceptance

**COMPLETE, 2026-12-01.** The stage 36 software acceptance passed on
`1737292465ff634f1e98e1ea3abcdd37d397a59d`. Its parent is
`bb92cd7487444cfe69e8923118c2b31912d2f8f1`. The commit subject and all 14
changed paths match `commit_20261201-161205.json`. The wrapper passed 33
native tests on the edited parent tree at 16:38:57 Prague time
(`local-checks/20261201-163811-native-81008/receipt.json`), committed the
checked files at 16:39:03 and verified equality with `origin/main` at
16:39:16. The clean-source acceptance receipt
`local-checks/20261201-164221-acceptance-59968/receipt.json` passed configure,
build, whitespace and 33/33 native tests on the resulting SHA. The two
independent reviews and their corrections are recorded in [phase c](#phase-c-review).

| Check | Command and result |
| --- | --- |
| Standalone shared-bus consumer | CMake 4.0.1 and MinGW GCC 15.1.0, using `cmake -S examples/shared_bus -B build/p36d/host-<peer> -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_WITH_TMP1X2=<peer>`, then `cmake --build build/p36d/host-<peer> --parallel 4` and `tmp11x_shared_bus_consumer.exe` from each build. Both OFF and ON passed. OFF reported 25 °C at tick 164 direct and 25/−1 °C at ticks 184/185 with routed TMP117s. ON reported 25/−1 °C at ticks 184/57 for TMP117/TMP102. Each sample carried its own freshness evidence. |
| Pinned peer and cancellation | ON also used `-DBUILD_TESTING=ON` and `-DFETCHCONTENT_SOURCE_DIR_TMP1X2=<checkout>/build/p36/deps/TMP1x2`. `git hash-object --no-filters` matched all 14 paths and blob IDs in `build/p36/deps/pin.json` for `0791429f8fce1170e2082f1b011456fc461318b8`. `ctest --test-dir build/p36d/host-ON -C Release -R '^shared_bus_peer_cpp$' --no-tests=error --output-on-failure` passed 1/1, including both cancellation boundaries, address and register refusal and retirement across both bindings. |
| Three ESP32-P4 full links | Ran `build/p36d/idf-profiles/link.ps1 OFF` and `ON`, then `idf.py --ccache -C examples/esp_idf/p4 -B build/p36d/p4-default -D IDF_TARGET=esp32p4 build` without wiring overrides. All three links passed with ESP-IDF v5.5.5 and RISC-V GCC 14.2.0. The two configured profiles used synthetic wiring inputs. `idf-profiles/verify.py` and `verify_boot.py` checked image target, embedded ELF digest, clean source stamp, real job/transfer references and peer inclusion. The default profile's disassembly and board data show the startup guard returns before the bus opens. All three images identify chip ID 18 and minimum revision 301 (v3.1). |
| Five ESP32-S2/S3 regression links | Ran `build/p36d/s2s3/link.ps1` for basic and minimal on S2 and S3 and `basic esp32s3 -second`. `s2s3/verify_images.py` passed all five image identities, source stamps, embedded ELF digests, native compile inventories, applicable console and transfer symbols, and doubled sensor storage in the two-address build. |
| Repository checks | `python scripts/check_promptset.py` passed all 55 stages. `python scripts/check_references.py` verified all 14 pinned PDFs. `git diff --check` passed. The managed `scripts/pio.cmd --version` reported Core 6.2.0. |

All three image verifiers took the clean SHA above. The full command and
output logs, maps, ELF/BIN pairs, sdkconfig and dependency locks are retained
under `build/p36d/`. `p4-images.json`, `boot.log` and `s2s3/images.json`
record image verification.

| Firmware profile | BIN bytes | ELF SHA-256 | BIN SHA-256 |
| --- | ---: | --- | --- |
| P4 default | 229232 | `ad4ddebdb1618a3ba24b02d9ce85be493635459d2a3782ba7774661421dcc747` | `66402d6cbaf13c899b586145e5fb243a9ab2b6f343bbf1b2d2a5aa762911f1e7` |
| P4 direct TMP117 | 229232 | `d5cf835c738cff1cbb2be8fe1305591dfe1fcdb910d763f5e09614e7b3df4d0a` | `b4d3f08f62238d4c4885e52db2eaa86179493687602f409cbfdb08f99cc42993` |
| P4 routed TMP117/TMP102 | 241840 | `428c723c92037db75fbe093dfc8b779d9840e99d42635b52f27c2afb89bdb39f` | `4d58bcd6b737e299cb2820765c0626c4b39e99eec7ae32097cef1d8c5d1e73e8` |
| S2 basic | 195680 | `0ed2048f5a249854474293ec598c0e51b23923dabb259f12158b13db4a3bcc2a` | `c5409cdfd5ce1abd5fa58b81b8faa7f1f6e5f4bdb0e9d5a50013e489c4e737d8` |
| S2 minimal | 131824 | `809585f16ff70def62ad1ce0b1061bd76203684db2539aac62e8ffee570f57f8` | `623420b53f764e0e2d57aa95e105eee7727e0de270c42d7f5cfd4da4a070812a` |
| S3 basic | 232960 | `ff66b2b488453c2f353a3becf2ad12fe89f53cc6fb7f3e853b6e6ed9bd783c22` | `4c2fd30079d1f2b5d9d42f4ba380e4ff1128031be29ffec3c480f8434d305266` |
| S3 basic, two addresses | 233712 | `6028c0c80aef6c3b2afda4ab79f1b31cab58199877865e9bae15e60fecb3dbb7` | `9e9e0b6417a2d1a81331abb293ce11333dde9813f0d10c86b432f13cf6126586` |
| S3 minimal | 161360 | `8cb8cb1ef9a1f7fa6e2471cf0fd0f45616b801f491bfc5dea2f771835171bbcc` | `bf88b7ee5ecef5f9b15dfcee58134a9390121d7c69e6c2c2e61307d475545ee9` |

`p4-consumer-source` is the [portable consumer and routes](../../examples/shared_bus)
with the [native P4 application](../../examples/esp_idf/p4).
`p4-build-record` is the exact-revision link and image evidence above.
Stage 52 owns the independent firmware audit. Stage 42 can reuse the portable
consumer for package qualification. Stage 43 owns deliberate remote CI.

Hardware and upload were **NOT RUN**. The first busy-bus clear waveform,
including its SCL frequency and margins across visible segments, still needs a
fixture trace. Stage 35 separately retains **BLOCKED** hard callback wall time
and terminal controller quiescence. The normal P4 profiles request 100 kHz on
every handle. Physical silicon revision, electrical behavior and thermal
qualification remain open.
