# Stage 55 — Audit of stage 42 package and documentation

**COMPLETE, 2026-12-04.** Two independent reviews and clean acceptance at `64115f5` close the package and documentation audit. The phase-b reviews covered the stage 42 changes from `96634524c8e8fdbf5d974b3d6e52410600a3f426` through `b2617102670d47387c6b7043dca00fb277fc97f2`. The latter commit landed directly on `e336b2b55118eea870c90e899425467c8a2d0514` with the requested subject “Record stage 42 package and firmware acceptance” and exactly the four requested documentation paths. The wrapper verified upstream equality at 13:26:55 Prague time. Its earlier clean acceptance receipt on `e336b2b` records 44/44 native tests. [Stage 42 acceptance](prompt_42.md#phase-d-acceptance).

## Findings and corrections

- **Installed consumer.** The package reviewer found that the checker imported the library during CMake's `project()` call, before the shipped sample reached its own `find_package`. The sample now configures independently against the moved prefix. A separate CMake project checks exact-version discovery and exported dependencies. Removing the lookup from a scratch copy of the sample now produces a missing-target error for `TMP11x::TMP11x`. [Package checker](../../tools/check_package.py), [shipped sample](../../examples/native_consumer/CMakeLists.txt).
- **Evidence revisions.** The documentation reviewer found that the current coverage definitions cited earlier package, CLI and P4 revisions. The ledger now identifies the 44-test acceptance run and all 12 firmware profiles at `e336b2b`. [Coverage definitions](../feature-coverage.md#current-evidence), [published image hashes](../firmware-cli-handoff.md#accepted-firmware-builds).
- **Console instructions.** The troubleshooting guide described bare command names. The parser requires a framed request. The revised first step supplies a complete passive bootstrap and explains how to frame subsequent requests. The compiled host fixture accepted the line printed in the guide with `--session 42 --clock fixed`, returning `cmd=version`, `status=OK` and `last_req=0`. [Troubleshooting](../troubleshooting.md#identify-the-selected-device), [request framing](../cli-protocol.md#request-framing).

## Focused verification

| Check on the phase-b working tree | Result |
| --- | --- |
| `python -B tools/check_package.py --archive build/p42-review/TMP11x.tar.gz` and `python -B tools/test_check_package.py` | PASS. The managed PlatformIO archive (SHA-256 `a30c7ae6250c4f26ca27833980c2b1f33a23360c06e4230dd769260d422b1b81`) matched all 45 files, including LICENSE. Source, extracted and relocated consumers ran version 0.1.0. All nine regressions passed. |
| `python -B build/p55/missing_lookup.py` | Expected exit 1. Removing only the copied installed sample's package lookup caused CMake generation to fail on its target link. |
| `ctest --test-dir build/p42-peer/installed -R "^shared_bus_peer_cpp$" --output-on-failure --no-tests=error` | PASS, 1/1. The retained Ninja link rule names the moved TMP11x archive and independent TMP1x2 archive. The peer source pin is `0791429f8fce1170e2082f1b011456fc461318b8`. |
| `python -B tools/check_doxygen.py` and `python -B tools/test_check_doxygen.py` | PASS with Doxygen 1.13.2, ten inputs, 101 HTML pages, synchronized version and four regression cases. TMP1x2 at the peer pin supplies the attributed link-checking precedent. TMP11x exercises its own relocated export. |
| `python -B build/p42-coverage/ledger.py` and `python -B scripts/check_references.py` | PASS. Checked 46 R/F/X rows, 78 native case references, 55 symbols, 31 command names and all 14 pinned PDF hashes. The documentation reviewer checked the averaging and package conditions in TMP116 p. 5, TMP117 p. 6 and TMP119 p. 7. |
| `python -B build/p55/verify_images.py` | PASS on the retained stage 42 binaries. Recomputed all 12 ELF/BIN digest pairs and checked both inventories, published hash pairs, maps, chip IDs, embedded ELF digests and clean `e336b2b` stamps. |

## Phase c independent review

Two fresh read-only reviewers examined the cumulative stage 42 changes and the phase-b corrections through `5874d97c56ca82a078d023312eca350f8f51f181`. The six requested paths and subject match that commit. The wrapper passed whitespace, configure, build and 44/44 native tests on the precommit edits to parent `b261710` (`local-checks/20261203-134806-native-88700/receipt.json`). It verified upstream equality at 13:48:37 Prague time.

- **Package review.** Repeating the archive command above verified all 45 files and ran all three consumers at version 0.1.0. The installed sample performs its own lookup. Removing it in the scratch case again failed CMake generation. The exact-version and exported-dependency probe configured in its own build directory. The installed peer test passed 1/1 and its Ninja link rule names the relocated TMP11x archive and independent TMP1x2 archive.
- **Documentation review.** The reviewer checked the six grade/package rows against the pinned TI electrical tables and package addenda and traced the documented job-admission clock read to the implementation. Doxygen 1.13.2 passed on ten inputs and 101 pages, with four regression cases passing. The coverage check resolved all 46 rows, 78 native case references, 55 symbols and 31 commands. The offline verifier matched all 14 pinned PDF hashes. [Board conditions](../board-integration.md#guaranteed-accuracy), [job admission](../../src/Operations.cpp).
- **Console and firmware evidence.** The host fixture accepted the troubleshooting guide's bootstrap, reported session 42 and preserved `last_req=0`. It then accepted `bus` at ID 1 and `identity` at ID 2. The following `xfer` reported one pointer write, one read and zero data writes. Repeating `python -B build/p55/verify_images.py` matched all 12 published ELF/BIN pairs, targets and embedded identities to the retained `e336b2b` images. [Troubleshooting procedure](../troubleshooting.md#identify-the-selected-device), [firmware inventory](../firmware-cli-handoff.md#accepted-firmware-builds).

Neither review found a further defect. The audit consumed stage 42's `package-qualification` and `package-doc-tools`.

## Phase d acceptance

Commit `64115f5702c74998560db733f97045cfffbb77ae` has the requested subject “Record independent package and documentation review”, parent `5874d97c56ca82a078d023312eca350f8f51f181` and the three requested paths (report, index and progress). The wrapper verified main/origin equality on December 3 at 14:16:58 Prague time. Its December 4 clean acceptance receipt, `local-checks/20261204-001204-acceptance-21624/receipt.json`, passed whitespace, native configure, build and **44/44 tests** on that revision. The suite includes Doxygen 1.13.2, version freshness, package regressions and isolated consumers.

Commands below ran from the repository root. `$out` denotes `build/p55-64115f5`. Each PowerShell recipe and verification script is retained there with its build logs.

| Package check | Result |
| --- | --- |
| `scripts/pio.cmd pkg pack . --output $out/TMP11x.tar.gz` then `python -B tools/check_package.py --archive $out/TMP11x.tar.gz` | All 45 regular files matched the checkout byte for byte, including the original MIT notice. The source, extracted and relocated applications each ran version 0.1.0. Archive SHA-256 `f49cdc937094cf5840dd415c95dc4fef5feca9cde0c8ade92d5e0b6898aa930f`. Managed Core 6.2.0 used the [verified offline SPDX response](prompt_10.md#phase-b-checks). |
| ESP-IDF 5.5.5 environment, `compote component pack --name tmp11x --project-dir . --dest-dir $out/idf-pack` then `python -B $out/verify_archives.py` | Both packers selected the same 45 paths and preserved LICENSE. The IDF manager reserialized its YAML with identical parsed fields. Every other file matched byte for byte. IDF archive SHA-256 `4f2750518798a003d9541784d6f851cac13e6bf1d14f187386626b2c8f3e3795`. |
| `python -B $out/installed_peer.py` | A fresh tests-off install from the PlatformIO archive moved to a new prefix. The isolated application's Ninja link rule used that library and the separately built TMP1x2 archive. All 14 cached peer files matched the Git tree at `0791429f8fce1170e2082f1b011456fc461318b8`. The scripted channels reported fresh TMP117 25 °C and TMP102 −1 °C. `shared_bus_peer_cpp` passed 1/1. |
| `powershell -NoProfile -File $out/arduino-package.ps1` with `github` and `local` | The GitHub acquisition of the example's `96634524` dependency failed with WinError 10013. The same S3 sketch linked using the new local archive. Its installed 45 files matched the checkout. The S3 image header and embedded ELF digest passed. BIN SHA-256 `5d8c3dcba9c1fd6e788506ec9729b0797eb71b3babe179cceadf238834ba4858`. |

| Full-link command (PowerShell recipes run with `powershell -NoProfile -File`) | Verified profiles |
| --- | --- |
| `$out/arduino.ps1` | Four CLI images with managed Core 6.2.0, pioarduino 55.03.311 and Arduino 3.3.11. The linked setup code gives 100 kHz defaults on S2/S3, 39,063 Hz on S2 and 1 kHz with the second address on S3. |
| `$out/idf.ps1` with `esp32s2 0`, `esp32s3 0`, `esp32s3 1`, then `python -B $out/verify-cli.py` | All seven CLI links passed. The native builds include the shared parser and target USB console. Both Arduino S2 entry objects reference the TinyUSB CDC FIFO. |
| `$out/minimal.ps1` with `minimal esp32s2` and `minimal esp32s3` | Both minimal applications link the core and native adapter. |
| `$out/p4.ps1` with `default`, `OFF`, `ON`, then `python -B $out/verify_compatibility.py` | All five compatibility links passed. P4 checks verified the unconfigured boot guard, the direct TMP117 route and paired TMP117/TMP102 mux channels 0 and 1. Only the paired profile linked the pinned peer. |

All 12 application BINs matched their chip ID, embedded clean revision and corresponding ELF SHA-256. Every link produced a map. The native profiles used ESP-IDF 5.5.5. Both frameworks used Espressif GCC 14.2.0 (20260121). The firmware handoff lists both digests and artifact paths. [CLI images](../firmware-cli-handoff.md#accepted-firmware-builds), [minimal and P4 images](../firmware-cli-handoff.md#shared-core-compatibility-links).

| Firmware profile | Application BIN SHA-256 |
| --- | --- |
| Arduino esp32s2 default | `3b4807c57353450bdb4bcaeacda7ff72a960b01e787cf14305d6ff0970cdcad8` |
| Arduino esp32s3 default | `563e0db02a05ef7eba1400e5941236759aaab0b4e492d7528531e6028a187df0` |
| Arduino esp32s2 edges | `7080003faecc3a8ea78f82bfdcc586be536a9727ec7e730faedf6eb38ff2f37f` |
| Arduino esp32s3 edges | `0b8c66eff63687f6c811cca6899e028366ce2e300252ee07d4fc608db7ce0246` |
| IDF esp32s2 0 | `eae356f19e99ef77518d9aedac7635f7d45422da1c10573f5169a275ac377a22` |
| IDF esp32s3 0 | `2ab47ed453730df1915967b55f652727b9c8a07e232b8fb896af41be7fb94d9e` |
| IDF esp32s3 1 | `ee6e491b86d1d341cc38ff478b0340ac8e40b3942b96c8e106e76cd94fd0c770` |
| minimal-esp32s2 | `a8dabfb4797c13293ac23aa8447b31008e76f004e6546966d1515ba06e3e3300` |
| minimal-esp32s3 | `4cc136f31ac021562f969d9dd6ef69b2f80d9f17253eec956aa798deee49171a` |
| p4-default | `75a2bbfe651ee3931cdc0d19f97d91cdb3465f4eb49240b369be37412fc32122` |
| p4-OFF | `d1f032b9e44d0f94dc0899a8658543097300ed2ab0fafd8b525a8e196db55bad` |
| p4-ON | `80a198771bfd4b9bca2441abc49c6eeef135e1ca1e056642c23f7f20b78dc0cd` |

The two stage 42 inventories and their images remain under `build/p42-e336b2b/`. The stage 55 evidence archive contains the new binaries, ELFs, maps, inventories, packages, commands and logs. All 110 archived files were checked against their originals. Archive SHA-256 `da9224ce9556fa263ce56d6b1b2cc066968e820f006702930cca151325d90fa8` (`local-checks/20261204-001204-stage55/acceptance-64115f5.zip`).

Closure checks passed with `python -B scripts/check_promptset.py`, `python -B build/p42-coverage/ledger.py`, `python -B build/p42-docs/links.py`, `python -B scripts/check_references.py`, `python -B $out/verify_published.py` and `git diff --check HEAD`. They verified 46 coverage rows, 384 documentation links, 148 fragments, all 14 pinned PDFs and all 12 published ELF/BIN pairs.

Stage 43 can consume `audit-42` for the first remote CI checkpoint. Pinned GitHub acquisition, hard callback timing, controller quiescence after a fault and physical qualification retain their separate evidence gates.
