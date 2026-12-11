# Stage 43 — Software CI checkpoint

**COMPLETE, 2026-12-05.** All eight hosted jobs passed on
`208715c34b7e8e320be593c616f58643beb6ba11`. The clean Windows build and both
hosted compilers passed 45 tests each. Both package routes and twelve firmware
profiles passed. [Final acceptance](#phase-d-acceptance)

## Inputs and source audit

The stage 55 closure `00a1e7a7468f61dbb251d586a1df04cc2f50c74b` landed directly
on `64115f5702c74998560db733f97045cfffbb77ae` with the requested subject and
five documentation paths. The wrapper verified upstream equality at 00:37:19
Prague time on December 4. GitHub main still matched at stage 43 intake. The
clean acceptance receipt for the parent passed 44/44 native tests. Its firmware
inventory contains seven CLI and five compatibility links. [Package audit](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_55.md#phase-d-acceptance)

| Producer artifacts consumed | Source used by CI |
| --- | --- |
| `host-test-entrypoint`, `native-qualification`, `version-tools`, `register-validator` | Root CMake builds each shipped header independently. CTest registers Release-active C++ checks, both version check entry points, the generator regressions, the register validator and its regressions. [Registration](../../CMakeLists.txt), [native qualification](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_33.md#phase-d-acceptance) |
| `cli-complete`, `hil-runner` | The compiled parser, operations and fixture under `test/cli` use the shared CLI in `examples/common`. Python checks drive its pipes, exercise fake serial I/O and verify trial outcomes. [Test inventory](../testing.md#host-suite) |
| `arduino-adapter-source`, `idf-adapter-source`, `firmware-cli-handoff` | The root PlatformIO environments build the final Arduino CLI. The IDF basic, minimal and P4 projects supply independent native links. [Firmware inventory](../firmware-cli-handoff.md), [IDF source and link qualification](prompt_35.md) |
| `package-doc-tools`, `package-qualification`, `audit-42` | The package checker executes source, extracted and relocated consumers. Doxygen validates public members and local links. Both have registered negative tests. The standalone Arduino example pins its library by commit. [Package qualification](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_42.md), [audit](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_55.md) |

The following sibling checkouts were clean. GitHub main matched all three
local HEADs. Inspection used committed objects.

- TMP1x2 `0791429f8fce1170e2082f1b011456fc461318b8` provides the CMake tests-on switch, eight native C++ registrations, version checks, sanitizer build, PlatformIO packing and IDF container precedent. TMP11x uses its own test registration and qualified IDF version. [Workflow](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/.github/workflows/ci.yml)
- TCA9548A `63b356afd6cb90642628e407548cacea3851aa96` pins checkout, setup-python and cache by commit, sets read-only contents permission, hashes the downloaded Doxygen archive, checks the generated version and separates the framework links. The TMP11x cache holds downloads only. Its key includes OS, architecture, Core version, profile and both dependency INIs. [Workflow](https://github.com/janhavelka/TCA9548A/blob/63b356afd6cb90642628e407548cacea3851aa96/.github/workflows/ci.yml)
- DP8382x prompt 71 at the recorded `87aafc01c959d5f811fb7342a037e26c105acac4` calls for the push run, terminal job provenance and distinct report commit. The prompt file matches current `944df8eacc39d36574f080ebe3ddc0dce13e2030`. That revision's workflow supplies the Linux Doxygen 1.13.2 archive digest and artifact action pin. TMP11x's own stage 44 repeats the checkpoint after CI-covered fixes. [Prompt 71](https://github.com/janhavelka/DP8382x/blob/87aafc01c959d5f811fb7342a037e26c105acac4/docs/prompts/71-ci-checkpoint.md)

## Workflow

The `ci-record` starts with eight required jobs on push, pull request or manual
dispatch. GCC 13 runs fatal UBSan and Clang 18 runs a second Release build.
Both compile the public headers, explicitly execute the three CLI and four
runner tests, then execute the remaining CTest registrations. The GCC job
also checks the promptset, reference hashes and both checker regression suites.
[Workflow](../../.github/workflows/ci.yml), [local commands](../testing.md#hosted-software-checkpoint)

Two Arduino jobs link the default and boundary profiles on S2 and S3. A
third PlatformIO job checks the independent archive and attempts the pinned
GitHub acquisition and S3 sketch link. Three native ESP-IDF jobs link eight
applications across S2, S3 and P4, including the routed TMP117/TMP102 pair.
The firmware jobs verify each image and retain the ELF, BIN and map for
seven days. Hosted HIL tests use compiled fixtures and fake ports. Physical
serial campaigns require a separately authorized fixture.

Local tools reported Python 3.12.10, CMake 4.0.1, MinGW GCC 15.1.0 and
Doxygen 1.13.2. The first workflow used these Python, host CMake and Doxygen
pins. Windows `scripts/pio.cmd --version` selected `C:/pio/penv/Scripts/pio.exe`
and reported 6.2.0. Linux independently installs the published 6.2.0
release, matching the managed Core. Both use the project pin for pioarduino
55.03.311. The IDF container selects v5.5.5 and checks SDK commit
`b774170ff46c393eeb5e495ea37936038d3f4f4f`. [PlatformIO release](https://pypi.org/project/platformio/6.2.0/)

## Focused verification

The following checks ran during phase b with source base `00a1e7a`.

| Check | Result |
| --- | --- |
| PyYAML 6.0.3 parse and Git Bash syntax checks | PASS. All ten shell steps parsed. Checked the three triggers, read-only permission, finite timeouts and full action SHA pins. |
| `ctest --test-dir build/agent-loop/local-verification/host -C Release --show-only=json-v1` | The seven individual selectors and the remaining filter split the 44 registrations into 7 + 37, with no omission or overlap. The wrapper owns the new native execution receipt. |
| `python -B tools/check_firmware_image.py <image.bin> --target <chip> --revision <source-sha>` with `--cli` for the seven CLI images | PASS on all 12 stage 55 images. The reported ELF and BIN hashes matched both published inventories. Negative checks rejected the wrong chip, wrong revision, a mixed clean/dirty stamp, a non-CLI image passed as CLI, an altered embedded ELF digest and an empty map. |
| Managed `scripts/pio.cmd run -e esp32s3dev -j 4 -c build/p43/local.ini` | PASS. Used the stage 55 local package cache and installed Xtensa toolchain path, `PLATFORMIO_BUILD_DIR=build/p43/arduino`, and the workflow's S3 boundary source flags. Arduino 3.3.11 and Espressif GCC 14.2.0 (20260121) linked the CLI. Verified BIN SHA-256 `62bf5f50fbc44fcb8aa277aa8217de3656e83a98a9666fddfb2a9e1596f1a5c5`. Build log in `build/p43/arduino.log`. |
| ESP-IDF 5.5.5 Python, `python scripts/ci_idf.py esp32s2 00a1e7a7468f61dbb251d586a1df04cc2f50c74b` | PASS. The minimal and CLI images matched the target, embedded revision and corresponding ELF digest. BIN SHA-256 values were `7663151f2fd2c98229ff6ded7e2da8aa7056bc28923f3d8caf8e45ff5b9dba22` and `3d4afed7b9c04bd555fc2e0587cd52031368caef00a6c28021285cab058ffd76`. Log in `build/p43/recipe-esp32s2.log`. Git Bash initially triggered the Windows SDK's unsupported-MSYS path. The delivered recipe invokes the activated SDK Python directly. |
| `python -B scripts/check_references.py` and `python -B scripts/test_check_references.py` | PASS. All 14 pinned PDFs matched and all nine regressions passed. |
| `python -B scripts/check_promptset.py` and `python -B scripts/test_check_promptset.py` | PASS. The checker verified the 55-stage sequence and its handoffs. All 36 regressions passed. |

## Phase c review

The wrapper committed the eight requested paths directly on `00a1e7a` with
subject “Add software CI for native tests, packages and firmware links”.
The precommit receipt `20261205-010339-native-57364` passed 44/44 tests
(fingerprint `82e378e28ef486913ad397c55b5bfe4e6e2ce395436c1eae04c99f0b1afe28cf`).
At 01:04:21 Prague time the wrapper verified upstream equality. The GitHub
branch and push run both identified `85b41cdfe331635b1ab6cbd14e96132e78391f80`.
All eight jobs reached a terminal state. [First push run](https://github.com/janhavelka/TMP11x/actions/runs/47451653519)

| Job | Terminal result on `85b41cd` |
| --- | --- |
| [GCC 13 Release](https://github.com/janhavelka/TMP11x/actions/runs/47451653519/job/145454684729) | FAIL at “Install native CMake and Doxygen”. Integrity checks, build and all 44 CTest registrations skipped. |
| [Clang 18 Release](https://github.com/janhavelka/TMP11x/actions/runs/47451653519/job/145454684694) | FAIL at the same install step. Build and all 44 CTest registrations skipped. |
| [PlatformIO package](https://github.com/janhavelka/TMP11x/actions/runs/47451653519/job/145454684391) | FAIL at “Install pinned Core”. Core 6.2.0 installed, then pip failed on CMake. Archive validation and the pinned GitHub sketch link both skipped. |
| [Arduino S2](https://github.com/janhavelka/TMP11x/actions/runs/47451653519/job/145454684570) | PASS. Default and boundary CLI links, image checks and upload succeeded. |
| [Arduino S3](https://github.com/janhavelka/TMP11x/actions/runs/47451653519/job/145454684666) | PASS. Default and two-address boundary CLI links, image checks and upload succeeded. |
| [IDF S2](https://github.com/janhavelka/TMP11x/actions/runs/47451653519/job/145454684701) | PASS. Minimal and CLI links, image checks and upload succeeded. |
| [IDF S3](https://github.com/janhavelka/TMP11x/actions/runs/47451653519/job/145454684684) | PASS. Minimal, CLI and two-address CLI links, image checks and upload succeeded. |
| [IDF P4](https://github.com/janhavelka/TMP11x/actions/runs/47451653519/job/145454684682) | PASS. Unconfigured, direct and routed peer links, image checks and upload succeeded. |

Hosted Arduino used Python 3.12.10, Core 6.2.0, espressif32 55.3.311,
Arduino 3.3.11 and Xtensa GCC 14.2.0 (20260121). The IDF jobs used the
verified SDK v5.5.5, Python 3.12.3, CMake 3.30.2 and GNU 14.2.0.
The twelve checker receipts match the push SHA across five uploaded artifacts.
[ELF and BIN digests](../firmware-cli-handoff.md#stage-43-integration)

The independent host/package review confirmed the original 7 + 37 test
partition and traced both package routes. The archive checks the current
checkout. The standalone S3 sketch consumes dependency `96634524c8e8fdbf5d974b3d6e52410600a3f426`.
All three failed logs reported `No matching distribution found for cmake==4.0.1`.
The shared Linux pin now selects 4.0.2, which PyPI publishes for Python 3 on
manylinux x86-64. The Windows installation remains at 4.0.1.
[Published wheel](https://pypi.org/project/cmake/4.0.2/#files)

The independent firmware review traced the twelve profiles and found that
the checker accepted a corrupted BIN. The lead reproduced this by changing
byte 8192 of a retained S2 minimal image. The ELF digest still matched.
The checker now requires the unsigned image's appended-digest flag and
verifies its final 32 bytes against the SHA-256 of the preceding bytes.
[Espressif image format](https://docs.espressif.com/projects/esptool/en/latest/esp32/advanced-topics/firmware-image-format.html#footer)

| Focused check on the repair | Result |
| --- | --- |
| `python -B tools/test_check_firmware_image.py` | PASS for an intact fixture, a changed payload, a missing trailer and a clear flag with a matching trailer. |
| `python -B tools/check_firmware_image.py <bin> --target <chip> --revision <source>` with `--cli` on CLI profiles | PASS on all twelve retained stage 55 profiles. Both hashes matched each inventory entry. |
| PyYAML 6.0.3, Git Bash `-n`, CMake registration and workflow selectors | Ten shell blocks parsed. Both pip commands use the corrected pin. The new `firmware_image_regressions` registration brings the next suite to 45 (7 named + 38 remaining). |
| `python -B scripts/check_promptset.py` and `git diff --check` | PASS. |

## Phase d acceptance on 7861da5

The wrapper committed the nine requested paths directly on `85b41cd` with
subject “Fix hosted CMake installation and verify firmware image integrity”.
The precommit native receipt `20261205-013009-native-101612` passed 45/45.
At 01:31:17 Prague time the wrapper verified upstream equality. The clean
acceptance receipt `20261205-013120-acceptance-100636` passed whitespace,
configure, build and 45/45 tests at `7861da506badff6536accf6cbf948686180cb52f`.
GitHub main and the push run's head SHA matched. [Second push run](https://github.com/janhavelka/TMP11x/actions/runs/47454966567)

| Job | Terminal result on `7861da5` |
| --- | --- |
| [GCC 13.3.0 Release](https://github.com/janhavelka/TMP11x/actions/runs/47454966567/job/145465978169) | FAIL at “Build Release tests and independent public headers”. The promptset and reference checkers passed, including 36 and nine regressions respectively and all 14 PDF hashes. CTest never started. |
| [Clang 18.1.3 Release](https://github.com/janhavelka/TMP11x/actions/runs/47454966567/job/145465978244) | PASS. All seven named CLI/runner tests and the remaining 38 registrations passed, including the firmware regression, package consumers and public Doxygen checks. |
| [PlatformIO package](https://github.com/janhavelka/TMP11x/actions/runs/47454966567/job/145465978268) | PASS. The archive contained 45 byte-matched files. Source, extracted and relocated consumers ran version 0.1.0. The independent S3 sketch fetched `96634524c8e8fdbf5d974b3d6e52410600a3f426` and linked. |
| [Arduino S2](https://github.com/janhavelka/TMP11x/actions/runs/47454966567/job/145465978166) | PASS. Default and boundary CLI links, both image checks and artifact upload. |
| [Arduino S3](https://github.com/janhavelka/TMP11x/actions/runs/47454966567/job/145465978222) | PASS. Default and two-address boundary CLI links, both image checks and artifact upload. |
| [IDF S2](https://github.com/janhavelka/TMP11x/actions/runs/47454966567/job/145465978203) | PASS. Minimal and CLI links, both image checks and artifact upload. |
| [IDF S3](https://github.com/janhavelka/TMP11x/actions/runs/47454966567/job/145465977892) | PASS. Minimal, CLI and two-address CLI links, three image checks and artifact upload. |
| [IDF P4](https://github.com/janhavelka/TMP11x/actions/runs/47454966567/job/145465978327) | PASS. Unconfigured, direct and routed peer links, three image checks and artifact upload. |

The native jobs installed CMake 4.0.2 with Python 3.12.10 and ran Doxygen
1.13.2. The package archive SHA-256 was
`c2509dde6429a050e17af237ca862dd8c68bab6c1d132415bf86b6b9076f60e2`.
Arduino used Core 6.2.0, espressif32 55.3.311, Arduino 3.3.11 and Xtensa
GCC 14.2.0 (20260121). IDF v5.5.5 used GNU 14.2.0, Python 3.12.3 and
CMake 3.30.2. The repaired verifier checked the appended digest on all twelve
images. [Firmware receipts](../firmware-cli-handoff.md#hosted-images-at-7861da5)

GCC's fatal array-bounds diagnostic traced a libstdc++ vector copy to
`WireDouble::requestFrom` in `test/test_arduino_wire.cpp`. Immediately
after checking the register-pointer frame length, the test double now
records a one-byte frame from the actual transmitted byte. Existing tests
still check register order, data frames, short transfers and cleanup.

The following focused checks passed with local MinGW GCC 15.1.0. The second
command links the changed tests against the core from clean local acceptance.

```sh
g++ -std=c++17 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -fsanitize=undefined -fno-sanitize-recover=undefined -Iinclude -c test/test_arduino_wire.cpp -o build/p43/wire-review/wire-ubsan.o
g++ -std=c++17 -O3 -DNDEBUG -Wall -Wextra -Wpedantic -Werror -fsanitize=undefined -fsanitize-undefined-trap-on-error -Iinclude test/test_arduino_wire.cpp test/test_arduino_adapter.cpp test/support/FakeTmp11xDevice.cpp build/agent-loop/local-verification/host/libTMP11x.a -o build/p43/wire-review/arduino_adapter.exe
build/p43/wire-review/arduino_adapter.exe
```

## Phase d acceptance

The five requested paths landed directly on `7861da5` with subject “Record
one-byte Wire read frames explicitly in the adapter test”. Precommit receipt
`20261205-013939-native-92988` passed 45/45. The wrapper verified upstream
equality at 01:40:15 Prague time. GitHub main and the completed `ci.yml`
push run both identified `208715c34b7e8e320be593c616f58643beb6ba11`. Attempt 1
passed all eight jobs. [Workflow run 3](https://github.com/janhavelka/TMP11x/actions/runs/47456044520)

| Hosted job | Terminal result on `208715c` |
| --- | --- |
| [GCC 13.3.0 Release](https://github.com/janhavelka/TMP11x/actions/runs/47456044520/job/145469646847) | PASS. The repaired Wire fixture compiled with fatal UBSan. All 45 tests passed. Promptset integrity, 36 checker regressions, 14 pinned PDF hashes and nine reference regressions passed. |
| [Clang 18.1.3 Release](https://github.com/janhavelka/TMP11x/actions/runs/47456044520/job/145469646511) | PASS. All 45 tests passed, including the Arduino adapter, public Doxygen, firmware image regressions and package consumers. |
| [PlatformIO package](https://github.com/janhavelka/TMP11x/actions/runs/47456044520/job/145469646463) | PASS. All 45 archive files matched the checkout. The source, extracted and relocated consumers ran version 0.1.0. The independent S3 sketch acquired dependency `96634524c8e8fdbf5d974b3d6e52410600a3f426` and linked. |
| [Arduino S2](https://github.com/janhavelka/TMP11x/actions/runs/47456044520/job/145469646216) | PASS. Default and 39,063 Hz CLI images checked and uploaded. |
| [Arduino S3](https://github.com/janhavelka/TMP11x/actions/runs/47456044520/job/145469646609) | PASS. Default and 1 kHz two-address CLI images checked and uploaded. |
| [IDF S2](https://github.com/janhavelka/TMP11x/actions/runs/47456044520/job/145469646643) | PASS. Minimal and CLI images checked and uploaded. |
| [IDF S3](https://github.com/janhavelka/TMP11x/actions/runs/47456044520/job/145469646577) | PASS. Minimal, CLI and two-address CLI images checked and uploaded. |
| [IDF P4](https://github.com/janhavelka/TMP11x/actions/runs/47456044520/job/145469646469) | PASS. Unconfigured, direct TMP117 and routed TMP117/TMP102 images checked and uploaded. |

Both Linux compilers ran `cli_parser_cpp`, `cli_operations_cpp`, `cli_golden`,
`hil_runner_unit`, `hil_runner_fixture`, `hil_runner_serial` and
`hil_runner_trial` individually, followed by all 38 other registrations.
They used Python 3.12.10, CMake 4.0.2 and Doxygen 1.13.2. The package
archive SHA-256 was `a309e038eee2df2b4fd9d2e4f3972270d8bb8af8348449a06a8b3f529b1e3fc8`.

The Arduino links used PlatformIO Core 6.2.0, espressif32 55.3.311, Arduino
3.3.11 and Xtensa GCC 14.2.0 (20260121). The IDF links used ESP-IDF 5.5.5
at `b774170ff46c393eeb5e495ea37936038d3f4f4f`, Python 3.12.3, CMake 3.30.2
and GNU 14.2.0. All twelve image receipts identified the tested SHA. The five
artifact uploads matched the SHA-256 digests in their job logs.
[ELF and BIN receipts](../firmware-cli-handoff.md#hosted-images-at-208715c)

Clean Windows receipt `20261205-014018-acceptance-71708` passed whitespace,
MinGW Release configure/build and 45/45 CTest cases on the tested SHA. The
build used `-DTMP11X_BUILD_TESTS=ON` under `build/agent-loop/local-verification/host`.
The 46 requirement rows now identify the hosted suites for their software
evidence. The closure edits passed `python -B scripts/check_promptset.py`,
`python -B tools/check_register_ledger.py`, all 31 regressions in
`tools/test_check_register_ledger.py` and `git diff --check`. [Coverage](../feature-coverage.md#current-evidence)

Stage 44 consumes this `ci-record` and repeats the checkpoint if it changes
CI-covered inputs. Stages 40, 41 and 54 still await physical fixture evidence.
