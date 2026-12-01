# Firmware CLI handoff

The ESP32-S2 and ESP32-S3 basic applications share the protocol-v1 parser, command table, job/watch scheduler and reply formatter with the native host fixture. Arduino uses Wire and USB CDC. Native IDF uses the synchronous I2C master driver and the chip-specific USB console. Both images start with a bus-silent TMP117 binding at 0x48. The optional second-address profile enables 0x49. An explicit command starts sensor traffic. [Protocol](cli-protocol.md) and [board connections](board-integration.md#arduino-observation-example).

## Matching an image

Use the session header or passive session-zero `version` bootstrap. Match `protocol=1`, source revision in `firmware`, target chip and embedded ELF SHA-256 in `build`. Check the downloaded application BIN against its own SHA-256. A fresh nonzero `session` identifies each boot. Commands that use a cached sensor identity or operation token must use the current session. A failed board setup leaves the device unbound and the address mask empty. An explicit `bind` can select only a configured route.

Both USB paths retain the suffix of partially accepted input and output and service cooperative jobs while output stalls. A successful endpoint write counts bytes queued locally. Sequence, checksum and terminal record checks detect missing or damaged replies on the host. The hardware-specific USB read APIs expose byte counts. Upstream endpoint loss visibility and electrical timing require fixture evidence.

## Phase c build evidence

All seven protocol-v1 profiles linked after the phase-c bind-mask and offset changes on the working tree based on `a58701faab0ecc376113ddcb09bfece7f12723bd`. Each embeds `a58701faab0ecc376113ddcb09bfece7f12723bd-dirty` in the application BIN. The four Arduino links use managed PlatformIO Core 6.2.0, pioarduino 55.03.311 and Arduino 3.3.11. The native links use ESP-IDF 5.5.5. Both use Espressif GCC 14.2.0 (20260121). All profiles were built under `build/p38c/` and refreshed after the common source was frozen. The commands and package-cache settings are in the [stage report](reports/prompt_38.md#verification-commands).

| Backend | Target and profile | Address mask | Application ELF SHA-256 | Application BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Arduino | esp32s2, 100 kHz | 1 | `742159a7441918ea30b253b9a48a8c552281965d2e4fbf8a9c3d459f88179324` | `2ae67ad01cd623a33d2f9c00f622ebf33760bc6efb93432bd898a94bf6b00e70` |
| Arduino | esp32s3, 100 kHz | 1 | `d3ce98ad99e95fa9fc17cf518fbd8ec2a74f2b9e0b9da305e39abd61bb39c92d` | `b45f59b1059d40e90189a82e08a76afbc23c28ac81aa399f46b37a0eedb66a78` |
| Arduino | esp32s2, 39,063 Hz | 1 | `70b16af84437357a3f66d2f4838b8b69557d6832aab55a9d026115c13f6e7429` | `5692d125a0cf37c2c2023715174897dba2f93e0c881d8f63d54a068e4b41c5c0` |
| Arduino | esp32s3, 1 kHz | 3 | `706b105a44b03c2becd4a6208357887fc1e679b0c912683c3209928d2c0f1cbc` | `5a021be8a369aa367bc911f989cb33d772fe26233b3abcdb75f2f0a2d0a3f169` |
| IDF | esp32s2, 100 kHz | 1 | `4225e6cd9e1df02216f84d39c0741667c296a7585c6aee101665625d72131322` | `3541bb3891fbb4534d314ea8ab9534699f4fb37345924000e40a1acb3aa2a89e` |
| IDF | esp32s3, 100 kHz | 1 | `c47d37ad319ff413cecc707df6b18e75d37e50b01ff10728e233fb6b25ca43f2` | `f7343e508a0818ff695149710b3bf690944449469a354c5da5db058ba6e0ae47` |
| IDF | esp32s3, 100 kHz | 3 | `304cbbf45c9d92291640204c05d3e153439bbff384aeb785f0d53b447e0d18e1` | `f293cb24cad2601ddd85024898a8804ecbc1830b940ddcfe3a8f4f3cd2a63243` |

Arduino application artifacts are `build/p38c/{default,edges}/build/{esp32s2dev,esp32s3dev}/firmware.{elf,bin}`. Native artifacts are `build/p38c/basic-<target>-<second>/tmp11x_observation.{elf,bin}`, where `second` is 0 or 1. The build verifier checked each BIN's chip ID, embedded source stamp, and ELF digest at offset 0xB0. The object inventories contain all three common CLI translation units. Each linked ELF contains the parser, owner service, retained-result route and backend entry points. Native compile commands contain no Arduino sources. Full local records are under `build/p38c/images.json`. The phase-b images and inventory remain under `build/p38/`.

A separate console test drove three framed requests through the actual shared firmware pump using the host device fixture. With TX stalled, the boot header remained queued and the sensor saw zero transfers. After job admission the owner serviced the deadline under a second output stall. Three-byte writes then delivered the requests and terminals in order, preserving an input suffix across frames.

Clean-source acceptance must refresh the hashes for the resulting revision. Stage 40 also requires a matching runner and a directly verified fixture grant. Stage 42/43 repeat affected links after source or toolchain changes. Physical USB delivery, sensor operation, hard transfer time and post-fault quiescence have no bench result in this handoff.

## Shared-core compatibility links

The updated cancellation evidence is part of the public driver. ESP-IDF 5.5.5 linked the two standalone minimal consumers (S2 and S3) and the separate P4 default, single-device and optional-peer profiles on the phase-b core with source stamp `0af7a355d534d032cff39b1e81d65cac68682b87-dirty`. Phase c rechecked their stored hashes and embedded ELF digests. Its edits affect the example CLI and host fixture only. The seven CLI images above are the runner candidates. These five compatibility links exercise separate applications. Their compile inventories contain the updated core and exclude the shared CLI.

The checks ran `build/p38/minimal.ps1 minimal esp32s2` and `esp32s3`, and `build/p38/p4.ps1 default`, `OFF` and `ON`, using the stage 52 cache and profile settings with output redirected to `build/p38/`. The ON input contained the 14 pinned TMP1x2 blobs from `0791429f8fce1170e2082f1b011456fc461318b8`. The P4 verification inspected the linked board settings and boot refusal branch before bus open, peer symbols and UART console. Target headers, embedded source stamps and all five ELF/BIN digest pairs passed. Local results are in `build/p38/compatibility-images.json`. Physical transfer and waveform gates stay with stages 34 through 36.
