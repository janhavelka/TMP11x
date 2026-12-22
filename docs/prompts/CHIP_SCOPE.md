# TMP11x library boundary

Apply this contract to both [feature work](CHIP_FEATURES.md) and
[scope reduction](SCOPE_REDUCTION.md), including fixes from later audits.
The library exposes every documented, supported chip action so firmware
can choose which ones to use. It also supplies enough test support to
exercise those actions without a product firmware build.

## Where a responsibility belongs

| Keep in the installed C++17 driver | Keep in optional examples, tests and bench tools | Leave to the application |
|---|---|---|
| Model and address validation, ID compatibility, typed registers, masks, validation and refusal | Explicit target selection, fixture identity, known addresses and wiring examples | Choice of BOM model, grade and strapped address, board inventory, discovery policy, pin assignment, mux management and bus arbitration |
| Settings, verification, adoption, bounded poll steps, deadlines and wait hints | Finite owner-loop examples, sync and job commands, injected clocks, multiple-device tests | Tasks, periodic acquisition schedules, queues, priorities, watchdogs and retry policy |
| Temperature conversion, raw value, freshness and flag evidence, thresholds, ALERT modes and silicon offset | CLI readout, finite watches, trace timing, fault injection, hardware and calibration checks | Alarm actions, process interlocks, sensor fusion, filtering, calibration workflows and pass/fail policy for a machine |
| Transfer status and counts, passive health, invalidation, explicit recovery and reset | Fault and restart rehearsals, restoration checks, reports and manifests | Recovery escalation, bus clearing, power switching, logging, telemetry, UI, networking and fleet health |
| EEPROM maps, lock and busy checks, guarded writes, history, reload verification, uncertainty and consent | Dedicated opt-in images, PROGRAM journal and restart evidence, per-unit endurance reservations and independent witnesses | Storage technology, settings database, factory production line, credential handling and device enrollment services |
| Retained TEMP and explicit general-call or alert-response frames over a declared segment, invalidation and bounded results | Peer simulation, guarded routing examples, wire checks and permission-bound campaigns | Segment topology, global reset policy, automatic alert servicing and coordination of unrelated devices |

Protect the existing public API, package entry points, Doxygen, shared CLI,
Arduino and native ESP-IDF examples, CMake consumers, fake devices, golden
transcripts, Python runners, HIL and CI. A test may simulate a caller's
decision or drive a finite experiment. It must state its stimulus, stop,
expected observations and cleanup. It cannot become a product workflow.
The core has no platform, storage or test dependency. The caller supplies
the bus and time and serializes access. Keep explicit optional commands
off ordinary paths.

## Decision rule

1. Name the feature row, consumer call or test that needs this behavior.
   If a driver must do it to satisfy the protocol, preserve state, avoid
   an unsafe transfer or report a truthful result, retain that mechanism.
2. If the behavior only demonstrates or measures a feature, keep the
   smallest useful implementation in the existing adapter or test owner.
   Preserve safeguards across interruption, reboot and ambiguous writes.
   A host test must never require a live board.
3. If two products can legitimately choose different actions for the same
   observation, expose the observation and the bounded mechanism. Leave
   the choice to the caller. For instance, report an alert and allow the
   owner to read the flags. Do not shut down a machine or send a notification.
4. For mixed cases trace the whole call path and failure path. Keep the
   required primitive and change only proven policy leakage. Prefer an
   existing owner and evidence over a new abstraction. Avoid code size
   targets, universal frameworks and automatic removal based on file names.

## Reference points

Read-only local README snapshots inspected on 22 December 2026 were clean.
TMP1x2 at `0d5b1ab`, ADS1115 at `56179c5` and LDC1614 at `a875dcb`
illustrate callback ownership, cooperative operations and separate example
support. Compare [peer sources](SOURCE_MAP.md) for conventions.
MotorControl-CAN at `3144ae7` and MotorControl-RS at `973801e` illustrate
a broader domain with motion targets and drive profiles. Neither defines
TMP11x requirements. MachineCore at `7c8ecff` describes coordinated
procedures and FieldCore-node at `09a85c9` describes product scheduling,
storage and communications. Use these projects to check the consumer boundary.
No source, SDK or runtime from these repositories is required to exercise
TMP11x. Recheck revisions at execution and use pinned TI documents for
chip behavior.
