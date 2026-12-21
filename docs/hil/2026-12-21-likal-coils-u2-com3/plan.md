# COM3 acquisition plan, 21 December 2026

Use the stage 69 receipts at 47de01b and runner at 214dd67. Qualify each
schedule once. Keep all publications and failures. Repetitions use the
seeded offsets in the dry-run plans. Stop at the fixed exposure or stock
deadline and skip repetitions on failed qualification. Stop changes on
unverified restoration. No retries to obtain a passing timing result.

| Selection | Requested spacing | Exposure per capture | Repetitions after qualification |
| --- | --- | --- | --- |
| Primary IDF 400 kHz, AVG 1, CONV 0 | 1 ms | 788 ms | 20, seed 69 |
| Guarded AVG 1, CONV 0 | 1, 2, 5, 10 ms plus 0.5 ms at 400 kHz | 1.2 s | 6, seed 73 |
| Unchanged AVG 8, CONV 4 | Same | 10 s | 3, seed 75 |

Use both stacks at both rates for the last two rows. The primary requires
all 20 complete repetitions with at least 41 brackets each, consistent
counts, full publication, restoration and fitted period within 13 to 17.5 ms.
A conclusive out-of-range fit fails. Otherwise insufficient evidence stays
inconclusive. Require inter-poll spacing within 25% of target, zero skips,
clock resolution at most 10 us and reads at most 500 us at 400 kHz or
900 us at 100 kHz. Window positions come from elapsed slots before sampling.
Also run the separate guarded AVG 1/8/32/64 trace and abort test on each image.

For loss, count inferred missing indications per fitted block between
first and last usable brackets, excluding qualification. Report count ranges
separately from descriptive 95% Wilson bounds assuming independent blocks.
Target a zero-event upper bound below 1% at AVG 1 (at least 381 blocks)
and 15% for the 1 s screen (at least 22 cycles). Keep shortfalls visible.
Do not infer a rate from an unresolved fit. No independent phase reference.
Finish with 28,801 read-only watch samples at 1 s on IDF 400 kHz.
