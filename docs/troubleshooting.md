# Troubleshooting a TMP11x installation

## Identify the selected device

At observation firmware startup the application binds the configured model and address. Select the bootstrap for the installed image. Current S2/S3 builds use the following line to identify the running image without a bus transfer.

```text
Q2 0 1 version *fb403649
```

For a protocol 1 image use

```text
Q1 0 1 version *2eb86a90
```

Use the reply's `session` and an ID greater than `last_req` to frame a `bus` request. Then frame `identity` with the next ID for one read of the bound device. Each line needs its own checksum. [Request framing](https://github.com/janhavelka/TMP11x/blob/main/docs/cli-protocol.md#request-framing) and [observation fields](cli-observations.md).

For an address NACK, check supply, ground, ADD0, the seven-bit address and the selected mux route. A responding address can belong to another device. On `IDENTITY_MISMATCH`, inspect the observed ID word and verify the BOM and routing before issuing a settings command. The device ID only narrows the family. [Model and package selection](https://github.com/janhavelka/TMP11x/blob/main/docs/variants.md).

## Adoption stops before initialization

Inspect `AdoptionEvidence::failedPointer` and the complete words returned by
`adopt(candidate, evidence)`. For a cooperative scan, take the terminal
result with the original token and inspect `result.adoption`. A timeout
can retain the final word even though the candidate was never installed.
A mismatch stops the scan. Verify the profile,
including limit counts and any managed offset, before retrying. CONFIG may
already have consumed READY or alert flags. A DIRTY profile needs verified
replay through `recover()` or `begin()`, both of which write settings.
For `EEPROM_UNSAFE`, resolve the external unlock before invalidating state.

If the therm candidate sets TLOW above THIGH, adoption returns
`INVALID_CONFIG` before I²C. If the candidate is ordered but the live
therm limits are crossed, expect `CONFIG_MISMATCH` at THIGH or TLOW.
Adoption leaves both words alone.
To repair the pair, check the bound target first. Use `recover()` if that
target is correct or `begin(config)` with the intended ordered profile.
After adopting crossed alert limits, use `configure()` to change the limits
and mode together.

## An unverified reset succeeded but managed reads still require initialization

`resetUnverified()` reports command acknowledgement. It leaves trust
UNKNOWN. Use `adopt()` to compare live registers or `recover()` to apply
the desired settings. Both honor the reset wait. After a timeout or I2C
error the command may have reached the device. Avoid automatic retries.
For `CONFIG_DIRTY`, use recovery to repair the profile.

## A trigger was acknowledged but completion is uncertain

Check `TriggerResult::completedAtMs` first. An absent value means no trigger
write was attempted. A late ACK can set `acknowledged` even when the call
returns `OPERATION_TIMEOUT`. Check `triggerReady` on the CONFIG observation
that consumed READY. An asserted shared line, a prior READY or MOD=01
cannot identify this shot.
Check for an intervening TEMP read, a premature retrigger, a failed CONFIG
read or changed routing or polarity. After an ambiguous write, recover the
dirty profile before another shot. For a fresh sample with a new shutdown
boundary, use `readOneShotBlocking()` or the managed one-shot job.

## A temperature repeats or readiness disappears

`read` observes stored TEMP. The same code can result from several consecutive conversions. TEMP reads acknowledge DATA_READY. CONFIG reads also acknowledge HIGH and LOW in alert mode. A short transfer can consume evidence even when no complete word reaches the application. Check the retained alert and sample snapshots before issuing another live diagnostic. An initial `0x8000` needs conversion evidence before it can be interpreted as a fresh measurement.

In verified continuous mode, `read --fresh` or `tryReadFresh()` checks
once. After a TEMP read, the [native caller](https://github.com/janhavelka/TMP11x/blob/main/docs/usage.md#pace-a-continuous-read)
waits a nominal period and spaces further attempts by 5 ms, only on
`MEASUREMENT_NOT_READY`. Include time for another block and bus transfers
in the deadline. If the deadline expires, check the selected CONV and AVG,
other readers and the clock. A shorter interval can still miss READY.

In shutdown, request an explicit one-shot. Allow time for the guarded
shutdown baseline, trigger, averaging and readback. A timeout can leave
a conversion active. Inspect the result before starting another operation.

## A settings change fails

After a short, failed or late write, inspect the returned status, desired settings and configuration trust. A write may have reached the sensor. Correct the transport fault, confirm access to the intended part and use explicit recovery to replay the owned profile. Recovery includes limits and any explicitly managed offset. For unmanaged calibration it observes the live value.

On `EEPROM_UNSAFE` an unlock or programming cycle may be unresolved. Suspend writes and have the board owner resolve the device state. After correcting a foreign unlock, report the outside change with `invalidateDeviceState()` and establish a verified profile. An owned session still requires reload verification. On TMP116/N, pointer `0x07` is an EEPROM data shadow. Offset management and addressed reset return `UNSUPPORTED` on those models.

If `writeEepromScratch` returns `UNSUPPORTED`, check the separate
`i2cScratchWrite` hook and the adapter's default-off `scratchWrite` flag.
Preserve `result.original` before another call. After a timeout, check
`result.attempted()` and `result.transferStatus`. A possible write may
have obscured a factory ID word even if no ACK arrived. Verify the unit
and read the live shadow explicitly. Recovery does not restore that word.

On scratch `INVALID_CONFIG`, check the ID revision and the raw word at
`result.original.failedPointer`. A changed revision or a shadow that
contradicts a qualified image invalidates startup evidence. Confirm the
physical unit, route and exclusive ownership before another attempt.

If `startProgram` or `programPowerOnDefaults` returns `UNSUPPORTED`,
check the session hook, selected model and CONFIG mode. Commissioning
requires shutdown startup when storing CONFIG. A failed admission
dispatches no transfer. Save the original result before reusing its
output variable. A BUSY timeout or an ambiguous location write requires an application
power cycle even if a later timed `04` read proves idle. Preserve all
`issued` bits for endurance accounting. Never retry a possible write.
After a controller restart, report missing history with
`restoreProgrammingSession(ProgramHistory::UNKNOWN, {})` on a fresh binding.
Expect `EEPROM_UNSAFE` until you supply a complete record for that unit.
After a witnessed reload, check `verifyProgrammingReload` for both
incomplete readback and differing words.
A broadcast ACK, result consumption and invalidation cannot prove reload. See the [commissioning states](https://github.com/janhavelka/TMP11x/blob/main/docs/eeprom-and-reset-policy.md#commissioning-and-power-on-defaults) before any reload.

## A job owns the instance

`BUSY` can mean a job is active or a completed result still occupies the slot. Inspect `jobs`, poll or cancel the active job, and take its result using the matching token. Inspect its terminal status, last transfer and possible write effect before starting the next operation. Cancellation releases the owner from further register steps and retains the result for retrieval. The application serializes all access to the instance.

## A firmware or fixture check fails

For the Arduino and native ESP-IDF examples, verify the compiled pin map, strapped address, pull-ups, target and bus clock. After a dispatched adapter fault the example can retire its transport. Check its attempt counters and fault detail, and re-establish safe bus and controller operation before starting another session. Hardware timing and post-fault quiescence require board evidence.

For a serial campaign, match the runner's required model, protocol, firmware source and ELF/BIN identity to the running image. An archived build and a successful host fixture run identify separate test results. The [board guide](https://github.com/janhavelka/TMP11x/blob/main/docs/board-integration.md), [firmware identities](https://github.com/janhavelka/TMP11x/blob/main/docs/firmware-cli-handoff.md) and [fixture procedure](https://github.com/janhavelka/TMP11x/blob/main/docs/testing.md#serial-acquisition-and-dry-run) give the target-specific checks.
