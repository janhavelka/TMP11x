# COM3 timing follow-up on 23 December 2026

**The first-read deadline and the IDF console shortfall are resolved on
these four images. Dense READY polling still gives incomplete evidence.**
The [original 14 inconclusive runs](../2026-12-22-likal-coils-u2-com3/stress.md#timing-results)
retain their verdicts. The [12-hour watch](README.md) used the earlier
Arduino image. It measured successful reads, which may repeat a conversion.

## What changed

The two IDF console runs previously saw 17 and 18 clear-to-ready
brackets at AVG 1. Both now saw **41/41**. All 16 console cases, 15/16
firmware AVG cases and all eight abort checks passed. The one unresolved
AVG case was IDF 100 kHz at AVG 1 with 2 ms polling.

The other 12 historical runs covered firmware AVG, guarded fast and
unchanged slow sweeps on each stack and rate. Previously 49/55 captures
exceeded the read ceiling on poll zero. The [new builds](../../firmware-cli-handoff.md#s3-timing-builds)
pace USB replies differently on IDF, run selected diagnostic and I²C code
from internal RAM and start the trace clock after admission formatting.
No discarded warm-up read. These changes were measured together.
The data cannot isolate a single latency source.

| Stack and rate | Captures meeting schedule | First read (µs) | Maximum read / limit (µs) | Spacing as % of request |
|---|---:|---:|---:|---:|
| IDF 400 kHz | 86/86 | 190–207 | 207 / 500 | 98.7–104.8 |
| IDF 100 kHz | 37/37 | 554–570 | 570 / 900 | 98.7–103.3 |
| Arduino 100 kHz | 37/37 | 610–638 | 638 / 900 | 99.1–100.3 |
| Arduino 400 kHz | 44/44 | 246–269 | 269 / 500 | 98.8–100.6 |

All 204 captures published completely with 1 µs reported resolution
and zero skipped slots. There were 534,482 CONFIG polls, 8,515 READY
indications and 8,311 usable brackets after removing the first indication
of each capture. Of those captures, 116 met the derived TMP117 criterion,
70 resolved only cycle cadence and 18 had no feasible fit. None produced
a conclusive out-of-range conversion time.

## Choosing a polling interval

- For these diagnostics, **5 ms** worked across all four builds.
  All 24 guarded repetitions fit CONV 0 AVG 1, with bounds spanning
  16.0152–16.0750 ms. All 12 passive repetitions fit CONV 4 AVG 8.
  The fits still imply some missed indications. See the [per-cell
  results](#sweep-repetitions) before interpreting a zero.
- On IDF 400 kHz the separate 788 ms series passed **20/20 at 1 ms**
  (45–50 usable brackets per run, 15.9958–16.0686 ms) and **20/20 at
  2 ms** (47–49 brackets, 15.9533–16.0875 ms). Each range encloses
  all the individual bounds. This is v2 evidence. The [December 21
  primary](../2026-12-21-likal-coils-u2-com3/README.md) used a different
  image and remains inconclusive.
- Use the driver's readiness hint and a bounded fresh read in ordinary
  firmware. A hint is an opportunity to check. A CONFIG or TEMP read
  can acknowledge flags. The sweeps do not identify a loss window,
  demonstrate a physical cause or prove every conversion can be counted.
  ALERT was unwired. A 10 ms guarded interval still cannot meet the
  strict 9,750 µs separation bound under the [fixed plan](timing-plan.md).
  The 10 ms passive cells measure only the slower cycle.

## What remains inconclusive

**Nine of 27 invocations** contained an unresolved timing result.
The other 18 passed. All eight inconclusive sweep cells and the one
AVG case appear below. Q denotes the preliminary schedule capture.
Repetition numbers start at one. A schedule can qualify even when the
READY cadence cannot be fitted. The runner judges sweep cadence on the
independent repetitions. The extra Arduino 400 kHz 1 ms row retains its
unresolved Q alongside two passing repetitions.

| Selection | Poll (ms) | Unresolved captures | Lower bound on missed blocks under one period | Cap per capture |
|---|---:|---|---|---:|
| i400 dense | 0.5 | 1, 2 | 5, 6 | 4 |
| i100 passive | 1 | 2 | 4 | 1 |
| i100 AVG 1 | 2 | AVG capture | 5 | 4 |
| i100 guarded | 2 | 2, 3, 4 | 7, 5, 5 | 4 |
| i100 dense | 1 | Q, 1, 2 | 12, 6, 9 | 4 |
| a100 passive | 1 | 1 | 2 | 1 |
| a100 guarded | 2 | 2 | 6 | 4 |
| a100 dense | 1 | Q, 1, 2 | 6, 8, 8 | 4 |
| a400 dense | 1 | Q | Incompatible period bounds | 4 |
| a400 dense | 0.5 | Q, 2 | 5, then incompatible bounds | 4 |

For the 16 over-budget cases, use the same usable brackets
`[Lᵢ, Uᵢ]` as the runner, widened by one clock quantum at either end.
The period cannot exceed the smallest `(Uⱼ − Lᵢ)/(j − i)` for any
`j > i` or the domain ceiling. With this upper bound `Pmax`, each
adjacent pair requires at least `max(0, ceil((Lᵢ₊₁ − Uᵢ)/Pmax) − 1)`
missed blocks. The sum already exceeds the cap. These are conditional
lower bounds, with no rate estimate for the unresolved cell.

The other two [Arduino captures](142510-5c94cb0140e3/summary.json)
contradict a single period. With at most four missing blocks, each
pair spans between `j − i` and `j − i + 4` periods. Intersecting the
pair bounds fixes each adjacent count. The following exact constraints
cannot hold together, even with widened timestamps.

| Capture | Polls imposing an upper bound (µs) | Polls imposing a lower bound (µs) |
|---|---|---|
| 1 ms Q | 20–788, 769208 / 48 | 788–1190, 400792 / 25 |
| 0.5 ms repetition 2 | 442–1147, 353208 / 22 | 1147–2112, 481792 / 30 |

Timing variation or timestamp error could violate these assumptions.
An independently timed conversion reference would help distinguish
the explanations. No criteria changed and no capture was retried.

## Provenance and restoration

Used the [predeclared plan](timing-plan.md) on the same Likal_coils U2
TMP117AIDRVR, ID 0x0117, at 0x4B on COM3. The owner requested resolution
of these results within the active COM3 feature test. Input came via
stdin. Each interpretation records its digest, route, selection and
restrictions. No future permission follows. The bus was direct and
exclusive, 3.3 V nominal, unmeasured. Initial dump TEMP ranged from
3006 to 3020 counts (23.48–23.59 °C rounded). No independent thermometer.
No scans, peer access, power switching, sensor resets, EEPROM writes,
general call or ARA.

- [Firmware CI](https://github.com/janhavelka/TMP11x/actions/runs/51346516306)
  passed eight jobs at `4f5cd368687f5c40b5bd30e718f9d51f59ad846e`.
  Both archive hashes and all 34 selected files matched in independent
  review. Local CTest passed 90/90, including CLI scheduling and trace
  regressions. [Receipt integration](https://github.com/janhavelka/TMP11x/actions/runs/51348481837)
  at `708c5977b78de5e34c3f659bbcb9a1b49ff81d6e` passed eight jobs
  and 11 focused local tests. Used that tree's stock runner and
  checked all 27 dry plans before opening the port.
- The [S3](timing-controller/identify.txt) matched USB 303A:1001 and
  MAC `1C:DB:D4:80:DC:2C`. [Verified the backup](timing-controller/verify-before.txt)
  before writing. All 14 segments in four [flash sets](timing-controller/)
  passed digest verification. The 19 sessions included 15 MCU-only
  restarts between independent tests. Windows error 31 followed each
  watchdog disconnect. Required the same USB identity on return.
- Replayed 19,474 requests and 45,018 replies. Independent review
  matched 15,859 published trace rows to the wire records. Counts
  totalled 557,955 reads and 2,640 volatile data writes. Each trace
  matched its scheduled reads and pointer writes with zero data or
  mux writes during capture. Checked all 124 trial baselines and
  readbacks across 18 writing invocations. All restored, no open hold.
- [Closing observation](142530-19b41ca37958/summary.json) found
  stable CONFIG 0220, THIGH 6000, TLOW 8000, OFFSET 0000, EEPROM_UL
  0000 and unchanged D02D/0F46/263D shadows. Restored and
  [verified all 4 MiB](timing-controller/verify-after.txt) against the
  [original image](timing-controller/before.json) with SHA-256
  `1552772b976a3ef4a02f744d4c18228bd4b0d401ad5d2b31072d56bc1da854a6`.
  The original application's runtime health was outside this check.
- Keep `../_archive/TMP11x-COM3-20261223-timing/` beside this checkout.
  Each linked run includes its manifest, authorization interpretation
  and image identity. The archive retains the 4 MiB backup, raw traces,
  transcripts, dry plans and `controller-logs/` with [original
  logs](timing-controller/logs.json), host timestamps, verification
  scripts and local test logs. [All 204 captures](timing-traces.csv)
  include schedule extrema, gap bounds and raw fit outcomes.

## Run index

Times are UTC on December 23, in HHMMSS. `i` denotes native IDF and
`a` Arduino. The suffix is the bus rate in kHz. INC means INCONCLUSIVE.
The closing run used Arduino at 400 kHz. Each row links to its summary.

Averaging bounds are per conversion in ms and rounded outward.
The console counts confirmed clears. The firmware counts usable
brackets. In the sweep table, counts exclude Q. A passive PASS
means a unique cycle fit, recorded as `cycle_cadence_only` in the raw
conversion verdict. A resolved cell has a unique missing count per
repetition. Its denominator sums the intervals between usable brackets
plus the inferred missing blocks. Each resolved main cell met the
planned exposure. Wilson intervals describe sampling uncertainty only
under independent opportunities. Correlation and model error remain
unmeasured. Dashes withhold rates on unresolved cells.

| Run | UTC | Status | Requests | Replies | Reads | Writes | Restore |
|---|---|---|---:|---:|---:|---:|---|
| [i400-observe](140251-6b3bb78137f7/summary.json) | 140251 | PASS | 52 | 67 | 47 | 0 | NOT RUN |
| [i400-passive](140257-57e405584f10/summary.json) | 140257 | PASS | 516 | 1848 | 152498 | 0 | NOT RUN |
| [i400-console](140631-b316c009c574/summary.json) | 140631 | PASS | 1260 | 1385 | 1364 | 40 | PASS |
| [i400-avg](140700-f4eecdcbba05/summary.json) | 140700 | PASS | 278 | 636 | 2623 | 40 | PASS |
| [i400-guarded](140735-87857f6f7489/summary.json) | 140735 | PASS | 1360 | 3774 | 7662 | 280 | PASS |
| [i400-dense](140811-db52c02e93df/summary.json) | 140811 | INC | 592 | 1616 | 11574 | 120 | PASS |
| [i400-replica1](140833-c8ceda3ac822/summary.json) | 140833 | PASS | 1969 | 5029 | 19212 | 420 | PASS |
| [i400-replication](140912-cb2d831ec8d1/summary.json) | 140912 | PASS | 1969 | 5032 | 10938 | 420 | PASS |
| [i100-observe](140955-48d92f6115ff/summary.json) | 140955 | PASS | 56 | 71 | 51 | 0 | NOT RUN |
| [i100-passive](141002-68d636014b15/summary.json) | 141002 | INC | 416 | 1480 | 72402 | 0 | NOT RUN |
| [i100-console](141253-5e27e96eaf47/summary.json) | 141253 | PASS | 1230 | 1355 | 1334 | 40 | PASS |
| [i100-avg](141322-8eac03b7596d/summary.json) | 141322 | INC | 276 | 627 | 2622 | 40 | PASS |
| [i100-guarded](141358-92f4ccdc8a88/summary.json) | 141358 | INC | 1359 | 3729 | 7662 | 280 | PASS |
| [i100-dense](141434-05c52d460edd/summary.json) | 141434 | INC | 302 | 803 | 3996 | 60 | PASS |
| [a100-observe](141457-2f4e6a3843b2/summary.json) | 141457 | PASS | 55 | 70 | 50 | 0 | NOT RUN |
| [a100-passive](141504-73c29b6e6a30/summary.json) | 141504 | INC | 416 | 1482 | 72402 | 0 | NOT RUN |
| [a100-console](141753-f92f598b08f6/summary.json) | 141753 | PASS | 1253 | 1378 | 1357 | 40 | PASS |
| [a100-avg](141823-12558bbc66fc/summary.json) | 141823 | PASS | 280 | 634 | 2625 | 40 | PASS |
| [a100-guarded](141858-7d9a5955cb6e/summary.json) | 141858 | INC | 1360 | 3745 | 7662 | 280 | PASS |
| [a100-dense](141932-43fce8471b95/summary.json) | 141932 | INC | 302 | 809 | 3996 | 60 | PASS |
| [a400-observe](141953-c629ab7cea12/summary.json) | 141953 | PASS | 56 | 71 | 51 | 0 | NOT RUN |
| [a400-passive](142000-a43a0db547ba/summary.json) | 142000 | PASS | 516 | 1851 | 152498 | 0 | NOT RUN |
| [a400-console](142332-b5cd54b49933/summary.json) | 142332 | PASS | 1313 | 1438 | 1417 | 40 | PASS |
| [a400-avg](142402-543840893af4/summary.json) | 142402 | PASS | 282 | 640 | 2627 | 40 | PASS |
| [a400-guarded](142437-1a911ab95e91/summary.json) | 142437 | PASS | 1360 | 3760 | 7662 | 280 | PASS |
| [a400-dense](142510-5c94cb0140e3/summary.json) | 142510 | INC | 592 | 1619 | 11574 | 120 | PASS |
| [closing-observe](142530-19b41ca37958/summary.json) | 142530 | PASS | 54 | 69 | 49 | 0 | NOT RUN |

## Averaging

| Run | AVG | READY | Clear or usable brackets | Conversion bounds (ms) | Outcome |
|---|---:|---:|---:|---|---|
| [i400-console](140631-b316c009c574/summary.json) | 1 | 41 | 41 | 15.9061–16.1509 | PASS |
| [i400-console](140631-b316c009c574/summary.json) | 8 | 13 | 13 | 15.6663–15.8058 | PASS |
| [i400-console](140631-b316c009c574/summary.json) | 32 | 7 | 7 | 15.6945–15.8506 | PASS |
| [i400-console](140631-b316c009c574/summary.json) | 64 | 6 | 6 | 15.6507–15.8194 | PASS |
| [i400-avg](140700-f4eecdcbba05/summary.json) | 1 | 50 | 49 | 15.9959–16.0499 | PASS |
| [i400-avg](140700-f4eecdcbba05/summary.json) | 8 | 18 | 17 | 15.7484–15.7805 | PASS |
| [i400-avg](140700-f4eecdcbba05/summary.json) | 32 | 11 | 10 | 15.7215–15.7785 | PASS |
| [i400-avg](140700-f4eecdcbba05/summary.json) | 64 | 10 | 9 | 15.7183–15.7817 | PASS |
| [i100-console](141253-5e27e96eaf47/summary.json) | 1 | 41 | 41 | 15.9090–16.1431 | PASS |
| [i100-console](141253-5e27e96eaf47/summary.json) | 8 | 13 | 13 | 15.6867–15.8399 | PASS |
| [i100-console](141253-5e27e96eaf47/summary.json) | 32 | 7 | 7 | 15.6243–15.7765 | PASS |
| [i100-console](141253-5e27e96eaf47/summary.json) | 64 | 6 | 6 | 15.6653–15.8389 | PASS |
| [i100-avg](141322-8eac03b7596d/summary.json) | 1 | 44 | 43 | — | INCONCLUSIVE |
| [i100-avg](141322-8eac03b7596d/summary.json) | 8 | 17 | 16 | 15.7286–15.7746 | PASS |
| [i100-avg](141322-8eac03b7596d/summary.json) | 32 | 11 | 10 | 15.7054–15.7520 | PASS |
| [i100-avg](141322-8eac03b7596d/summary.json) | 64 | 10 | 9 | 15.7176–15.7824 | PASS |
| [a100-console](141753-f92f598b08f6/summary.json) | 1 | 41 | 41 | 15.8817–16.0983 | PASS |
| [a100-console](141753-f92f598b08f6/summary.json) | 8 | 13 | 13 | 15.6497–15.8126 | PASS |
| [a100-console](141753-f92f598b08f6/summary.json) | 32 | 7 | 7 | 15.6370–15.7717 | PASS |
| [a100-console](141753-f92f598b08f6/summary.json) | 64 | 6 | 6 | 15.6273–15.8097 | PASS |
| [a100-avg](141823-12558bbc66fc/summary.json) | 1 | 47 | 46 | 15.9881–16.0953 | PASS |
| [a100-avg](141823-12558bbc66fc/summary.json) | 8 | 18 | 17 | 15.7448–15.7858 | PASS |
| [a100-avg](141823-12558bbc66fc/summary.json) | 32 | 10 | 9 | 15.7117–15.7520 | PASS |
| [a100-avg](141823-12558bbc66fc/summary.json) | 64 | 10 | 9 | 15.6863–15.7512 | PASS |
| [a400-console](142332-b5cd54b49933/summary.json) | 1 | 41 | 41 | 15.9188–16.1431 | PASS |
| [a400-console](142332-b5cd54b49933/summary.json) | 8 | 13 | 13 | 15.6994–15.8399 | PASS |
| [a400-console](142332-b5cd54b49933/summary.json) | 32 | 7 | 7 | 15.6770–15.7814 | PASS |
| [a400-console](142332-b5cd54b49933/summary.json) | 64 | 6 | 6 | 15.6711–15.8536 | PASS |
| [a400-avg](142402-543840893af4/summary.json) | 1 | 50 | 49 | 15.9540–16.0460 | PASS |
| [a400-avg](142402-543840893af4/summary.json) | 8 | 18 | 17 | 15.7249–15.7517 | PASS |
| [a400-avg](142402-543840893af4/summary.json) | 32 | 11 | 10 | 15.6986–15.7508 | PASS |
| [a400-avg](142402-543840893af4/summary.json) | 64 | 10 | 9 | 15.6870–15.7505 | PASS |

## Sweep repetitions

| Run | µs | Schedule qualified | PASS / reps | Polls | READY | Missing / blocks | 95% Wilson (%) | Outcome |
|---|---:|---|---:|---:|---:|---|---|---|
| [i400-passive](140257-57e405584f10/summary.json) | 1000 | yes | 3/3 | 30003 | 31 | 0/25 | 0.00–13.32 | PASS |
| [i400-passive](140257-57e405584f10/summary.json) | 2000 | yes | 3/3 | 15003 | 29 | 1/24 | 0.74–20.24 | PASS |
| [i400-passive](140257-57e405584f10/summary.json) | 5000 | yes | 3/3 | 6003 | 30 | 1/25 | 0.71–19.54 | PASS |
| [i400-passive](140257-57e405584f10/summary.json) | 10000 | yes | 3/3 | 3003 | 31 | 0/25 | 0.00–13.32 | PASS |
| [i400-passive](140257-57e405584f10/summary.json) | 500 | yes | 3/3 | 60003 | 28 | 1/23 | 0.77–20.99 | PASS |
| [i400-guarded](140735-87857f6f7489/summary.json) | 2000 | yes | 6/6 | 3606 | 449 | 5/442 | 0.48–2.62 | PASS |
| [i400-guarded](140735-87857f6f7489/summary.json) | 5000 | yes | 6/6 | 1446 | 455 | 0/443 | 0.00–0.86 | PASS |
| [i400-dense](140811-db52c02e93df/summary.json) | 1000 | yes | 2/2 | 2402 | 148 | 3/147 | 0.70–5.83 | PASS |
| [i400-dense](140811-db52c02e93df/summary.json) | 500 | yes | 0/2 | 4802 | 139 | — | — | INCONCLUSIVE |
| [i400-replica1](140833-c8ceda3ac822/summary.json) | 1000 | yes | 20/20 | 15780 | 982 | 17/959 | 1.11–2.82 | PASS |
| [i400-replication](140912-cb2d831ec8d1/summary.json) | 2000 | yes | 20/20 | 7900 | 983 | 15/958 | 0.95–2.57 | PASS |
| [i100-passive](141002-68d636014b15/summary.json) | 1000 | yes | 2/3 | 30003 | 27 | — | — | INCONCLUSIVE |
| [i100-passive](141002-68d636014b15/summary.json) | 2000 | yes | 3/3 | 15003 | 27 | 2/23 | 2.42–26.80 | PASS |
| [i100-passive](141002-68d636014b15/summary.json) | 5000 | yes | 3/3 | 6003 | 30 | 1/25 | 0.71–19.54 | PASS |
| [i100-passive](141002-68d636014b15/summary.json) | 10000 | yes | 3/3 | 3003 | 31 | 0/25 | 0.00–13.32 | PASS |
| [i100-guarded](141358-92f4ccdc8a88/summary.json) | 2000 | yes | 3/6 | 3606 | 426 | — | — | INCONCLUSIVE |
| [i100-guarded](141358-92f4ccdc8a88/summary.json) | 5000 | yes | 6/6 | 1446 | 440 | 11/439 | 1.40–4.43 | PASS |
| [i100-dense](141434-05c52d460edd/summary.json) | 1000 | yes | 0/2 | 2402 | 135 | — | — | INCONCLUSIVE |
| [a100-passive](141504-73c29b6e6a30/summary.json) | 1000 | yes | 2/3 | 30003 | 28 | — | — | INCONCLUSIVE |
| [a100-passive](141504-73c29b6e6a30/summary.json) | 2000 | yes | 3/3 | 15003 | 28 | 2/24 | 2.32–25.85 | PASS |
| [a100-passive](141504-73c29b6e6a30/summary.json) | 5000 | yes | 3/3 | 6003 | 29 | 1/24 | 0.74–20.24 | PASS |
| [a100-passive](141504-73c29b6e6a30/summary.json) | 10000 | yes | 3/3 | 3003 | 31 | 0/25 | 0.00–13.32 | PASS |
| [a100-guarded](141858-7d9a5955cb6e/summary.json) | 2000 | yes | 5/6 | 3606 | 433 | — | — | INCONCLUSIVE |
| [a100-guarded](141858-7d9a5955cb6e/summary.json) | 5000 | yes | 6/6 | 1446 | 447 | 7/442 | 0.77–3.23 | PASS |
| [a100-dense](141932-43fce8471b95/summary.json) | 1000 | yes | 0/2 | 2402 | 135 | — | — | INCONCLUSIVE |
| [a400-passive](142000-a43a0db547ba/summary.json) | 1000 | yes | 3/3 | 30003 | 30 | 0/24 | 0.00–13.80 | PASS |
| [a400-passive](142000-a43a0db547ba/summary.json) | 2000 | yes | 3/3 | 15003 | 29 | 1/24 | 0.74–20.24 | PASS |
| [a400-passive](142000-a43a0db547ba/summary.json) | 5000 | yes | 3/3 | 6003 | 30 | 0/24 | 0.00–13.80 | PASS |
| [a400-passive](142000-a43a0db547ba/summary.json) | 10000 | yes | 3/3 | 3003 | 31 | 0/25 | 0.00–13.32 | PASS |
| [a400-passive](142000-a43a0db547ba/summary.json) | 500 | yes | 3/3 | 60003 | 31 | 0/25 | 0.00–13.32 | PASS |
| [a400-guarded](142437-1a911ab95e91/summary.json) | 2000 | yes | 6/6 | 3606 | 444 | 8/440 | 0.92–3.55 | PASS |
| [a400-guarded](142437-1a911ab95e91/summary.json) | 5000 | yes | 6/6 | 1446 | 450 | 1/439 | 0.04–1.28 | PASS |
| [a400-dense](142510-5c94cb0140e3/summary.json) | 1000 | yes | 2/2 | 2402 | 146 | 3/145 | 0.71–5.91 | PASS |
| [a400-dense](142510-5c94cb0140e3/summary.json) | 500 | yes | 1/2 | 4802 | 146 | — | — | INCONCLUSIVE |
