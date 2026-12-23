# COM3 TMP117 endurance test on 23 December 2026

**PASS for 12 continuous hours of read-only TEMP access.** All 432,001
samples returned OK on one boot. Device timestamps span **12 h 00 min
04.953 s**. The first and last complete host replies were 43,205.586 s
apart. The [first attempt](../2026-12-22-likal-coils-u2-com3/stress.md#first-long-watch)
failed on one short interval. No data from it counts toward this run.

The [later timing retest](timing.md) measured conversion cadence
on four updated images. Its results are separate from this watch.

## Results

[Plan](plan.md) · [Raw file digests](002801-88a92a2ddc1c/manifest.json) ·
[Statistics and gap histogram](stress-controller/stress-stats.json)

| Check | Observation |
|---|---|
| Time | Runner from 00:28:00 to 12:28:07 UTC, 01:28 to 13:28 Prague time. Device ticks 13056 to 43218009 ms. |
| Completion | 72 windows of 6,000 readings and one final reading. 432,001 ordinary reads, pointer writes matched, no data, retained or mux activity during the watch. |
| Spacing | 431,893 intervals of 100 ms and 35 of 101 ms within windows. The 72 host-paced boundaries ranged from 149 to 309 ms. No gap below the stock 99 ms floor. |
| Longest gaps | 309 ms on the device across windows 69–70, before sample 414,001. Maximum interval between complete host replies was 591 ms. No maximum jitter guarantee. |
| TEMP | 22.921875 to 23.8125 °C, mean 23.413794 °C. Largest step 0.015625 °C. All within 0 to 60 °C and the 1 °C step limit. |
| Continuity | Session `6088009307788114248`. Sequential replies 2 through 432389 across all three invocations. No restarts, counter saturation, transport errors or retries. |

The sensor ran continuously at CONV 4, AVG 8 with roughly one update
per second. The watch requested reads every 100 ms. Samples report
`fresh=null` and may repeat the last conversion. CONFIG and TEMP
reads can acknowledge flags. The run measures read reliability on
one fixture. It cannot establish absolute accuracy, conversion count,
READY loss or pin behavior.

## Configuration and verification

Used the [same fixture and authorization](../2026-12-22-likal-coils-u2-com3/stress.md#setup)
on Likal_coils U2 TMP117AIDRVR at 0x4B, direct 400 kHz. Unchanged
[reviewed Arduino S3 bench application](stress-controller/na400-flash.json)
`b62529f080cd0f4656db17c29209ba3ba8eea0d5`, library 1.0.0, protocol
2 and stock [runner](../../../tools/hil_tmp11x_runner.py) at
`8ff6078529954b147ad019dadea54294774cbcbd`. After dry admission and
live review, used COM3 at 115200 baud with `--soak-watch 432001
--soak-interval-ms 100 --soak-window 6000 --timeout 60 --archive-raw`.
Windows were ten times longer than in the failed attempt. Python 3.13.15
reported 100 ns monotonic resolution on this Windows host. The 59
offline serial tests passed on this interpreter with pySerial 3.5.
Window size and host clock both changed. Their individual effects
were not measured.

The ledger gives UTC start HHMMSS, requests, reply lines and increments
in firmware transfer counters. No sensor restoration was needed.

| Run | UTC | Status | Requests | Replies | Reads | Retained | Writes | Restore |
|---|---|---|---:|---:|---:|---:|---:|---|
| [long-observe](002754-f01790a40c44/summary.json) | 002754 | PASS | 52 | 67 | 47 | 0 | 0 | NOT RUN |
| [long-overnight](002801-88a92a2ddc1c/summary.json) | 002801 | PASS | 236 | 432252 | 432019 | 0 | 0 | NOT RUN |
| [closing-observe](122809-9f32f044a817/summary.json) | 122809 | PASS | 54 | 69 | 49 | 0 | 0 | NOT RUN |

- The watch invocation included 18 preliminary reads. Its sample
  counter snapshots went from 65 to 432066. Both surrounding
  `--poll-ready` checks passed. Stable CONFIG 0220, ID 0117,
  THIGH 6000, TLOW 8000, OFFSET 0000, EEPROM_UL 0000 and all three
  shadows D02D/0F46/263D (hex) agreed before and after. No pending
  COM3 restoration hold. The [fixture limits](../2026-12-22-likal-coils-u2-com3/stress.md#unperformed-cases)
  still apply. No EEPROM cycle spent.
- Checked all manifest digests, request intent and bytes, protocol
  checksums, sequence, target, every sample against the transcript and
  all 73 counter windows. An independent reader reproduced the spans,
  counts, extrema, largest device gap and final profile.
- [Fresh backup](stress-controller/before.json) and
  [verification](stress-controller/verify-before.txt) preceded the
  [bench upload](stress-controller/na400-flash.txt). Wrote the original
  image back to address zero and [verified all 4 MiB](stress-controller/verify-after.txt).
  Windows reported error 31 on watchdog disconnect after verification.
  Checked the same S3 MAC on re-enumeration before recording
  [restoration](stress-controller/watch-restored.json). Both backups
  matched SHA-256 `1552772b976a3ef4a02f744d4c18228bd4b0d401ad5d2b31072d56bc1da854a6`.
  The test did not check the original application's runtime health.
- Keep `../_archive/TMP11x-COM3-20261223-stress/` beside this checkout.
  The manifest in each run directory identifies the original transcript
  and samples. The archive includes `as-found.bin`, `dry/` plans and
  `controller-logs/` with [original logs](stress-controller/logs.json),
  timestamps, offline results and local review scripts.
