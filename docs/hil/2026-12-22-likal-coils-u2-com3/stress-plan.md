# Follow-up feature and endurance plan

Separate owner request after stage 44, input `8ff6078529954b147ad019dadea54294774cbcbd`.
Use the same [COM3 fixture and verified images](README.md#fixture-and-authorization).
These selections apply only to Likal_coils U2 TMP117AIDRVR at 0x4B.
Use a fresh 4 MiB backup. Stop on lost identity or continuity, failed
restoration or unsafe admission. Preserve all failed or incomplete runs.
Use only reviewed stock runner routes with live original instructions.
No scan or peer access. No controlled sensor power. No unlock, scratch
or EEPROM programming, general call or ARA.

1. With each ordinary S3 image, repeat observation and READY polling,
   explicit bind, warm adoption, comparator reset and restoration, cycle
   5, mode, limits, offset, recovery, jobs, console AVG and trace AVG.
   Include new controller-only boots between writing runs. Require the
   original 0117 ID, stable 0220, limits 8000/6000, offset 0000, locked
   idle and D02D/0F46/263D shadows. Confirm zero data writes before each
   reversible trial. Keep primary and restoration verdicts separate.
2. Repeat the short [trace selections](plan.md) under unchanged rules.
   Do not substitute any trace for the deferred v1 study. Compare
   retained and ordinary TEMP on both 100 kHz retained images.
3. Exercise all eight cycle codes on the Arduino 400 kHz image.
   Verify readbacks for 0, 1, 2, 3, 5, 6 and 7, returning to 4 each time.
   This checks settings, independent of conversion period. Include
   repeated trials and controller-only reboot recovery. Exercise READY
   and managed one-shot sampling on both stacks. Run the separate
   issuance-only addressed reset last. It can discard volatile settings.
   Require independent read-only verification after issuance before
   proceeding. Do not retry commands or infer EEPROM reload.
4. On a clean bound-only Arduino 400 kHz boot after final qualification,
   run one continuous TEMP watch, 432,001 samples at 100 ms minimum
   intervals, windows of 600 and a 60-second timeout per request or
   sample. Require at least 43,200 s elapsed, no session change, no
   counter saturation, one ordinary TEMP read per sample, no writes,
   all OK, 0 to 60 °C and adjacent changes at most 1 °C. Calculate
   global gaps, steps and actual duration across window boundaries.
   Repeated readings need no freshness claim. Keep raw logs externally,
   including any interruption. Never join separate runs to claim 12 hours.
5. Verify the final settings and the original controller image separately.
   Preserve hashes, preimages, runner selections and controller logs.
   No physical requirement carries over to another unit.
