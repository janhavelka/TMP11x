# Firmware CLI handoff

The ESP32-S2 and ESP32-S3 basic applications share the protocol-v1 parser, command table, job/watch scheduler and reply formatter with the native host fixture. Arduino uses Wire and USB CDC. Native IDF uses the synchronous I2C master driver and the chip-specific USB console. Both images start with a bus-silent TMP117 binding at 0x48. The optional second-address profile enables 0x49. An explicit command starts sensor traffic. [Protocol](cli-protocol.md) and [board connections](board-integration.md#arduino-observation-example).

## Matching an image

Use the session header or passive session-zero `version` bootstrap. Match `protocol=1`, source revision in `firmware`, target chip and embedded ELF SHA-256 in `build`. Check the downloaded application BIN against its own SHA-256. A fresh nonzero `session` identifies each boot. Commands that use a cached sensor identity or operation token must use the current session. A failed board setup leaves the device unbound and the address mask empty. An explicit `bind` can select only a configured route.

Both USB paths retain the suffix of partially accepted input and output and service cooperative jobs while output stalls. A successful endpoint write counts bytes queued locally. Sequence, checksum and terminal record checks detect missing or damaged replies on the host. The hardware-specific USB read APIs expose byte counts. Upstream endpoint loss visibility and electrical timing require fixture evidence.

## Accepted firmware builds

**Pending audit 53 acceptance.** The current CLI and runner verify continuous-fresh job evidence and command-local write counts. The Arduino S2 receive path also changed. Phase d must replace the seven stage 38 image identities below with clean links before serial qualification. The stage 38 images are retained for audit.

All seven stage 38 profiles linked from clean source at `13cc373406bae709e18f16f945184f205ccf53ef`. Each application BIN embeds that exact revision followed by NUL. The four Arduino links use managed PlatformIO Core 6.2.0, pioarduino 55.03.311 and Arduino 3.3.11. The three native links use ESP-IDF 5.5.5. Both use Espressif GCC 14.2.0 (20260121). The commands and package-cache settings are in the [stage report](reports/prompt_38.md#phase-d-acceptance).

| Backend | Target and profile | Address mask | Application ELF SHA-256 | Application BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Arduino | esp32s2, 100 kHz | 1 | `a62bb0101a028b57a2b20f0f8bd508c4d6ff06a118cd0eb73b93a56d6bfe2d32` | `41485f33a613833749990889ae2a271c2d2e07c137d010c706221035c850b8f5` |
| Arduino | esp32s3, 100 kHz | 1 | `38e04995e6637830624dfa1ff59e57741c3c48a76bb68bf53048670f9ab554c1` | `96e50c079d85d0249f55b2241f2e9b49f28f663709741e1aa95f963cc5f0dd0b` |
| Arduino | esp32s2, 39,063 Hz | 1 | `2077e4a5cef91c57323e183b5e6c909a2caedc31f7532af8f1ecacd22ba5d051` | `d7e68ee2908f7ccefcefc31475c0eb6ea9047df8f1376a05b5126e956b1c7f39` |
| Arduino | esp32s3, 1 kHz | 3 | `1fb5a68740f328584111dcdcbde8906091715366112cd901993394e163e318fb` | `e4c1caad1c58db2c45029c3e06ede95391ac27d3e71b2be27aac3713747a1a34` |
| IDF | esp32s2, 100 kHz | 1 | `d8b921fe5e7f8d03026f00ad2aa5c3f70d617a5a2ce7ce4cf817e78d0d137a68` | `55f0f872a725d500f1ef761d00e4e5133c1afa0c04f36637bfc74198d455e07a` |
| IDF | esp32s3, 100 kHz | 1 | `6c5942eda32421c62b8fefdf59a884fb936bdaa087d8ff38de974e6bc5bf55fe` | `f7cc011ded170519fba986e64deda3e3d83d09106557d5db56bb3c7dd94b9116` |
| IDF | esp32s3, 100 kHz | 3 | `b561db8a15c71b35dbee5fa99aee1e1e7d7bcffdd85e8cef05251cd69b34ecc4` | `56007bfcd039e29849c179c3b18dd2623cd5c647e487fc6bdbdd3de602ace35d` |

Arduino application artifacts are `build/p38d/{default,edges}/build/{esp32s2dev,esp32s3dev}/firmware.{elf,bin}`. Native artifacts are `build/p38d/basic-<target>-<second>/tmp11x_observation.{elf,bin}`, where `second` is 0 or 1. The verifier checked the chip ID, source stamp and ELF digest at offset 0xB0 in each BIN. The object inventories contain all three common CLI translation units. Each ELF contains the parser, owner service, retained-result route and backend entry points. The native compile inventory confirms the dedicated IDF sources and target USB console. All seven local records are in `build/p38d/images.json`. The phase-b and phase-c images and inventories remain under `build/p38/` and `build/p38c/`.

A separate console test drove three framed requests through the actual shared firmware pump using the host device fixture. With TX stalled, the boot header remained queued and the sensor saw zero transfers. After job admission the owner serviced the deadline under a second output stall. Three-byte writes then delivered the requests and terminals in order, preserving an input suffix across frames.

Stage 40 requires a matching runner and a directly verified fixture grant. Stages 42 and 43 repeat affected links after source or toolchain changes. Physical USB delivery, sensor operation, hard transfer time and post-fault quiescence await bench evidence.

## Shared-core compatibility links

The updated cancellation evidence is part of the public driver. ESP-IDF 5.5.5 linked the two standalone minimal consumers (S2 and S3) and the separate P4 default, single-device and optional-peer profiles on the phase-b core with source stamp `0af7a355d534d032cff39b1e81d65cac68682b87-dirty`. Phase c rechecked their stored hashes and embedded ELF digests. Its edits affect the example CLI and host fixture only. Stage 53 phase d owns the current runner candidates. These minimal and P4 records identify their earlier core revision. These five compatibility links exercise separate applications. Their compile inventories contain the updated core and exclude the shared CLI.

The checks ran `build/p38/minimal.ps1 minimal esp32s2` and `esp32s3`, and `build/p38/p4.ps1 default`, `OFF` and `ON`, using the stage 52 cache and profile settings with output redirected to `build/p38/`. The ON input contained the 14 pinned TMP1x2 blobs from `0791429f8fce1170e2082f1b011456fc461318b8`. The P4 verification inspected the linked board settings and boot refusal branch before bus open, peer symbols and UART console. Target headers, embedded source stamps and all five ELF/BIN digest pairs passed. Local results are in `build/p38/compatibility-images.json`. Physical transfer and waveform gates stay with stages 34 through 36.
