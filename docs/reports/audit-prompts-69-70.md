# Independent review of prompts 69 and 70, 2026-12-10

Stages 69 and 70 follow the stage 41 averaging result that stayed
INCONCLUSIVE at AVG 1 on the native IDF console
([record](../hil/2026-12-10-likal-coils-u2-com3/README.md#results)). The cause
is the runner's rule that at least half of the READY indications follow a
cleared poll. With console polls 10–14 ms apart against 16 ms blocks, only 17
of 41 did. The fitted 14.59–16.17 ms stayed inside the TMP117 limits.

## Sources checked

- TMP117 SNOSD82D: one-shot conversion time 13/15.5/17.5 ms (p.6).
  Figure 6-11 (p.9) plots active conversion time against temperature at 1.8,
  3.3 and 5.5 V. Table 7-7 (p.28): CONV 000 with AVG 00 gives a 15.5 ms cycle
  without standby.
  CONFIG and TEMP reads clear DATA_READY.
- TMP119 SNIS236 p.7: 13/15.5/17.5 ms without internal averages.
- TMP116 SBOS740A p.5: active conversion time 13.5/15.5/17 ms for one
  conversion. The runner's single 13–17.5 ms band is therefore wrong for
  TMP116; stage 69 corrects it.
- TI E2E threads 1019457 (TMP117, Data_Ready cleared when a conversion
  completes during a CONFIG read), 822036 (TMP116 polling losses that fall as
  the polling delay grows, with a TI moderator replication) and 909104
  (TMP117 one-shot polling). The pages return HTTP 403 to automated fetches.
  Only search-result excerpts were readable, so these are unverified context.
  The excerpts are consistent with the read/set race recorded in stage 40 and
  attribute to a TI reply the advice to use the ALERT pin in data-ready mode.

## Audits

Both audits used openai-auditor `audit_promptset` at complex depth
(gpt-6.2-astra) on the two prompts. They had the shared contracts, runner
sources, the HIL records and the extracted datasheet audits as context.

| Audit | Draft | Assessment | Findings |
| --- | --- | --- | --- |
| `aud-20261210-110149-8f5623` | first | blocking issues | 10 defects, 1 improvement |
| `aud-20261210-110855-54e54c` | revised | significant issues | 10 defects |

Every finding was checked against the prompts, the runner code and the
datasheet extracts. All were accepted, and the prompts were revised as
follows:

- **Inference.** A short-gap check bounds coalescence only under a stated
  minimum period. A set that coincides with a read can still be lost. The
  trace estimator uses exact feasibility and a fixed decision order: an empty
  set, an alias, an unsupported assumption or an exhausted search is
  INCONCLUSIVE. Observed counts are separate from inferred ones.
- **Datasheet conditions.** The CONV 000 block criterion is a derivation from
  conditional table entries. One model-to-criterion function serves both
  estimators, and the 1 s profile reports cycle cadence only.
- **CLI lifecycle.** The CLI cannot parse `stop` while a reply drains, so the
  trace uses a pull lifecycle: admission, capture serviced independently of
  TX, immutable result, bounded pages and release. Integer-microsecond
  scheduling has a defined late-slot policy, and an unattainable schedule is
  a measurement limitation.
- **Evidence.** Cadence brackets are kept separate from contiguous all-poll
  windows, selected by elapsed time independently of READY outcomes.
- **Runner.** Stock entry points for the guarded and read-only sweeps. The
  mutating sweep is classified as mutating. A fresh READY anchors the AVG 64
  abort. A `trace` receipt route class is added without rewriting old
  receipts. An outstanding-restoration hold carries across runs: COM18 run
  093250 left CYCLE changed into the next run.
- **Physical stage.** A directly readable grant is required per unit, and
  missing authority is BLOCKED without invented records. Durable flash
  artifacts and as-found controller state are recorded. The primary closure
  case is named, with a closure table and aggregation rules frozen before
  acquisition. Restoration is a clean-run condition with a hold, not an exit
  sentence. Loss rates need a declared denominator, a precision target and
  randomized phase.

Still open for stage 69 or 70 to answer, as the audits noted: the achieved
owner-turn cadence, read durations and RAM margin of each trace build; an
independent basis for the skip allowance and period variation; and the
directly readable grant for new images and experiments.
