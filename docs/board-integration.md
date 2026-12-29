# TMP11x board integration

Use the exact ordering code and package in the BOM to select the
[driver model](variants.md#model-selection-and-capabilities). Confirm the
assembled part, supply and ADD0 strap before accessing a board.

## Orderable packages and conditions

The table gives example ordering codes and their operating ranges from the
pinned package addenda. The recommended conditions column is the datasheet
family envelope. Apply both limits for the selected ordering code, then apply
the applicable accuracy row and its test conditions.

| BOM model | DRV, 6-pin WSON | YBG, 6-ball DSBGA | Orderable operating range | Datasheet recommended conditions |
|---|---|---|---|---|
| TMP116 | `TMP116AIDRVR` | — | −55 to +125 °C | 1.9–5.5 V, −55 to +150 °C |
| TMP116N | `TMP116NAIDRVR` | — | −55 to +125 °C | 1.9–5.5 V, −55 to +150 °C |
| TMP117 | `TMP117AIDRVR` | `TMP117AIYBGR` | −55 to +150 °C | 1.7–5.5 V at −55 to +70 °C, or 1.8–5.5 V at −55 to +150 °C |
| TMP117M | `TMP117MAIDRVR` | `TMP117MAIYBGR` | 0 to +85 °C | Same TMP117 family envelope, restricted to the 0 to +85 °C orderable range |
| TMP117N | `TMP117NAIDRVR` | `TMP117NAIYBGR` | −55 to +150 °C | Same TMP117 family envelope |
| TMP119 | — | `TMP119AIYBGR` | −55 to +150 °C | 1.7–5.5 V at −55 to +70 °C, or 1.8–5.5 V at −55 to +150 °C |

The dated addenda establish package and grade evidence as archived.
[SBOS740A p.43, 25 Sep 2026](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=43),
[SNOSD82D p.46, 30 Sep 2026](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=46),
[SNIS236 p.45, 9 Nov 2025](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=45).

For TMP116 and TMP116N, the recommended free-air range reaches +150 °C, while
the addendum lists +125 °C and the electrical-characteristics limits end at
+125 °C. Use +125 °C as the upper orderable and specified electrical limit.
For TMP117M, +70 °C is the upper limit for operation from 1.7 V up to
1.8 V exclusive. At 1.8–5.5 V, the orderable range extends to +85 °C.
Use each exact-part electrical table for supply, current and accuracy data.
[SBOS740A §§6.3, 6.5, pp.4–5](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=4),
[SNOSD82D §§6.3, 6.5, pp.5–6](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=5),
[SNIS236 §§6.3, 6.5, pp.6–8](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=6).

## Guaranteed accuracy

These are the maximum absolute temperature errors from the pinned electrical
tables. All rows use eight averages and a 1 Hz conversion cycle. SBOS740A
specifies oil-bath measurements for TMP116 and TMP116N. For TMP117, TMP117M,
TMP117N and TMP119, the I²C input test levels are LOW ≤ 0.05 × V+ and HIGH
≥ 0.95 × V+. The TMP117 test condition calls for an unsoldered DRV thermal pad
across all three TMP117 grades. Apply the supply and orderable limits above
where the table shows “Family limits.”
[SBOS740A p.5, §6.5 and notes 1–2](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=5),
[SNOSD82D p.6, §6.5](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=6),
[SNIS236 p.7, §6.5](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=7).

| BOM model | Test temperature range | V+ | Maximum absolute error |
|---|---|---|---|
| TMP116 | −10 to +85 °C | 3.3 V | 0.20 °C |
| TMP116 | −40 to +105 °C | 3.0–3.6 V | 0.25 °C |
| TMP116 | +105 to +125 °C | 3.0–3.6 V | 0.30 °C |
| TMP116 | −40 to +125 °C | 1.9–5.5 V | 0.40 °C |
| TMP116N | −25 to +85 °C | 3.3 V | 0.30 °C |
| TMP116N | −40 to +125 °C | 3.0–3.6 V | 0.40 °C |
| TMP116N | −40 to +125 °C | 1.9–5.5 V | 0.50 °C |
| TMP116 and TMP116N, note 2 | −55 to −40 °C | 1.9–5.5 V | 0.75 °C |
| TMP117 | −20 to +50 °C | Family limits | 0.10 °C |
| TMP117 | −40 to +70 °C | Family limits | 0.15 °C |
| TMP117 | −40 to +100 °C | Family limits | 0.20 °C |
| TMP117 | −55 to +125 °C | Family limits | 0.25 °C |
| TMP117 | −55 to +150 °C | Family limits | 0.30 °C |
| TMP117M | +25 to +50 °C | Family limits | 0.10 °C |
| TMP117M | 0 to +70 °C | Family limits | 0.15 °C |
| TMP117M | 0 to +85 °C | Family limits | 0.20 °C |
| TMP117N | −40 to +100 °C | Family limits | 0.20 °C |
| TMP117N | −55 to +125 °C | Family limits | 0.25 °C |
| TMP117N | −55 to +150 °C | Family limits | 0.30 °C |
| TMP119 | 0 to +45 °C | Family limits | 0.08 °C |
| TMP119 | −25 to +85 °C | Family limits | 0.09 °C |
| TMP119 | −40 to +85 °C | Family limits | 0.12 °C |
| TMP119 | −55 to +125 °C | Family limits | 0.15 °C |
| TMP119 | −55 to +150 °C | Family limits | 0.20 °C |

Use the TMP117M electrical table in SNOSD82D p. 6. The comparison in
SNIS236 p. 4 lists 0.10 °C maximum across 0–45 °C for this grade,
yet lists 0.15 °C at 0 °C. Only the exact-part table above sets the
limits used here. Reading a compatible ID cannot establish the grade.

The signed 16-bit TEMP encoding has a step of 1/128 °C (0.0078125 °C) and a
numeric span of −256 to +255.9921875 °C. The power-up word `0x8000` represents
the initial sentinel until the first conversion result. The encoding describes
register resolution. The table above supplies the accuracy limits. Board
thermal conditions and any offset setting affect the measurement, so verify
system accuracy separately under the intended assembly and use conditions.
[SBOS740A p.25, Table 5](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=25),
[SNOSD82D p.26, §7.6.2](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=26),
[SNIS236 p.33, §8.5.2](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=33).

## Pins and ADD0 straps

Pin numbers and ball names match the datasheet top views. Use the package
drawing to orient the footprint.

| Signal | DRV pin | YBG ball | Function |
|---|---:|---|---|
| SCL | 1 | A2 | Serial clock input |
| GND | 2 | B2 | Ground |
| ALERT | 3 | C2 | Open-drain threshold or data-ready output |
| ADD0 | 4 | C1 | Address strap |
| V+ | 5 | B1 | Sensor supply |
| SDA | 6 | A1 | Serial data input and open-drain output |

Pin sources are [SBOS740A p.3](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=3),
[SNOSD82D p.4](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=4)
and [SNIS236 p.5](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=5).

| ADD0 connects to | Seven-bit I²C address |
|---|---|
| GND | `0x48` |
| V+ | `0x49` |
| SDA | `0x4A` |
| SCL | `0x4B` |

Give each target a unique address on its active segment, including any
simultaneously enabled mux routes. Pass the unshifted seven-bit address to
the driver. The I²C controller handles the wire address byte and R/W bit.
Address collisions can affect transfers even if the identity word appears
compatible. [SBOS740A p.20, Table 2](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=20),
[SNOSD82D p.21, Table 7-2](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=21),
[SNIS236 p.23, Table 7-2](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=23).

## Register transfers

Each ordinary read sends the seven-bit target address with W and a register pointer,
then a repeated START and the same address with R. The controller ACKs the
MSB, NACKs the LSB and sends STOP. A write sends pointer, MSB and LSB after
address+W. Supply the pointer on every ordinary transfer, including consecutive
reads of EEPROM shadows. TI documents retention of the register pointer.
Verify continuity across STOP on the fixture before relying on it.
[TMP116 Fig. 27–28](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=22),
[TMP117 Fig. 7-9–7-10](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=22),
[TMP119 Fig. 7-10–7-11](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=25).

The sensor never drives SCL. All six models specify 1–400 kHz and a
20–40 ms serial-interface timeout (35 ms typical) for a held line without
clocks. TMP117 p. 20 and TMP119 p. 23 also document interface reset at STOP
and ignoring traffic until START. TMP116 p. 21 documents timeout recovery.
The adapter must enforce the software timeout grant across lock acquisition,
route selection and controller work. Proving the wire sequence requires an
adapter and a physical bus capture.

Wait for the bus to become idle before connecting TMP117, TMP117M or
TMP117N. For best precision on TMP119, TI recommends avoiding bus
traffic during active conversion. The 400 kHz limit applies even though
SNOSD82D p.9 and SNIS236 p.11 plot shutdown current at 1 MHz.
[TMP116 timing](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=6),
[TMP117 interface](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=20),
[TMP119 interface](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=23).

## Pullups, logic levels and decoupling

Pull SDA up to a rail compatible with every participant. Provide a pullup for
an open-drain controller's SCL and for ALERT when used. The TI example uses
5 kΩ pullups. Choose actual resistance from total segment capacitance, rise-time
limits, sink-current and LOW-voltage limits, and the effective resistance of
pullups already fitted. For noise or high source impedance, review the supply
decoupling at the sensor. Place a 100 nF ceramic bypass capacitor close to V+
and GND and choose a temperature rating that covers the operating range.
[SBOS740A pp.32, 36](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=32),
[SNOSD82D pp.33, 35](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=33),
[SNIS236 pp.28, 30](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=28).

For the optional TMP116/N supply filter, SBOS740A p.36 labels the
resistor in Figure 44 as 0.5 kΩ. Follow the stricter text on that page.
Use less than 0.5 kΩ, at least 100 nF and maintain at least 1.9 V
at the sensor after the resistor drop.

TMP117 grades and TMP119 specify a recommended 0–5.5 V range for SCL, SDA,
ALERT and ADD0. The TMP116/N recommended conditions list supply and ambient
limits. Their −0.3 to +6 V pin ratings are absolute maximum stress limits.
[SBOS740A p.4, §§6.1, 6.3](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=4),
[SNOSD82D p.5, §6.3](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=5),
[SNIS236 p.6, §6.3](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=6).

The ordinary serial-input bounds are LOW ≤ 0.3 × V+ and HIGH ≥ 0.7 × V+.
The TMP119 table includes ADD0 in these threshold rows. Check the host
thresholds, rail tolerances, leakage and actual signal levels as well. The
TMP117/TMP119 accuracy tables specify tighter I²C input levels. The supported
clock range is 1–400 kHz for all six models. Validate rise and fall times at
the chosen rate. [SBOS740A pp.5–6, §§6.5–6.6](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=5),
[SNOSD82D pp.6–7, §§6.5, 6.7](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=6),
[SNIS236 pp.7–8, §§6.5, 6.7](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=7).

TMP117 and TMP119 allow unused ALERT to float or connect to GND. For TMP116,
the pin table and Figure 41 show a pulled-up ALERT when used. The unqualified
grounding sentence in §8.1.1.1 conflicts with that interrupt circuit. Use the
pulled-up circuit for a connected host input. Figure 44 omits signal wiring
to show the supply filter and leaves the intended unused-ALERT guidance
unresolved. [SBOS740A p.3](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=3),
[SBOS740A p.32, Figure 41 and §8.1.1.1](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=32),
[SBOS740A p.36, Figure 44](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=36),
[SNOSD82D p.33](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=33),
[SNIS236 p.28](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=28).

A direct 3.3 V I²C connection exceeds the TMP114 SCL/SDA absolute maximum
of 2.1 V. TMP114 requires 1.08–1.98 V supply and SCL/SDA at or below 1.98 V
in normal operation. On a low-voltage or level-shifted segment, verify each
participant's supply range, HIGH and LOW thresholds, I/O limits and timing
across operating conditions. Check the [neighbor address ranges](variants.md#excluded-and-shared-bus-devices)
before assigning a strap. [SNIS214E p.4, §§7.1, 7.3](reference/source/TMP114-Digital-Temperature-Sensor-Datasheet-SNIS214E.pdf#page=4).

## Thermal layout and precision

Route heat from the measured surface or air to the sensor and limit competing
paths to the host, regulators and pullups. A thin board and a low-resistance
contact path help with surface measurements. For moving air, board thermal
mass can reduce fluctuations at the cost of a slower response. Prevent board
bending near the package and control reflow strain. Verify the response and
steady-state error with the actual stackup, airflow or surface contact.
[SBOS740A pp.36–37](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=36),
[SNOSD82D pp.36–37](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=36),
[SNIS236 pp.30–31](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=30).

For DRV, TI recommends leaving the exposed pad unsoldered for highest
precision on rigid PCBs. Soldering the pad can improve thermal coupling and
flex-board reliability, while assembly stress can shift the reading. If
soldered, connect the pad to GND or leave it electrically floating. The
separate GND pin remains required. Use the six-ball land pattern for YBG.
[SBOS740A p.36](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=36),
[SNOSD82D pp.35–36](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=35),
[SNOSD82D pp.43–45, YBG drawing](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=43),
[SNIS236 pp.42–44, YBG drawing](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=42).

Active conversion heats the die. Account for supply voltage, conversion duty
cycle, averaging, input leakage and traffic on the shared bus in the power
and thermal budget. TI recommends allowing standby time between conversions
and reducing unrelated traffic when practical. TMP119 also recommends
avoiding I²C traffic during active conversion for best precision. Typical
current and self-heating curves describe their test setups. Measure the error
under the expected bus load and thermal conditions.
[SBOS740A pp.5, 34–35](reference/source/TMP116-Digital-Temperature-Sensor-Datasheet-SBOS740A.pdf#page=35),
[SNOSD82D pp.6, 34–35](reference/source/TMP117-Digital-Temperature-Sensor-Datasheet-SNOSD82D.pdf#page=34),
[SNIS236 p.23, §7.5.3.1.1](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=23),
[SNIS236 pp.29–30](reference/source/TMP119-Digital-Temperature-Sensor-Datasheet-SNIS236.pdf#page=29).

## Arduino observation example

The [CLI firmware](../examples/arduino/main.cpp) uses one Arduino task and the
first Wire controller on either an ESP32-S2-Saola-1 or an ESP32-S3-DevKitC-1.
The [build profiles](../platformio.ini) select TinyUSB CDC on S2 and USB
Serial/JTAG on S3. On S2 the owner reads the TinyUSB CDC FIFO directly.
When the CLI stalls, the FIFO applies USB backpressure. This application
leaves Arduino's CDC line-state reboot handler inactive. For bootloader
entry use the board controls or UART bridge. The Saola-1 v1.2 Micro-USB port
goes to its UART bridge.
For the S2 console, connect a native USB data breakout to GPIO19 (D−),
GPIO20 (D+) and common GND, using a single board power source. On the S3
DevKitC-1 use the connector labeled USB.
[Saola-1 connections](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s2/esp32-s2-saola-1/user_guide_v1.2.html),
[DevKitC-1 ports](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html).

From the repository root, build a target with `scripts/pio.cmd run -e esp32s2dev`
or `scripts/pio.cmd run -e esp32s3dev`. Each command builds an image without
accessing a fixture. The S3 development profile uses an 8 MB layout.
For a 4 MB S3 sensor fixture, use the matching
[fixture profile and complete flash set](firmware-cli-handoff.md#reviewed-v2-applications).

| Example connection | Wiring for a 3.3 V TMP117 |
| --- | --- |
| GPIO8 → SDA, GPIO9 → SCL | Connect SDA to DRV pin 6 or YBG A1 and SCL to DRV pin 1 or YBG A2. Use external pullups to 3.3 V sized for the measured bus capacitance and selected speed. Check that the chosen GPIOs are free on the actual board. |
| 3V3 and common GND | V+ is DRV pin 5 or YBG B1. GND is DRV pin 2 or YBG B2. Place 100 nF between them at the sensor. Verify logic thresholds and supply limits for all participants. |
| ADD0 | Ground DRV pin 4 or YBG C1 for the primary address 0x48. The optional second TMP117 uses V+ and 0x49. The SDA and SCL straps select 0x4A and 0x4B respectively. |
| ALERT | The CLI firmware leaves this pin unconnected to the driver. For a used ALERT, pull DRV pin 3 or YBG C2 up to a compatible rail. Active-high signaling still uses an open-drain pin. Retain the TMP116/N connection qualification in the electrical guidance above. |

The example selects 100 kHz. Set `TMP11X_SDA`, `TMP11X_SCL` and
`TMP11X_SCL_HZ` in the board's build flags to match the wiring. Both pins
must be distinct integer GPIO numbers or GPIO enumerators for output-capable
pins on the selected chip. GPIO19 and GPIO20 carry USB D− and D+ on
both boards. Assigning either to Wire can prevent bus startup or disconnect
the console. GPIO27–32 connect to quad SPI flash on the selected profiles.
The build rejects these flash and USB pins and checks the full GPIO values
before Wire stores them as signed 8-bit pin numbers. Check any additional
module reservations, including PSRAM, against the actual board.
The pinned Arduino HAL also enables internal pullups. Include them in the
effective resistance when sizing the external pullups. The S3
profile accepts 1,000–400,000 Hz. The S2 profile accepts 39,063–400,000 Hz
because the selected 80 MHz clock must fit the controller's setup fields.
Enable `-DTMP11X_SECOND_SENSOR=1` only for the second populated address.
For a single sensor strapped to V+, SDA or SCL, set `-DTMP11X_ADDRESS=0x49`,
`0x4A` or `0x4B`. The second-sensor option requires the default `0x48`.
The CLI owns the USB console, so the example compiles out Arduino HAL logs
with `CORE_DEBUG_LEVEL=0` and silences ESP-IDF logging at runtime. On S3 it
also routes ROM `ets_printf` output to UART0 only. Unsolicited text on the
console would split checksummed records.

Reserve I²C0 for this task from boot. The observation firmware draws a
64-bit session ID once. If it draws zero, the value reserved for bootstrap
requests, it leaves Wire closed and starts no CLI session on that boot.
On an existing master, Wire 3.3.11 can return success from `begin` without
changing the pins or rate. The example refuses an already started
controller, a failed open or a mismatch between `Wire.getClock()` and
the selected rate. This checks HAL configuration.
Measure SCL separately. On refusal the observation console stays unbound,
`bus` reports `bus_hz=null authorized_mask=0` and `xfer` returns `UNSUPPORTED`.
A missing history cannot establish zero writes.

On success the task binds the primary TMP117 without issuing a sensor
transfer, then emits its source revision, target, image digest and boot nonce.
After reconnect use the [bootstrap for the exact image](cli-protocol.md#runner-protocol-selection).
Current Arduino and native IDF builds use `Q2 0 1 version *fb403649`.
Previously admitted v1 images use `Q1 0 1 version *2eb86a90`. The
first sensor transfer requires an explicit command. CONFIG can acknowledge
READY and alert flags. TEMP can acknowledge READY and at startup may still
hold the reset value. Use the reported freshness and read-clear evidence.

For the fixed observation sequence, request `xfer`, `identity`, `config`,
`read` and `xfer` in order. Stop on failure or incompatible identity.
Expect three pointer writes, three reads and zero data writes across the
sequence. Check the BOM independently of the reported revision. A READY
bit in CONFIG describes that read. The following TEMP reports stored
counts and `fresh=null`. The [standalone helper](../examples/arduino/Observation.h)
performs the three diagnostics without the console. A failed step preserves
the completed words. Check `possibleReadClearMask` for flags the failed read
could have acknowledged. It covers HIGH, LOW and READY for an incomplete
CONFIG and READY alone for an incomplete TEMP.

With two approved addresses, `discover` uses a separate candidate instance
for the other address and reads only IDs, one transaction at a time.
Use `bind TMP117 0x49` to select the second TMP117 and repeat the observation
sequence. Binding issues no transfer. For a standalone application, give
each instance its own `Config` with the same `i2cUser` and 1,000 ms timeout.
Share one `WireTransport` for the whole boot. Its board argument supplies
monotonic `nowUs()` and a passive `busIdle()` check for the same controller
and pins as Wire. See [WireBoard](../examples/arduino/main.cpp).
Set the model and address before calling `Transport::configure` on each
binding. This selects the matching write callbacks. Keep any external mux
selection and transfer under one owner, count the selection separately
and release the bus between conversion polls.

USB output advances only by the acknowledged byte count. Check record
sequence and checksum across disconnects. [Protocol](cli-protocol.md) and
[Firmware image handoff](firmware-cli-handoff.md)

Immediately before dispatch and again when Wire returns, the owner checks
that I²C0 is idle, its transaction interrupts are masked, the bus-clear
request is inactive and SCL and SDA are high. These passive checks count
against the callback deadline. An unsafe sample blocks new transfers at
both addresses for the rest of the boot. It cannot stop pulses already
requested by the SDK.

An unsafe first sample discards any staged bytes without a START or an
attempt count. A write returns `I2C_NOT_STARTED`. A read returns `I2C_BUS`
or `I2C_TIMEOUT` if its budget is insufficient. An unsafe final sample
overrides an apparent success with `I2C_BUS`, or `I2C_TIMEOUT` at expiry.
A combined read leaves the caller's word unchanged. A dispatched write
may have taken effect. An unsafe sample also prevents reuse after an
unclassified alert-response failure.

If an addressed Wire transfer fails after dispatch or reaches its deadline,
both addresses refuse later calls for that boot. Reads return `I2C_BUS`
and writes return `I2C_NOT_STARTED`. Wire gives the SDK the
same buffers at both addresses, and post-fault controller quiescence is
unverified. If a short TX or insufficient budget is the only problem,
the adapter releases ownership and remains available. A write refused
during staging returns `I2C_NOT_STARTED`. A failure after dispatch stays
ambiguous.
The passive counters cover attempted pointer phases, reads and data writes,
including failed diagnostic transfers. The direct bus has zero route traffic.
The adapter snapshot carries the same nonzero session ID as the CLI.
Compare counters only within one boot and while saturation is clear.

The [Wire policy](../examples/arduino/WireTransport.h) budgets a callback
across SDK waits, possible bus clears and cleanup. Its callback cap is
1,000 ms. It subtracts elapsed microseconds before rounding down to
whole milliseconds at entry and again after locking, staging and checking
the bus. Each check needs the following time remaining. Allow extra time
for work between checks.

| Configured SCL | Register write | Combined read |
|---|---:|---:|
| 100 or 400 kHz on either target | 132 ms | 138 ms |
| 39,063 Hz on S2 | 138 ms | 147 ms |
| 1 kHz on S3 | 414 ms | 678 ms |

The SDK can start two bus clears during one call. The adapter reserves
51 ms for each and never retries. On both targets the pinned SDK lacks
a working clear-completion test. Idle samples cannot rule out later
pulses. The [timing calculation](reports/prompt_34.md#admission-and-remaining-qualification)
depends on allowances for setup, recovery, scheduling and return.
Hard wall-time and controller-idle evidence after a fault remain open.
The sensor's 20–40 ms line-held timeout has a separate electrical meaning.
The CLI leaves the installed conversion and averaging settings in effect
until an explicit initialization or configuration command. Compare them with
the exact-grade accuracy conditions above. Allow
the assembled package to settle, and assess I²C activity, self-heating and
DRV pad strain or YBG mounting on the actual board.

## Optional bus frames

The [Arduino](../examples/arduino/main.cpp), [native IDF](../examples/esp_idf/basic/main/main.cpp)
and [P4](../examples/esp_idf/p4/main/main.cpp) owners construct
[`BusFrames`](../examples/common/BusFrames.h) with five permissions off by
default. Ordinary CLI builds report `retained_temp=0`. The two explicit
[S3 retained profiles](firmware-cli-handoff.md#protocol-2-receipts) enable
only `retainedTemperature`. Both [board builds](../examples/common/ObservationProfile.h)
require a single direct sensor at `0x4B` and 100 kHz for this option.
Use it only while the owner can exclude all other pointer accesses.
At the same address and rate the S3 `dedicated` profile enables only
`scratchWrite` among the optional frames. The [build settings](firmware-cli-handoff.md#protocol-2-receipts)
must agree with the compiled command table. Keep exclusive ownership,
stable power and the same sensor throughout capture, write and readback.
An outside unlock could turn a shadow write into programming.
The [direct segment builds](cli-protocol.md#direct-s3-segment-commands)
use the same bus settings. Among these builds only `broadcast` enables `generalCallReset`
and only `ara` enables `alertResponse`. Each assumes the board owns
one sensor with no other responder or alias. Keep both disabled on a
shared or routed bus. Neither enables scratch or session writes.
For a [direct serial run](testing.md#direct-serial-segment), verify
the single-device wiring independently before granting the exact
action. Firmware cannot discover every general-call listener.
For a separate application, set only the fields needed for an
authorized operation before constructing the transport. Enabling a hook
issues no traffic and grants no fixture access.

The [direct PROGRAM startup test](testing.md#direct-program-test)
checks the exact adapter permissions after owner admission. Both backends
require an unused transport matching the session established by the owner.
Its single direct target uses address `0x4B` at 100 kHz. Keep the
[local assignment and enrollment records](firmware-cli-handoff.md#program-flash-layout)
outside application updates. Reserve USB Serial/JTAG for one owner.
Open the bus without discovery or initialization transfers. Keep ordinary register
writes on their original allowlist. The Arduino and IDF S3 `program`
builds enable session writes alone among optional frames. The separate
`program-reset` builds also enable the general call for a confirmed
reload. Verify exclusive wiring and sole participation independently.
Both profiles exclude ARA, retained TEMP and scratch writes.
Follow the [firmware gates](firmware-cli-handoff.md#protocol-2-receipts).
Ordinary `serial` refuses these builds before opening a port. The
[PROGRAM commands](testing.md#program-operator-commands) require a
matching flash archive and a separate grant for the enrolled unit.

| Field | Frame and ownership |
| --- | --- |
| `generalCallReset` | One `06` byte to `00`. Account for all responders, including root devices reachable with a mux branch selected. Supply the complete instance list to `generalCallReset`. |
| `alertResponse` | Receive one byte from `0C`. Call `scanAlertResponses` with bounded storage and exclusive segment ownership. |
| `scratchWrite` | Install `i2cScratchWrite` for one model-mapped data word. Use [locked scratch](api-contracts.md#locked-scratch) under exclusive ownership. Neither `04` nor OFFSET is allowed. |
| `sessionWrite` | Enable only for authorized commissioning. Installs `i2cSessionWrite` for exactly `04 80 00` or one stored word. CONFIG must encode shutdown with no command or reserved bits. The core owns selection, timing and token checks. Leave disabled for ordinary use. |
| `retainedTemperature` | Receive two bytes from the bound address only after successful TEMP acquisition. Call `invalidateRetainedPointer` on route changes. Call `SharedBus::invalidateRoute` on lost mux continuity. Switching back cannot restore pointer evidence. |

Set the BOM model, address and `i2cUser` before calling the direct
transport's `configure(binding)`. Repeat for a changed binding. The CLI
does this on local candidates, including settings changes. For a routed
device use `binding.tmp11xConfig(model)`. Its callback context must outlive
the sensor and the bus must outlive the context. Ordinary writes reject
EEPROM shadows, including `07` on TMP116/N, before mux selection.

On the first Wire controller, the receive-only path uses Arduino's
`i2cRead` HAL directly under the same exclusive owner. This preserves SDK
timeouts and avoids the repeated START state left by cancelled TX staging.
IDF uses `i2c_master_receive`. Both report only bytes available from the
backend. Neither exposes partial data on SDK failure or distinguishes an
empty ARA by NACK phase. An ambiguous ARA ends the scan as indeterminate
and leaves the bus available for an addressed check. Explicit timeout,
busy bus or controller fault retires it. ARA uses dedicated storage.
Receive attempts increment the adapter's total reads without pointer writes.
The adapter records `alertResponses` within `reads` and `generalCalls`
within `dataWrites` at SDK dispatch, including delayed and failed calls.
Rejected frames, staging failures and selector refusals add no target
attempt. The CLI separates both subsets in `xfer`.
Wire and IDF also count two-byte TEMP attempts in `retainedReads` at SDK
dispatch, including failures. The v2 CLI subtracts this subset from
`reads` and reports it as `retained_reads`. Reject saturated evidence.
See [admission and effects](api-contracts.md#stage-59-bus-operations).

## Native ESP-IDF observation example

The [native app](../examples/esp_idf/basic/main/main.cpp) owns I2C0 on GPIO8
(SDA) and GPIO9 (SCL). Its one CPU-0 task creates the bus and an IDF device
handle for the TMP117 at `0x48`. Tie ADD0 to GND for this address. For a
second populated TMP117, tie its ADD0 to V+ (`0x49`) and build with the
CMake option `-D TMP11X_SECOND_SENSOR=1`. The two devices share the owner.
For a single sensor with ADD0 at V+, SDA or SCL, build with
`-D TMP11X_ADDRESS=0x49`, `0x4A` or `0x4B`. The bind and discovery mask then
holds only that address. The second-sensor option requires the default
primary address `0x48`. The example uses direct routes.

On the 3.3 V example bus, fit external SDA/SCL pullups and a 100 nF ceramic
capacitor at each sensor's supply pins. Connect a used ALERT output to an
input with an external pullup. ALERT remains open-drain with active-high
polarity. Check the BOM grade and DRV/YBG pinout against the package, rail,
temperature and accuracy rows above. Allow the board to settle and evaluate
thermal contact, bus activity, solder-pad stress and package strain under
the measurement conditions. Binding and observation preserve the existing
settings. Explicit initialization and mutation commands can change them.
[Orderable packages and conditions](#orderable-packages-and-conditions),
[thermal layout](#thermal-layout-and-precision).

Use the native USB data connection described above. S2 uses IDF's ROM USB
CDC console and S3 uses USB Serial/JTAG. The owner opens the configured
handles, binds the primary sensor without I2C and serves the same protocol as
the Arduino app. Each turn gives an active cooperative job one transfer of
polling budget. Explicit synchronous commands retain their own operation
bounds. Bind to the second device with `bind TMP117 0x49` when configured.
Attempts include failed and health-neutral reads. Each combined call counts
one pointer and one read, even when the SDK cannot identify the failed phase.
Compare counts within the printed boot session while saturation is clear.

Open the ESP-IDF 5.5.5 PowerShell environment with the Xtensa tools
installed. Build the basic S3 image from the checkout root. For S2, replace `esp32s3`
in the output directory and target argument. Alternatively select
`examples/esp_idf/minimal` and a fresh
output directory for the component-only consumer.

```powershell
$idfPython = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts/python.exe'
$out = Join-Path $PWD 'build/idf/basic-esp32s3'
& $idfPython "$env:IDF_PATH/tools/idf.py" -C examples/esp_idf/basic -B $out -D "SDKCONFIG=$out/sdkconfig" -D IDF_TARGET=esp32s3 build
```

For a local S3 [timing build](firmware-cli-handoff.md#s3-timing-builds)
on the 4 MB fixture, use a fresh output directory per profile. Include
`sdkconfig.fixture` for the flash size, as in the [CI build](../scripts/ci_idf.py).
The `address` and `bench` profiles add the trace linker script and
`sdkconfig.trace`. Changing only the bus frequency leaves the basic
build settings in place.

```powershell
$idfPython = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts/python.exe'
$project = (Resolve-Path examples/esp_idf/basic).Path.Replace('\', '/')
$out = Join-Path $PWD 'build/idf/esp32s3-address'
& $idfPython "$env:IDF_PATH/tools/idf.py" -C $project -B $out -D IDF_TARGET=esp32s3 `
    -D "SDKCONFIG_DEFAULTS=$project/sdkconfig.defaults;$project/sdkconfig.fixture" `
    -D TMP11X_CLI_PROFILE=address -D TMP11X_ADDRESS=0x4B -D TMP11X_SECOND_SENSOR=0 -D TMP11X_SCL_HZ=100000 build
```

For 400 kHz change the output directory to `build/idf/esp32s3-bench`,
the profile to `bench` and `TMP11X_SCL_HZ` to `400000`. Local builds need
their own receipts and qualification.

Default SCL is 100 kHz. Set `TMP11X_SCL_HZ` to an integer frequency in Hz.
The sensor supports 1–400 kHz. The S2 example uses
an 80 MHz APB source and requires at least 39,063 Hz to fit the controller
setup fields. S3 uses the XTAL divider. Its configured clock can go down to
1 kHz. Check the waveform, rise time and actual SCL at the device.
The sensor's 20–40 ms held-line/no-clock timeout is independent of the
1000 Hz RTOS tick and callback deadline. The backend may initiate hardware
bus clear both before a transfer and while handling an error. Every attached
participant must tolerate this recovery. The example retires the bus for
the boot after a failed or late SDK transfer except for the
[ARA exception](#optional-bus-frames). Its owner retains private
transfer storage for the lifetime of the controller. Before opening the bus,
the app verifies that the `i2c.master` log tag is silent. The CLI
reports the returned transfer status and native detail. Scheduling,
log-filter overhead and controller cleanup still lack a hard time bound.
[Timing analysis and build evidence](reports/prompt_35.md).

## ESP32-P4 shared-bus example

The [native P4 application](../examples/esp_idf/p4) uses one CPU0 owner task
and its board-supplied high-power I²C controller. With no board settings the
image prints a setup message before opening the bus. Once configured, it runs
**managed volatile initialization and a one-shot acquisition** on each selected
device. Each driver may change CONFIG and temperature limits. Use this example
on devices whose volatile settings the application owns.

Open the ESP-IDF 5.5.5 PowerShell environment with the P4 RISC-V tools
installed. From the checkout root, run the commands below to open the
project settings and build the example. Under **TMP11x shared bus**,
enter the HP port, SDA and SCL GPIOs, the TMP117 ADD0 address and its route.
Use GPIOs the board exposes for open-drain input/output. Leave the second
address at zero for a single TMP117, or supply another TMP117's address and
route. The optional TMP102 build requires its own confirmed address and route.

```powershell
$idfPython = Join-Path $env:IDF_PYTHON_ENV_PATH 'Scripts/python.exe'
$out = Join-Path $PWD 'build/p4-local'
& $idfPython "$env:IDF_PATH/tools/idf.py" -C examples/esp_idf/p4 -B $out -D IDF_TARGET=esp32p4 menuconfig
& $idfPython "$env:IDF_PATH/tools/idf.py" -C examples/esp_idf/p4 -B $out build
```

For TMP102, configure a separate output directory and add
`-D TMP11X_WITH_TMP1X2=ON` to the first IDF command. The sample resolves
TMP1x2 at commit `0791429f8fce1170e2082f1b011456fc461318b8`. The core
library has no TMP1x2 dependency. The SDK's default minimum P4 silicon
revision is v3.1. Check the generated configuration against the actual board
before deployment. [Optional dependency](../examples/shared_bus/Peer.cmake).

Supply external pullups and check voltage, capacitance, rise/fall times,
decoupling and thermal conditions on the root and every selected branch.
TMP102 specifies a 1.4–3.6 V supply. Apply the TMP117 grade and temperature
limits above and check the pullup rail against the P4 and mux I/O limits.
All device handles, including the TCA9548A, use the same nominal 100 kHz,
inside the 1–400 kHz range of TMP117 and TMP102 fast-mode transfers. Respect
every visible device's limits when adding traffic to the board. The TMP117 held-line
timeout is 20–40 ms, and the TMP102 timeout is 30–40 ms. The callback
budget and controller stretch timer serve separate purposes. Confirm actual
SCL, low/high times, repeated START and STOP at the farthest active device.
[Electrical conditions](#pullups-logic-levels-and-decoupling),
[TMP102 datasheet SBOS397I](https://github.com/janhavelka/TMP1x2/blob/0791429f8fce1170e2082f1b011456fc461318b8/docs/reference/tmp102.pdf).

With a TCA9548A, enter its strapped seven-bit address (0x70–0x77). Channel
`-1` selects the root with all branches off. Channels 0–7 select a single
branch. A root device remains visible with any selected branch. Two devices
at the same address require separate downstream channels. Check the complete
address inventory, including other root and downstream devices. The app
assumes exclusive control of the mux and controller. A changed route costs
one selector write, capped at 250 ms inside the callback deadline. Call
`SharedBus::invalidateRoute()` after any foreign selection, mux reset or
other loss of route continuity, before returning control to the consumer.
The next access must select again. A failed selection invalidates the
previous route. A completed selector can remain cached if the remaining
grant is too small to start the target. The IDF adapter reports
`I2C_NOT_STARTED` for a write blocked by routing, retirement or insufficient
time before the sensor SDK call. Count any selector attempt in `muxWrites`
and leave `dataWrites` unchanged. A failed addressed target transfer
retires the bus and its route. If the sensor itself lost power or exclusive
ownership, also [invalidate its evidence](owner-operations.md#slot-and-result-lifetime).

The owner skips TMP117 jobs until their `nextPollAtMs` tick and offers the
turn to the other device. A turn issues at most one sensor callback and
releases the bus during conversions. Cancellation leaves an applied mux mask
or volatile sensor write in hardware.

Results carry per-device status, possible writes, temperature, observation
time and fresh-conversion evidence. Separate one-shots have separate sampling
windows. SDK bus clear can affect all reachable devices. Except for
[indeterminate ARA](#optional-bus-frames), a failed or late physical
call retires the shared transport for that boot and keeps its private
buffers alive. Hard elapsed-time and controller-idle guarantees after a fault
remain open. If the controller detects a busy bus on the first transaction,
ESP-IDF 5.5.5 can issue clear pulses before applying the first handle's
100 kHz timing. The frequency and electrical margins of those pulses still
need a board trace. [Portable consumer](../examples/shared_bus/Consumer.h),
[verification record](https://github.com/janhavelka/TMP11x/blob/ba20399fd9248d1f8575fa597333ddde7b90d630/docs/reports/prompt_36.md).

For a board-free check, the [two-channel owner](../test/consumer/shared_owner.cpp)
uses the same shared-bus bindings with a simulated clock. It exercises
one-step service, route loss, explicit recovery and a failed receive.
Follow [the installation checks](testing.md#protected-consumers) to run it
against a relocated library. The board decides when or whether to resume
after a fault. See [firmware owner decisions](owner-operations.md#firmware-owner-decisions).

## Fixture evidence

Identify the board revision, installed part, controller pins, route, wiring
and supply in the fixture record. The application initializes the bus.

The [read-only session](reports/prompt_40.md#physical-session-2026-12-05)
identified the COM3 fixture as an owner-confirmed TMP117AIDRVR at `0x4B`
on ESP32-S3. [Arduino](hil/2026-12-08-likal-coils-u2-com3/README.md)
and [native ESP-IDF](hil/2026-12-09-likal-coils-u2-com3/README.md)
campaigns exercised read-only and volatile operations at 100 and 400 kHz.

| ESP32-S3 fixture | Long runs | Limits |
| --- | --- | --- |
| [COM3](hil/2026-12-10-likal-coils-u2-com3/README.md) | 28,800 READY samples and 28,800 managed one-shots | All 20 averaging verdicts were inconclusive. Only the last iteration retains detail identifying AVG 1. |
| [COM18](hil/2026-12-10-likal-coils-com18/README.md) | 28,800 READY samples and a 28,800-sample watch | Compatible ID, exact part unconfirmed. Averaging timing was inconclusive in iteration 7. |

Both units restored the baseline in each endurance iteration. A separate
[interrupted COM18 run](hil/2026-12-10-likal-coils-com18/README.md#reset-command-defect)
still requires live restoration verification.

On COM3, both stacks passed [warm adoption and pointer-free TEMP
receive](hil/2026-12-22-likal-coils-u2-com3/README.md#results).
The [addressed reset trials](hil/2026-12-22-likal-coils-u2-com3/stress.md#addressed-resets)
verified comparator mismatch detection, recovery and restoration at both
rates. These runs predate the [stricter runner checks](testing.md#stage-41-volatile-campaigns-and-finite-soaks).
Their summaries lack the full reset reply and adjacent counters needed
to repeat those checks. Only Arduino at 400 kHz exercised `reset-unverified`. That trial
confirmed acknowledgement. A separate read-only check after controller
restart matched the original live settings. Neither result establishes
the stored defaults or the time needed to reload them.

After an [initial cadence failure](hil/2026-12-22-likal-coils-u2-com3/stress.md#first-long-watch),
the independent [12-hour watch](hil/2026-12-23-likal-coils-u2-com3/README.md)
returned 432,001 successful TEMP reads on Arduino at 400 kHz. A TEMP
watch can repeat the last conversion.

The [December 21 captures](hil/2026-12-21-likal-coils-u2-com3/README.md)
and [COM3 v2 trials](hil/2026-12-22-likal-coils-u2-com3/README.md)
exercised the firmware trace. Their timing results remain inconclusive.
On the [December 23 timing builds](hil/2026-12-23-likal-coils-u2-com3/timing.md)
both stacks at 100 and 400 kHz passed the 5 ms diagnostic sweep on both
tested profiles. All 18 empty fits had enough usable READY brackets.
Sixteen exceeded the allowed missing-block count and two had incompatible
period constraints under the model. For regular use, schedule a bounded
fresh read using the readiness hint.

The [unperformed COM3 cases](hil/2026-12-22-likal-coils-u2-com3/stress.md#unperformed-cases)
include trigger-only operation, witnessed power-on image capture,
EEPROM programming, scratch writes and bus-wide operations. The
continuous baseline supplied no independent shutdown witness, and an
MCU restart left the sensor powered. The other five BOM selections,
physical ALERT level, P4 hardware, hard adapter time bounds and
controller quiescence after faults remain unqualified.

For a board accuracy claim, identify the exact ordering code and package,
pad attachment, supply, averaging and cadence from the tables above. Record
the reference instrument and its uncertainty, the sensor and reference
locations, equilibrium time, airflow and nearby power dissipation. Retain
the simultaneous reference readings and raw sensor words with the fixture
identity. A chip-grade error limit or traceability word alone cannot
establish the assembled board's measurement uncertainty.
