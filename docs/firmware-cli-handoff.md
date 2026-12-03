# Firmware CLI handoff

The ESP32-S2 and ESP32-S3 basic applications share the protocol-v1 parser, command table, job/watch scheduler and reply formatter with the native host fixture. Arduino uses Wire and USB CDC. Native IDF uses the synchronous I2C master driver and the chip-specific USB console. Both images start with a bus-silent TMP117 binding at 0x48. The optional second-address profile enables 0x49. An explicit command starts sensor traffic. [Protocol](cli-protocol.md) and [board connections](board-integration.md#arduino-observation-example).

## Matching an image

Use the session header or passive session-zero `version` bootstrap. Match `protocol=1`, source revision in `firmware`, target chip and embedded ELF SHA-256 in `build`. Check the downloaded application BIN against its own SHA-256. A fresh nonzero `session` identifies each boot. Commands that use a cached sensor identity or operation token must use the current session. A failed board setup leaves the device unbound and the address mask empty. An explicit `bind` can select only a configured route.

Both USB paths retain the suffix of partially accepted input and output and service cooperative jobs while output stalls. A successful endpoint write counts bytes queued locally. Sequence, checksum and terminal record checks detect missing or damaged replies on the host. The hardware-specific USB read APIs expose byte counts. Upstream endpoint loss visibility and electrical timing require fixture evidence.

## Accepted firmware builds

All seven protocol-v1 profiles linked from clean source at `e336b2b55118eea870c90e899425467c8a2d0514`. Each application BIN embeds that source revision and its ELF digest. The four Arduino profiles use managed PlatformIO Core 6.2.0, pioarduino 55.03.311 and Arduino 3.3.11. The three native profiles use ESP-IDF 5.5.5. Both use Espressif GCC 14.2.0 (20260121). [Stage 42 acceptance](reports/prompt_42.md#phase-d-acceptance)

| Backend | Target and profile | Address mask | Application ELF SHA-256 | Application BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Arduino | esp32s2, 100 kHz | 1 | `839954070c8947746f139c30c092b9c4ee058aa7983d1bdf5c3c0d1621deb407` | `a5b06ed4a65c7f497956259a0ce9e824a4491c471c7a073d6b1368957744aa69` |
| Arduino | esp32s3, 100 kHz | 1 | `d4b8c2ed87ed7f14b5b197314c1e1c5e2ef1c7201c881c6854a71db8becd42dd` | `72594fe466355a583f2b55a0791628ded5806b87b28021433acec7f9b0c58bee` |
| Arduino | esp32s2, 39,063 Hz | 1 | `c9756bb29174c92fe943c689eab140dd863f05ab1b8de9e23cf06cfe938dd14c` | `ef98456ef7ed160be68104cd946bb28c1dd2ca1e8782741b1051d0db95d9a28d` |
| Arduino | esp32s3, 1 kHz | 3 | `dc111229404912d25a887c66231fcc02e123002794d689306fb49b90dab74938` | `c18fca59449e1fb5f99b09c511c2511fa864ccb6493df645ace72f289e614b7f` |
| IDF | esp32s2, 100 kHz | 1 | `d5dce14a80f3da617eedb94e7181c434a3a5c9472c530f5f1765b2295fc537f9` | `e397c97f5761cdeaebfb61798aee0d72ab3ccf6bdbf5acfcd51cf9691d2c1c0c` |
| IDF | esp32s3, 100 kHz | 1 | `847fd8a7b4abd754e7752cf4a940f8446ce47dd276a7c67f1ba22ad087d9e202` | `d46f0702f2ff360785423d9b7a7e88b794b4b46a38aa333c1f8c76d73361b3ad` |
| IDF | esp32s3, 100 kHz | 3 | `4788808a648cf332f2af74116e8ee096e7daab051982ff5a8df76db66358e6cd` | `40d7c72ed02f69109f0c519e84a4be0dc19e7ec6934196366d7a77ba517885fc` |

Arduino application artifacts are `build/p42-e336b2b/{default,edges}/build/{esp32s2dev,esp32s3dev}/firmware.{elf,bin}`. Native artifacts are `build/p42-e336b2b/basic-<target>-<second>/tmp11x_observation.{elf,bin}`, where `second` is 0 or 1. The inventory is `build/p42-e336b2b/images.json`. All seven BINs passed chip ID, source stamp and embedded ELF digest checks. Each ELF contains the shared parser, job service, result retrieval and its backend entry points. Both S2 Arduino entry objects call the TinyUSB CDC FIFO directly. Earlier image inventories remain at `build/p53/images.json` for `cab6b38` and in `build/p38d/` for stage 38. [Stage 53 acceptance](reports/prompt_53.md#phase-d-acceptance) and [stage 38 acceptance](reports/prompt_38.md#phase-d-acceptance).

A separate console test drove three framed requests through the actual shared firmware pump using the host device fixture. With TX stalled, the boot header remained queued and the sensor saw zero transfers. After job admission the owner serviced the deadline under a second output stall. Three-byte writes then delivered the requests and terminals in order, preserving an input suffix across frames.

Stage 40 requires a matching runner and a directly verified fixture grant. Stage 43 owns the first remote integration checkpoint. Physical USB delivery, sensor operation, hard transfer time and post-fault quiescence await bench evidence.

## Stage 42 package consumer

The standalone S3 Arduino sketch reads the linked version and TMP117 capabilities.
The local-archive package consumer linked at `96634524`. The pinned GitHub acquisition remains blocked with WinError 10013. [Package commands and evidence](reports/prompt_42.md#package-and-consumer-qualification).

## Shared-core compatibility links

Five ESP-IDF 5.5.5 compatibility profiles linked from the same clean source `e336b2b55118eea870c90e899425467c8a2d0514`.
The P4 ON profile uses the 14 verified TMP1x2 blobs from `0791429f8fce1170e2082f1b011456fc461318b8`. Link checks verified the board topology, boot refusal before I²C open, UART console and peer symbols. The minimal S2/S3 examples link the portable core with the native adapter.

| Profile | Target | TMP1x2 linked | Application ELF SHA-256 | Application BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Minimal ESP-IDF | esp32s2 | No | `caef07ce97ca95351adbf418267da8bb22567df62076fc588ae1e33979a1dd71` | `2ab3cf49e64610bed70bb74d06737a4bc8e4adc3ae21890ad312f5e14ee98e31` |
| Minimal ESP-IDF | esp32s3 | No | `d753d7619c0bccc6e6fe52860c8561709a43508505e31407de0fa6382039e8fb` | `b521f263296e03d9b7053417ea0390c8864f91a1686e4bc732151e82aa0ff904` |
| Default, unconfigured pins | esp32p4 | No | `f59e8f289d6c65db0cac114715d0ef99235e3d5d637beafaedae85bcb905b3a4` | `e421e129ed6534dd33fd3a29c8245671a3f48ae308e175f9cfbee403e48706af` |
| Direct TMP117 | esp32p4 | No | `04f3249c2af43377bddbd3bf0319f68dc69c6fff141323122568efab809e6ce7` | `96e6b5644294e45c36c38527d7bcddb6f0acbb386e1c4a51c4d05e9e3effa558` |
| Routed TMP117 and TMP102 | esp32p4 | Yes | `3109f3b662736bfaaa46448c758623b66ce2ed7acd2ac05d17ab69b29340e2ab` | `f79781aa331f6048b185dcd67f955692125980adb1760faa1720689b040f3f9b` |

Artifacts and build logs are under `build/p42-e336b2b/`. Minimal application artifacts are `minimal-<target>/tmp11x_minimal.{elf,bin}`. P4 application artifacts are `p4-<profile>/tmp11x_p4_shared_bus.{elf,bin}`, where `<profile>` is `default`, `OFF` or `ON`. The inventory is `build/p42-e336b2b/compatibility-images.json`. Earlier records remain under `build/p38/`. [Stage 42 verification](reports/prompt_42.md#phase-d-acceptance).
