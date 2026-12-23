# COM3 follow-up timing plan

Use only the [same COM3 head and wiring](../2026-12-22-likal-coils-u2-com3/stress.md#setup)
under the live owner's request for all feasible tests and resolution of
the inconclusive timing. Separate v2 evidence. Preserve the [December 21
primary](../2026-12-21-likal-coils-u2-com3/plan.md) and all [December 22
outcomes](../2026-12-22-likal-coils-u2-com3/stress.md#timing-results).

## Why new firmware

- Replay showed 49 of 55 trace captures outside the schedule limits.
  Poll zero equalled the reported maximum in all 55, including the
  six that met the schedule. A later published poll also exceeded the
  read ceiling in 12 IDF 400 kHz captures. No discarded read can fix it.
  The timer included admission reply formatting before the first poll.
  The repeated excess on the first diagnostic call at both bus rates
  is consistent with instruction fetch overhead. No instrument isolated
  the CPU, SDK, interrupt and wire contributions.
- Native IDF paced a roughly 470-byte CONFIG reply in 64-byte chunks
  with a tick per turn. Polling every 11 ms on average left only
  17 or 18 cleared brackets from 41 indications, below 21.
- Use only the four CI-reviewed S3 applications at
  `4f5cd368687f5c40b5bd30e718f9d51f59ad846e`. Their
  [changes](../../firmware-cli-handoff.md#s3-timing-builds) apply
  together. This experiment measures the combined effect.
  No extra warm-up transfer. Time every poll including the first.

## Fixed selections

Use Arduino and IDF `address` at 100 kHz and `bench` at 400 kHz.
Run `--poll-ready` before each series. Require ID 0117, stable CONFIG
0220, limits 8000/6000, OFFSET 0000, EEPROM_UL 0000 and unchanged
D02D/0F46/263D shadows. Use original grant via stdin, direct COM3,
protocol 2 at 115200 baud, sensor 0x4B only. Capture and verify the
as-found S3 flash before upload. Confirm the same MAC and match each
flash set, application, session and configuration. Use dry plans,
`--timeout 60 --archive-raw` and the unchanged stock runner. Check
holds before each run. After writes require verified restoration
and restart the MCU alone before the next independent invocation.
Stop changes on uncertainty, lost continuity or unverified restoration.
No power switching, peer, EEPROM, broadcast, ARA or sensor reset commands.
Verify the final profile and independently restore all 4 MiB.

| Selection | Configuration | Schedule and stop rule |
|---|---|---|
| Console | `--campaign avg` | Default 41, 13, 7 and 6 indications, require at least half after a confirmed clear and the original period bounds. |
| Trace AVG | `--campaign avg --avg-timing trace` | Seed 71. Use 2, 4, 8 and 16 ms at AVG 1, 8, 32 and 64. Default minimum brackets 41, 12, 6, 5 and original abort checks. |
| Guarded | CONV 0 AVG 1 | 2 and 5 ms, 1.2 s, six independent repetitions each after qualification, seed 73. |
| Passive | CONV 4 AVG 8 unchanged | 1, 2, 5 and 10 ms plus 0.5 ms at 400 kHz, 10 s, three repetitions after qualification, seed 75. Cycle cadence only. |
| Dense diagnostic | CONV 0 AVG 1 | 1 ms plus 0.5 ms at 400 kHz, 1.2 s, two repetitions after qualification, seed 73. Report separately. |
| IDF 400 kHz replication | CONV 0 AVG 1 | Separate 1 ms (December 21 cadence) and 2 ms series, 788 ms, 20 independent repetitions per qualified series, seed 69. Each requires all 20 PASS with at least 41 usable brackets apiece. |

The old 1 ms and 0.5 ms guarded profiles could exceed the missing-block
budget even when many indications were observed. Select 2 ms for
high-exposure timing and keep the dense tests separate. A 10 ms guarded
interval cannot put every adjacent read within the strict 9,750 µs
minimum-period test. Keep that old cell unresolved and use 10 ms only
for slower passive conversion cycles.

Use one full qualification per sweep cell, skip repetitions on schedule
failure, and retain every outcome. Require clock resolution ≤10 µs,
zero skipped slots, spacing within 25%, maximum diagnostic read
900 µs at 100 kHz or 500 µs at 400 kHz. Keep preselected elapsed
windows and seeded host offsets independent of READY. Retain the
stock search domain, missing-block allowance and unique-fit requirement.
The derived TMP117 criterion for CONV 0 is 13–17.5 ms per conversion.
A complete out-of-bounds fit fails. Incomplete evidence stays inconclusive.

For any loss estimate use fitted blocks between usable brackets in
repetitions only. Retain bounds separately from descriptive Wilson 95%
intervals under the independence assumption. Target at least 381 blocks
at AVG 1 or 22 cycles at 1 s per main sweep cell. The dense screen
carries no precision target. Do not infer a rate for unresolved cells
or a physical loss window without aligned independent evidence.
