# CLI observation fields

These fields apply to v1 and v2 unless marked otherwise. The session, request,
record type, selected target, cached ID and request status come from the
[common envelope](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md). Each command uses the application-owned
driver and bus. All observations are synchronous. Each combined word read
attempt selects one register pointer and requests two bytes. None of the
commands below sends a sensor data write.

Numbers are decimal. Flags use `0` or `1`. A `null` timestamp means the
binding supplied no completion tick. A tick of zero is valid. Ticks are
wrapping 32-bit milliseconds in that binding's clock epoch. Temperatures,
limits and offsets use signed counts of 1/128 °C. Divide by 128 for °C.
The sensor's startup word can also encode a valid measurement. A raw word by
itself cannot establish conversion freshness.

## Passive commands

These commands issue zero I²C callbacks, including before initialization.

| Command | Terminal fields and interpretation |
| --- | --- |
| `help`, `version`, `model`, `addr` | Help lists operational routes. Version uses application metadata and the linked library version. Model and address use the current binding in the envelope. A missing ID stays null until an explicit read supplies it. |
| `caps` | `offset`, `addressed_reset` and `eeprom_words` come from the selected BOM model. An invalid selection returns the driver's failure. `trace=1` means the board supplies a microsecond clock, its resolution and a bus rate for `trace-ready`. `clock_us` is that resolution, or 0 without a clock. V2 adds `retained_temp` for a binding that supports pointer-free TEMP reads. See the profile-specific fields below. |
| `bus` | `bus_hz` is the application's declared bus frequency, or null when unspecified. Bit *n* in `authorized_mask` corresponds to discovery candidate 0x48 + *n*. |
| `xfer` | `pointer_writes`, `data_writes`, `reads` and `mux_writes` count adapter attempts since this boot, including failures and health-neutral reads. V2 counts combined reads in `reads` and pointer-free TEMP receives in `retained_reads`. Only authorized mux-route attempts belong in `mux_writes`. `saturated=1` indicates a counter has reached its limit. A missing counter provider returns UNSUPPORTED. Electrical traffic requires separate evidence. |
| `health` | `state` codes 0–3 mean UNINIT, READY, DEGRADED and OFFLINE. `initialized` and `online` reflect managed driver state. `successes`, `failures`, `streak` count tracked physical callbacks. `success_at` and `error_at` are nullable completion ticks. `last_error` and `last_detail` preserve the latest tracked error across a later success. |
| `settings` | Reports the bound desired profile. `mode` is continuous/shutdown (0/1), `cycle` is CONV code 0–7, and `avg_code` is 0–3 for 1, 8, 32 or 64 samples. `alert_mode` is alert/therm (0/1), `polarity` is active-low/high (0/1), and `pin` is threshold/data-ready (0/1). `low_counts`, `high_counts` and nullable `managed_offset` are signed words. An unmanaged offset leaves calibration with its existing owner. |
| `jobs` | `state` is FREE, ACTIVE or RESULT_PENDING. `token` is the driver's nonzero serial within this boot and device instance. `kind` is INITIALIZE, CONFIGURE, RECOVER or READ. V2 adds ADOPT and, on programming builds, PROGRAM. `read_kind` is LATEST, CONTINUOUS_FRESH or ONE_SHOT for READ. Unoccupied or inapplicable fields are null. `op_status` is null until a result is pending. Inspection leaves the slot intact. The owner can separately service automatic jobs during the same turn. |
| `wait-hint` (v2) | The `jobs` fields plus `next_poll_ms`, an absolute tick on the owner's wrapping millisecond clock. A null value with ACTIVE means service is due now. |
| `latest` | Reads the driver's last published sample. `valid=0 raw=null at=null` accompanies MEASUREMENT_NOT_READY for an empty cache. A valid sample includes the sample fields below and `age_ms`, the elapsed time since capture, or null without clock evidence. Age is meaningful within one 32-bit wrap and clock epoch. |

V2 reports additional fields according to the linked profile. Check the
live `caps` values before using a route. A capability alone grants no
authority to issue a command.

- Locked scratch uses `scratch_write`. Programming builds report `program`.
  The direct S3 reset variant also reports `program_reset`. A blocked
  programming session disables these programming capabilities.
- Segment builds report `general_call_reset` and `alert_response`. Their
  `xfer` replies and those of the direct S3 programming reset variant
  count `general_calls` and `alert_responses` separately from addressed
  data writes and reads.

`settings` also reports whole-profile `trust` (UNKNOWN, DIRTY or VERIFIED),
last verified `generation` and nullable `verified_at`. An unbound request
returns NOT_BOUND. `dirty_reason` codes 0–3 mean NONE, READBACK_MISMATCH,
AMBIGUOUS_WRITE and INCOMPLETE_APPLY. The `affected` and `verified_fields`
bitmasks assign 1 to CONFIG, 2 to TLOW, 4 to THIGH and 8 to OFFSET.
Verification describes the indicated profile generation.

## Live observations

| Command | Work and response |
| --- | --- |
| `read` | Bound-only sessions read TEMP once. The result uses register fields with `source=REGISTER fresh=null`. This path leaves the sample cache untouched. Initialized sessions acquire the stored TEMP through `readLatest()` and return sample fields with `source=LATEST fresh=0`. |
| `read-retained` (v2) | With verified settings and a retained TEMP selection, receive two bytes without TX. A complete word acknowledges DATA_READY and replaces the cache with a LATEST sample. A short transfer preserves the cache and loses pointer ownership. [Evidence and refusals](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#retained-temp) |
| `read --fresh` | Uses the driver's continuous-mode `tryReadFresh()`. At most three callbacks check EEPROM_UL, available readiness evidence, and TEMP. The route can acknowledge CONFIG flags as well as DATA_READY. `route_may_clear=57344` gives the maximum mask for the route. An admission refusal performs no sensor access. A successful sample carries owned conversion evidence. |
| `identity` | One ID read. The register fields and identity fields describe this request, including a complete incompatible word. A transport failure leaves `raw=null at=null` for this request, even when the envelope retains an earlier ID. |
| `config`, `status` | One CONFIG read. Both return the register fields and the observed `high`, `low`, `ready`, `busy` and `therm` flags. These flags describe the word before acknowledgement. Retained alert history follows. V2 adds [`trigger_ready`](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#trigger-only-one-shot) on success. A raw READY bit alone cannot attribute a shot. |
| `dump` | Up to ten sequential reads. The first is ID. One row per complete word includes its own timestamp, name, counts and clear mask. A mismatch emits the actual ID row and stops. A later fault retains all preceding rows. `failed_ptr` is the failed register or null. `possible_cleared` concerns the failing read. The terminal includes retained alert history. |
| `eeprom` | ID, EEPROM_UL, then the selected model's data shadows in order (at most six reads). The ID row includes identity fields. The lock row includes `unlocked` and `busy`. Each data row has `reg=SHADOW` and a one-based `shadow`. All rows carry `ptr raw at`. Terminal fields give the count of complete `shadows` and nullable `failed_ptr`. A mismatch or error stops the scan. The result describes sequential observations of volatile shadows. |
| `power-on-image` (v2) | With [explicit reload evidence](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#witnessed-power-on-capture), return up to nine register rows starting with ID and EEPROM_UL. The terminal adds `qualified` to the dump fields. `compare-defaults` uses that image without reading again. |
| `discover` | One ID read per explicitly authorized candidate, in address order, up to four. The owner's template must describe the same bus and route as the selected binding. The selected address uses the live device so a changed ID updates its evidence. Other addresses use a temporary bus-silent binding with the template's BOM model. Each row gives `candidate_addr candidate_model candidate_status raw at`. When a word arrived, its identity fields report compatibility with that row's `candidate_model`. The envelope identifies the owner throughout the scan. The terminal carries the first candidate failure, if any. An occupied device returns BUSY. Missing authorization returns UNSUPPORTED. |

### Raw unique-ID words

On v2, `unique-id` uses the `eeprom` scan and row format above. After
DEVICE_ID and EEPROM_UL it reads one word per pointer in this order.

| Selected model | Shadow pointers | Reads on success |
| --- | --- | --- |
| TMP116, TMP116N | `0x05 0x06 0x07 0x08` | 6 |
| TMP117, TMP117M, TMP117N, TMP119 | `0x05 0x06 0x08` | 5 |

The envelope `id` reports DEVICE_ID. The potential factory ID words
are the one-based `SHADOW` rows. The terminal adds `provenance=UNKNOWN`
even on a partial scan. A short read leaves only the completed prefix
and identifies the failed pointer. A watch or trace can return `BUSY`
before a scan starts, with no rows or scan fields. The scan never reads
CONFIG, TEMP or OFFSET. Selecting these pointers ends retained TEMP access.

Both scratch writes and programming can change the observed words.
Keep the shipment lot code and independent unit records. TI gives no
bit layout for decoding a serial number. Matching words cannot establish
factory origin, stored NVM contents or continuity of a physical unit.
See [register maps and traceability](https://github.com/janhavelka/TMP11x/blob/main/docs/variants.md#eeprom-shadow-and-traceability).

### Register and sample evidence

Successful scalar reads and dump rows report `ptr reg raw counts at cleared
trust generation startup_proven`. The register name reflects the bound
model. TEMP, limits and OFFSET have signed `counts`. Other registers have
null counts. `cleared` records the flag positions acknowledged regardless
of their previous values. TEMP acknowledges DATA_READY (8192). CONFIG
acknowledges DATA_READY in both modes and HIGH/LOW in alert mode (57344
combined). In therm mode HIGH remains a level. Failed destructive scalar
transfers report `raw=null at=null` and the conservative `possible_cleared`
mask. `startup_proven=0` means the driver lacks positive startup evidence.

Identity fields are `group` (TMP116, TMP117_LIKE or UNKNOWN), `compatible`
with the selected model, and nullable `revision`. Several BOM selections
share the same ID. TMP116/N pointer 0x07 is EEPROM3. On TMP117 variants and
TMP119 it is OFFSET, and their third EEPROM shadow is 0x08.

Sample fields on success are `valid raw counts at source fresh trust
generation offset_state offset_counts cleared`. Offset state codes 0–3
mean UNKNOWN, UNAVAILABLE, OBSERVED_UNMANAGED and VERIFIED_MANAGED.
`offset_counts` is null without attributable offset evidence. `source`
names the acquisition that produced the sample. Cached `fresh`, `trust`
and `generation` refer to that original acquisition. For a live sample,
`cleared` gives the TEMP acknowledgement. Cached queries set it to zero.
An unsuccessful managed acquisition emits `valid=0 raw=null at=null` and
preserves the previous cached sample.

### Retained alert history

CONFIG, status, dump and continuous-fresh responses include
`pending_high pending_low alert_loss mixed therm_high last_config_at
last_config_source first_source first_mode first_generation first_at`.
`alert_loss` allows for a gap in history. `mixed` marks mixed or unverified
captures. The therm level and ticks may be null. The `first_` fields are
null until a pending alert has an origin. Source codes 0–5 are APPLY,
OBSERVATION, VERIFICATION, ACQUISITION, RESET and DIAGNOSTIC, respectively.
V2 adds ADOPTION (6), RESET_PREFLIGHT (7) and POWER_ON_IMAGE (8).
The `reset-unverified` row includes this history after the command returns.
A pending alert can retain its origin even when a later word fails in the
same operation.
Mode codes 0–2 are CONTINUOUS, SHUTDOWN and ONE_SHOT. Inspecting this
history preserves it for its owner. On a failure these fields still describe
the driver's retained history.
