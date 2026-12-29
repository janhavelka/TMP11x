# Native IDF campaigns and empty-address tests, 2026-12-09

Fixture: the stage 40 and 41 head on COM3
([2026-12-08 record](../2026-12-08-likal-coils-u2-com3/README.md)): an
owner-confirmed TMP117AIDRVR at 0x4B on a direct bus with the LDC1614 at 0x2A
and passive peers 0x3C, 0x50, 0x51 and 0x54. ALERT is not connected. The
second Likal-coils board on COM18 has its own [record](../2026-12-09-likal-coils-com18/README.md).

Authority: the owner's message of 2026-12-08, "ok regarding the com ports and
ldc1614 - after the ldc1614 tests finish you can finish all the remaining
tests for this concrete hardware setup - you can also use both ports. Btw
also test the idf version". It extends the earlier volatile grant to both
boards. The stage 40 restrictions stay: 400 kHz or below, no general call, no
EEPROM write, only 0x4B except the empty-address test at 0x48. The
[interpretations](interpretations/) bind each run to the original digest
(`fe38a946…`) and its selection. The LDC161x session released both ports
before these runs.

Images, from the d104df5 CI run in the inventory: native IDF 5.5.5 S3 `bench`
(0x4B, 400 kHz) and `address` (0x4B, 100 kHz), IDF `basic` and Arduino
`default` (0x48, 100 kHz) for the empty-address test. A CI IDF artifact holds
the application only; it was flashed at 0x10000 with the stage 40 build's
ESP-IDF 5.5.5 bootloader (SHA-256 `66a097b4…`) at 0x0 and partition table
(`7f00b6c0…`) at 0x8000 ([flash logs](flash/)). Raw transcripts and sample rows
stay in `C:\Users\Honza\Documents\Projects\_archive\TMP11x-remaining-20261208\`.

| Run (UTC) | Image | Selection | Result |
| --- | --- | --- | --- |
| [123540-ababa3e2f647](123540-ababa3e2f647/manifest.json) | IDF 400 kHz | observe, poll-ready, READY soak 600, cycle trial, all campaigns, one-shot soak 600 | FAIL from a runner defect: the averaging estimator aliased (below); READY soak, cycle trial and mode had passed, and restoration passed |
| [125044-af996c50dcc9](125044-af996c50dcc9/manifest.json) | IDF 400 kHz | same, with the fixed estimator | PASS |
| [131409-2d74b69df699](131409-2d74b69df699/manifest.json) | IDF 100 kHz | observe, poll-ready, cycle trial, all campaigns | INCONCLUSIVE: AVG 1 timing unresolved by the first fix; every other campaign PASS |
| [131814-d8f4b833bc93](131814-d8f4b833bc93/manifest.json) | IDF 100 kHz | `avg` with the second fix | PASS |
| [131902-4e899590dfeb](131902-4e899590dfeb/manifest.json) | IDF `basic` at empty 0x48 | `--expect-absent` | FAIL from a runner criterion that expected one bus attempt per command (below) |
| [131939-345ee64fc095](131939-345ee64fc095/manifest.json) | IDF `basic` at empty 0x48 | `--expect-absent` | PASS |
| [132049-6d94a4673e9e](132049-6d94a4673e9e/manifest.json) | Arduino `default` at empty 0x48 | `--expect-absent` | PASS |

Each campaign run started from a fresh firmware boot and ended with the sensor
bound-only at its initial profile (CONFIG `0x0220`, THIGH `0x6000`, TLOW
`0x8000`, OFFSET 0), verified by readback. Every data write was attributed to
a typed command. The final flash log records verified writes of the Arduino
`c563ed1` image and partition table, followed by reset-time serial exceptions.
The campaign journal ends before this flash. [Flash log](flash/final.log)

Runs 131939 and 132049 used the relaxed empty-address criterion before it was
committed in `66fa9cb`; their summaries record the runner file digests.

## Results on the native IDF image

| Campaign | 400 kHz | 100 kHz |
| --- | --- | --- |
| Polling | READY 1091 and 952 ms apart; CONFIG and TEMP read-to-clear PASS | 960 and 1096 ms; PASS |
| Conversion time per conversion (AVG 1, 8, 32, 64) | 16.03–16.18, 15.77–15.85, 15.75–15.82, 15.68–15.84 ms | 15.97–16.15, 15.69–15.86, 15.70–15.89, 15.65–15.84 ms |
| Abort at AVG 64 | Shutdown 538–564 ms into a 1009 ms block: no READY, TEMP unchanged; first READY after resume 1025–1055 ms | Shutdown 538–571 ms; first READY after resume 1027–1060 ms |
| Mode and one-shot | Two writes per shot; MOD=11 after each | Same |
| Limits, routing | Alert latch, acknowledgement, re-arm; LOW latch; therm hold and release; CONFIG `0x0228`, `0x0224`, `0x022C` | Same |
| Offset | +128 counts managed: TEMP +126; exact word restored | +125 |
| Invalidate, recover | Bus-silent invalidate; recover with four writes | Same |
| Addressed reset | One write. Initial profile observed again with `CONFIG_MISMATCH`, DIRTY and EEPROM_UL locked. Stored defaults unverified. | Same |
| Jobs | `read --fresh` after two tries; jobs `read`, `tryfresh` (no writes), `recover`, `configure`, `init` (four writes each), cancelled `tryfresh` (no transfer), one-shot job (two writes), watch stopped after two samples | Same |
| READY soak, 600 samples | No unobserved indication; TEMP 21.59–21.73 °C | — |
| One-shot soak, 600 at 1 s | Shots 1148–1195 ms apart, 1200 writes and 3000 reads, TEMP 21.70–21.86 °C | — |

The IDF console needs about 10 ms per request, against about 3 ms on the
Arduino image, so CONFIG polls are coarser there. In the first run the
averaging campaign counted blocks by rounding READY gaps to their median.
With 10.5 ms polls against 16 ms blocks the gaps alternate near 11 and 22 ms,
the median fell between them, and the count doubled. The runner now fits one
period to every READY bracket (`1e147d5`) and assigns block counts in order
with 1 ms of read latency (`fca8790`). Coarse polling then widens the bounds
instead of failing the sensor. The fixed fit gives 15.97–16.19 ms for the
100 kHz AVG 1 data of run 131409.

## Empty address

With no device at 0x48, both adapters report the first transfer as a
transport failure. The IDF adapter reports `I2C_ERROR`; the Arduino adapter
reports `I2C_SHORT_TRANSFER`, because Wire cannot tell an address NACK from
a short read. Each subsequent `config`, `read` and `begin` reply reported
`I2C_BUS`, consistent with the adapters' fault latch. The snapshots before
`identity` and after `begin` recorded one pointer/read attempt in total and
zero data writes. Health reported the failure and an offline sensor. The
current runner brackets each of `identity`, `config` and `read` with
counters. Physical verification of those per-command counts remains open.

## Still NOT RUN

The ALERT pin, MOD during a shot, power loss and other models, as in the
[stage 41 record](../2026-12-08-likal-coils-u2-com3/README.md#still-not-run).

## Unattended runs

Runs 170328 and 170418 started the unattended series under the owner's later
message of 2026-12-09. They are recorded with the runs of 2026-12-10 in the
[unattended record](../2026-12-10-likal-coils-u2-com3/README.md).
