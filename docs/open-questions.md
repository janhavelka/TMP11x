# Open questions and decisions

## What still needs a physical fixture?

The [S3 fixture records](board-integration.md#fixture-evidence) cover an
owner-confirmed TMP117AIDRVR and a second unit with a compatible ID.
The second unit still needs a BOM or assembly record for exact-part
claims and [live verification of an interrupted restoration](hil/2026-12-10-likal-coils-com18/README.md#reset-command-defect).

- For ALERT, record the wiring, pull-up and pin level alongside CONFIG.
  For bus timing and fault recovery, capture SDA, SCL and controller
  state across the callback deadline on each adapter.
- For a product accuracy claim, identify the fitted grade, thermal layout,
  supply, averaging, reference instrument and uncertainty. Temperature
  plausibility on the bench cannot establish product accuracy.
- For another board or part, record the route, ADD0 strap and bus ownership
  before [read-only qualification](prompts/deferred/40_hil-readonly.md). Plan
  volatile trials and restoration separately. EEPROM programming and
  bus-wide operations require [their own grants and evidence](eeprom-and-reset-policy.md).

## How should the first shared-bus board address its sensors?

Choose the route from the fitted board when bringing up the optional P4
consumer. Its example leaves the pins, address straps and routing to the
application. A successful compile does not identify the product's wiring.

**Example.** Two sensor boards are set to address `0x48` by their ADD0 pins.
If both are connected to the same I²C wires, a request to `0x48` reaches both.
Changing one ADD0 connection gives the sensors different addresses. If the
addresses are fixed, a multiplexer (mux) can switch between separate pairs
of wires so only the selected sensor sees the request.

| Option | Pros | Cons |
| --- | --- | --- |
| Fit unique ADD0 straps on the same segment when the board permits. | One bus, no route-switch transfers, and simple scheduling. | Needs a free address for each device. Fixed straps and existing peers can rule it out. |
| Put devices with the same fixed address on separate channels of an existing or planned mux. | Keeps both devices individually addressable without changing their straps. | Needs mux hardware and verified route selection. The owner must include route-switch traffic in deadline and cancellation tests. |

[Address straps](board-integration.md#pins-and-add0-straps) · [P4 shared-bus consumer](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/prompts/36_p4-consumer.md)

## How should the first product meet its temperature accuracy target?

Specify what temperature is being measured, the operating range, and the
allowed error and response time. Compare the fitted sensor with a suitable
reference under the intended workload before choosing a mitigation.

**Example.** A sensor agrees with a reference on a quiet bench at room
temperature. In the enclosure it reads higher when the processor is busy.
Repeat the comparison with typical and heavy loads. If active conversions or
I²C activity drive the error, compare a quieter conversion schedule. If heat
from the processor dominates, test the sensor location and thermal path.

| Option | Pros | Cons |
| --- | --- | --- |
| Keep the fitted layout and normal schedule if they meet the measured limits. | No board or scheduler changes. | Qualification covers the tested range and loads. A room-temperature check alone leaves the rest of the range open. |
| Reduce conversion duty or move unrelated I²C work away from conversions if measurement identifies that cause. | Can reduce workload-dependent error without a board change. | Lower duty can slow updates. Quiet windows can delay other bus clients. Recheck both against product timing needs. |
| Improve coupling to the measured surface or air and isolate the sensor from nearby heat sources if board heat dominates. | Addresses the measured source of bias while retaining the required reporting cadence if the revised placement meets it. | Requires a prototype or assembly change and renewed checks for settling time and error. |

[Accuracy conditions](board-integration.md#guaranteed-accuracy) · [Thermal layout](board-integration.md#thermal-layout-and-precision)

## How should the product obtain a fresh sample?

Choose how often the product needs an update and how old a reading can be.
Two reads of 25 °C could come from two actual conversions, or both could
read the same stored result. The controller's timestamp tells when it read
the register. Use a new ready indication after the previous one was accounted
for, or a completed requested conversion, to establish that a new measurement
took place.

**Example.** A dashboard that needs regular fresh updates and a test that
needs one identifiable conversion on demand can both display 25 °C. The
dashboard can accept successive verified updates with the same value. The
test needs a result attributable to its own trigger.

| Option | Pros | Cons |
| --- | --- | --- |
| Let the sensor measure continuously and check readiness before regular reads. | The firmware can share the bus with other devices without sending a start command for every reading. | One ready flag can represent multiple updates. If the sensor updates the temperature register during a read, the datasheet leaves open whether both bytes come from the same measurement. Report missed readiness or deadlines. |
| Start one measurement on request from shutdown (one-shot). | With exclusive control and a completed request, the firmware can tie the result to that trigger and read it while the sensor is idle. | Each request needs a start command and a wait for the conversion. Too many requests can miss the required update rate. |

For a display that only needs the latest observation, the latest-read route
uses one temperature transfer and reports freshness unproven.
[Acquisition routes](api-contracts.md#operation-gates) · [Freshness evidence](device-behavior.md#temp-destructive-reads-and-sample-publication)

## Does the product need an ALERT signal at the MCU?

Choose whether the owner can poll within the product's latency budget. If the
board needs the pin, choose its primary purpose. The same pin can route
threshold indication or conversion readiness according to configuration.

**Example.** With a threshold set at 40 °C, the product may need to wake on
an excursion. A periodic dashboard can read the temperature on its normal
schedule, while a wake-on-threshold application needs a qualified electrical
signal and acknowledgement behavior.

| Option | Pros | Cons |
| --- | --- | --- |
| Have the code in charge of the bus check status regularly if that meets the response-time requirement. | Uses the existing bus without an MCU pin or interrupt configuration. | Detection depends on the conversion and check intervals. Some flags clear when the firmware reads them, so other callers must use the owner's recorded result. |
| Wire ALERT as a threshold signal if the product must wake on an excursion. | A threshold event can request service without a polling round trip. | Takes an MCU input and electrical and re-arm qualification. Conversion timing still limits when the excursion is detected. |
| Wire ALERT to signal that a new result is ready if the main need is scheduling reads. | The owner can read when prompted and avoid unnecessary checks. | The pin is then used for readiness. A change on the pin alone cannot prove which conversion produced a reading. |

Use the same owner to read and attribute events on either wired route.
If the product needs both threshold wake and fresh samples, reserve the pin
for threshold wake and have that owner service conversion readiness over I²C
at the required cadence.

[Board wiring](board-integration.md#pins-and-add0-straps) · [Alert behavior](device-behavior.md) · [Physical alert evidence](https://github.com/janhavelka/TMP11x/blob/2b075011b5fe0012608c101d3aef4f9c535bf880/docs/prompts/41_hil-volatile-soak.md)

## Who owns a temperature correction?

Decide this only if measurements show the assembled product needs a
temperature correction. The driver applies a hardware offset only if the
product explicitly enables it. Ordinary settings writes are volatile. [Commissioning](eeprom-and-reset-policy.md#commissioning-and-power-on-defaults) permits stored OFFSET only
for an explicitly managed target in the programming session. TMP116 and TMP116N
have no supported hardware offset.

**Example.** An installed TMP117 reads 0.3 °C high against an independent
reference under the intended conditions. If firmware subtracts 0.3 °C only
from the displayed measurement, the sensor's own threshold comparison may still
use its uncorrected reading. Applying a hardware offset and subtracting the same
correction again in the application would double it.

| Option | Pros | Cons |
| --- | --- | --- |
| Leave the sensor configured as it is and apply the correction in the application. | Leaves existing calibration intact and works across the supported models. | The application must record where the correction came from and which temperature the thresholds use. The sensor's own ALERT threshold may still use the uncorrected value. |
| Enable the hardware offset on a supported model for the current run. | The verified sensor configuration applies the correction once for all callers. | Save the old offset so it can be restored and handle reset or failure. Verify whether the sensor applies the offset before checking its own thresholds. |

If an application-side correction is paired with a hardware threshold,
translate the required trip point into the sensor's uncorrected units and
verify the actual trip point against the reference.

[Offset and reset scope](eeprom-and-reset-policy.md#model-gates) · [Remaining silicon unknowns](device-behavior.md#partial-writes-and-remaining-unknowns)

## Evidence still needed

The documented conservative rules cover the unresolved silicon behavior. For
example, a CONFIG read that fails mid-transfer may already have cleared an
event. The owner retains that uncertainty. A successful bench retry would
give one observation, while a broader change would need exact-part evidence
about the clear edge. The same distinction applies to TEMP byte coherence,
partial writes, startup busy behavior and addressed reset effects.

- TMP116/N comparison at the end of an averaging block is inferred. Test
  individual crossings, shutdown retention and the wired pin separately
  [after read-only qualification](prompts/deferred/79_hil-reversible.md).
  An aligned update with distinguishable words is needed for TEMP coherence.
- A locked read after addressed reset cannot establish relock. Keep the
  `0x0000` relock and live unlocked-CONFIG questions with
  [stage 64](prompts/deferred/64_hil-nonvolatile-bus.md). A clear first BUSY
  poll gives an upper bound only. Continuous-start programming stays refused.
- READY fits depend on the assumed cadence and allowed missing blocks.
  Independent conversion timing is needed to count actual losses or locate
  a clear edge. Keep [stage 70](prompts/deferred/70_hil-ready-timing.md)
  results separate by image and polling schedule.

[Silicon evidence ledger](prompts/SILICON.md) · [Source conflicts](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/feature-gap-audit.md#source-contradictions-and-unresolved-questions) · [Current progress](prompts/PROGRESS.md)
