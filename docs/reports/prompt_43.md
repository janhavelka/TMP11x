# Stage 43 — Software CI checkpoint

**PARTIAL, 2026-12-05.** The workflow and local firmware checks are ready for
review. Remote CI is **NOT RUN** for these inputs. The wrapper must commit
and push the workflow before GitHub can assign a run to its SHA.

## Inputs and source audit

The stage 55 closure `00a1e7a7468f61dbb251d586a1df04cc2f50c74b` landed directly
on `64115f5702c74998560db733f97045cfffbb77ae` with the requested subject and
five documentation paths. The wrapper verified upstream equality at 00:37:19
Prague time on December 4. GitHub main still matched at stage 43 intake. The
clean acceptance receipt for the parent passed 44/44 native tests. Its firmware
inventory contains seven CLI and five compatibility links. [Package audit](prompt_55.md#phase-d-acceptance)

| Producer artifacts consumed | Source used by CI |
| --- | --- |
| `host-test-entrypoint`, `native-qualification`, `version-tools`, `register-validator` | Root CMake builds each shipped header independently. CTest registers Release-active C++ checks, both version check entry points, the generator regressions, the register validator and its regressions. [Registration](../../CMakeLists.txt), [native qualification](prompt_33.md#phase-d-acceptance) |
| `cli-complete`, `hil-runner` | The compiled parser, operations and fixture under `test/cli` use the shared CLI in `examples/common`. Python checks drive its pipes, exercise fake serial I/O and verify trial outcomes. [Test inventory](../testing.md#host-suite) |
| `arduino-adapter-source`, `idf-adapter-source`, `firmware-cli-handoff` | The root PlatformIO environments build the final Arduino CLI. The IDF basic, minimal and P4 projects supply independent native links. [Firmware inventory](../firmware-cli-handoff.md), [IDF source and link qualification](prompt_35.md) |
| `package-doc-tools`, `package-qualification`, `audit-42` | The package checker executes source, extracted and relocated consumers. Doxygen validates public members and local links. Both have registered negative tests. The standalone Arduino example pins its library by commit. [Package qualification](prompt_42.md), [audit](prompt_55.md) |

The following sibling checkouts were clean. GitHub main matched all three
local HEADs. Inspection used committed objects.

- TMP1x2 `0791429f8fce1170e2082f1b011456fc461318b8` provides the CMake tests-on switch, eight native C++ registrations, version checks, sanitizer build, PlatformIO packing and IDF container precedent. TMP11x uses its own 44 registrations and qualified IDF version. [Workflow](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/.github/workflows/ci.yml)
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
Doxygen 1.13.2. The workflow pins the same Python, host CMake and Doxygen
versions. Windows `scripts/pio.cmd --version` selected `C:/pio/penv/Scripts/pio.exe`
and reported 6.2.0. Linux independently installs the published 6.2.0
release, matching the managed Core. Both use the project pin for pioarduino
55.03.311. The IDF container selects v5.5.5 and checks SDK commit
`b774170ff46c393eeb5e495ea37936038d3f4f4f`. Hosted resolved compiler
and package versions await job logs. [PlatformIO release](https://pypi.org/project/platformio/6.2.0/)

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

## Pending checkpoint

Phase c reviews the pushed workflow and its inputs. Find the push run by
its full SHA, then capture its run URL, eight job URLs, tool versions, suite
counts, firmware digests and terminal step conclusions. Inspect the first
failed step before changing any inputs. Phase d records the wrapper's clean
acceptance on the tested revision. The prior pinned Arduino dependency download
was blocked locally by WinError 10013. Its hosted acquisition has a separate
step. Physical stages 40, 41 and 54 remain blocked, including hard callback
time and post-fault quiescence. Stage 44 consumes the resulting CI record.
