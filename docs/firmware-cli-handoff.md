# Firmware CLI handoff

The ESP32-S2 and ESP32-S3 basic applications share the protocol-v1 parser, command table, job/watch scheduler and reply formatter with the native host fixture. Arduino uses Wire and USB CDC. Native IDF uses the synchronous I2C master driver and the chip-specific USB console. Both images start with a bus-silent TMP117 binding at 0x48. The optional second-address profile enables 0x49. An explicit command starts sensor traffic. [Protocol](cli-protocol.md) and [board connections](board-integration.md#arduino-observation-example).

## Matching an image

Use the session header or passive session-zero `version` bootstrap. Match `protocol=1`, source revision in `firmware`, target chip and embedded ELF SHA-256 in `build`. Check the downloaded application BIN against its own SHA-256. A fresh nonzero `session` identifies each boot. Commands that use a cached sensor identity or operation token must use the current session. A failed board setup leaves the device unbound and the address mask empty. An explicit `bind` can select only a configured route.

Both USB paths retain the suffix of partially accepted input and output and service cooperative jobs while output stalls. A successful endpoint write counts bytes queued locally. Sequence, checksum and terminal record checks detect missing or damaged replies on the host. The hardware-specific USB read APIs expose byte counts. Upstream endpoint loss visibility and electrical timing require fixture evidence.

## Accepted firmware builds

All seven protocol-v1 profiles linked from clean source at `64115f5702c74998560db733f97045cfffbb77ae`. Each application BIN embeds that source revision and its ELF digest. The four Arduino profiles use managed PlatformIO Core 6.2.0, pioarduino 55.03.311 and Arduino 3.3.11. The three native profiles use ESP-IDF 5.5.5. Both use Espressif GCC 14.2.0 (20260121). [Stage 55 acceptance](reports/prompt_55.md#phase-d-acceptance)

| Backend | Target and profile | Address mask | Application ELF SHA-256 | Application BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Arduino | esp32s2, 100 kHz | 1 | `4c87ad1565991864384104cfa9be63504dcf9f22a8f37b93254fc9f105d40bd7` | `3b4807c57353450bdb4bcaeacda7ff72a960b01e787cf14305d6ff0970cdcad8` |
| Arduino | esp32s3, 100 kHz | 1 | `7a50f0f6385dc8aa3dc8c607064f2922709b86cc421bd5462d5d7ec4410915e2` | `563e0db02a05ef7eba1400e5941236759aaab0b4e492d7528531e6028a187df0` |
| Arduino | esp32s2, 39,063 Hz | 1 | `b56c9eb962c737bf2c26b1bee6ad6b044ba8dd57c87926a875cc04ba870f3ba2` | `7080003faecc3a8ea78f82bfdcc586be536a9727ec7e730faedf6eb38ff2f37f` |
| Arduino | esp32s3, 1 kHz | 3 | `52e36bb07b2598f4b239cc32a9d972b1a5c0b08133d0c732695e9b56368f1460` | `0b8c66eff63687f6c811cca6899e028366ce2e300252ee07d4fc608db7ce0246` |
| IDF | esp32s2, 100 kHz | 1 | `3d61a3fb2179d56f83c43d2c767d7ce072be7c3299f3b2fc0a91583f1a3d3861` | `eae356f19e99ef77518d9aedac7635f7d45422da1c10573f5169a275ac377a22` |
| IDF | esp32s3, 100 kHz | 1 | `012e242f40c845a3010c7bd02ad76fae8ddeef344439a4cc8432398dafa22ff2` | `2ab47ed453730df1915967b55f652727b9c8a07e232b8fb896af41be7fb94d9e` |
| IDF | esp32s3, 100 kHz | 3 | `f5f387777b741c0d67f12fe2bb093b1147723ff1ba89d0d970dc1b7f18853005` | `ee6e491b86d1d341cc38ff478b0340ac8e40b3942b96c8e106e76cd94fd0c770` |

Arduino application artifacts are `build/p55-64115f5/{default,edges}/build/{esp32s2dev,esp32s3dev}/firmware.{elf,bin}`. Native artifacts are `build/p55-64115f5/basic-<target>-<second>/tmp11x_observation.{elf,bin}`, where `second` is 0 or 1. The inventory is `build/p55-64115f5/images.json`. All seven BINs passed chip ID, source stamp and embedded ELF digest checks. Each ELF contains the shared parser, job service, result retrieval and its backend entry points. Both S2 Arduino entry objects call the TinyUSB CDC FIFO directly. Both stage 42 inventories remain in `build/p42-e336b2b/`. Earlier image inventories remain at `build/p53/images.json` for `cab6b38` and in `build/p38d/` for stage 38. [Stage 53 acceptance](reports/prompt_53.md#phase-d-acceptance) and [stage 38 acceptance](reports/prompt_38.md#phase-d-acceptance).

A separate console test drove three framed requests through the actual shared firmware pump using the host device fixture. With TX stalled, the boot header remained queued and the sensor saw zero transfers. After job admission the owner serviced the deadline under a second output stall. Three-byte writes then delivered the requests and terminals in order, preserving an input suffix across frames.

Stage 40 requires a matching runner and a directly verified fixture grant. Stage 43 owns the first remote integration checkpoint. Physical USB delivery, sensor operation, hard transfer time and post-fault quiescence await bench evidence.

## Stage 42 package consumer

The standalone S3 Arduino sketch reads the linked version and TMP117 capabilities.
The sketch linked from the independently packed `64115f5` archive. Downloading its pinned GitHub dependency (`96634524`) remains blocked by WinError 10013. [Package acceptance](reports/prompt_55.md#phase-d-acceptance).

## Shared-core compatibility links

Five ESP-IDF 5.5.5 compatibility profiles linked from the same clean source `64115f5702c74998560db733f97045cfffbb77ae`.
The P4 ON profile uses the 14 verified TMP1x2 blobs from `0791429f8fce1170e2082f1b011456fc461318b8`. Link checks verified the board topology, boot refusal before I²C open, UART console and peer symbols. The minimal S2/S3 examples link the portable core with the native adapter.

| Profile | Target | TMP1x2 linked | Application ELF SHA-256 | Application BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Minimal ESP-IDF | esp32s2 | No | `667bf26442894df54f623a478e27f0eb801d50bd71a8961af39d52dd898cb814` | `a8dabfb4797c13293ac23aa8447b31008e76f004e6546966d1515ba06e3e3300` |
| Minimal ESP-IDF | esp32s3 | No | `32847adb382f508b699ef913dcbe8dcaaf3428eb0d40fedf3bf0b02a309558dc` | `4cc136f31ac021562f969d9dd6ef69b2f80d9f17253eec956aa798deee49171a` |
| Default, unconfigured pins | esp32p4 | No | `787ff69bb774832c74a18e40456ef70b8cefd07bfa5f4e0ec42a32221b244872` | `75a2bbfe651ee3931cdc0d19f97d91cdb3465f4eb49240b369be37412fc32122` |
| Direct TMP117 | esp32p4 | No | `33fa29a95aec728bab6b94a8ccf4a10f965baa3143cbd202ce0d418cbedcd4ca` | `d1f032b9e44d0f94dc0899a8658543097300ed2ab0fafd8b525a8e196db55bad` |
| Routed TMP117 and TMP102 | esp32p4 | Yes | `4611508f521671d2cc4eceef548f0ce94c9aae7c9456aeadbf5a30e0928cc0c7` | `80a198771bfd4b9bca2441abc49c6eeef135e1ca1e056642c23f7f20b78dc0cd` |

Artifacts and build logs are under `build/p55-64115f5/`. Minimal application artifacts are `minimal-<target>/tmp11x_minimal.{elf,bin}`. P4 application artifacts are `p4-<profile>/tmp11x_p4_shared_bus.{elf,bin}`, where `<profile>` is `default`, `OFF` or `ON`. The inventory is `build/p55-64115f5/compatibility-images.json`. Earlier records remain under `build/p38/`. [Stage 55 verification](reports/prompt_55.md#phase-d-acceptance).

## Stage 43 integration

The hosted workflow builds the seven CLI and five compatibility profiles.
For each application it checks the chip ID, embedded source revision and ELF
digest against the linked files, and logs both ELF and BIN hashes. The CLI
images also carry the observation, job-admission and write-attempt fields.
During workflow preparation the local checker matched all 12 published
pairs above. Fresh local S2 minimal, S2 CLI and Arduino S3 boundary links
carry source revision `00a1e7a7468f61dbb251d586a1df04cc2f50c74b`.
Remote run and job evidence is pending the workflow commit. [Stage 43 checks](reports/prompt_43.md#focused-verification)
