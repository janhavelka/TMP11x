# Stage 63 — Audit of bus commands, EEPROM programming and the runner

**COMPLETE · 2026-12-21.** All eight CI jobs passed on the runner fix.
The image regressions passed directly and in CI but exceeded the local
Windows CTest timeout. Stage 64 still requires fixture grants.
[Stage 68](../prompts/HANDOFFS.md) owns release preparation.

## Inputs and scope

The audit started on clean `main` at `ec59ccc35d2863eff03224c533dc17bbb15ba37f`.
Reviewed `4e1a4874af87e2b1c306e19a5bec010eb85a2b8c` and resumed on clean
`d1f51815398f9b36dfa16fb747708deadbea0eea`, two commits ahead of that
cached `origin/main`. Read the original
[59](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/59_bus-level-commands.md),
[60](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/60_eeprom-programming.md)
and [61](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/61_cli-runner-full-features.md)
prompts at `2b07501` and checked the intervening Wire and Windows fixture
changes. Applied the [commissioning states](../eeprom-and-reset-policy.md#commissioning-and-power-on-defaults)
and [bus contract](../api-contracts.md#stage-59-bus-operations).

| Input | Checked implementation |
|---|---|
| `bus-commands` | `src/GeneralCall.cpp`, `AlertResponse.cpp`, `RegisterTransport.cpp`, `DeviceEvidence.cpp` and the Wire, IDF and shared bus adapters |
| `eeprom-programming` | `src/Programming.cpp`, `PowerOnImage.cpp`, `Scratch.cpp`, register fake and six-model traces |
| `cli-full-features` | `examples/common/Tmp11xCli.cpp`, CLI operations and observations, `ProgramJournal.cpp`, S3 profiles and golden transcripts |
| `hil-runner-v2` | `tools/hil_tmp11x_*.py` grant, budget, owner, PROGRAM, segment and image checks against compiled fixtures and serial doubles |

Rechecked the [pinned TI PDFs](../reference/manifest.json) at SBOS740A
pp. 6, 15–31, 35, SNOSD82D pp. 7, 16–32, 34 and SNIS236 pp. 8, 18–26,
29, 32–39. Preserve the TMP116 startup BUSY conflict and independent
startup wait. Use the register maps for 07, EEPROM3 on TMP116/N and
OFFSET on TMP117/M/N and TMP119. Protect all mapped data words. The
7 ms wait precedes BUSY polling. TI gives no programming maximum and
does not assign the 1,000-write minimum to each location.

Clean read-only siblings were TMP1x2 `0d5b1ab` and 24Cxx `104dd7e`.
Kept the bounded callback and firmware identity checks. Neither the
TMP1x2 standalone broadcast nor external EEPROM write timing supplies
this driver's segment admission or completion evidence.

## Independent review and fixes

Three parallel read-only reviewers repeated the programming, bus and core
traces at `d1f5181`. Rechecked the cumulative diff and reproduced both
runner findings with serial doubles. The [CLI contract](../prompts/CLI_CONTRACT.md)
already reflects the earlier mismatch fix in `4e1a487`.

1. **Programming trace.** The CLI requires explicit nonvolatile consent
   and traceability acknowledgement for data. The runner matches the
   physical unit, exclusive grant, words, budget, reload and restoration.
   It captures the preimage and reserves both sessions under lock before
   dispatch. Flushed atomic replacement and the independent checkpoint
   preserve both charges. A crash with an outstanding intent or DISPATCH
   blocks replay. Only a committed PENDING power-cycle result can finish
   on a fresh boot. A lost ACK at `0x08` keeps mask `0x0100` issued, failed and
   ambiguous. Timed idle cannot lift the reset veto. After a witnessed
   cycle, ID, startup and locked idle precede each issued word's readback.
   Both runners stopped too early on a complete mismatch. They now capture
   the nine-word image and attach ID and all shadows to each issued write.
   See the [serial lost ACK](../../test/test_hil_program_serial.py) and
   [fixture mismatch](../../test/test_hil_program.py) cases.
   Whether readback matches or differs, a lost ACK keeps both charges
   and blocks restoration. Partial readback stops without another scan.
   The serial runner accepted an impossible unlock after three shutdown
   reads or too few reads after a reported BUSY wait. It now stops before
   the next poll and retains DISPATCH, the intent and both charges. Three
   invalid traces failed before the fix. A complete renewal still passes.
2. **Bus and image trace.** ARA ends normally only on an identified
   address NACK at 0x0C with zero bytes. Data with a NACK, a mux failure
   or an opaque error leaves the scan indeterminate. Repeat, capacity and
   deadline preserve the prefix. Unclassified empty receives leave the
   adapter available. Identified timeouts and bus faults retire it.
   General call checks every listed slot, alias and session before `00:06`.
   A foreign unlock needs a timed idle check even after an early BUSY clear.
   Any possible dispatch invalidates all listed instances, including TEMP
   selection. Aggregate ACK proves no individual reload. Retained reads
   require owned TEMP publication and use the normal read-clear path.
   Diagnostic reads, route changes and failed transfers revoke the pointer.
   Ordinary profiles exclude destructive commands. Receipt validation
   missed scratch markers in v1 and ordinary v2 ELFs. It now checks both
   BIN and ELF outside the dedicated v2 profile. The 52 accepted v1 rows
   remain unchanged, including four with historical trace support.
   The [direct runner](../../tools/hil_tmp11x_segment.py) also dispatched
   both commands despite an unexpected PROGRAM reset capability, nonzero
   generation or startup proof after a fresh bind. All six
   [replays](../../test/test_hil_serial_segment.py) now stop before dispatch.
3. **Core and fake.** Partial requests could combine valid input settings
   with omitted defaults to invert THERM limits. Admission now checks the
   signed merged target against a qualified image before I²C. A BUSY final
   guard now requires another locked guard, shutdown readback and final
   guard. Invalid restart records retain the veto for impossible unlock
   results and fully selected inverted THERM targets. The six-model tests
   cover equality, crossed ALERT limits, changed mode and lost completion.
   The [fake](../../test/test_eeprom_fixture.cpp) independently rejects
   unlock after a BUSY final guard until shutdown is verified again.
   The policy now warns about partially stored limits after power loss.

## Verification

**Native checks.** Rebuilt both MinGW Release trees with CMake 4.0.1,
GCC 15.1.0, Python 3.11.5 and Doxygen 1.13.2. The second build used
`-fsanitize=undefined -fsanitize-undefined-trap-on-error`.

```powershell
cmake --build build/h34 --config Release --parallel 6
cmake --build build/63/trap --config Release --parallel 6
ctest --test-dir build/h34 -C Release -R '^(hil_runner_(serial|serial_segment|scratch|segment)|eeprom_fixture_cpp|programming_cpp|cli_scratch_cpp|cli_segment_cpp|general_call_cpp|alert_response_cpp)$' --output-on-failure --no-tests=error -O build/63/review/h34-final.log
ctest --test-dir build/63/trap -C Release --output-on-failure --no-tests=error -j 3 -O build/63/review/trap-final.log
ctest --test-dir build/63/trap -C Release --rerun-failed --output-on-failure --no-tests=error
ctest --test-dir build/63/trap -C Release -R '^firmware_image_regressions$' --output-on-failure --no-tests=error
```

The saved review trap log ended at test 81. On resumption the full
Windows trap suite started at `c851728` and picked up the runner fixes
before both serial suites. It passed 81/83 on the first attempt.
`hil_runner_program_dispatch` passed on retry. The ten focused Release
tests passed at `e4b5a78`. Both full hosted suites below used that commit.

`firmware_image_regressions` exceeded the unchanged 120 s local CTest
limit on retry in both the trap tree and the Python 3.12.10 host tree.
`python -B tools/test_check_firmware_image.py -v` passed 22/22 in
122.044 s on Windows. The registered test passed in 14.62 s on hosted
GCC and 16.74 s on hosted Clang.

**Additional consumer checks.** The 111 peer files matched the local
`0791429f8fce1170e2082f1b011456fc461318b8` archive. Configured
`examples/shared_bus` in `build/63/peer` with `TMP11X_WITH_TMP1X2=ON`,
`BUILD_TESTING=ON` and `FETCHCONTENT_SOURCE_DIR_TMP1X2` pointing to
`build/p58/TMP1x2`. The Release build and CTest passed 1/1. The
consumer reported fresh 25 °C and −1 °C results on separate routes.

**Firmware PASS at `4e1a487`.** Used the [workflow](../../.github/workflows/ci.yml)
and [IDF matrix](../../scripts/ci_idf.py) for profile names, flags, targets,
routes, masks and rates. Ran each configure, build and check separately
under `build/63`. The previous uncommitted source stamps were superseded.

| Backend | Local commands and evidence |
|---|---|
| Arduino | 13/13 links. Used the [offline package settings](prompt_34.md#firmware-and-checkpoint-at-aa1737f) and `scripts/pio.cmd run -c build/y34/check.ini --disable-auto-clean -e <environment> -j 8`. Core 6.2.0, pioarduino 55.03.311, Arduino 3.3.11 and esptool 5.3.0. |
| ESP-IDF | 17/17 links. IDF 5.5.5 at `b774170ff46c393eeb5e495ea37936038d3f4f4f`, CMake 3.30.2 and Espressif GCC 14.2.0 (20260121). Used `cmake -G "MinGW Makefiles" -S examples/esp_idf/<app> -B <out>` with the IDF target, Python and profile definitions, then `cmake --build <out> --parallel 14`. |

Windows denied the initial IDF subprocess pipe. MinGW Makefiles allowed
the native SDK links. The P4 objdump wrapper could not launch readelf.
Verified `xespv2p2` with `riscv32-esp-elf-readelf -A` on `libriscv.a` and
set `CMAKE_OBJDUMP` to that toolchain's `riscv32-esp-elf-objdump-xespv2p2.exe`.
Default, direct and paired links passed with the same project sources.

Used fresh directories for PROGRAM and PROGRAM reset on both backends.
`python -B tools/check_firmware_image.py` checked all 30 applications
and created 25 protocol 2 receipts. Imported all 25 with `--from-receipt`
into `build/63/receipts-v2.json` using the job's declared classes.
`python -B tools/check_fixture_flash.py` passed with and without
`--record` on all 16 S3 flash sets. Recomputed the 30 ELF/BIN digest
pairs against `build/63/firmware.json` and verified all 120 files listed
in the manifests. The firmware inputs and image checkers are unchanged
since `4e1a487`. Rechecked all 30 images and 16 flash sets on resumption.
The 25 imports in `build/63/review/images.json` byte-match the original
temporary inventory. No changes to the accepted inventory.

**Package.** Initially, managed PlatformIO 6.2.0 could not fetch the SPDX list for
`scripts/pio.cmd pkg pack . --output build/63/review/TMP11x.tar.gz`. Temporary
directory cleanup also hit WinError 5. The standalone sketch's GitHub
dependency download was blocked. Two independent local checks passed.

- `tar -czf build/63/review/source.tar.gz -T build/63/exports.txt` used
  the tracked files in the manifest export. Python 3.11.5 ran
  `tools/check_package.py --generator "MinGW Makefiles" --archive build/63/review/source.tar.gz`.
  All 51 files matched and all three consumers passed.
- Linked the copied S3 sketch with `scripts/pio.cmd run -d build/63/review/app -c $PWD/build/63/pkg/pinned.ini -e esp32s3dev --disable-auto-clean -j 4`.
  All 45 local files matched the sketch's pinned Git
  dependency `96634524c8e8fdbf5d974b3d6e52410600a3f426`.

On resumption, stopped a slow in-place pack and used a clean
`git archive` of `e4b5a78` in `build/63/review/export-e4b5a78`.
`scripts/pio.cmd pkg pack` succeeded there. Checking that archive
against the existing checkout first flagged its CRLF `LICENSE` (1,153
bytes locally, 1,132 in Git). Running `tools/check_package.py` from
the matching export passed all 51 byte comparisons and all three consumers.

**Repository checks PASS.** Python 3.12.10 ran `scripts/check_references.py`
(14 PDFs), `tools/check_register_ledger.py` (six maps),
`tools/check_version_sync.py` and `scripts/check_promptset.py` (70 stages).
Python 3.11.5 ran `scripts/test_check_references.py` (9),
`tools/test_check_register_ledger.py` (35) and
`scripts/test_check_promptset.py` (44). Checked the working diff and
the cumulative changes from `ec59ccc` with `git diff --check`.

## Final runner review

Two independent reviewers repeated the programming and bus traces at
`c851728`. The programming trace preserved both charges on ambiguous
readback. On the bus path, a contradictory `FREE` slot could pass before
either command. All six replays with stale job kind, read kind or status
reproduced the dispatch. The shared protocol 2 reader now requires the
empty snapshot emitted by [the CLI](../../examples/common/CliObservations.cpp).

Both host jobs in [run 50741905933](https://github.com/janhavelka/TMP11x/actions/runs/50741905933)
failed `hil_runner_serial` at `c851728`. Three scratch tests had landed
without matching capability checks. The [runner](../../tools/hil_tmp11x_scratch.py)
now requires retained TEMP off and rejects all PROGRAM and segment fields
before the preimage scan. The focused `Direct.test_bad_evidence` and
`SerialTests.test_scratch_replay` tests passed with both fixes.

## Hosted verification

The [push workflow](https://github.com/janhavelka/TMP11x/actions/runs/50742544598)
passed all eight jobs at `e4b5a78daf6610c611350f18a6b208b415c03249`,
which fixes both failures from the previous run. Checked the SHA and
individual steps with `gh run view 50742544598 --json headSha,jobs`
and the logs with `gh run view 50742544598 --log`.

- [GCC 13 with fatal UBSan](https://github.com/janhavelka/TMP11x/actions/runs/50742544598/job/156580893394)
  and [Clang 18](https://github.com/janhavelka/TMP11x/actions/runs/50742544598/job/156580893080)
  each passed 83/83 with CMake 4.0.2, Python 3.12.10 and Doxygen 1.13.2.
- [PlatformIO 6.2.0 packaging](https://github.com/janhavelka/TMP11x/actions/runs/50742544598/job/156580893307)
  matched all 51 files, ran the three consumers, fetched the pinned
  GitHub dependency and linked the standalone S3 sketch.
- Arduino [S2](https://github.com/janhavelka/TMP11x/actions/runs/50742544598/job/156580893508)
  and [S3](https://github.com/janhavelka/TMP11x/actions/runs/50742544598/job/156580893350)
  linked 13 images. ESP-IDF 5.5.5 [S2](https://github.com/janhavelka/TMP11x/actions/runs/50742544598/job/156580893436),
  [S3](https://github.com/janhavelka/TMP11x/actions/runs/50742544598/job/156580893486)
  and [P4](https://github.com/janhavelka/TMP11x/actions/runs/50742544598/job/156580893474)
  linked 17.

Downloaded all five archives with `gh run download 50742544598`.
Repeated the image checks against the job profiles, imported 25 v2
receipts with `--from-receipt` into separate inventories and checked
16 S3 flash sets without `--record`. All 30 ELF/BIN digest pairs and
16 manifest digests matched the hosted logs. The 52 accepted v1 rows
are unchanged.

## Handoff

`audit-59-61` is this report. GitHub access resumed on December 21.
Fetched `origin/main` at `ec59ccc`, verified both clean sibling HEADs
against their remotes and pushed the three outstanding commits through
`c851728ac3f26f7609d29108fa6e4d3e40173e68`. Local and upstream `main`
matched at `e4b5a78`. The final handoff records the archive commit and
its own CI result. No physical fixture access, uploads,
programming, bus commands, inventory promotion or release work occurred.
