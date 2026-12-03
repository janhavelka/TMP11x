# Firmware CLI handoff

The ESP32-S2 and ESP32-S3 basic applications share the protocol-v1 parser, command table, job/watch scheduler and reply formatter with the native host fixture. Arduino uses Wire and USB CDC. Native IDF uses the synchronous I2C master driver and the chip-specific USB console. Both images start with a bus-silent TMP117 binding at 0x48. The optional second-address profile enables 0x49. An explicit command starts sensor traffic. [Protocol](cli-protocol.md) and [board connections](board-integration.md#arduino-observation-example).

## Matching an image

Use the session header or passive session-zero `version` bootstrap. Match `protocol=1`, source revision in `firmware`, target chip and embedded ELF SHA-256 in `build`. Check the downloaded application BIN against its own SHA-256. A fresh nonzero `session` identifies each boot. Commands that use a cached sensor identity or operation token must use the current session. A failed board setup leaves the device unbound and the address mask empty. An explicit `bind` can select only a configured route.

Both USB paths retain the suffix of partially accepted input and output and service cooperative jobs while output stalls. A successful endpoint write counts bytes queued locally. Sequence, checksum and terminal record checks detect missing or damaged replies on the host. The hardware-specific USB read APIs expose byte counts. Upstream endpoint loss visibility and electrical timing require fixture evidence.

## Accepted firmware builds

All seven protocol-v1 profiles linked from clean source at `cab6b38db9a05fada412c651a8921442f0e2c1c0`. Each application BIN embeds that source revision and its ELF digest. The four Arduino profiles use managed PlatformIO Core 6.2.0, pioarduino 55.03.311 and Arduino 3.3.11. The three native profiles use ESP-IDF 5.5.5. Both use Espressif GCC 14.2.0 (20260121). [Stage 53 acceptance](reports/prompt_53.md#phase-d-acceptance)

| Backend | Target and profile | Address mask | Application ELF SHA-256 | Application BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Arduino | esp32s2, 100 kHz | 1 | `546bf201355db6157b2f9467274956cbf26a2c52d5035d5c710d7d6b229033c0` | `1ca0940ba47b3ac22328510b5e6d0f79c775990f1d1202ebd36feb00cd948eb3` |
| Arduino | esp32s3, 100 kHz | 1 | `678662ea2a6684178845e1ae6ae258e5367b814196415dc1607132c35330dcd2` | `9309a27267b8961c3619401554238f17cb5aae8eeaf8267c457732ddd630c19f` |
| Arduino | esp32s2, 39,063 Hz | 1 | `7e0581aa3a8e9aa05b4c9cbbd264b4a6bc4c1291af83e2b60e2ca1a8df648ec9` | `9a90383d203fb65aae1dd436a0fe7b30419c2bc763e5ee6a40602d9982a70aa3` |
| Arduino | esp32s3, 1 kHz | 3 | `2e2a35235e07fc3df1bc8593b6fb556f727ead5665eee7f659710680b479a2dd` | `a82c719af8d5c2729d402f372bb65a8250f939fd3b957d9c7c6fb3c20ab73877` |
| IDF | esp32s2, 100 kHz | 1 | `7dc07d294b6fb4114e1c2260ac27f1a86bdcf3f8e1e0c8bcf4a54320bcbbf2bd` | `8e8d7cc97e04c145b14cebf2434f817fab4fbd10abe67b0cc245480d342786fb` |
| IDF | esp32s3, 100 kHz | 1 | `998b475e18be67667857a06b980f21ad725c539e5b8563b0572edd4e0d14ecc0` | `d6916ceaf2ae445f5bbffe6d6f56dea8fb16be1ee299e24f662cb286bae3526c` |
| IDF | esp32s3, 100 kHz | 3 | `e5754f860abb4f698153ea7726d5c97b336eec64ed777e3afebc1b64cf8dc419` | `f3c6f5390ff175966dac6d5bfbb98cd8e9acdff181943afe0e019ac25716c00f` |

Arduino application artifacts are `build/p53/{default,edges}/build/{esp32s2dev,esp32s3dev}/firmware.{elf,bin}`. Native artifacts are `build/p53/basic-<target>-<second>/tmp11x_observation.{elf,bin}`, where `second` is 0 or 1. The inventory is `build/p53/images.json`. All seven BINs passed chip ID, source stamp and embedded ELF digest checks. Each ELF contains the shared parser, job service, result retrieval and its backend entry points. Both S2 Arduino entry objects call the TinyUSB CDC FIFO directly. Stage 38 images and their inventory remain in `build/p38d/`. [Historical build record](reports/prompt_38.md#phase-d-acceptance)

A separate console test drove three framed requests through the actual shared firmware pump using the host device fixture. With TX stalled, the boot header remained queued and the sensor saw zero transfers. After job admission the owner serviced the deadline under a second output stall. Three-byte writes then delivered the requests and terminals in order, preserving an input suffix across frames.

Stage 40 requires a matching runner and a directly verified fixture grant. Stages 42 and 43 repeat affected links after source or toolchain changes. Physical USB delivery, sensor operation, hard transfer time and post-fault quiescence await bench evidence.

## Stage 42 package consumer

The standalone S3 Arduino sketch reads the linked version and TMP117
capabilities. Its local-archive link covers the package consumer at
`96634524`; the pinned GitHub acquisition is blocked. The seven CLI image
identities above still refer to `cab6b38`. The stage 42 changes affect native
CMake packaging and a separate Arduino application. The CLI, adapters and
IDF component sources used by those seven images are unchanged in this
package checkpoint. The subsequent documentation edits annotate public headers.
Refresh firmware source stamps and link evidence on the final stage 42
revision before recording new image identities. [Package commands and evidence](reports/prompt_42.md#package-and-consumer-qualification).

## Shared-core compatibility links

Stage 38 also linked two minimal ESP-IDF consumers (S2 and S3) and three P4 profiles (default, single-device and optional-peer) on source stamped `0af7a355d534d032cff39b1e81d65cac68682b87-dirty`. Stage 38 phase c verified their stored hashes and embedded ELF digests. Those five records cover the earlier core and its cancellation evidence. Stage 53 added job readiness evidence and rebuilt the seven CLI applications listed above.

The checks ran `build/p38/minimal.ps1 minimal esp32s2` and `esp32s3`, and `build/p38/p4.ps1 default`, `OFF` and `ON`, using the stage 52 cache and profile settings with output redirected to `build/p38/`. The ON input contained the 14 pinned TMP1x2 blobs from `0791429f8fce1170e2082f1b011456fc461318b8`. The P4 verification inspected the linked board settings and boot refusal branch before bus open, peer symbols and UART console. Target headers, embedded source stamps and all five ELF/BIN digest pairs passed. Local results are in `build/p38/compatibility-images.json`. Physical transfer and waveform gates stay with stages 34 through 36.
