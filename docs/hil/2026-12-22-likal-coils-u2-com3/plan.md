# COM3 follow-up plan, 22 December 2026

This plan covers the stage 44 follow-up on Likal_coils U2 after the first
seven Arduino sessions. Keep their results under their own image and
runner revisions. The [fixture record](../../reports/prompt_40.md#physical-session-2026-12-05)
identifies a TMP117AIDRVR at 0x4B. Match the S3 MAC and check the saved
4 MiB backup and preflight verification before each upload. Use only
complete, reviewed flash sets from the passing audit build. Overwrite
only the listed segments during testing and restore all 4 MiB on exit.

Run the installed stock runner in protocol 2 serial mode after checking
the dry plan, admission, live message scope, peers and outstanding holds.
No scans, peer accesses, bus-wide commands, EEPROM programming or power
control. Use CONFIG/TEMP reads knowing they can consume events. Stop
affected tests on lost continuity, unexpected profile or unverified
restoration. Keep failed, skipped and inconclusive results. Never issue
a write to clear a hold.

- Run Arduino and native IDF on S3 at 100 and 400 kHz. Require observation
  with polling, 0117, stable 0220, limits 8000/6000, offset 0000, locked
  idle and the original three shadows. Require zero data writes since
  boot. Test explicit binding and warm adoption. Use a fresh controller
  boot after adoption and after writes. Retained TEMP uses the separate
  retained image on each stack at 100 kHz.
- On both rates test cycle 5, mode, limits, offset, recovery, jobs,
  averaging by trace (seed 71) and console. Exercise repeat and
  MCU-only reboot recovery on both stacks. Preserve and compare every
  preimage. Restore the controller independently of sensor outcomes.
- Stress the sampling paths in short runs. Use 31 READY observations,
  301 TEMP reads 100 ms apart with windows of 50, and 61 managed
  one-shots 250 ms apart with windows of 15. Use at most two further
  runs per selection with a 420-second wall stop per process.
  Even counting the three earlier attempts, limit all soak processes
  together to under one hour. Retain the runner's plausibility, timing,
  counter and restoration checks. An interrupted writer leaves a hold.
- Sweep READY with CONV 0 and AVG 1 for 1.2 s, two repetitions after
  qualification, seed 73. Sweep the unchanged CONV 4 and AVG 8 for
  10 s, one repetition after qualification, seed 75. Request 1, 2, 5
  and 10 ms and add 0.5 ms at 400 kHz. Windows and start offsets come
  from the frozen dry plans. Apply stock spacing, skipped-slot, clock
  and callback limits. Skip repetitions on qualification failure.
  Count usable brackets and inferred gaps by achieved schedule.
  These short sweeps characterize this firmware. They cannot close
  the [frozen timing study](../../prompts/deferred/70_hil-ready-timing.md)
  or identify a causal loss window.
- Maintain separate admission for the [additional trials](../../prompts/deferred/64_hil-nonvolatile-bus.md).
  Do not infer sensor reload or quiescence from a controller restart,
  a successful addressed command or stable settings.
