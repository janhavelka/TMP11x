# Firmware CLI handoff

The ESP32-S2 and ESP32-S3 basic applications share the protocol-v1 parser, command table, job/watch scheduler and reply formatter with the native host fixture. Arduino uses Wire and USB CDC. Native IDF uses the synchronous I2C master driver and the chip-specific USB console. Both images start with a bus-silent TMP117 binding at 0x48. The optional second-address profile enables 0x49. An explicit command starts sensor traffic. [Protocol](cli-protocol.md) and [board connections](board-integration.md#arduino-observation-example).

## Matching an image

Use the session header or passive session-zero `version` bootstrap. Match `protocol=1`, source revision in `firmware`, target chip and embedded ELF SHA-256 in `build`. Check the downloaded application BIN against its own SHA-256. A fresh nonzero `session` identifies each boot. Commands that use a cached sensor identity or operation token must use the current session. A failed board setup leaves the device unbound and the address mask empty. An explicit `bind` can select only a configured route.

Both USB paths retain the suffix of partially accepted input and output and service cooperative jobs while output stalls. A successful endpoint write counts bytes queued locally. Sequence, checksum and terminal record checks detect missing or damaged replies on the host. The hardware-specific USB read APIs expose byte counts. Upstream endpoint loss visibility and electrical timing require fixture evidence.

## Phase b build evidence

All seven protocol-v1 profiles linked on the working tree based on `0af7a355d534d032cff39b1e81d65cac68682b87`. Each embeds `0af7a355d534d032cff39b1e81d65cac68682b87-dirty` in the application BIN. The four Arduino links use managed PlatformIO Core 6.2.0, pioarduino 55.03.311 and Arduino 3.3.11. The native links use ESP-IDF 5.5.5. Both use Espressif GCC 14.2.0 (20260121). All profiles were built under `build/p38/` and refreshed after the common source was frozen. The commands and package-cache settings are in the [stage report](reports/prompt_38.md#verification-commands).

| Backend | Target and profile | Address mask | Application ELF SHA-256 | Application BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Arduino | esp32s2, 100 kHz | 1 | `bba0f25e75fedb9b3d3a96c0a13c4b4d92434b6d7f3c2fe0f8855eb7460e42d5` | `72aea81e57519140cc5b15557648e297f0910d7a9713c03725d4fa4448c47440` |
| Arduino | esp32s3, 100 kHz | 1 | `8e7c6c18a43dfde6e1c664da9538b0188e0e2c4f863a9658b51a3e3de694a67f` | `0486496f9a80736b9103967b0c626ebd724a0362259710ac39276c27bd79cda3` |
| Arduino | esp32s2, 39,063 Hz | 1 | `8d9b4074ef1f92023038861731319ea011aca3141a44b488f892d3b9d6000f8d` | `c1ea33adcb846dc183d77165ed0b94b7f88b265b99e2d048c43f6d6bf9889df8` |
| Arduino | esp32s3, 1 kHz | 3 | `b2d856229f17136351e3857337487627ea2a995d457a864d2d21ca0abd59c5cb` | `4e8e04127ad6bfd01275fcb3673bfa6db857829aa2cac7d0fba2271a154b2428` |
| IDF | esp32s2, 100 kHz | 1 | `e19168d06028c5c68455835e9bd2d44bafb38f3681617f7e3a94f3b49ca6b9c9` | `2a25d8ea76dc91dafd5264d9f25149e83cc4d727d0b2cf8774817a4663bd97a0` |
| IDF | esp32s3, 100 kHz | 1 | `0fa3dd9f800f612cede6019392269969f9fa498fe2bf332848c91801262d3351` | `7b71257a226061ae30d1c46ba274f1527006d7f595f477f84fdc78566459e0f3` |
| IDF | esp32s3, 100 kHz | 3 | `80b5b35f564f3ce2b1c7e87224a362915c72a7a395a634869c56f3fe7a4bac42` | `2b8662f6a176521188982a5847459ab8c9b133f3080d7f2b0f4997bb3a2b4fe7` |

Arduino application artifacts are `build/p38/{default,edges}/build/{esp32s2dev,esp32s3dev}/firmware.{elf,bin}`. Native artifacts are `build/p38/basic-<target>-<second>/tmp11x_observation.{elf,bin}`, where `second` is 0 or 1. The build verifier checked each BIN's chip ID, embedded source stamp, and ELF digest at offset 0xB0. The object inventories contain all three common CLI translation units. Each linked ELF contains the parser, owner service, retained-result route and backend entry points. Native compile commands contain no Arduino sources. Full local records are under `build/p38/images.json`.

A separate console test drove three framed requests through the actual shared firmware pump using the host device fixture. With TX stalled, the boot header remained queued and the sensor saw zero transfers. After job admission the owner serviced the deadline under a second output stall. Three-byte writes then delivered the requests and terminals in order, preserving an input suffix across frames.

Clean-source acceptance must refresh the hashes for the resulting revision. Stage 40 also requires a matching runner and a directly verified fixture grant. Stage 42/43 repeat affected links after source or toolchain changes. Physical USB delivery, sensor operation, hard transfer time and post-fault quiescence have no bench result in this handoff.

## Shared-core compatibility links

The updated cancellation evidence is part of the public driver. ESP-IDF 5.5.5 linked the two standalone minimal consumers (S2 and S3) and the separate P4 default, single-device and optional-peer profiles on the same edited core. The seven CLI images above are the runner candidates. These five compatibility links exercise separate applications. Their compile inventories contain the updated core and exclude the shared CLI.

The checks ran `build/p38/minimal.ps1 minimal esp32s2` and `esp32s3`, and `build/p38/p4.ps1 default`, `OFF` and `ON`, using the stage 52 cache and profile settings with output redirected to `build/p38/`. The ON input contained the 14 pinned TMP1x2 blobs from `0791429f8fce1170e2082f1b011456fc461318b8`. The P4 verification inspected the linked board settings and boot refusal branch before bus open, peer symbols and UART console. Target headers, embedded source stamps and all five ELF/BIN digest pairs passed. Local results are in `build/p38/compatibility-images.json`. Physical transfer and waveform gates stay with stages 34 through 36.
