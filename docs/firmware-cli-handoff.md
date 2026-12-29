# Firmware CLI handoff

The ESP32-S2 and ESP32-S3 observation applications use protocol 2 and
share the parser, command table, job and watch scheduler and reply
formatter with the native host fixture. Arduino uses Wire and native
ESP-IDF uses the synchronous I²C master driver. Both use USB CDC on S2
and USB Serial/JTAG on S3. Default images bind a TMP117 at `0x48`
without bus traffic. Other profiles add `0x49` or bind at `0x4B`.
An explicit command starts sensor traffic. See the [protocol](cli-protocol.md)
and [board connections](board-integration.md#arduino-observation-example).

## Matching an image

The [runner](cli-protocol.md#runner-protocol-selection) selects the wire
version from the accepted image before sending the first request. The
[inventory](accepted-images.json) retains the v1 records and two v2 sets.
For S3 `address` and `bench`, match the source and both digests before
selecting the manifest for [`4f5cd36`](#s3-timing-builds) or
[`b62529f`](#reviewed-v2-applications). These builds share profile names
and rates. Keep the bootloader, partition table and application together
with their original flash set.

New board builds and the [compiled host fixture](testing.md#run-the-compiled-cli-fixture)
with `--protocol 2` support [`unique-id`](cli-observations.md#raw-unique-id-words),
[verify-only adoption](cli-protocol.md#verify-only-adoption) and
[witnessed power-on capture](cli-protocol.md#witnessed-power-on-capture).
These routes belong to `observe`. Historical v1 builds use `eeprom`
for the same raw words. Serial `--adopt` requires a v2 observation
image and an explicit candidate. Serial `--power-on-image` additionally
requires exclusive scope and the owner's reload assertions. It runs
without the usual CONFIG and TEMP baseline. Both selections reject v1
before port open. No reload or programming authority follows from either.

The [retained TEMP check](cli-protocol.md#retained-temp) requires v2
with both `observe` and `retained-temp` image classes. The runner checks
the image before opening a port and the live receive capability before
sensor access. It requires exclusive observation scope on the direct
route. Only the separate S3 [`retained` jobs](#protocol-2-receipts)
enable this board callback. The host fixture enables its receive callback separately.

The [trigger-only route](cli-protocol.md#trigger-only-one-shot) requires
a v2 image with `observe` and `trigger-only`.
The host runner requires an exclusive observation and volatile grant,
an explicit quiescence assertion and successful adoption in shutdown.
The v1 `volatile-cycle` class never admits this route. Keep the existing
managed `oneshot` and observation campaigns separate.

[Unverified addressed reset](cli-protocol.md#unverified-addressed-reset)
requires a v2 image with `observe` and `addressed-reset`.
Verified `--campaign reset` uses the original v1 `volatile-cycle`
route or, on v2, also requires `addressed-reset`. The separate
[THIGH trial](testing.md#witnessed-thigh-marker) needs both classes on
v2 and a fresh witnessed stored image. All three paths require
`observe`, `volatile`, `addressed-reset` and exclusive access in the grant.
Neither an image declaration nor a previous volatile trial authorizes reset.

Use the session header or passive session-zero `version` bootstrap. Match the inventory's `protocol`, source revision in `firmware`, target chip and embedded ELF SHA-256 in `build`. Check the downloaded application BIN against its own SHA-256. A fresh nonzero `session` identifies each boot. Commands that use a cached sensor identity or operation token must use the current session. A failed board setup leaves the device unbound and the address mask empty. An explicit `bind` can select only a configured route.

On Arduino, the observation console requires exclusive ownership of I²C0
from boot. If the random session ID is zero, the board starts neither
Wire nor the CLI. If the controller is already running, fails to open or reports
a different configured rate, `bus` reports a null rate and zero mask.
`xfer` returns `UNSUPPORTED`. Never treat that response as a zero-write
record. A later boot starts a separate history.

Native IDF basic and P4 owners also take one session draw and refuse
zero before I²C setup. For non-PROGRAM S3 profiles the sole USB reader
uses a 512-byte RX queue. If the bytes just read plus those still
waiting exceed 448, the next 64-byte packet might have been lost.
The CLI retires that stream before parsing the returned bytes. Restart
the controller and reconcile any outstanding operation before resuming.
This conservative limit applies even when no loss was observed. S2 and
the exclusive PROGRAM console have separate receive paths.

Both USB paths retain the suffix of partially accepted input and output and service cooperative jobs while output stalls. A successful endpoint write counts bytes queued locally. Sequence, checksum and terminal record checks detect missing or damaged replies on the host. The hardware-specific USB read APIs expose byte counts. Upstream endpoint loss visibility and electrical timing require fixture evidence.

## S3 timing builds

The S3 native IDF observation owner can drain up to four 64-byte USB
packets after one service step. It yields on short or stalled writes
and uses one packet during trace acquisition. This reduces the tick
waits per CONFIG reply while keeping the same transfer budget and
retaining partial replies. S2 and PROGRAM keep their previous policies.

Both S3 `address` and `bench` builds use the [trace linker script](../examples/esp32/trace-iram.ld)
to place the I²C master, HAL and selected diagnostic code in instruction
RAM. Check the linked map and application segments for `.iram0.trace`
between the vectors and regular instruction RAM code. This uses shared
internal memory. Some code still runs from flash. Native IDF also uses
[fixture settings](../examples/esp_idf/basic/sdkconfig.trace) for 240 MHz,
32 KiB instruction cache and size optimization. Use a fresh build directory
when changing profiles. No warm-up transfer is added. Every poll still
measures the complete diagnostic read against the original limits.

The [hosted run](https://github.com/janhavelka/TMP11x/actions/runs/51346516306)
for `4f5cd368687f5c40b5bd30e718f9d51f59ad846e` passed all eight jobs.
Four additional [protocol 2 receipts](accepted-images.json) cover only
these S3 profiles at 0x4B. The previous 25 v2 and 52 v1 records remain
unchanged. Check each `flash-set.json` SHA-256 below before upload.
The archive is `../_archive/TMP11x-timing-4f5cd36/BACKEND/esp32s3/PROFILE/`.

| Profile | Arduino | Native IDF |
|---|---|---|
| `address`, 100 kHz | `cac057c24ca39ba2a7dd6a334b86317997d0baca4939840be57ec5ae41436b95` | `b9f62048242418d025575cca270fa2beefcd1d20546abe9d957279f03705003c` |
| `bench`, 400 kHz | `724ad14194cfba82f341c62072994327c10c622876666ffa985519b7d1811959` | `58501b4bcb80f045726526cdc9c2436c63ca68c338128224eb6a083b62bda247` |

Both archive digests matched GitHub. All four BINs contained the
corresponding ELF digest and matched the linked vectors, trace and
regular instruction RAM bytes. Diagnostic, register transport, master
and HAL symbols landed in `.iram0.trace`, including Wire on Arduino.
This section starts at `0x40374404` (20,619 bytes) on Arduino and
`0x40378404` (16,751 bytes) on IDF. Use the
[separate physical plan](hil/2026-12-23-likal-coils-u2-com3/timing-plan.md)
for these images.

## Reviewed v2 applications

Start with the [offline recipes](testing.md#offline-chip-recipes).
The [accepted inventory](accepted-images.json) identifies 25 builds of
`b62529f080cd0f4656db17c29209ba3ba8eea0d5` by backend, target, job,
wire version, route classes, mask, bus rate and distinct ELF and BIN
SHA-256. These [hosted builds](https://github.com/janhavelka/TMP11x/actions/runs/51073050637)
replace the [stage 75 selection](https://github.com/janhavelka/TMP11x/blob/c18980bf1330201ea0c98463a15afd19a1280146/docs/accepted-images.json).
The stage 75 builds lack the S3 backlog checks and one-shot witness
refusals. Older `d0cf6e7` builds could continue applying a profile
after a revision change. Earlier `bd5d16c` builds also lack commands.
Keep previous results with their tested images. All 52 protocol 1 records remain
historical evidence.

| Backend | Configuration, address mask and rate | Fixture sets |
|---|---|---|
| Arduino S2 | `default` 1 at 100 kHz, `boundary` 8 at 39,063 Hz, `bench` 8 at 400 kHz | No S3 layout |
| Arduino S3 | `default` 1 at 100 kHz, `boundary` 3 at 1 kHz, eight direct jobs below | 8 |
| IDF S2 | `basic` 1 and `address` 8 at 100 kHz | No S3 layout |
| IDF S3 | `basic` 1 and `two-address` 3 at 100 kHz, eight direct jobs below | 8 |

Both backends use mask 8 for S3 `address`, `retained`, `dedicated`,
`broadcast`, `ara`, `program` and `program-reset` at 100 kHz and
`bench` at 400 kHz. Each has a separate checked 4 MiB manifest.
Use [the per-job settings](#protocol-2-receipts) and the original
manifest beside the matching receipt. Re-run
`python -B tools/check_fixture_flash.py DIRECTORY BACKEND PROFILE REVISION`
before selecting a set. No PROGRAM layout, bootloader, partition table
or application may be substituted across jobs. For a new build, repeat
the clean [Arduino](../.github/workflows/ci.yml) or [IDF](../scripts/ci_idf.py)
job and review its own receipt and flash set before import. A rebuild
may produce different digests even from identical sources.

Masks 1, 3 and 8 expose 48, 48/49 and 4B hex. V2 `--bind` can explicitly
select the BOM within the board's mask before traffic on a fresh boot.
It needs a [separate scope check](testing.md#serial-acquisition-and-dry-run).
There is no 4A job. To add one, first review the wiring and fixture,
provide a matching `TMP11X_ADDRESS=0x4A` build job and mask 4 checks,
then verify the link and admission as above. No routed segment, mux or
multiple-responder image is available. Use the host doubles for those
semantics. The fakes do not qualify electrical behavior.

Stage 44 verified the selected source and images offline. Any later
changes need [review and CI](prompts/HANDOFFS.md#physical-retests).
Physical use also requires a fixture-specific original grant and resolution
of applicable holds. Preserve the [stage 69
images](#stage-69-trace-images) for stage 70. Keep any v2 trace evidence
separate from that timing qualification.

The local archive is `../_archive/TMP11x-44-b62529f/BACKEND/TARGET/PROFILE/`
relative to this checkout. For each S3 fixture use the exact SHA-256
of `flash-set.json` below, then check the files it names. Use the
inventory for the corresponding ELF and application digests.

| S3 profile | Arduino manifest | Native IDF manifest |
|---|---|---|
| `address` | `46d6599144b91c43ca616cf3042bd0bc7563e26ed42eea34b6367af20b5d9dbe` | `5ea8c30f6a6c4b1eed552798cbb8af142284a135915217e19c2eb7c089bc6a86` |
| `retained` | `38ee1f40d38cb12052af06760c6211990e50d4e4ae606d0be99e7bf88a7daaae` | `2c9ca466a1bdc2c7eefff2505f3a0d821c2ca035c1f6625eb50e80b6b598a974` |
| `dedicated` | `a459d9bfadd98b7244b449e02b0ea2999b63eba5957d94a4c2c807c17ade0f7c` | `fd9373116e7948d4a67c15ee76f9cafa659cab334245a8941011c88e62c9c9f0` |
| `program` | `e38ddea4d7125f3b11b30496de6e912ba8ca0db01f0af68ce68e3897840597d9` | `eeb60e39b2a1634be4e6f1ed47156ac12c9605a04289762ec867d3a9e1547561` |
| `program-reset` | `433043e1e82f5aeeaa45dc029a1740987db5f225ea2fca1a9ab074ce5baf44e5` | `65fca93e27bf4636481be83520eec38677a9d7a5fa4e316959ea33b019f299f1` |
| `broadcast` | `52dabe6bc7289be713b0d4c02231e34f4a0787d2760faf50d304e158c1cde609` | `fe92b8a468cb202b290632497018491b7d5ccbb9eb67c59394d6325163843d6a` |
| `ara` | `28b2f8ccb8833f51592e72dfecd2c623aece859c16820a722d40ba4a2f7ba6c7` | `ce7cf981196c9f0b8efae5b8f5cafd216984e95a6def1a610f5047112c5a4800` |
| `bench` | `af59b234f8004dcd5d697627b82efdf95974726a8167747d74fe527ff99e5809` | `c912ea0ee9d754c1ae09b9fd3bc61c45321df105a7d87f7cf9010c6e10943cde` |

## Local Arduino links on 2026-12-20

All 13 protocol 2 images include the [checks before and after dispatch](reports/prompt_34.md#checks-before-and-after-dispatch).
They use library 1.0.0 and firmware source `aa1737fe5aa5ed75d1f53fd79a71bc8ab37a4174`.
The image verifier checked the linked CLI, target, rate, address mask,
route classes and digests. The eight 4 MiB S3 builds also passed
[flash layout verification](../tools/check_fixture_flash.py).
These local receipts do not change the accepted inventory. The
[physical timing checks](testing.md#arduino-callback-qualification)
remain open.

| PlatformIO target and profile | Rate and address | BIN bytes | ELF SHA-256 (build ID) | Application BIN SHA-256 |
|---|---|---:|---|---|
| esp32s2dev default | 100 kHz, 0x48 | 397728 | `9a632887d25eeef992378e19d30673644ceeb59ce4430a874e4887b4097aaec5` | `0f6cc5f872aff63e0ab14981b620ebdb85b826c869890332aeed71818b3075a4` |
| esp32s2dev boundary | 39,063 Hz, 0x4B | 397744 | `4911abd1c306204ca6b8b28f9b33aa36421176eae7d5c974d78a4a8d2d39ec61` | `2b2d1cf6d78a51ba3eda9519011dfb73605025d1f7f5f3adf340c0c41c932e5a` |
| esp32s2dev bench | 400 kHz, 0x4B | 397744 | `ff89ec154ac07bf293bc277bb679d5a204740e0becba63e7794c1b85970930b7` | `2e1564389945bb34373da9aa27219746a63fd67ef023765e787a1b92211e3623` |
| esp32s3dev default | 100 kHz, 0x48 | 402464 | `0f6b552ea2bd9e9160e7f289208d60c3d21c6423d375df22e849769166886d73` | `e2baae023b1f0d9920627d9c841994b016c05a9f4a8eb834195fd701c2d0bd4d` |
| esp32s3dev boundary | 1 kHz, 0x48 and 0x49 | 402464 | `cee0d6a6ea8a394cc53ecba7bb30262d8cce32edd094537dadafea9e0062add8` | `0ef5d7f379991fe66dce19f513c767710ed6d29621c668a5dd20b98260288432` |
| esp32s3fixture bench | 400 kHz, 0x4B | 402464 | `6ab33c704b9acc6b93723a5f8e3661a593e110523287df58cd9c69b83b47c2cf` | `92b0234b66d8230953bbf00b3ce1a50df0184170595914e5f422edc128326bd7` |
| esp32s3fixture address | 100 kHz, 0x4B | 402464 | `161bf4e2a725b1230f6218022ce17fb0ef9dfd7138040ecf27e2ebd89df634b4` | `59d1f61ddfa653837e0e57ed4e7b7251dc8a277a2c838a0212119865b480c57a` |
| esp32s3fixture retained | 100 kHz, 0x4B | 402464 | `0c22c6869f9bc6e5a745025722777a465ad5386fdbfe8c5b884162dab0cb6d5f` | `93ba22f97db62f999edca18ff7fb739a2a5d18444c12aeb397194195fbf2523e` |
| esp32s3fixture dedicated | 100 kHz, 0x4B | 404288 | `c592290f659286816a051b59db8b2d006ce7dce6e00453eda4c6a2e5994a1b06` | `981cbd4d332cb557583ab3cdd5aaebc4e8dbe305a6dbdf5b34a009ed8faed3b0` |
| esp32s3fixture broadcast | 100 kHz, 0x4B | 404112 | `72b88747e8c68f24f7235dba868c50cb03a15de93de4889d5495b48a18724d7e` | `7c3fccfea3bdad54877eb00fd02dd255f35e78ae2139ca2864e7d45a0fba7a57` |
| esp32s3fixture ara | 100 kHz, 0x4B | 405424 | `2838722e1aa78ab47cf84b4d1074821b97a8f23b9a3c195e14ce3804aea1cdb9` | `fd71b51d27e8ed1f4a5b23d0b7aa90ae36fb0b851d0556ef4133ebb1c47ce1ce` |
| esp32s3program program | 100 kHz, 0x4B | 391936 | `2bfdbf81221b4596a06c10c6438f05db2a4f54b2ab0ab494e9a99289673e0db3` | `5894286cfdfd0891cfd34a68dec60f760a382d182d73cf37851b289eba1ec869` |
| esp32s3programreset program-reset | 100 kHz, 0x4B | 393792 | `b2ec26a5b4422d000f89500efb7900f624e4359f4d557b9d9adb4177636393bb` | `6bedb62ffb1a5281636b0176e12a4913ef4b79d3391f0ad46fddef20dd707c9e` |

## Local Arduino links on 2026-12-19

The [flash pin and observation review](reports/prompt_34.md#flash-pin-and-observation-review)
rebuilt the six protocol 2 images on
`bf521dda6ff51fee852d50a34d6910cd4d979b25-dirty` with library 1.0.0.
Both targets reject quad SPI flash pins in the Wire configuration.
These are local link checks only. The accepted inventory is unchanged.

| PlatformIO target and profile | Rate and address | BIN bytes | ELF SHA-256 (build ID) | Application BIN SHA-256 |
|---|---|---:|---|---|
| esp32s2dev default | 100 kHz, 0x48 | 397216 | `6372fe104e32774dbdcdd4e06d6251ce756692801696706e2b04ec31db5f9deb` | `436fe84343746e368aed07f4eadc69c360722c60bf90e828565d17c37d68761d` |
| esp32s3dev default | 100 kHz, 0x48 | 402000 | `f2843599b9ea5be922cbbdd99024a40bc53f006c7666c8f9d99ba0581b8e1882` | `95499aeadbd5f2a1dbedb8cae42f50261befc5937c5a0f30e71735bcae7eea0d` |
| esp32s2dev boundary | 39,063 Hz, 0x4B | 397216 | `fada1ec3158dd49c6d8a6c8fe4d797b9255130b6ead2b8b1b59a5ad5c2aa26a7` | `7ed7bbdb0187d7de7359a6490ac061bbf20f82e56e4f4babdcfc2cb2d807afb9` |
| esp32s3dev boundary | 1 kHz, 0x48 and 0x49 | 402000 | `dc4c1c79abe45b4f273b8208d1c5a080d34a2c15889a704b1a8b21b54e4de969` | `a852936c6dd8d259128af89cad189a4d4dd7f07753510508301467f940c64fcb` |
| esp32s3program program | 100 kHz, 0x4B | 391456 | `ae458931fd37ee0c90242506cbc826a5eb01162361053773d719fff7d48223e2` | `99c6a92703ff1a6242f790d41c9749dcf356696789a3e52baf7c54b9bb583bbc` |
| esp32s3programreset program-reset | 100 kHz, 0x4B | 393312 | `7d8c1955d869598b4e54c996af8ce55d2722c35267b14c6b63edf3e87b736cad` | `00c28537c2ba2afc251148236c1bb806fbabe06d43380e0a638a81b5967fab69` |

### Earlier links before the flash pin check

The [session and USB pin review](reports/prompt_34.md#session-and-usb-pin-review)
rebuilt six protocol 2 images with library 1.0.0 on
`86d07cfb81115d5894b4de351861beec3c355ed8-dirty`. Each uses the
shared CLI. Both PROGRAM variants check that the Wire session matches
the boot exchange before binding. These are local software checks only.
No upload, inventory admission or fixture qualification took place.

| PlatformIO target and profile | Rate and address | BIN bytes | ELF SHA-256 (build ID) | Application BIN SHA-256 |
|---|---|---:|---|---|
| esp32s2dev default | 100 kHz, 0x48 | 397184 | `09c746b406554e74797b379a2e92ab2d8c41672d112f5acc0ac9563f7a48f69a` | `131f528c7c59425df4105a1088424d7dc1a70d45c28501ae02c580bb093d4e75` |
| esp32s3dev default | 100 kHz, 0x48 | 401984 | `388afe5633920e0ea1bebad20995600839c8f842a0ac26440ac2315a5dfec2fe` | `1b4edf5bf0f517587b695b52752589c113b295ff54fc794e4637da6b18300714` |
| esp32s2dev boundary | 39,063 Hz, 0x4B | 397200 | `363f0f33efd865b7c12c12033d067429bf29b6bea724122351b97bf2ad6c82d5` | `4b2af540c48f12425fd9748ce85a64497aa58a9592bef247b2fab2c86d67b2c5` |
| esp32s3dev boundary | 1 kHz, 0x48 and 0x49 | 401984 | `abcfaa2c505240c19cf7928f6b81231b9c382a302a9ccbbdb1a6cd69e959be0c` | `bb2952eef6a4868938e67796d130ad2cdf38304a6b3b73d1ba13cc4d6fa440c5` |
| esp32s3program program | 100 kHz, 0x4B | 391456 | `8833eff63bc5470e6db1c39b9b929eb3e164af81de3ebb456df6b4d630238c1b` | `f49d3c97070a3e4f3b080361c8c4a8f828398de349eca3fd54ab764d7ba45ded` |
| esp32s3programreset program-reset | 100 kHz, 0x4B | 393312 | `4f83a58b0ec1279d20d2e34bdce2b9852a0c6bcd2199087b41ac06edde2ff091` | `46af7f284c2eda4f88be231911f9ce019ab5822cce9a7a533c53a70f70e13feb` |

### Earlier links before the session and pin checks

These protocol 2 images carry
`68badeec43752c68d6a53d0df4e0ddcdee9e8218-dirty` and library 1.0.0.
The [adapter recheck](reports/prompt_34.md#protocol-2-recheck)
covers five full links with the current shared CLI. The PROGRAM build
checks the other startup path and its dedicated command set. No image
was uploaded or admitted. Inventory admission requires a clean revision
and the [receipt procedure](#protocol-2-receipts).

| PlatformIO target and profile | Rate and address | BIN bytes | ELF SHA-256 (build ID) | Application BIN SHA-256 |
|---|---|---:|---|---|
| esp32s2dev default | 100 kHz, 0x48 | 397168 | `4d674245a59af1bb238ef3ab0fa91cd7ecc040c5f870cf5c643f4c38fbc4b959` | `d4a4caa142d239d7f0e9d45e629a799d7e83d53b9040b0aa71e88b10572042d7` |
| esp32s3dev default | 100 kHz, 0x48 | 401040 | `168cfc225e3966e197a86af314aa3f6473bf59b21c31b201166fed91157f1d51` | `17c67266a191fc8bce17309e1d6c04ab736e79b6e9dd4fc36cf017ead2f1ec43` |
| esp32s2dev boundary | 39,063 Hz, 0x4B | 397168 | `12f4371c083b6a02436125e4c602bd79bee65cad862145011f338adc0237cce7` | `4c6a8185b5d89b70faf7bedb1bdec355d0e14b4975875799231638f829f24ec3` |
| esp32s3dev boundary | 1 kHz, 0x48 and 0x49 | 401040 | `d659e23d011088f3c5e33df27f0961093aa9a42b74fec41ec328c032890b2f77` | `64dac16ffdd63f5f2910f17ddfdb5c88007d5b0eb90f6f15534bdf2d13f245cc` |
| esp32s3program program | 100 kHz, 0x4B | 391376 | `edc32cd396d1eda29e668b6f75289bd047137de485010a363b1d4911b4a012ad` | `b7ced77531fe5642c4a19c3adae6e937064e0736e281a64ed94797c30835c452` |

## Accepted firmware builds

Keep the selected BIN and inventory unchanged for a mutating serial run.
The runner checks both digests again at authorization boundaries and
before resuming a short serial write. Keep locally imported review
receipts separate from the [accepted inventory](accepted-images.json).

The runner reads one record per accepted application from the [CLI image inventory](accepted-images.json). Each record ties both file digests to the exact source, backend, target, protocol, build profile, address mask, bus rate and available campaign classes. The mask uses bits 0 through 3 for addresses 0x48 through 0x4B. Historical profiles retain the configuration used to link those artifacts. The initial inventory includes seven local CLI builds, the stage 40 image and seven CLI builds from each of three hosted revisions. The [Arduino S3 bench image](#arduino-s3-bench-image-at-c563ed1) and its [400 kHz variant](#arduino-s3-400-khz-bench-image-at-74fb5da) were added on 2026-12-07. The [hosted images at 35af3ec](#hosted-images-at-35af3ec) followed on 2026-12-08 and include CI's 400 kHz `0x4B` bench profile. The minimal and P4 applications have separate compatibility receipts.

CI uploads an `image-receipt.json` beside each CLI ELF, BIN and map. For a local link, use the actual build definitions and repeat `--route-class` once for each class supported by the image. Current Arduino and ESP-IDF CLI jobs use the [protocol 2 commands](#protocol-2-receipts) below. The earlier stage 40 native image used these two v1 classes.

```text
python -B tools/check_firmware_image.py <app.bin> --cli --target esp32s3 --revision 0e3db4c7796a0e5312c30718352111b4325f0252 --backend IDF --profile address --address-mask 8 --bus-hz 100000 --route-class observe --route-class volatile-cycle --record <build-directory>/image-receipt.json
```

To admit a new image, take the source SHA, target, backend and profile directly
from the reviewed link job. Keep the matching ELF and map beside the BIN.
Supply `--backend Arduino` or `--backend IDF` and the job's `--profile` on
import. Both backends share S3 bus settings for a given profile. The v2
`address`, `retained`, `dedicated`, `broadcast` and `ara` jobs share the same target, mask and rate
within a backend. Copying selectors from the receipt defeats the independent
check. The example below imports a v1 IDF S3 `address` build.

```text
python -B tools/check_firmware_image.py <app.bin> --cli --target esp32s3 --revision <full-source-sha> --backend IDF --profile address --from-receipt <image-receipt.json> --record docs/accepted-images.json
```

The [checker](../tools/check_firmware_image.py) verifies the selected job,
address mask, SCL rate and route classes on receipt creation and import.
Keep the [shared profile table](../tools/hil_tmp11x_images.py) in sync with the [Arduino workflow](../.github/workflows/ci.yml)
and [IDF builds](../scripts/ci_idf.py). Four earlier S2 boundary builds used
mask 1 and the [74fb5da S3 address build](#arduino-s3-400-khz-bench-image-at-74fb5da)
used 400 kHz. Only their exact ELF hashes qualify for those settings.
Import also checks the linked files, clean source stamp, target, embedded ELF
identity, CLI markers and BIN trailer before appending. Review the inventory
diff. Reimporting an identical record is safe.

### Protocol 2 receipts

[Stage 61](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#hosted-jobs-and-receipt-review) verified
13 Arduino and 12 IDF receipts at `6f5cdda`. All 16 S3 fixture sets passed
offline checks. For a build review, direct each import to a fresh inventory
under `build/`. Select the route classes from the job configuration
independently of the receipt. Preserve the 52 accepted v1 rows unchanged.
Stage 61 promoted no v2 image. See [the subsequent review](#reviewed-v2-applications).

The [observation profile](../examples/common/ObservationProfile.h) supplies
the protocol, transport permissions, target, rate and authorized address
mask. `TMP11X_CLI_PROFILE` names the build job. In Arduino source flags
use a bare token, for example `-DTMP11X_CLI_PROFILE=boundary`. In IDF
use a CMake setting such as `-D TMP11X_CLI_PROFILE=two-address`.
Changing the name alone does not configure the addresses or rate.

| Backend | Targets | Job names |
| --- | --- | --- |
| Arduino | S2 and S3 | `default` (default), `boundary`, `bench`. S3 also supports `address`. |
| Native IDF | S2 and S3 | `basic` (default), `address`. S3 also supports `two-address` and `bench`. |
| Both | S3 only | `retained` enables a two-byte TEMP receive at `0x4B`, 100 kHz. |
| Both | S3 only | `dedicated` adds [locked scratch](cli-protocol.md#locked-scratch-write) at `0x4B`, 100 kHz. It keeps retained TEMP, programming and bus-wide transfers disabled. |
| Both | S3 only | `broadcast` adds only `general-call-reset` to the ordinary classes. Use one direct sensor at `0x4B`, 100 kHz. |
| Both | S3 only | `ara` adds only `alert-response` to the ordinary classes at that same address and rate. |
| Both | S3 only | `program` adds `nonvolatile` and `traceability-loss` at that same address and rate. It requires the [single-app layout](#program-flash-layout) and an external boot owner. |
| Both | S3 only | `program-reset` adds `general-call-reset` to the PROGRAM classes for [witnessed reload](cli-protocol.md#native-program-general-call-reload) on one isolated unit. It requires the same layout and owner. |

All 13 ordinary jobs declare the same five classes. For an IDF S3
`address` build from clean source, produce and then independently
import the receipt with the following commands.

```text
python -B tools/check_firmware_image.py <app.bin> --cli --protocol 2 --target esp32s3 --revision <full-source-sha> --backend IDF --profile address --address-mask 8 --bus-hz 100000 --route-class observe --route-class volatile-cycle --route-class trace --route-class trigger-only --route-class addressed-reset --record <build-directory>/image-receipt.json
python -B tools/check_firmware_image.py <app.bin> --cli --protocol 2 --target esp32s3 --revision <full-source-sha> --backend IDF --profile address --route-class observe --route-class volatile-cycle --route-class trace --route-class trigger-only --route-class addressed-reset --from-receipt <image-receipt.json> --record docs/accepted-images.json
```

For either retained TEMP job, use `--profile retained` and **add**
`--route-class retained-temp` to both commands. Set the actual backend.
Select `TMP11X_CLI_PROFILE=retained`, `TMP11X_ADDRESS=0x4B`,
`TMP11X_SECOND_SENSOR=0` and `TMP11X_SCL_HZ=100000` at build time.
Use Arduino's `esp32s3fixture` environment or IDF's `basic` project
with `sdkconfig.defaults` and `sdkconfig.fixture`. Verify the complete
4 MiB set with `python -B tools/check_fixture_flash.py <build-directory> <backend> retained <full-source-sha>`
after the link job creates its manifest with `--record`.

For locked scratch select `TMP11X_CLI_PROFILE=dedicated` with the same
address, rate, second-sensor and fixture settings. Arduino also needs
`-DTMP11X_CLI_DEDICATED=1` in the project source flags. IDF sets this
definition for the dedicated component. The compile-time check rejects
disagreement with the profile. Start from the ordinary commands above,
select the backend, use `--profile dedicated` and add
`--route-class scratch-write --route-class traceability-loss` on both
creation and import. Use `dedicated` as the flash checker profile.
Uploading or operating this image requires separate fixture authority.

For a [direct segment command](cli-protocol.md#direct-s3-segment-commands)
keep the same fixture settings. Set the profile name in the build,
both receipt commands and the flash checker. Add the indicated route to
both receipt commands. Arduino needs `-DTMP11X_CLI_DEDICATED=1` plus
the single action flag. IDF selects both definitions from the profile.

| Profile | Arduino action flag | Additional receipt argument |
| --- | --- | --- |
| `broadcast` | `-DTMP11X_CLI_BROADCAST=1` | `--route-class general-call-reset` |
| `ara` | `-DTMP11X_CLI_ARA=1` | `--route-class alert-response` |

The checker defaults to protocol 1 for the existing commands. For v2,
pass `--protocol 2` and repeat `--route-class` for the job's full class
list on **both** creation and import. Get these values from the reviewed
build settings. On import the job selectors must agree with the receipt.
The profile table supplies the expected mask and rate. Pass `--address-mask`
and `--bus-hz` only when creating the receipt. The five historical ELF
exceptions apply only to v1.

The board must derive a NUL-terminated ASCII declaration from the same
settings that select `Platform::protocol`, the target, adapter permissions
and exposed routes. Keep it in the linked ELF and exactly once in the
application BIN. The layout uses decimal mask and Hz and an ASCII-sorted
list of distinct class names. The IDF S3 `address` job embeds

```text
TMP11X-CLI:2:IDF:esp32s3:address:8:100000:addressed-reset,observe,trace,trigger-only,volatile-cycle
```

The fields after the prefix are protocol, backend, target, profile, mask,
rate and comma-separated classes. Every image needs `observe`. The current
v2 checker also accepts `volatile-cycle`, `trace`, `trigger-only`,
`addressed-reset`, `retained-temp`, the segment classes above,
`scratch-write`, `nonvolatile` and `traceability-loss`.
Only the `retained` profile declares `retained-temp`. The `dedicated`
profile requires both `scratch-write` and `traceability-loss`. The checker
requires the scratch command, consent grammar and capability strings in
the dedicated v2 BIN. It rejects those markers in either the BIN or ELF
of every other profile, including protocol 1.

The [PROGRAM simulator](testing.md#programming-fixture) is host-only.
Every firmware job excludes its power, restart and pairing controls.
Both `program` and `program-reset` select `TMP11X_CLI_DEDICATED=1`
with `TMP11X_CLI_PROGRAM=1`.
The checker requires the step and consent grammar, idle and reload,
boot challenge, storage labels and correlation fields in both ELF and
BIN. It rejects scratch and standalone segment commands in both jobs. Other jobs
must exclude the PROGRAM commands.

The [direct PROGRAM test](testing.md#direct-program-test) compiles the
common commands without either simulation hook. It supplies
[`ProgramStorage`](../examples/common/ProgramJournal.h) before any transfer.
The [S3 storage backend](architecture.md#s3-program-storage) requires
an external owner to supply the exact unit, model and trusted generation
on every boot. Keep the owner ledger and reload witness separate.
The [native owner rehearsal](testing.md#direct-owner-rehearsal) uses a
fresh boot session and saves possible advances outside the fixture.
The [S3 boot gate](../examples/esp32/S3ProgramBoot.h) now checks the
[challenge and response](cli-protocol.md#direct-program-boot) with
the real storage backend on a native partition double. The
[S3 startup path](../examples/esp32/S3ProgramConsole.h) has native
coverage through both adapters. Both PROGRAM entry points run the
[same startup](../examples/esp32/S3ProgramFirmware.h) once.
The observation path rejects both reserved profile names even with
all optional commands disabled.

The [direct USB port](../examples/esp32/S3ProgramUsb.h) uses the IDF
USB Serial/JTAG driver on both frameworks. Reserve the entire stream.
Arduino disables HWCDC startup and ROM output to USB. The pinned SDK
also opens a secondary mirror before setup. The PROGRAM linker wraps
`esp_vfs_register_fs` to route only `/dev/secondary` to nullfs. A failed
redirect stops startup. IDF selects UART with no secondary console.
Both allow two seconds for enumeration before one open attempt.
Arrange an exclusive host reader in advance. Supply a fresh
nonzero nonce to the console and keep the same port object alive for
every `start` and `turn`. On rejection, timeout or a false return from
`turn`, stop. Reopening requires a fresh boot and owner decision.

Use one printable ASCII request with LF only, at most 257 bytes total.
Wait for the complete challenge, then for the matching session and
each terminal reply. The two 512-byte rings allow a full request
before the first 64-byte read. The driver can silently drop data on
overflow. The port waits for TX completion before queueing each
successive 64-byte packet or reading a request. It limits queued plus
consumed input and rejects a visible suffix or input observed during
output. These checks cannot establish when a delayed byte was sent.

The port checks the driver's sampled connection flag and the raw bus
reset latch. A sampled disconnect or a reset after opening retires
the stream. SOF packets can continue after a host process exits.
Neither USB nor the checksum authenticates the owner. Enforce host
exclusivity separately and abandon the session on any interruption.
Physical enumeration, resets and sustained transfer remain untested.

Never include the native bench controls. The host-only
`provision-log` permission grants no board or upload access.
Do not select the simulator flag on a board.
The [reviewed v2 applications](#reviewed-v2-applications) include both
PROGRAM profiles for Arduino and IDF. Only the dedicated
[operator commands](testing.md#program-operator-commands) can use them. Ordinary serial
campaigns refuse both profiles before port open even with a valid receipt.
The [serial boot test](testing.md#serial-program-boot) uses a port double.
It requires the independently selected digest of the complete
`flash-set.json` in addition to the application identity. Keep the
original grant, reviewed interpretation when used, inventory and
archive available for rereading throughout the exchange.
The [paired reservation test](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#protected-paired-reservations)
continues on that stream only for a CLEAN unit. Keep the enrolled
ledger and independent checkpoint available for every update. The
[manual dispatch test](testing.md#serial-program-dispatch) also checks
the original grant, unit history and complete firmware archive before
every request fragment through retrieval. The [reload test](testing.md#serial-program-reload)
keeps those checks through power verification and the full capture.
Only the sensor may be power cycled during that exchange. The S3 and
its USB session must stay up through [restoration](testing.md#serial-program-restoration).
Compare a fresh capture before starting the second job. Obtain a new
witness after each possible unlock. A new PENDING boot needs a fresh
idle check and witness and can only verify the saved result. Lost
replies retain the charges. The [operator commands](testing.md#program-operator-commands)
require separate host paths for the protected checkpoint and ledger.
Keep an independent observer ready to attest each sensor power cycle
in the local exchange directory. The inventory still blocks admission.

The [native reset fixture](testing.md#native-program-general-call-reload)
and the S3 `program-reset` builds select `TMP11X_CLI_PROGRAM_RESET=1`.
Use an exclusive direct bus with exactly one participant at address
75, no other alias or listener and a grant naming the reset. A
`program` or `broadcast` receipt cannot substitute for this profile.
The [protected host rehearsal](testing.md#protected-program-reset-rehearsal)
checks the original boot, fresh idle evidence and a separate witness
bound to each reset request. A power-cycle requirement vetoes the
reset. Never replay a reset after interruption. Use the
[reset dispatch options](testing.md#independent-reset-evidence)
only on the original boot. Start the independent observer before
dispatch. A power-cycle plan alone permits `program-finish`. Keep the
native executable and its `--reset-pair` option out of firmware.

At `76b77b0` both [clean reset archives](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#program-reset-operator)
passed creation, full flash checks and import into a separate review
inventory. The port double exercised both archives. These checks leave
the tracked inventory and physical admission unchanged.

The [segment fixture](testing.md#segment-rehearsal) has its own native
target. Every board profile rejects `TMP11X_CLI_SEGMENT=1`. The checker
rejects the simulated participant list and any unselected segment action
in the BIN or ELF. It requires the selected confirmation grammar in both
files and the capability, participant and counter markers in the BIN.
The [serial runner](testing.md#direct-serial-segment) requires the exact
profile, action, participant and confirmation. It refuses ordinary
campaigns on either segment profile. It checks the accepted inventory
and BIN again before bootstrap, bind, identity and the segment command.

The checker compares the declaration across both files. The serial runner
checks the selected BIN again before port open and checks the requested
classes again before bootstrap. Live capability and fixture grant checks
still apply. [Local verification](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#retained-temp-board-profiles)
imported all 13 clean ordinary receipts into a separate test inventory.
[Both direct S3 pairs](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#dedicated-locked-scratch)
also passed local import at `3954ae7`, including the retained profiles.
At `f713738`, [all six direct S3 receipts](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#per-unit-programming-budget)
including the dedicated builds passed independent import and flash-set
verification. At `79ef7fd` all six passed again with the
[PROGRAM exclusion checks](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#program-runner-rehearsal).
At `56b4320` the [six clean S3 links](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#host-write-journal)
also excluded the idle, simulated power cycle and reload commands.
At `88403e1` the [six clean S3 receipts](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#host-segment-actions)
passed import and flash-set verification with the restart and segment
confirmation strings absent.
At `973c893` all six passed again. At `c0ef83d` all ten clean S3
receipts passed [import and flash-set verification](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#direct-serial-segment),
including both backends for `broadcast` and `ara`. The local test
inventory conveys no physical authorization.
At `a1f6f86` both [clean PROGRAM receipts](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_61.md#serial-program-boot)
passed import and manifest verification in a separate review inventory.
Neither the [budget check](testing.md#programming-budget) nor the
[host rehearsal](testing.md#programming-rehearsal) grants image permissions.
Only the exact [reviewed v2 applications](#reviewed-v2-applications)
qualify for their respective routes.

### PROGRAM flash layout

The [Arduino table](../examples/esp32/program-arduino.csv) retains the
first OTA slot and coredump. It omits the second slot so the bootloader
cannot fall back to an old application there. The [IDF table](../examples/esp32/program-idf.csv)
retains the factory app and PHY data. Both reserve `tmp11x_log` on
the default 4 MiB S3 flash at `[0x290000, 0x390000)`, type `0x40`,
subtype zero. The [owner](../examples/esp32/S3ProgramStorage.cpp)
also requires the two following 4 KiB sectors. All three partitions
must be unique, unencrypted and nonoverlapping with 4 KiB erase size.
Only the log and first-use sector are writable. The other CLI jobs
and their receipt checks still require their original tables.

| Partition | Address | Type and subtype | Owner record at byte zero |
| --- | --- | --- | --- |
| `tmp11x_unit` | `0x390000` | `0x40`, `0x01`, readonly | `U1 UNIT MODEL 75 100000 *hhhhhhhh` |
| `tmp11x_first` | `0x391000` | `0x40`, `0x02` | `P1 UNIT MODEL 75 100000 *hhhhhhhh` |

Use the [boot checksum and LF](cli-protocol.md#direct-program-boot).
UNIT is the exact case-sensitive physical label, 1–64 ASCII letters,
digits, dots, underscores or hyphens, starting with a letter or digit.
MODEL is the exact protocol spelling of the ordered part. Fill the
rest of each sector with `0xff`. The P1 record is separate authority
for a verified clean first use. Its bytes 256–511 become all zero
when spent. Any intermediate value blocks startup. A blank sector
never grants permission.

These are owner records outside the application flash set. No current
tool installs them. Protect them against external replacement and
rollback. The SDK read-only flag only restricts partition API writes.
Require explicit enrollment authority and preserve all three regions
on updates. Never reinstall the initial records to clear a hold.

Arduino startup can erase the first NVS partition before `setup`.
The dedicated log is outside NVS. Arduino's ordinary `default.csv`
assigns all three regions to SPIFFS. Existing filesystem contents
block provisioning. Do not mount, format or upload a filesystem there.
Exclude whole-chip erase, padded full-flash writes and any image or
upload that could erase the log or bypass the boot check. This includes
switching an enrolled unit to an ordinary CLI while a session may be open.

Build offline from a clean checkout into **new directories**. Leave
`PLATFORMIO_BUILD_SRC_FLAGS` unset for the standalone Arduino command.
Use separate shells for managed PlatformIO and activated IDF 5.5.5.

```powershell
$env:PLATFORMIO_BUILD_DIR="$PWD/build/program-arduino"
.\scripts\pio.cmd run -e esp32s3program -j 4
```

```text
python "$env:IDF_PATH/tools/idf.py" -C examples/esp_idf/basic -B "$PWD/build/program-idf" -D IDF_TARGET=esp32s3 -D TMP11X_CLI_PROFILE=program -D TMP11X_ADDRESS=0x4B -D TMP11X_SCL_HZ=100000 -D TMP11X_SECOND_SENSOR=0 build
```

For the separate reset profile use the same shell setup and fresh outputs.

```powershell
$env:PLATFORMIO_BUILD_DIR="$PWD/build/program-reset-arduino"
.\scripts\pio.cmd run -e esp32s3programreset -j 4
```

```text
python "$env:IDF_PATH/tools/idf.py" -C examples/esp_idf/basic -B "$PWD/build/program-reset-idf" -D IDF_TARGET=esp32s3 -D TMP11X_CLI_PROFILE=program-reset -D TMP11X_ADDRESS=0x4B -D TMP11X_SCL_HZ=100000 -D TMP11X_SECOND_SENSOR=0 build
```

Check the result offline with the [flash checker](../tools/check_fixture_flash.py).
For Arduino, place the pinned framework's `tools/partitions/boot_app0.bin`
beside `firmware.bin`. For IDF, keep the generated directory structure,
`tmp11x_observation.bin` and `flasher_args.json`.

```text
python -B tools/check_fixture_flash.py <arduino-directory> Arduino --program-layout-only
python -B tools/check_fixture_flash.py <idf-directory> IDF --program-layout-only
```

The check pins the table digest, rounds each payload up to a sector
and verifies the bootloader and application headers and hashes.
Arduino requires first-slot OTA data and a byte-for-byte match of
`firmware.factory.bin`, including erased padding. An incremental build
can leave a stale table in that file after regenerating `partitions.bin`.
IDF requires the exact three-file selection and options emitted by 5.5.5.
The check reads only the named artifacts. It cannot certify a separate
upload command, an existing board or the application's route permissions.
It produces no receipt or manifest. Preserve the log and independent
generation across updates. Require separate authority for upload and first enrollment.

For a clean PROGRAM job, use `build/program-arduino/esp32s3program`
or `build/program-idf` as DIR. APP is the application BIN in DIR.
Use the full source SHA and the same backend (`Arduino` or `IDF`)
throughout. Retain all files hashed by the flash manifest together.

```text
python -B tools/check_firmware_image.py <APP> --cli --protocol 2 --target esp32s3 --revision <SHA> --backend <BACKEND> --profile program --address-mask 8 --bus-hz 100000 --route-class observe --route-class volatile-cycle --route-class trace --route-class trigger-only --route-class addressed-reset --route-class nonvolatile --route-class traceability-loss --record <DIR>/image-receipt.json
python -B tools/check_fixture_flash.py <DIR> <BACKEND> program <SHA> --record
python -B tools/check_firmware_image.py <APP> --cli --protocol 2 --target esp32s3 --revision <SHA> --backend <BACKEND> --profile program --route-class observe --route-class volatile-cycle --route-class trace --route-class trigger-only --route-class addressed-reset --route-class nonvolatile --route-class traceability-loss --from-receipt <DIR>/image-receipt.json --record build/reviewed-program.json
```

For reset builds select `build/program-reset-arduino/esp32s3programreset`
or `build/program-reset-idf`. Change the profile to `program-reset` in
all three commands. Add `--route-class general-call-reset` to **both**
application checks and use `build/reviewed-program-reset.json` for import.
The linked command must name the token, idle request and participant.
Both files must include the attempt, ACK, transfer status and detail,
separate segment counters and the witnessed reset correlation.

Creation checks the layout before writing a fresh singleton receipt
beside the application. Import recomputes the complete flash manifest
and requires the same adjacent receipt. The example uses a separate
review inventory. It grants no serial, provisioning or upload access.

An interrupted dispatch requires owner reconciliation even if the
sensor still reports the expected ID. See [opening and enrollment](architecture.md#s3-program-storage).

### Earlier builds

The stage 43 hosted checkpoint linked seven CLI and five compatibility images on
`208715c`. [Stage 43 image receipts](#hosted-images-at-208715c)

All seven protocol-v1 profiles linked from clean source at `64115f5702c74998560db733f97045cfffbb77ae`. Each application BIN embeds that source revision and its ELF digest. The four Arduino profiles use managed PlatformIO Core 6.2.0, pioarduino 55.03.311 and Arduino 3.3.11. The three native profiles use ESP-IDF 5.5.5. Both use Espressif GCC 14.2.0 (20260121). [Stage 55 acceptance](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_55.md#phase-d-acceptance)

| Backend | Target and profile | Address mask | Application ELF SHA-256 | Application BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Arduino | esp32s2, 100 kHz | 1 | `4c87ad1565991864384104cfa9be63504dcf9f22a8f37b93254fc9f105d40bd7` | `3b4807c57353450bdb4bcaeacda7ff72a960b01e787cf14305d6ff0970cdcad8` |
| Arduino | esp32s3, 100 kHz | 1 | `7a50f0f6385dc8aa3dc8c607064f2922709b86cc421bd5462d5d7ec4410915e2` | `563e0db02a05ef7eba1400e5941236759aaab0b4e492d7528531e6028a187df0` |
| Arduino | esp32s2, 39,063 Hz | 1 | `b56c9eb962c737bf2c26b1bee6ad6b044ba8dd57c87926a875cc04ba870f3ba2` | `7080003faecc3a8ea78f82bfdcc586be536a9727ec7e730faedf6eb38ff2f37f` |
| Arduino | esp32s3, 1 kHz | 3 | `52e36bb07b2598f4b239cc32a9d972b1a5c0b08133d0c732695e9b56368f1460` | `0b8c66eff63687f6c811cca6899e028366ce2e300252ee07d4fc608db7ce0246` |
| IDF | esp32s2, 100 kHz | 1 | `3d61a3fb2179d56f83c43d2c767d7ce072be7c3299f3b2fc0a91583f1a3d3861` | `eae356f19e99ef77518d9aedac7635f7d45422da1c10573f5169a275ac377a22` |
| IDF | esp32s3, 100 kHz | 1 | `012e242f40c845a3010c7bd02ad76fae8ddeef344439a4cc8432398dafa22ff2` | `2ab47ed453730df1915967b55f652727b9c8a07e232b8fb896af41be7fb94d9e` |
| IDF | esp32s3, 100 kHz | 3 | `f5f387777b741c0d67f12fe2bb093b1147723ff1ba89d0d970dc1b7f18853005` | `ee6e491b86d1d341cc38ff478b0340ac8e40b3942b96c8e106e76cd94fd0c770` |

Arduino application artifacts are `build/p55-64115f5/{default,edges}/build/{esp32s2dev,esp32s3dev}/firmware.{elf,bin}`. Native artifacts are `build/p55-64115f5/basic-<target>-<second>/tmp11x_observation.{elf,bin}`, where `second` is 0 or 1. The inventory is `build/p55-64115f5/images.json`. All seven BINs passed chip ID, source stamp and embedded ELF digest checks. Each ELF contains the shared parser, job service, result retrieval and its backend entry points. Both S2 Arduino entry objects call the TinyUSB CDC FIFO directly. Both stage 42 inventories remain in `build/p42-e336b2b/`. Earlier image inventories remain at `build/p53/images.json` for `cab6b38` and in `build/p38d/` for stage 38. [Stage 53 acceptance](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_53.md#phase-d-acceptance) and [stage 38 acceptance](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_38.md#phase-d-acceptance).

A separate console test drove three framed requests through the actual shared firmware pump using the host device fixture. With TX stalled, the boot header remained queued and the sensor saw zero transfers. After job admission the owner serviced the deadline under a second output stall. Three-byte writes then delivered the requests and terminals in order, preserving an input suffix across frames.

The [hosted software checkpoint](testing.md#hosted-software-checkpoint)
covers builds and tests. The [bench records](board-integration.md#fixture-evidence)
cover serial delivery and sensor operations on specific S3 fixtures.
Hard transfer time and post-fault quiescence remain unqualified.

## Stage 40 bench image

The read-only bench session flashed one native IDF S3 observation image
built from clean source `0e3db4c7796a0e5312c30718352111b4325f0252` with
ESP-IDF 5.5.5. It binds the TMP117 at `0x4B` without I²C at boot. Its
bind and discovery mask is 8, and SCL is 100 kHz. The application ELF
SHA-256 is `945c1d895de3c2689cd91bc0aa60cf3fefe555b792d859665d235a579922fb74`.
The application BIN SHA-256 is `de140fd39ef63183a647ed055840f63ae1f909b954e745309daa6ae8998e725d`.
`tools/check_firmware_image.py --cli` verified the target, source stamp
and embedded ELF digest. The inventory admits this BIN on its original
direct 100 kHz profile with mask 8. The command below records the old
build. Use the [current board guide](board-integration.md#native-esp-idf-observation-example)
for a new build and match the resulting image to its own receipt. [Stage 40 physical record](reports/prompt_40.md#physical-session-2026-12-05)

```powershell
$out = Join-Path $PWD 'build/p40/basic-esp32s3-4b'
C:/esp/idf.cmd 5.5.5 --ccache -C examples/esp_idf/basic -B $out -D "SDKCONFIG=$out/sdkconfig" -D IDF_TARGET=esp32s3 -D TMP11X_SECOND_SENSOR=0 -D TMP11X_ADDRESS=0x4B build
```

Since 2026-12-08 the IDF example also takes `-D TMP11X_SCL_HZ=<Hz>` (1000
through 400000, default 100000). CI links the S3 `address` (0x4B, 100 kHz)
and `bench` (0x4B, 400 kHz) profiles with `scripts/ci_idf.py`.

## Arduino S3 bench image at c563ed1

On 2026-12-07 the Arduino S3 CLI was linked from clean source
`c563ed15ecf951bccac42f7f1358d84db7b95a64` with the CI flags for profile
`address`. That is 100 kHz, `TMP11X_ADDRESS=0x4B` and no second sensor, giving
mask 8. Its receipt was imported into the inventory. The application ELF
SHA-256 is `a7e5a38f562bcbd9cd29a7f4678466bed5fd9bd7da73850ce8aa3295434924df`.
The application BIN SHA-256 is `d70c19e886939707bc5f928c4d0e528b3d79a389d6034e45f09ee43c4350e89f`.
It passed the read-only campaign on the stage 40 head.
[Session record](hil/2026-12-07-likal-coils-u2-com3/README.md)

```powershell
$env:PLATFORMIO_BUILD_DIR = "$PWD\build\hil1207\arduino-s3-4b"
$env:PLATFORMIO_BUILD_SRC_FLAGS = '-DTMP11X_SCL_HZ=100000 -DTMP11X_ADDRESS=0x4B -DTMP11X_SECOND_SENSOR=0'
scripts\pio.cmd run -e esp32s3dev
```

The `esp32s3dev` environment targets `esp32-s3-devkitc-1` (8 MB flash,
`default_8MB.csv`). On a 4 MB module the bootloader rejects that partition
table and resets in a loop. Flash the application unchanged and write a
4 MB table at 0x8000, for example Arduino's `tools/partitions/default.csv`
converted with `gen_esp32part.py --flash-size 4MB`.

## Arduino S3 400 kHz bench image at 74fb5da

The owner's main bus rate for the stage 40 head is 400 kHz. On 2026-12-07
the same profile was linked from clean source
`74fb5da31678670fb233028673e6d16ceedc74a4` with `TMP11X_SCL_HZ=400000`.
Its receipt (bus 400000, mask 8) was imported into the inventory. The
application ELF SHA-256 is
`4de308a511779fc65fcb8d7d75681c405c714ccf0396229354b1d29af15f4f1b`. The
application BIN SHA-256 is
`75f1c20087a42afe4d260bc4ed0d106ddce4241a9cc025629a99e84c5a21db32`.
Build it with the commands above, using a separate `PLATFORMIO_BUILD_DIR`
and `-DTMP11X_SCL_HZ=400000`, then flash the 4 MB table as above.

## Stage 42 package consumer

The standalone S3 Arduino sketch reads the linked version and TMP117 capabilities.
The sketch linked locally from the independently packed `64115f5` archive. WinError 10013 blocked the local dependency download. The hosted S3 job later fetched the pinned GitHub revision `96634524` and linked the standalone sketch. [Local package acceptance](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_55.md#phase-d-acceptance), [hosted package result](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_43.md#phase-d-acceptance-on-7861da5)

## Consumer link baseline

For the independent audit and size comparisons, use the core at
`0e912d82a03ceb4dc644b9557b4440ec4949247f`. Stage 74 changed the native
consumer and package prose. [Host sizes and exports](testing.md#consumer-build-baseline)
use the same core. These are local full application links. They add no
entries to the accepted image inventory and establish no bench results.

| Application | Target | Application BIN bytes | Evidence |
| --- | --- | ---: | --- |
| Arduino package, GitHub `96634524` | S3 | 284016 | PASS, TMP11x 0.1.0, downloaded successfully |
| Arduino package, 1.0.0 PlatformIO archive | S3 | 284016 | PASS, TMP11x 1.0.0, all 51 library files matched |
| IDF minimal | S2 | 131824 | PASS, Version only |
| IDF basic | S2 | 285648 | PASS, v2 CLI and native transport |
| IDF minimal | S3 | 161360 | PASS, Version only |
| IDF basic | S3 | 322224 | PASS, v2 CLI and native transport |
| IDF P4, default pins unset | P4 | 248976 | PASS, boot refusal profile |
| IDF P4, direct TMP117 | P4 | 248976 | PASS, HP0, GPIO4/5, address 0x48 |
| IDF P4, paired | P4 | 261584 | PASS, mux 0x70, channels 0 and 1, each 0x48 |

Use the application BIN length, excluding bootloader, partitions and
padding to a flash slot. Compare only like targets and SDK settings.
The Arduino sketch calls `version` and `getCapabilities`. Both links used
PlatformIO Core 6.2.0, pioarduino 55.03.311, Arduino 3.3.11, the existing
Xtensa toolchain and the sketch's `-std=gnu++17` flag. PlatformIO reported
280109 flash and 21584 RAM bytes for each.

The native links used ESP-IDF 5.5.5 (`b774170`), CMake 3.30.2 and Ninja,
Espressif GCC 14.2.0_20260121 (Xtensa or RISC-V), `-Og -std=gnu++2b` on
the component. Inspect `compile_commands.json` and the application map.
Minimal pulls `Version.cpp.obj` alone from the component. Basic pulls
20 component objects with the 100 kHz, address-mask 1 observation profile.
Only paired P4 links TMP1x2 `0791429f8fce1170e2082f1b011456fc461318b8`
for TMP102. P4 uses the shared owner and no CLI.

## Shared-core compatibility links

Five ESP-IDF 5.5.5 compatibility profiles linked from the same clean source `64115f5702c74998560db733f97045cfffbb77ae`.
The P4 ON profile uses the 14 verified TMP1x2 blobs from `0791429f8fce1170e2082f1b011456fc461318b8`. Link checks verified the board topology, boot refusal before I²C open, UART console and peer symbols. The minimal S2/S3 applications print the library version and source revision. The basic applications exercise the native adapter.

| Profile | Target | TMP1x2 linked | Application ELF SHA-256 | Application BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Minimal ESP-IDF | esp32s2 | No | `667bf26442894df54f623a478e27f0eb801d50bd71a8961af39d52dd898cb814` | `a8dabfb4797c13293ac23aa8447b31008e76f004e6546966d1515ba06e3e3300` |
| Minimal ESP-IDF | esp32s3 | No | `32847adb382f508b699ef913dcbe8dcaaf3428eb0d40fedf3bf0b02a309558dc` | `4cc136f31ac021562f969d9dd6ef69b2f80d9f17253eec956aa798deee49171a` |
| Default, unconfigured pins | esp32p4 | No | `787ff69bb774832c74a18e40456ef70b8cefd07bfa5f4e0ec42a32221b244872` | `75a2bbfe651ee3931cdc0d19f97d91cdb3465f4eb49240b369be37412fc32122` |
| Direct TMP117 | esp32p4 | No | `33fa29a95aec728bab6b94a8ccf4a10f965baa3143cbd202ce0d418cbedcd4ca` | `d1f032b9e44d0f94dc0899a8658543097300ed2ab0fafd8b525a8e196db55bad` |
| Routed TMP117 and TMP102 | esp32p4 | Yes | `4611508f521671d2cc4eceef548f0ce94c9aae7c9456aeadbf5a30e0928cc0c7` | `80a198771bfd4b9bca2441abc49c6eeef135e1ca1e056642c23f7f20b78dc0cd` |

Artifacts and build logs are under `build/p55-64115f5/`. Minimal application artifacts are `minimal-<target>/tmp11x_minimal.{elf,bin}`. P4 application artifacts are `p4-<profile>/tmp11x_p4_shared_bus.{elf,bin}`, where `<profile>` is `default`, `OFF` or `ON`. The inventory is `build/p55-64115f5/compatibility-images.json`. Earlier records remain under `build/p38/`. [Stage 55 verification](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_55.md#phase-d-acceptance).

## Stage 43 integration

The hosted workflow builds the seven CLI and five compatibility profiles.
After stage 40 it also links a native IDF S2 CLI profile at `0x4B`, and the
Arduino S2 boundary profile selects `0x4B`, so both address options compile.
For each application it checks the chip ID, embedded source revision and ELF
digest against the linked files, and logs both ELF and BIN hashes. The CLI
images also carry the observation, job-admission and write-attempt fields.
During workflow preparation the local checker matched all 12 published
pairs above. Fresh local S2 minimal, S2 CLI and Arduino S3 boundary links
carry source revision `00a1e7a7468f61dbb251d586a1df04cc2f50c74b`.

The five hosted firmware jobs passed for `85b41cdfe331635b1ab6cbd14e96132e78391f80`.
All twelve BINs carried that revision. Each job uploaded the corresponding ELF,
BIN and map files. The overall run failed during host tool installation.
[Job results](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_43.md#phase-c-review)

| Hosted profile | ELF SHA-256 | BIN SHA-256 |
| --- | --- | --- |
| Arduino S2 default | `34c2c1c2f9a86723d0b674aa32f8b05fca488893de6d3824a7f6f78a1477cf5f` | `9e19a6be777e9ee04d25b67dea768057df72eb1520e62618dde3723976d3a8ab` |
| Arduino S2 boundary | `2cfd64e002f13a78d3a9b86f946a08fd96005f6639936b2e83c77f9a5d3812da` | `cc944f5904bebd577ed858e479a38015e8293f302ccb32b0480528a53b3af259` |
| Arduino S3 default | `74330a5cf5afb8129d0f8b4a8722c5f7aa36caff102885c3cc36de116b40a0d4` | `a3a22a38729e2d316ae240d984d8e1f8616c20519fdba02f4fde600c4822f27f` |
| Arduino S3 boundary, two addresses | `84941e8af78af67130ed91c68901211170bd8b85e27c053e594bb7aac4f2eb74` | `b6ba9064ac6b6e938494a784647a0bbcbd3d4727081c35c5c6a1b9231ed1d35a` |
| IDF S2 minimal | `0d655d85eea8e7c909e0ebcf8b3a485258527c797e588ac93392b0938fe0f369` | `4875c82904a09b60be368f09d163c8e9a778e5ec2abdc41aeb12716a6a4c49fd` |
| IDF S2 CLI | `fb415e94195b0b09b41a3f5994ba04bc2409465a452f9654385ccd1da97bae0c` | `b79ec336e6366c0b57323995493a840f3551a2f0b6750bd53c231deb7b77c219` |
| IDF S3 minimal | `b19445afe30b13cbd8d632df506df2e81b98380a0030f10e1dd7e6c3d4599d2a` | `d1791b693a8a2ecc1ec8bef8a6bb8ac7dc397f78e2f5bff306feb263a73e9397` |
| IDF S3 CLI | `87fc107136608694d4fc63234398d6869bdde45e1a65a10468494652c1bcaa98` | `19708880ad2360348cb60183916a25d3c48c5d46a876d08803998013fd7f8d5a` |
| IDF S3 CLI, two addresses | `7a1065bc6ac8992de04bc2f77e14058a40f4849f857acc4bb1900730f9fe85df` | `7a48ceb96d804e9887f32ece4e1a01d41366cf4e489821a263356647b206a96b` |
| IDF P4 unconfigured | `8eb5983ae7edf8a15137cf24a43d38a2aee35c1f7c6d49e6f9d51a6796c6190b` | `d4e2a1102095b3a76d03caf03285996947125d7c2f74a8b493471b61aa508b73` |
| IDF P4 direct TMP117 | `01a0860bf67f5a469b27d75dbbd7dd816caa71a350d839066612a3774b3bb39c` | `5736a8b619e9d88d8647de518b25d5bc37b4fbe27809fecda13464392636b63d` |
| IDF P4 routed TMP117 and TMP102 | `2b4e4186ea9f4f5b8afd1441ee9bfe5d51ac9b2e53216ef75b31e88424d19fae` | `025953f449e4468df1846308f453f59bf86b7e6876b7af0b1a04d53c24fe053f` |

### Hosted images at 7861da5

The five firmware jobs linked these profiles on
`7861da506badff6536accf6cbf948686180cb52f`. Each job checked the embedded
revision, target, ELF digest and appended BIN SHA-256, then uploaded the ELF,
BIN and map files. [Run and job results](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_43.md#phase-d-acceptance-on-7861da5)

| Hosted profile | ELF SHA-256 | BIN SHA-256 |
| --- | --- | --- |
| Arduino S2 default | `46c88a0b2569838e061872f4a9eff86b39ef6c17e28e797fffb4734b5b7c729c` | `260fb6a565f8bd18b76db8a9af77f6670fd62d60c4b731ce0a65835df1f7df77` |
| Arduino S2 boundary | `219cd433b0f5bc4d1f3841dddb593fd7f8b5bf0807fe57bb2555c82e8c126521` | `833d00cd0c1f12c2189034e2f9acae3caade256c21a7bca2e5dd81687c112c5a` |
| Arduino S3 default | `ea61e18168972e5ad2682501f143da33710ce5d0372f7de00e073a534dcf3f96` | `d107372ed4cb0677ea76c1fca13a69bef69bc905e453420e653fca5b157582fe` |
| Arduino S3 boundary, two addresses | `f556be96f86a49884009dccd02b043d3b40e1ad9385838c01e8d406addfbc8ad` | `bbd67bfc67110ed37a9cdef8982e988911b1aa20a430716935b0bf32dd7c875c` |
| IDF S2 minimal | `1b886a1183124d0aa7cd0e1a25c90f7d79d5a1c8fc12a499407bc4c597df031d` | `330fb1cb8e90943eed4e500203d21d86579ae32550cb975902fa80eb8c28c4f1` |
| IDF S2 CLI | `8a43589c192e5020e5598c07b1b24a72d938b2a7047485cd2caa3d2e0f683e25` | `114772beddcd6561f1dd446fca4af53fb81a802348ea8159603b14b63a123c21` |
| IDF S3 minimal | `c0965e997c3da0b120260d6a47bf11cfb0da4eb06f17dbfd99ca16e5bad68723` | `cfdfd56abbf8548c04c39b17226b7a9ae66040b0c4fe228d50885845798d4274` |
| IDF S3 CLI | `c7f11b0b17937e792987947050a97f7e7b3abe915a1eb9f0053897e21c9e0745` | `f5e6da85f56ae3d560714e642b8e490c6317106e3b6d31f7f9393662470647c9` |
| IDF S3 CLI, two addresses | `7eee28f1fd12626768c02d3692b9ba9c9b2f5a30ad6266f358c055c8569b954d` | `faa9491ccd380d83b39b037bdb6590895f86711904316c3e71613962052ba037` |
| IDF P4 unconfigured | `eb29ba659efaacd557d93bcbf1068c7cf4ca3fca98cf74f6009df8fd56df1378` | `0e521a089a85d1bc26bb6452b5a7dcd2f9fbde2c2315a5ad7eb8f299c877f8ea` |
| IDF P4 direct TMP117 | `9413cb427e032d3cf41d150f5b858c9139a56412b08124a3268a632a6ee2b01a` | `aed9912684a33714d087478ea5f834701748ccdd12ac40c76ae21495745832fe` |
| IDF P4 routed TMP117 and TMP102 | `de43a7dc19ac16c481b3a4ebc96a256e58fd04ba8e663e5cee3c37322391cfd4` | `56c2fb67b5eb7ef53b60904a131a1529a7d2057d94344d8848905e1d6490bb2a` |

### Hosted images at 208715c

The final stage 43 push run built each profile from
`208715c34b7e8e320be593c616f58643beb6ba11`. The checker verified the
target, source revision, embedded ELF digest and appended BIN SHA-256. The
five target jobs uploaded the corresponding ELF, BIN and map files.
[Stage 43 acceptance and job logs](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_43.md#phase-d-acceptance)

| Hosted profile | ELF SHA-256 | BIN SHA-256 |
| --- | --- | --- |
| Arduino S2 default | `c326a28edb994d7cfa2fd9d4d7c8c8b27fe2aa9f4c5bc27b16349c73c604a40c` | `671feec0a284e0e8b74e316ea7b577b8f32ac3031bfc17eb307d7f2c3c980d45` |
| Arduino S2 boundary | `e39b9b9d0a6abf85d7c17ee683ff1b8941cd6ead9f55ae6f89ab0c8de9ed7162` | `19e596fb2c5dde9bd27621a95e2b80aef70407ff65de678b358f5405bdeb332b` |
| Arduino S3 default | `d53ff5ebdc72a364c1273de09c706e18f0722a671f010c7b9ba142ec7ce64cec` | `9acb0cfb8b741d187b17b5c757a02f8c7117a04759f9d65335427a11f6aea2ef` |
| Arduino S3 boundary, two addresses | `9905704335d5d14224745515059b82b448bca665a8d9b3a0387d93a21e2292f6` | `74c7e5fe86004c3ec1b52e2216e8570ccb24c5379b4ab5437f742af91cb3ce75` |
| IDF S2 minimal | `2678f0b8df91e8340822592e52a266807cf7f8b211e69dddaef84118b54ae78b` | `179e07f0c96905dfe8365f197559625b7f2c9342c917db9d58ca058ab9e01f90` |
| IDF S2 CLI | `988ecd3560f909844b544a748a7afec36775a1159a8b3724c765d27ead344c29` | `6b6a765021327cb3c72efccb6ac595a00e7b189e43b7f9b94d9311c4880865ea` |
| IDF S3 minimal | `1a914e37ccff7ecec32f805d810a19cb2aa6004867aaa36bd17599758bf57045` | `2cdd1fafca37dc9d4c3acdd00789ebe3690f021052dba293d6f3d26dda17230a` |
| IDF S3 CLI | `0211f86f91ab4bb70d225a3ec61d254b4f9a74926e0b0391df6957dd8ecae600` | `610484139f90fbb26e2f0842d73a25b710931918cfa42e814f3e943dd0f1cf00` |
| IDF S3 CLI, two addresses | `9b3e036c1c5b06a4a0e3562b7760889d8f728d6998df19c971e85e425d341c44` | `6f28710663e5557259068ad281c94193a211c2383f2e845b5d89a440ba65e78e` |
| IDF P4 unconfigured | `cc0e9935cecb3801abe53099b1b261ca10c154ea1c08c51eccdfaf9979cf0674` | `74314fa3142077535939afefaa5ec80a7020a06d457cc570e856cdaf69e25a82` |
| IDF P4 direct TMP117 | `0da9402cfddb8dc54dc56d91ae8bbb2d7b1f75ad3847e30f5628fe3c10db40cc` | `4570612f0b0782a1d66f6e9ac60dab6bb12c0101a485a26fe8f8b7367b13c371` |
| IDF P4 routed TMP117 and TMP102 | `6b540059368555495f102c77b29c7c7fe215f8422ce029a8f74955653172c472` | `d4365c06fb51b1e8e510574349d32f90e92608bf52f1277942005a1a5b0496a1` |

### Hosted images at 35af3ec

The stage 67 push run built each profile from
`35af3ec392790083417c39d9cd6c12bea9f93874`, including the new Arduino `bench`
variant (400 kHz, `0x4B`) for S2 and S3. Its ten receipts matched the build
definitions and were imported with the checker, which rechecked the ELF, BIN,
map and source stamp. [Stage 67 report](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_67.md)

| Hosted profile | Bus | Mask | ELF SHA-256 | BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Arduino S2 bench, 400 kHz at 0x4B | 400000 | 8 | `ec5330112aceb258df5e9c8b69a46f93a7746c050f3749c2a2763d44dc0e7657` | `4453dc55ed029f61af6da7b5ca948a531a2f079aca7d969db1e4d08d7fd9e268` |
| Arduino S2 boundary | 39063 | 8 | `82da230700e4866d8ba8146d26b7da794636dc7a8493b7bf2f70326936960141` | `a3a83bd53682d45381aaa9321da1183f1c9b71bb0fb9a2fb255d877ddd4a2c1a` |
| Arduino S2 default | 100000 | 1 | `a811db60d9348f0fa5ffe0a11b4f397ebf78a537ac2d0d40ab86216430c126c9` | `532e1078f4942821eabb582752aee5aed5ee8505a1cf4a9299c976eb414f2f8a` |
| Arduino S3 bench, 400 kHz at 0x4B | 400000 | 8 | `30c3cd31893fda2d2f601953597f64107c3b9fa6e6a5f0c0b31c044fc3c8dc86` | `3c142f8ba744e981151c402c952061214e33aad4e9f0a9a74e9ea5723d648ab6` |
| Arduino S3 boundary | 1000 | 3 | `05f4f35fb1e2547b012db534f327f7b61983f7e12cef9c319d265e6fd84708a1` | `5359c36ec233f876c210132a927179a475c8bfe10096be715fb1eac9153abfb4` |
| Arduino S3 default | 100000 | 1 | `93c8d830ab4ddef3874a90b01d3a1ccb4d0c80b782e882b1425cd49775192fc0` | `995fede37fa3819297f0810a62e3c2d8f2d4e489bc5db72ae21383bf9fae7227` |
| IDF S2 address 0x4B | 100000 | 8 | `e25fd52fffda1b1e638654959ef12900ccc563f1c472d952b7df43017ed6b059` | `8c87d8142df6454b4bc4df54a1f9fdaf8e966d46c1738c3f208c729395806c3b` |
| IDF S2 basic | 100000 | 1 | `2ef0ba58e29441a8d0551cda56db27c68bb89ac6d12ddb8c880bd48bc429a3d7` | `82c1d962143b32da55ed533ad8e25f97350cecf154a797e4a1ae7a3a5893de38` |
| IDF S3 basic | 100000 | 1 | `42fd2a740da62b28c1ca6203430dbb2fb1945bd235d127f4d877d743af2ec028` | `6cbd0c23c7491c5a39b7d059ab7ebb4a7a7b776dec553d257139931ad3275269` |
| IDF S3 two addresses | 100000 | 3 | `760db186723bdbb6c432f76c7cdea755428353af1c2abcac3565f08de3112fbf` | `3e3aba4ddad3b4a1f1850af9b802c29271977638fa0d5171707d28e30c56341a` |

### Hosted S3 images at d104df5

The push run for `d104df5c18831a90094e581f376ba1ff88ac5a18` added the native IDF S3
`address` and `bench` profiles for direct 0x4B heads. Its seven S3 receipts were
imported with the checker. That run's IDF artifacts contained only the
application at `0x10000`. The historical layout called for an ESP-IDF 5.5.5
bootloader at `0x0` and a default partition table at `0x8000` from a local
build of the same example, such as the stage 40 build. Current S3 fixture
images have [complete flash sets](#matching-an-image).

| Hosted profile | Bus | Mask | ELF SHA-256 | BIN SHA-256 |
| --- | --- | --- | --- | --- |
| Arduino S3 bench, 400 kHz at 0x4B | 400000 | 8 | `ab806313df9c74199cfa02cf3ee0dbf83fcce6ea08533ccee43857575d0beaba` | `d5983db3bc856696e8f1aacfceaf082278bf1536ab1eea31362652e5fcc817ae` |
| Arduino S3 boundary | 1000 | 3 | `2d7e3bd2a3e69600fd15e4ddc67c655ea36a30826b1dee32f7d8adbfa076a62d` | `1b77fcd8fa427271801c55dbb41754106bc9bbfacf636826c1da1ca66b00ec8e` |
| Arduino S3 default | 100000 | 1 | `3fe29aee077f448e822db9b2c6f684a6501ca408dc860148f23104cefdedde75` | `ab1357f67ae23bb34a0deda551c7a1e057d2b1a24aff2efb8f7334e00f1e9bec` |
| IDF S3 address, 0x4B at 100 kHz | 100000 | 8 | `be4cd2a5c332cbc3cf7e17aaa9f1b976061161333d99e83e7fb8b0f1570ff6ea` | `ede42ae0e20c8a0beed20d7a3548c1474babb560d88a33c7f54a9c9e61dcdf21` |
| IDF S3 basic | 100000 | 1 | `de171e2358f5d3cdbe9e39d85e49f5722607284440fe158393dae081e794207f` | `7431673df174c794d0607f04fea32ff471b2c265125101cde0fddfdf0ea94455` |
| IDF S3 bench, 0x4B at 400 kHz | 400000 | 8 | `acafdff23ca27c7a2931030f1df10fc89dd13e38078ad04ead14c4931de23a46` | `78921fd1b71850500c9074ebd40cf9f78a0064def9d98c2c31612f384e59241b` |
| IDF S3 two addresses | 100000 | 3 | `4e18e09bcc003e9818dcb788dae50ba8f53b1ac2ca5fa43f4d426545e3b91daa` | `d072f0f321b5216388ba4e500f0505fb277c33d6f34fd808ce4e8f0536e86feb` |

### Stage 69 trace images

The CI `address` (100 kHz) and `bench` (400 kHz) profiles target the single
direct `0x4B` device on the 4 MiB ESP32-S3 fixture. Both backends produce
an application receipt with `observe`, `volatile-cycle` and `trace`.
CI built and checked all four flash sets from
`47de01bbf27e56115a9bc16c66d6ec6cc711f695`. The link jobs printed the
SHA-256 of each `flash-set.json` and application BIN. On 2026-12-12 all four
archived sets matched these digests. The [inventory](accepted-images.json)
keeps its 48 earlier rows and adds these four receipts in table order.
[Arduino S3 job](https://github.com/janhavelka/TMP11x/actions/runs/48647021973/job/149511825534) · [ESP-IDF S3 job](https://github.com/janhavelka/TMP11x/actions/runs/48647021973/job/149511825574)

| Backend | Direct 0x4B profile | CI manifest SHA-256 | Application BIN SHA-256 |
| --- | --- | --- | --- |
| Arduino | `address`, 100 kHz | `979a50deb4554c3bf5b15b9dd0e954a753dbce8ee6e63a2ea6c48901c39ace51` | `c65c718e3b769dba5304d808e4dafaf5613efc057ebcbca1184562d31cc7274e` |
| Arduino | `bench`, 400 kHz | `b557f5e2c2a32691f7608b099ca6c18d623781fe2db7b81be80de35b3b9eea0d` | `9cdad4de0805b718a552efac28d61474b9a82c41779870b769b6c7dbe0709cc6` |
| IDF | `address`, 100 kHz | `bb29fcff3f8d08c1b4616745b37d074fddeb4478196de52bfc4c7bd16f8035fe` | `d2408f933d4ff075e776bae35e495cb6b1275b4ee605907a956fbb2813eed269` |
| IDF | `bench`, 400 kHz | `10c17015ae24a8dfe8a94d16eb930087932cead9cb6d1baeef24985fdd6c40f8` | `fa2722ada43209aa1f7f7d776110f53c7bc81255751a263af5a3bebd7a3676c2` |

All four builds predate release 1.0.0. For a live session with one of
these images use `--library 0.1.0`, the full build revision above for
`--firmware` and that row's ELF SHA-256 for `--build`. The
[host rehearsal](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/reports/prompt_69.md#archive-import-and-host-rehearsal)
verified the IDF `bench` BIN and emulated its source and ELF identity
over pipes. The host executable reported its own linked version, 1.0.0.

GitHub lists the Arduino ZIP SHA-256 as `f9a4f43ffdfcae9947a05b8e46ff7ca6aca7fc8047d68d2e4cf27199d372b520`
and the IDF ZIP SHA-256 as `2bc48d3eef4c65ed1166921338eb1d1d0620290370e8ca37b085c621cdc5c012`. Both expire
on 2026-12-17 at approximately 21:06–21:08 UTC.
[Arduino artifact 16454359616](https://github.com/janhavelka/TMP11x/actions/runs/48647021973/artifacts/16454359616) and
[IDF artifact 16455153822](https://github.com/janhavelka/TMP11x/actions/runs/48647021973/artifacts/16455153822)

| Backend | Bootloader | Partition table | Boot selection | Application |
| --- | --- | --- | --- | --- |
| Arduino, `esp32s3fixture` | `0x0 bootloader.bin` | `0x8000 partitions.bin` (Arduino `default.csv`) | `0xE000 boot_app0.bin` | `0x10000 firmware.bin` |
| ESP-IDF 5.5.5 | `0x0 bootloader/bootloader.bin` | `0x8000 partition_table/partition-table.bin` (IDF single factory app) | Factory slot | `0x10000 tmp11x_observation.bin` |

CI checks the linked app, bootloader headers, exact partition table and app
slot capacity. It compares all four Arduino pieces to the generated factory
image and verifies the native offsets and settings against `flasher_args.json`.
Each profile's `flash-set.json` records the build SHA, bus rate, addresses,
flash offsets and the size and SHA-256 of every file, including the ELF, map
and application receipt. The CI log prints the manifest digest.

The durable archive root is
`C:\Users\Honza\agent-loop-logs\TMP11x\firmware\stage69\47de01bbf27e56115a9bc16c66d6ec6cc711f695\`.
It contains `Arduino\address`, `Arduino\bench`, `IDF\address` and
`IDF\bench`. Keep each directory intact. Before use, rerun the checker
on that directory and compare its printed manifest digest to the table.
Inventory commit `94eae959d8346ff883f9e986661e191eb630b832` added the four
receipts in Git blob `df141ee798c9a7a3f444717778599832838fb72d`. The wrapper
verified `main` and `origin/main` at that commit on 2026-12-12 at 08:34:58
Prague time. The firmware source remains `47de01b`.

```text
python -B tools/check_fixture_flash.py <profile-directory> <Arduino|IDF> <address|bench> <built-sha>
```
