# Unattended native IDF runs on COM3, 2026-12-09 and 2026-12-10

Fixture: the stage 40 and 41 head on COM3, with an owner-confirmed
TMP117AIDRVR at 0x4B ([record](../2026-12-08-likal-coils-u2-com3/README.md)).
ALERT is not connected. Authority, restrictions and the grant digest
(`3f9cfc79…`) are those of the
[COM18 unattended record](../2026-12-10-likal-coils-com18/README.md). The
[interpretations](interpretations/) bind each run's selection.

Image: the native IDF 5.5.5 `d104df5` S3 `bench` application (0x4B, 400 kHz,
ELF `acafdff2…`) with the stage 40 bootloader and partition table
([flash log](../2026-12-09-likal-coils-u2-com3/flash/unattended-idf-400k.log)).
The board ran it from the first flash on 2026-12-09 to the end of this
record. Raw transcripts and sample rows stay in
`C:\Users\Honza\Documents\Projects\_archive\TMP11x-unattended-20261209\`.

| Run (UTC) | Selection | Result |
| --- | --- | --- |
| [09 170328-ba692ebe6489](../2026-12-09-likal-coils-u2-com3/170328-ba692ebe6489/manifest.json) | poll-ready, READY soak 28800 | FAIL before sensor traffic: the IDF flash had failed on a busy port, and the runner refused the Arduino firmware still on the board |
| [09 170418-9988ec448490](../2026-12-09-likal-coils-u2-com3/170418-9988ec448490/manifest.json) | same, after a verified flash | PASS |
| [011744-910b59d98aaa](011744-910b59d98aaa/manifest.json) | all seven campaigns, 20 iterations | INCONCLUSIVE: averaging in every iteration (below). The other 120 campaign runs PASS, every restoration PASS |
| [012924-80961148cb4b](012924-80961148cb4b/manifest.json) | one-shot soak 28800 × 1 s | PASS |
| [104213-f0c781a38819](104213-f0c781a38819/manifest.json) | reboot recovery | PASS |

Every write was attributed to a typed command. Each run that wrote ended with
the sensor bound-only at its initial profile (CONFIG `0x0220`, THIGH
`0x6000`, TLOW `0x8000`, OFFSET 0), verified by readback.

## Results

READY soak (170418) collected 28,800 samples. Of the 28,799 intervals,
28,767 were 997–1,060 ms and 32 were 2,026–2,071 ms. From the long intervals
and continuous polling, the runner inferred 32 missed READY indications
(0.11% relative to the sample count).
Their physical cause remains unverified. The sample journal counted 93,638
CONFIG polls. The last counter snapshot showed 122,485 reads and zero data
or mux writes. TEMP ranged from 21.60 to 22.84 °C with a largest step of
0.023 °C. The second unit had 35 long intervals with denser polling.
[COM18 results](../2026-12-10-likal-coils-com18/README.md#results)

Endurance (011744): 20 iterations of mode, averaging, limits, offset,
recover, reset and jobs, each restoring the baseline every time. Mode,
limits, offset, recover, reset and jobs passed all 20 iterations. The last
iteration gave 15.60–15.87, 15.71–15.90 and 15.71–15.86 ms per conversion at
AVG 8, 32 and 64. At AVG 64, shutdown occurred 539–568 ms into a
1010 ms block. The first READY after resume at 972–1034 ms was consistent
with a fresh block. The managed offset shifted TEMP by 126 counts.

Averaging was INCONCLUSIVE in all 20 iterations. The archived summary
retains detailed timing only for the last iteration, where AVG 1 alone
was inconclusive. It gives no reason for the earlier 19 verdicts. The IDF
console needs about 10 ms per request, so READY polls land 10–14 ms apart
against 16 ms blocks. Since `b4739ec` a timing verdict needs at least half of
the READY indications to follow a poll that saw the flag clear. Otherwise
READY on consecutive polls could hide two blocks in one interval. In the last
iteration only 17 of 41 did. The AVG 1 fit of 14.59–16.17 ms stayed inside
the 13–17.5 ms one-shot range used here as a derived comparison. The fit
allows up to 10 % unobserved indications. The earlier fit had no such rule,
gave each READY its nearest block count and reported 16.03–16.18 ms in run
[125044](../2026-12-09-likal-coils-u2-com3/README.md). The Arduino console
polls about every 3 ms and resolves AVG 1 (15.92–16.14 ms on COM18). Stages
69 and 70 plan a firmware-timed READY trace that takes the console out of the
measurement.

One-shot soak (012924) collected 28,800 successful, fresh managed one-shots.
The first and last sample were 33,083.717 s apart (9 h 11 min), with
1,148–1,220 ms between samples. Every 60-shot window recorded 120 writes (guarded
shutdown and trigger) and 300 reads, 57600 writes and 144000 reads in total.
TEMP read 20.34–22.66 °C, largest step 0.039 °C. The baseline mode was
restored and verified.

Reboot recovery (104213), with runner `79b3a7f`: CYCLE 5 survived the MCU
watchdog reset with the sensor powered. The new boot showed no write since
boot, the original bus, ID and EEPROM words, and a bound-only instance with
unknown trust. `begin` wrote four words to restore the initial profile.
`end` returned the instance to bound-only. As on COM18, esptool exited 1
after the successful reset. The runner recorded the status and let the
new boot decide.
