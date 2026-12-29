# Second TMP117-compatible unit on COM18, 2026-12-09

Fixture: the second Likal-coils head, on an ESP32-S3 board with 4 MB flash
(MAC `1c:db:d4:80:c9:5c`) on COM18. Its sensor answers at 0x4B with ID
`0x0117` (TMP117 group, revision 0). The head follows the same design as the
COM3 head, with the LDC1614 at 0x2A and passive peers 0x3C, 0x50, 0x51 and
0x54. None of them was addressed, and ALERT is not connected. The part
marking was not verified: the summary of the identification run 123558
copies the COM3 package text "owner-confirmed TMP117AIDRVR", and from run
123617 the package field says the marking is unverified. Its initial profile equals the
COM3 unit's (CONFIG `0x0220`, THIGH `0x6000`, TLOW `0x8000`, OFFSET 0). Its
EEPROM2 and EEPROM3 words (`3926`, `9762`) differ from the COM3 unit's
(`3910`, `9789`), consistent with the two separately identified fixtures.
The shadow words do not identify a package or grade.

Authority, restrictions and images are those of the
[COM3 record of the same day](../2026-12-09-likal-coils-u2-com3/README.md). The
Arduino images are the inventory's S3 `address` profiles from `74fb5da`
(400 kHz) and `c563ed1` (100 kHz), each with the 4 MB partition table. The IDF
image is the d104df5 `bench` application with the stage 40 bootloader and
partition table ([flash logs](flash/), [interpretations](interpretations/)).

| Run (UTC) | Image | Selection | Result |
| --- | --- | --- | --- |
| [123558-0481ad3b966b](123558-0481ad3b966b/manifest.json) | Arduino 400 kHz | observe, poll-ready (identification) | PASS, READY 1026 ms apart |
| [123617-63438656ae8a](123617-63438656ae8a/manifest.json) | Arduino 400 kHz | poll-ready, cycle trial, all seven campaigns, watch soak 600 | PASS |
| [125133-6b3ff889ba5f](125133-6b3ff889ba5f/manifest.json) | Arduino 100 kHz | poll-ready, `jobs`, one-shot soak 3600 × 1 s | PASS |
| [140128-cd84588e6167](140128-cd84588e6167/manifest.json) | IDF 400 kHz | poll-ready, READY soak 600, cycle trial, all seven campaigns, one-shot soak 600 | PASS |

Every write was attributed and restored, and each run ended at the initial
profile. The final flash log records verified writes of the Arduino
`74fb5da` 400 kHz image and partition table, followed by reset-time serial
exceptions. The campaign journal ends before this flash. [Flash log](flash/final.log)

| Campaign | Arduino 400 kHz | IDF 400 kHz |
| --- | --- | --- |
| Conversion time per conversion (AVG 1, 8, 32, 64) | 15.93–16.18, 15.75–15.87, 15.60–15.78, 15.62–15.78 ms | 15.87–16.19, 15.71–15.83, 15.73–15.82, 15.74–15.88 ms |
| Abort at AVG 64 | Shutdown 513–524 ms into a 1005 ms block; first READY after resume 1018–1030 ms | Shutdown 538–565 ms into 1012 ms; 1001–1028 ms |
| Mode and one-shot | MOD=11 after each completed shot | Same |
| Limits, routing, offset | Latches, therm hold and release, routing registers; offset shift 126 counts | Same; 126 counts |
| Reset, recover, jobs | Initial profile observed again with `CONFIG_MISMATCH` and DIRTY. Bus-silent invalidate and every job kind. | Same |
| Soaks | Watch: 600 samples 1000–1001 ms apart, 22.38–22.57 °C, largest step 0.023 °C | READY: 600 samples, one unobserved indication; one-shot: 600, 1148–1195 ms apart, 22.83–23.05 °C |

At 100 kHz the jobs campaign passed, and the 1 h one-shot soak ran 3600 shots
1145–1164 ms apart at 22.38–23.07 °C with a largest step of 0.023 °C.
Each 60-shot window recorded 120 writes and 300 reads.

The second unit matches the first within the measured bounds, which supports
the [stage 41 observations](../2026-12-08-likal-coils-u2-com3/README.md#results):
15.6–16.2 ms per conversion and MOD=11 after a completed one-shot.
Resume timing was consistent with a new block. The post-reset match to
the initial profile does not establish a reload mechanism.

## Unattended runs

Runs 170353, 170420 and 170540 started the unattended series under the owner's
later message of 2026-12-09. They are recorded with the runs of 2026-12-10 in
the [unattended record](../2026-12-10-likal-coils-com18/README.md).
