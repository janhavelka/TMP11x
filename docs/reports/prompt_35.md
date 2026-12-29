# Prompt 35 — Native ESP-IDF examples and adapter

**Current status — PARTIAL.** The [linked examples](#phase-d-acceptance)
and [SDK analysis](#target-check) leave hard callback latency and controller
quiescence after faults open. Use the [current ESP-IDF guide](../board-integration.md#native-esp-idf-observation-example)
for build commands. Paths and versions below belong to their dated checkpoints.

## Phase a — Brief and baseline, 2026-12-01

Both ESP32-S2 and ESP32-S3 have a local v5.5.5 toolchain. Phase b can implement and link an observation app and a minimal component consumer. The SDK's synchronous path still needs a finite elapsed-time bound and proof that interrupt-driven receive work has finished on every return. A link or a host test alone cannot close either gate. [Stage requirements](../prompts/deferred/35_idf-examples.md).

**Entry revision.** `main` and `origin/main` resolve to `26c3c91ef95d97fc890c265c349b5d16cd48a127`. The diff from parent `7952d5c1d595e3f97922847dd26e5101b9761438` matches the subject and three paths in `commit_20261201-132704.json` (progress, report index and prompt 34 report). The wrapper recorded the commit at 13:34:01 and upstream equality at 13:34:07 Prague time. Its earlier `local-checks/20261201-132704-acceptance-88140/receipt.json` covered the parent, including native configure/build and 31/31 tests. The four linked images on that parent are Arduino images. The tracked tree was clean at intake. The existing untracked `.claude/settings.local.json` belongs to the owner.

### Verified inputs

| Input | Evidence available at entry |
| --- | --- |
| `tooling-plan` | [Toolchain plan](../toolchain-and-package-plan.md) identifies the side-by-side installation and SDK hazards. The launcher, compiler, sources and target records were inspected again below. |
| `board-guide` | [Board integration](../board-integration.md) covers all six BOM selections, ADD0, exact-part conditions, interface timing, ALERT, decoupling and thermal layout. Register framing and address tables were checked in SBOS740A pp. 6, 20–22, SNOSD82D pp. 7, 20–22 and SNIS236 pp. 8, 23–25. [Pinned references](../reference/manifest.json). |
| `version-tools` | [Package manifest](../../library.json), [generator](../../scripts/generate_version.py), [checked header](../../include/TMP11x/Version.h) and [sync check](../../tools/check_version_sync.py) agree on 0.1.0. Firmware and boot identities have separate owners. |
| `sync-api` | [Callback signatures](../../include/TMP11x/Config.h), [bind](../../src/TMP11x.cpp), [diagnostic reads](../../src/Diagnostics.cpp) and [consumer tests](../../test/test_sync_api.cpp) support observation without managed initialization. Stage 27 accepted `f526449a`. |
| `measurement-jobs` | [Owner-driven jobs](../../src/Operations.cpp), [acquisition engine](../../src/Acquisition.cpp) and [interleaving tests](../../test/test_measurement_jobs.cpp) cover the managed path if selected later. Stage 30 accepted `1ac7f36a`. |
| `native-qualification` | [Stage 33 acceptance](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_33.md#phase-d-acceptance) at `b37db674` covers independent headers, 30 Release and UBSan trap tests, and the [tests-off source consumer](../../examples/native_consumer/CMakeLists.txt). The retained `build/p33d/ubsan-tests.log` confirms 30/30. |
| `audit-28-33` | [Audit 51](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_51.md#phase-d-acceptance) accepted `411a99ca`, including TEMP deadline and foreign-pointer corrections. Both reviews are recorded. The export, consumer executables and 30/30 trap test log remain under `build/p51d*`. |

### Installed targets and source provenance

`C:/esp/idf.cmd 5.5.5 --version` activated Python 3.12.10 and reported **ESP-IDF v5.5.5-dirty**. The SDK root is `C:/esp/v5.5.5/esp-idf`, tag `v5.5.5`, commit `b774170ff46c393eeb5e495ea37936038d3f4f4f`. Of the 42 top-level tracked paths reported modified (including clock, timer, UART, Xtensa port and SoC headers), all 42 matched their HEAD blobs after CRLF normalization. That comparison excludes untracked files and submodule contents. Keep the actual SDK identity in link records. The installed I2C master C file and public header also matched Git blobs `d8a782277c4e765ae0de6c6d5fac4d5ded24f6f5` and `3c49e3a7c5cae7e9b756bbd2f7e8c6c56780abbb` after normalization.

`C:/esp/v5.5.5/tools/idf-env.json` lists both targets. Under that tools root the compiler is `tools/xtensa-esp-elf/esp-14.2.0_20260121/xtensa-esp-elf/bin/xtensa-esp-elf-g++.exe` (GCC 14.2.0). CMake 3.30.2 and Ninja 1.12.1 are installed there. Separately, `scripts/pio.cmd --version` selected `C:/pio/penv/Scripts/pio.exe`, Core 6.2.0. Its `C:/pio/packages/framework-espidf/package.json` reports 3.50505. The link plan below uses the versioned native IDF launcher.

| IDF target | Verified peer configuration and selected example profile |
| --- | --- |
| `esp32s2` | Saola-1, one core, native ROM USB CDC. Default I2C source is APB. At 80 MHz the 10-bit setup field holds `floor(80000000 / (2 * SCL))`. The lower request boundary for this field is 39,063 Hz. At 39,062 Hz the result is 1024. |
| `esp32s3` | DevKitC-1, two cores, USB Serial/JTAG. Default source is XTAL. Its low-level driver divides the source before computing the half-cycle. Check representability separately, including the 1 kHz case. |

The local TMP1x2 generated `examples/esp_idf/basic/sdkconfig.{esp32s2,esp32s3}` files identify IDF 5.5.5, 1000 Hz, `CONFIG_FREERTOS_SMP=n` and the respective console/core counts. These files describe the peer. Capture TMP11x's own generated configuration for each image. Select 100 kHz initially and validate the *actual* clock against the sensor's 1–400 kHz range, target register widths and source tolerance. SDK paths are `components/hal/{esp32s2,esp32s3}/include/hal/i2c_ll.h` (S2 lines 87–130, S3 lines 93–121 and 180–205), `components/soc/<target>/include/soc/clk_tree_defs.h` and `components/soc/<target>/register/soc/i2c_struct.h`.

Both read-only sibling checkouts had clean status. TMP1x2 at `0791429f8fce1170e2082f1b011456fc461318b8` supplies the project and component pattern in `examples/esp_idf/basic/{CMakeLists.txt,main/CMakeLists.txt,platformio.ini,sdkconfig.defaults*}`. Its `main/main.cpp` lines 42–84 and 101–184 show handle lookup, combined transfers, console hooks and bus setup. OPT4001 at `f17d4944640145773d3331e155a5bc728fcc4c66` uses a per-device context in `examples/esp_idf/basic/main/Opt4001IdfI2cTransport.cpp`. Retain the single-owner pattern and native error detail. Exclude general-call, alert-response, discovery, invisible counter resets and the peers' simple timeout casts/clamps. Both licenses are MIT. Preserve the THYMOS/Jan Havelka notices if adapting source.

### Timing and terminal cleanup

Line references here are relative to the SDK root. The public contract in `components/esp_driver_i2c/include/driver/i2c_master.h:153–208` takes a signed millisecond timeout. In `components/esp_driver_i2c/i2c_master.c:1125–1133` a nonzero **bus** transaction queue depth selects async mode. Set it to zero for all participating devices and leave transfer callbacks unregistered. Lines 1274–1340 construct START/write/STOP and START/pointer/repeated START/read-ACK/read-NACK/STOP. For two bytes the master ACKs the MSB and NACKs the LSB. Keep ACK checking enabled. A single combined SDK call exposes one result with no byte count or NACK phase. Preserve `esp_err_t` in the typed status. Lines 725–732 collapse several non-DONE conditions to `ESP_ERR_INVALID_STATE`.

| Synchronous path in `i2c_master.c` | Contribution to budget or lifetime |
| --- | --- |
| 1007–1038, 679–718 | One timed bus semaphore before copying descriptors. The copy contains buffer pointers. A previously busy or timed-out bus can trigger one pre-transfer reset with hardware clear. PM, clock setup and spinlock time need accounting. |
| 181–259, 287–375, 425–531, 533–589 | The command loop reuses the timeout. With a seven-bit address, single three-byte write or one-byte pointer/two-byte read, both 32-byte FIFOs fit the frame. Budget up to three or six command semaphore takes respectively, then one event queue wait. Restrict this count to those frame shapes. |
| 51, 89–106, 117–153, 553–560, 592–613 | On hardware timeout the command loop can clear and return. A NACK can instead poll BUSY with strict `> t` and then clear. These two error clears are alternatives. Either may follow a pre-transfer clear. Both targets set `SOC_I2C_SUPPORT_HW_CLR_BUS` in `components/soc/<target>/include/soc/soc_caps.h`. The generic loop has a 50 ms setting independent of the transfer timeout. On S2/S3 the completion test returns false immediately. See the [target check](#target-check). Final reset at line 1036 requests **no** clear. Account for the effect of SDK bus clear on every participant. |
| 296, 725–737, 743–815, 1034–1038 | The receive ISR accesses the copied data pointers. It queues the event before its receive handler drains the FIFO. The caller masks event interrupts after the synchronous send and resets hardware on error. Test and account for a pending/already-running ISR, failed read followed by a write/read, and dual-core placement. Merely returning from an SDK call or observing a late return does not prove buffer lifetime. |

Use the selected `components/freertos/FreeRTOS-Kernel/include/freertos/projdefs.h:46`. The Xtensa `portable/xtensa/include/freertos/portmacro.h:93–100` and `components/freertos/config/include/freertos/FreeRTOSConfig.h:92–95` select 32-bit ticks. Its multiply happens before division. The alternate `FreeRTOS-Kernel-SMP/include/freertos/projdefs.h:46` multiplies in 64 bits. Verify generated settings and any macro override in each final build. At 1000 Hz the safe SDK argument cap is **4,294,967 ms**. Clip in wider arithmetic against the remaining grant, signed-int maximum and conversion cap before casting. Never send zero or `-1` on exhaustion.

### Target check

The pinned [master driver](https://github.com/espressif/esp-idf/blob/b774170ff46c393eeb5e495ea37936038d3f4f4f/components/esp_driver_i2c/i2c_master.c#L89-L106)
starts a hardware clear. Its loop runs only while `i2c_ll_master_is_bus_clear_done`
returns true. Both [S2](https://github.com/espressif/esp-idf/blob/b774170ff46c393eeb5e495ea37936038d3f4f4f/components/hal/esp32s2/include/hal/i2c_ll.h)
and [S3](https://github.com/espressif/esp-idf/blob/b774170ff46c393eeb5e495ea37936038d3f4f4f/components/hal/esp32s3/include/hal/i2c_ll.h)
return constant false. The 51 ticks per clear below are conservative
admission reserves. They establish neither elapsed time nor the last
pulse or STOP. The NACK busy wait is separate. [P4](https://github.com/espressif/esp-idf/blob/b774170ff46c393eeb5e495ea37936038d3f4f4f/components/hal/esp32p4/include/hal/i2c_ll.h)
reads a register bit and requires its own qualification.

For `P = 1000 / configTICK_RATE_HZ` ms and actual truncated `t = pdMS_TO_TICKS(sdkTimeoutMs)`, require `t >= 2`, `(t - 1) * P >= Ttransfer` and `t * P <= remainingMs`. Base `Ttransfer` on 36 write or 45 read clocks at the bounded maximum period plus START/repeated START/STOP, controller and IRQ-service allowances. For the listed frames a conservative wait envelope is one bus lock + three/six commands + one event, each at most `t * P` before scheduling delay, plus `(t + 1) * P` for NACK and up to two clears at `(pdMS_TO_TICKS(50) + 1) * P` each. At 1000 Hz this gives **6t + 103 ms for write, 9t + 103 ms for read**, before setup, recovery overhead, scheduling and terminal cleanup. The default 50-ms binding cap cannot admit this worst path.

Phase b must select and publish numerical clock/service assumptions and setup, recovery, scheduling and cleanup reserves, with their sources and applicability. Apply the full bound before routing, remeasure using monotonic time after actual lock/route work, and admit sensor I2C only if it still fits. Establish interrupt affinity, task/ISR scheduling, error logging and post-failure quiescence. Use adapter-owned staging if needed to isolate borrowed buffers, including their safe reuse after a fault. **Hard deadline and terminal cleanup qualification are open.** Report either gate BLOCKED if its assumptions cannot be established.

### Implementation and verification brief

- **Ownership.** Add `examples/esp_idf/basic/` as a native IDF CMake project and `examples/esp_idf/minimal/` as a separate app linking a real public TMP11x symbol. Reuse root `CMakeLists.txt:3–27` for component registration. Keep IDF driver, console and timer dependencies in the app. One owner creates the bus and only the configured seven-bit device handles. Exercise a second declared device on the same bus. Serialize routing and access, release ownership between scheduled observations, and keep GPIO, pin selection and explicit bus recovery in the app.
- **Observation.** Start counters and boot identity before any bus access. Use bus-silent `bind`, check identity explicitly, then schedule bounded diagnostic observations from the owner with `esp_timer_get_time()`. Preserve CONFIG/TEMP read effects and freshness uncertainty. Show zero sensor data writes through startup and observation, including mismatch and failed reads. Record pointer and read attempts at combined dispatch, sensor data writes and mux attempts separately, including failures and health-neutral traffic. Snapshot without I2C, with session and saturation/continuity status. Keep input/GPIO callbacks out of the driver. Implement bounded byte hooks that report actual progress under console backpressure.
- **Board and identity.** Extend the [board guide](../board-integration.md) for native IDF using the package/grade supply, temperature and accuracy tables. Cover ADD0 to GND/V+/SDA/SCL (0x48–0x4B), external pullups, 100 nF at the sensor, open-drain ALERT including active-high configuration, thermal coupling and assembly strain. Document the sensor's 20–40 ms held-line/no-clock timeout separately from the controller and software budgets. Capture the application source/dirty state, target, SDK, image identity and per-boot session without sensor reads.
- **Focused cases.** Register `idf_adapter_cpp` in the existing host CTest suite. Test 0/1/2 ticks, adverse tick phase, 4,294,967/4,294,968 ms at the conversion seam, signed-int clipping, clock-field and slow-SCL edges, two clears, and budgets just below/at the calculated total. Verify pre-route refusal, lock/route exhaustion with separate mux count, late error, post-failure buffer lifetime, following transfer, exact typed error/detail and no invented short count. Trace two addresses, sensor-write-free observation, passive counters, saturation and bounded byte input/output. Test the safe conversion cap without sending a sensor transaction.

After implementation use the wrapper's MinGW Release build for the focused host tests. Link both apps from fresh per-target build directories. Run from the repository root in PowerShell.

```powershell
ctest --test-dir build/agent-loop/local-verification/host -C Release -R '^(idf_adapter|register_transport|diagnostics|measurement_jobs)_cpp$' --no-tests=error --output-on-failure
foreach ($app in 'basic','minimal') {
    foreach ($chip in 'esp32s2','esp32s3') {
        $out = Join-Path $PWD "build/p35/$app-$chip"
        & C:/esp/idf.cmd 5.5.5 -C "examples/esp_idf/$app" -B $out -D "SDKCONFIG=$out/sdkconfig" -D "IDF_TARGET=$chip" build
        if ($LASTEXITCODE -ne 0) { throw "Link failed for $app on $chip" }
    }
}
```

For `idf-adapter-source`, inspect the final diff, bound calculations, console backpressure, transfer traces and IDF-only build graph. For `idf-build-record`, retain all four link logs, generated sdkconfigs, target/tool identities, link maps, ELF/BIN hashes and source stamps. Verify the app descriptor/ELF digest and a real core symbol in each consumer. Check the example with the second device enabled. Phase d needs a wrapper receipt for the exact final source revision plus target links on that revision. Stage 36 consumes this native source for P4. Stage 37 owns parsing, stage 38 attaches the CLI and relinks, and stage 52 owns the independent firmware audit. Stage 40 requires a current CLI image and the original scoped fixture grant. Stage 43 owns deliberate remote CI.

**Phase-a evidence.** The SDK and managed PlatformIO version probes succeeded. Python 3.12.10 verified the 14 pinned PDF hashes, promptset (55 stages) and version synchronization. No TMP11x IDF images or fixture results exist at this checkpoint. The next phase is implementation.

## Phase b implementation

**PARTIAL, 2026-12-01.** The native observation app and minimal component consumer linked for ESP32-S2 and ESP32-S3. An additional S3 image linked with two TMP117 instances. The four focused host suites passed. Hard callback wall time and complete controller quiescence on failure remain **BLOCKED**. Phase c owns review of the checked source revision.

The one-file request `commit_20261201-134204.json` matches the diff, parent and subject of `42789782be21b0aba5789a3e344074f8c7f66d1f`. The wrapper recorded upstream equality at 13:54:10 Prague. All images below identify this SHA with `-dirty` because they include the phase-b source edits.

### Source and timing decisions

The [observation app](../../examples/esp_idf/basic/main/main.cpp) creates the session and counters before bus setup. It registers one master bus and handles only for populated addresses. `app_main` serializes all access. The [fixed observation](../../examples/esp_idf/basic/main/Observation.h) starts with a bus-silent bind and progresses one word per turn. Identity failure stops that sensor before CONFIG/TEMP. The output retains successful words, read-clear masks and an explicit unknown freshness for stored TEMP. [USB hooks](../../examples/esp_idf/basic/main/Console.h) accept at most 64 bytes per call. The S2 path checks the ROM CDC endpoint and the S3 ring-buffer calls use zero wait. The [minimal consumer](../../examples/esp_idf/minimal/main/main.cpp) resolves the core version symbol without creating a bus. Together these implement `idf-adapter-source`. SDK dependencies reside in the example projects.

The [adapter](../../examples/esp_idf/basic/main/IdfTransport.h) uses microsecond elapsed time and floors the remaining grant before each admission check. The SDK argument is positive, signed-int representable, and capped at 4,294,967 ms for the selected 32-bit multiplication. Both target builds check the SDK macro at the cap and one above it. At 1000 Hz the configured worst path is **118 + 6t ms for a write** and **118 + 9t ms for a combined read**. This reserves 51 ticks for each of two possible clears and one extra NACK tick. The additional 15 ms consists of 2 ms for controller setup, 3 ms for FSM reset/recovery overhead, 8 ms for cumulative scheduling and logging, and 2 ms for staging, quantization and return. Device allocation/registration is outside the callback.

The transfer window uses `ceil(1,250,000 / SCL_Hz)` µs per clock period, 36 write or 45 read clocks, one full period per START/repeated START/STOP, 100 µs controller service and 200 µs interrupt service. These are explicit example allowances. At 1 kHz on S3 the read's 60,300 µs requires 62 ticks under adverse phase and a 676 ms caller budget. At 400 kHz a read requires at least two ticks and 136 ms total. The example grants 1000 ms. Direct handle lookup produces zero mux traffic. A synthetic routed selection in the host suite consumes its own time and records its mux attempt even if the remaining sensor budget is insufficient.

**Buffer lifetime.** CPU 0 creates and uses the bus. The native driver installs its ISR at `i2c_master.c:1158`. The interrupt allocator selects the calling CPU at `components/esp_hw_support/intr_alloc.c:580,714`. Both observation profiles confirm affinity 0. A completed ISR therefore finishes its FIFO drain before the owner can resume on that CPU. The SDK receives only private, boot-lifetime TX/RX storage. A failed or late dispatched register transfer retires the whole bus for that session and preserves the caller's output. Later calls through either handle are refused before route selection or buffer reuse. The host test writes into the SDK receive buffer after a failed return to check isolation. Masking and FSM reset are evidenced in source. A finite bound for all interrupt delays, error output, preemption, clear/reset and terminal controller return has not been established. The retired-buffer rule protects caller memory while these backend qualification gates remain open.

### Focused checks and target links

The MinGW Release directory `build/p35b-host` ran `idf_adapter_cpp`, `register_transport_cpp`, `diagnostics_cpp` and `measurement_jobs_cpp` (4/4 PASS). The new [test source](../../test/test_idf_adapter.cpp) exercises `timeoutBoundaries`, `dispatchAndBudget`, `failureLifetime`, `fixedObservation` and `consolePackets`. Tests include sub-millisecond clipping before and after route work, the tick cap and slow-clock boundaries, failure and late-return details, private staging after a fault, the following transfer, two-device frame order, passive health, saturation and USB backpressure. The wrapper owns the full registered host suite.

```powershell
cmake -S . -B build/p35b-host -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DTMP11X_BUILD_TESTS=ON
cmake --build build/p35b-host --target tmp11x_idf_adapter_test tmp11x_register_transport_test tmp11x_diagnostics_test tmp11x_measurement_jobs_test --parallel 4
ctest --test-dir build/p35b-host -C Release -R '^(idf_adapter|register_transport|diagnostics|measurement_jobs)_cpp$' --no-tests=error --output-on-failure
```

For `idf-build-record`, the retained `build/p35/link.ps1` activated `C:/esp/activate.ps1 5.5.5` and used the selected environment's Python to run `$env:IDF_PATH/tools/idf.py --ccache -C examples/esp_idf/<app> -B <out> -D SDKCONFIG=<out>/sdkconfig -D IDF_TARGET=<chip> build`. Basic also sets `-D TMP11X_SECOND_SENSOR=0` or `1`. The component manager was disabled, compiler cache was under `build/p35/ccache` and each build used four jobs. The three basic images were relinked after the last callback-entry and formatting changes. The compiler was Espressif Xtensa GCC 14.2.0 (20260121). SDK checkout/tag provenance is recorded in phase a. Each image embeds the IDF descriptor version `v5.5.5`.

| App / target | BIN bytes | ELF SHA-256 | BIN SHA-256 |
| --- | ---: | --- | --- |
| basic / S2 | 184656 | `7cee4fe751a62c1f6b46c074c441de1b32c43ea6dacf64672f88980fdf41062b` | `d4c0a03218f342bd01324b0f0b4ab602bffeb15aa959c7791d965e0ae2dcd47b` |
| basic / S3 | 221808 | `fea90af8326967a487ccdee73aa67f93770aa471e19e10dbfd5adb198ece1da2` | `97ce0deda7f6beb61f90c16809823b30283f925cf27fab0bea1bb8f596c177e4` |
| basic / S3, two devices | 222544 | `e1d316a6e52df0820567fb7b3fc3e2ba67103317893605482d31a6e0128e5863` | `5efd6c0921d5e13a43608b4dcd61eb4fd37bb1e568aac994da31d0f4737025c1` |
| minimal / S2 | 131824 | `4071ba334605a8f3fbf0297d8f5469bbd014b83e23fe8e1de6b395705ba1e955` | `ea162b9ef3045d5a12558f17a414faec98fae4090c8de3e0653d19d68c15ef48` |
| minimal / S3 | 161360 | `9b0330b4fc3a2db80c2eed3a8a96412dce7600d47abf289a73dc83621eb9cccb` | `4781a7d58d0862d9b8089cb7091ee276554a381dcd4954f5b5e2ec79f57fff5f` |

`python build/p35/verify_images.py` checked chip ID 2/9, the source stamp and application descriptor including the ELF digest at offset 0xB0. The five link maps and ELF symbol tables resolve `app_main` and `TMP11x::version()`. The basic ELFs also resolve `i2c_master_transmit_receive`. The S3 sensor array grows from 704 to 1,408 bytes when the second address is enabled. Compile inventories contain no Arduino sources. The observation images select 1000 Hz, default kernel and native USB. The two minimal consumers use the SDK default 100 Hz and have no adapter. Logs, maps, generated configs, ELF/BIN pairs, verifier and `images.json` are under `build/p35/`.

Python 3.12.10 passed promptset, reference hashes (14 PDFs), six-model ledger, its 31 regressions and version sync. Phase c should review the final diff, buffer retirement, timing assumptions and clean-revision target identity. Phase d owns wrapper acceptance and fresh exact-revision links. No upload or physical check ran. Stage 38 owns CLI integration and stage 43 owns deliberate remote CI.

## Phase c review

**PARTIAL, 2026-12-01.** The 23 paths and subject in `commit_20261201-135412.json` match the full diff from `42789782be21b0aba5789a3e344074f8c7f66d1f` to `c84292c531bfffa8806befca4d739a6a56ec5cad`. The wrapper passed 32/32 tests on the edited parent tree at 14:14:35 Prague and recorded upstream equality for the child at 14:14:40. The receipt is `local-checks/20261201-141428-native-58844/receipt.json`. Phase d owns exact-revision acceptance. Stage 52 owns the independent firmware audit.

### Findings and corrections

- **S2 startup.** The phase-b link map contains `esp_usb_console_is_installed` but omits `esp_usb_console_init`. The former reads a flag initialized by the latter. With the restricted component list the app could exit before its first observation on every boot. The basic component now requires VFS and its console registration. On S2 the SDK startup hook calls `esp_vfs_console_register`, which initializes ROM CDC before `app_main`. The profile requires VFS I/O at compile time. On S3, standard output now shares the installed USB Serial/JTAG driver's TX ring with the application. This also resolves the missing `esp_vfs.h` exposed by the first S3 rebuild. SDK sources are `components/esp_vfs_console/vfs_console.c:240–276` and `components/esp_driver_usb_serial_jtag/src/usb_serial_jtag_vfs.c`.
- **USB backpressure.** S2 ROM `cdc_acm_irq_tx_ready` reads and clears an event. IDF's USB ISR consumes it even without an application select listener. In addition, `esp_usb_console_flush_internal(0)` can discard staged bytes when the FIFO accepts zero. The S2 hook now queries the actual bulk-IN FIFO and writes at most one packet. A single-core critical section keeps the space check and copy together. The returned byte count advances the owner's cursor. The pinned ROM ELF's `cdc_acm_fifo_fill` uses endpoint `0x84` at `cdc_acm_ep_data + 20`. Its `usb_dc_ep_write_would_block` and `usb_dc_ep_write` check the same FIFO count. Inspected with the installed Xtensa objdump against `esp32s2_rev0_rom.elf` SHA-256 `cabae5c901fe816aea5e74fbb621ad6479ad1b399d6e7212295191559654572d`. IDF source is `components/esp_system/port/usb_console.c:212–223,354–424,471–477`. USB behavior on an attached host remains unmeasured.
- **Route error timing.** The old post-route millisecond floor classified a failed route with 1 µs left as expired and discarded native error detail at expiry. The adapter now compares elapsed microseconds before flooring the remaining sensor grant. At a 136 ms deadline the test returns `I2C_ERROR` at 135,999 µs and `I2C_TIMEOUT` at 136,000 µs. Both preserve detail 259, count the mux attempt and emit zero sensor frames. Recovery from a route refusal still permits the next valid direct transfer. [Adapter](../../examples/esp_idf/basic/main/IdfTransport.h), [regression](../../test/test_idf_adapter.cpp).
- **Synchronous error output.** A clear or transfer fault can invoke multiple `ESP_LOGE` calls from `i2c_master.c:99,159,548,557,600`. The S2 ROM FIFO wrapper contains a 100,000 µs retry allowance. The S3 VFS console uses a 50 ms TX allowance. Either exceeds the configured 8 ms scheduling/logging reserve. The app now sets and checks the `i2c.master` tag level before bus setup. A failed filter check stops setup. The owner prints SDK status and detail after the transaction. This removes that console output from the admitted path. Log filtering, critical sections, interrupt latency and scheduling still lack a proven aggregate bound. [Application](../../examples/esp_idf/basic/main/main.cpp).

### Timing, ownership and observation

The local v5.5.5 SDK is still at `b774170ff46c393eeb5e495ea37936038d3f4f4f`. Both sibling source revisions match phase a. A sweep of each admitted integer SCL request through the pinned LL divider equations checked 360,938 S2 settings with an 80 MHz APB and 399,001 S3 settings with a 40 MHz XTAL. S2's setup field fits from 39,063 Hz. At the S3 1 kHz boundary the divisor is 40, half-cycle 500 and wait-high field 125. The programmed nominal rates fit the sensor range. Actual SCL, pullups, clock tolerance and the assumed 25% period allowance require board evidence.

The three- and six-command transactions fit both 32-byte FIFOs. A combined read sends an explicit pointer, repeated START, ACK on byte one, NACK on byte two and STOP. The reviewed command loop, one bus lock, event wait and strict-`>` NACK poll support the conservative six/nine variable waits. Admission reserves 51 ticks apiece for a pre-transfer clear and a possible error clear. The final FSM reset requests no clear. The selected 32-bit conversion, two-tick floor, adverse tick phase and cap of 4,294,967 ms preserve the configured admission formulas of `118 + 6t` and `118 + 9t` ms. The 2/3/8/2 ms setup/recovery/scheduling/return reserves and the 100/200 µs controller/IRQ allowances are example assumptions. A hard callback wall time remains **BLOCKED**.

The owner creates the bus and IRQ on CPU 0. For a successful combined read the same-core ISR drains the SDK buffer before the owner can resume. A register transfer error or late return retires both handles and leaves the caller's bytes unchanged. The later [alert-response exception](../board-integration.md#optional-bus-frames) has a narrower retirement rule. The host suite exercises delayed writes into private boot-lifetime storage and refuses subsequent traffic at either address. A mask and FSM reset after failure do not establish terminal controller quiescence. That gate remains **BLOCKED**. Bus-silent binding, identity mismatch, partial observation, read-clear flags, unknown TEMP freshness, startup attempts and passive health agree with the phase-b traces. The boot session, firmware source, ELF digest and library version have separate origins.

### Phase-c checks

The following checks passed on the edited tree based on `c84292c`. The IDF component manager used its normal local dependency resolution. Each build directory contains its generated `sdkconfig`, dependency lock, compile inventory, map, ELF and BIN. No explicit `SDKCONFIG` override was supplied. The retained `build/p35c/link.ps1` activates IDF v5.5.5 and invokes its Python with `tools/idf.py --ccache -C examples/esp_idf/<app> -B <out> -D IDF_TARGET=<chip> build`. Basic also sets `TMP11X_SECOND_SENSOR`. The installed Xtensa compiler is GCC 14.2.0. The portable core and minimal consumer gained no console dependencies.

```powershell
cmake --build build/p35b-host --target tmp11x_idf_adapter_test --parallel 4
ctest --test-dir build/p35b-host -C Release -R '^(idf_adapter|register_transport|diagnostics|measurement_jobs)_cpp$' --no-tests=error --output-on-failure
foreach ($app in 'basic','minimal') {
    foreach ($chip in 'esp32s2','esp32s3') {
        & ./build/p35c/link.ps1 $app $chip
        if ($LASTEXITCODE) { throw "Link failed for $app on $chip" }
    }
}
& ./build/p35c/link.ps1 basic esp32s3 -second
python build/p35c/verify_images.py c84292c531bfffa8806befca4d739a6a56ec5cad-dirty
python build/p35c/clock_fields.py
python scripts/check_references.py
python scripts/check_promptset.py
git diff --check
```

Four focused Release tests passed. The verifier checked the five image descriptors against their ELF digests, source stamps, chip IDs, library symbols and native-only compile inventories. It confirmed the VFS startup hook in each basic ELF, the CDC initializer and direct FIFO calls on S2, the shared VFS driver on S3, the filtered logging calls, CPU affinity, tick rate and doubled sensor storage in the two-device image. All 14 pinned PDF hashes and the 55-stage promptset check passed. The wrapper owns the full native suite on these edits and the acceptance receipt for their resulting commit.

| App / target | BIN bytes | Firmware BIN SHA-256 |
| --- | ---: | --- |
| Basic / S2 | 195328 | `a0f62e568d972ea3d482196587f1cc1ce30ddfb0dfa0fbc8d71aceb94fed8823` |
| Basic / S3 | 232608 | `5405d7b0374c7e7372c2c92512e3d2e6904479cbc2131372cd92b91c48a2a6d4` |
| Basic / S3, two devices | 233344 | `938094df01ffe957d3a6458d6768ee84ce1c5e8bcf5151b4a055bda7e97c3bdd` |
| Minimal / S2 | 131824 | `1621fa8a614faca80e869175b87e40df84847e24f57fc6c819bdae451fd2838f` |
| Minimal / S3 | 161360 | `6e0994ebc9344d375a1441473f9bb37ea55fa201fc1db8568d0fe34a9a07cb41` |

Full ELF hashes and build settings are in `build/p35c/images.json`. These pre-CLI builds carry the edited-tree stamp. No firmware upload or hardware test ran. Stage 38 owns CLI integration and stage 43 owns deliberate remote CI.

## Phase d acceptance

**PARTIAL, 2026-12-01.** Native acceptance and all five ESP-IDF links passed at
`f0b5cc8b656cb1e0509e8f6fa16987fdaddf51b6`. Hard callback wall time and complete
controller quiescence after a fault remain **BLOCKED**.

The subject and eight paths in `commit_20261201-142703.json` match the diff
from `c84292c531bfffa8806befca4d739a6a56ec5cad`. The wrapper recorded the commit
at 14:51:45 and `main` matching `origin/main` at 14:51:50 Prague time. Both refs
still matched at acceptance. The clean-source wrapper receipt
`local-checks/20261201-145705-acceptance-80844/receipt.json` names the same SHA
and records PASS for Git whitespace, MinGW Release configure/build and all
32 CTest entries, including `idf_adapter_cpp`. No source corrections were needed.

The phase-c helper and verifier were copied into `build/p35d/` with fresh build,
log and cache paths. Native ESP-IDF v5.5.5 at
`b774170ff46c393eeb5e495ea37936038d3f4f4f` used the normal component manager
and Xtensa GCC 14.2.0. Both sibling revisions still matched phase a. Each helper
invocation and the image verifier exited zero.

```powershell
foreach ($app in 'basic','minimal') {
    foreach ($chip in 'esp32s2','esp32s3') {
        & ./build/p35d/link.ps1 $app $chip
        if ($LASTEXITCODE) { throw "Link failed for $app on $chip" }
    }
}
& ./build/p35d/link.ps1 basic esp32s3 -second
if ($LASTEXITCODE) { throw 'Two-device S3 link failed' }
python build/p35d/verify_images.py f0b5cc8b656cb1e0509e8f6fa16987fdaddf51b6
```

All five BINs embed the full source SHA without a dirty suffix. The verifier
checked the chip IDs, application descriptors, ELF digests, real core and app
symbols, and native-only compile inventories. It confirmed the basic apps' USB
startup symbols, I2C log filter, pinned CPU affinity, 1000 Hz tick, and growth
from 704 to 1,408 bytes of sensor storage in the S3 two-device image. The minimal
consumers link the component under the SDK's default 100 Hz tick.

| Profile | BIN bytes | ELF SHA-256 | BIN SHA-256 |
| --- | ---: | --- | --- |
| Basic / S2 | 195328 | `c244c3777ee716ee0ecbdd017d8d9d71904295f7dfffe08ad0bb476400fc134e` | `4a3ba3a008176f94104b81a636cacc01a228d9c1fc3605914c7569a6227de6b7` |
| Basic / S3 | 232608 | `48fe6a344b72c5a7f28e67006531100341723449ce54e6631da2f9538eba94d9` | `33eb1670d6322949978159afa4acf5e2de0bbeb923477829189c2a0845c99e74` |
| Basic / S3, two devices | 233344 | `fe05e8e61f37798f6c78f61e20988dac28d9b3e14f263df0c4071f53fb964b58` | `99b1a294a1b944dbf56548b60a4b764c97dd1af3b2a203b68cad8322b782b4bc` |
| Minimal / S2 | 131824 | `d85dc03c04dc1b4126614e4a5ede43bac12c3b6a54d97bd19b89f37e1033c7b5` | `6eef89295bab6e0bb6b9877ed3c3c7082550090056b56fb2c6d6f2da0ddf04bf` |
| Minimal / S3 | 161360 | `fc6a72498f72e0d0f1655d787367c4d37226cd6cad56c82bee99c7cd74568020` | `a002488e47eb4a1fd88afcf403a5a2e37b431ce907b7d45c971e441f83ed8622` |

The `idf-adapter-source` artifact is under [examples/esp_idf](../../examples/esp_idf).
The `idf-build-record` includes `build/p35d/images.json`, `verify_images.log`,
the five target logs and their build directories with maps, generated configs,
project descriptions, dependency locks and ELF/BIN pairs. Phase-b and phase-c
build records remain in `build/p35/` and `build/p35c/`. Python 3.12.10 passed
`scripts/check_promptset.py`, `scripts/check_references.py` (14 pinned PDFs)
and `scripts/generate_version.py check`. `git diff --check` passed for this
evidence update.

For coverage rows F16/F20 and X03/X05, the board guide documents electrical
constraints, source and host evidence cover app-owned routing and the absence
of ARA traffic, and the five links establish the S2/S3 build layer. Source and
host evidence show caller-buffer isolation and retirement before either address
can dispatch another transfer. Closing the timing and controller gates requires
finite platform bounds for scheduling, controller/IRQ service and cleanup, plus
proof of terminal controller state after faults. Physical observation and
firmware upload were NOT RUN. Stage 36 may consume the verified native source.
Stage 52 owns the independent firmware audit, stage 38 attaches the shared CLI
and relinks, and stage 43 owns the first deliberate remote CI checkpoint.
