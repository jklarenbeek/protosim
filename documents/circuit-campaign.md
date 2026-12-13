# Protosim circuit campaign

## Router

Start at Protosim 1.0.14. Take the first ready order, test the changed
modules and their disabled builds, then record evidence here. Keep the
editor a separate executable. The MCU and electrical state share the
worker's cycle clock. The same document and firmware must work headless.
Do not require a board. Distinguish Linux, Wine and native Windows or macOS.

| Order | Depends on | Acceptance gate | Status |
| --- | --- | --- | --- |
| CS01 | — | Round-trip a versioned UTF-8 schematic and reject invalid documents. | Verified |
| CS02 | CS01 | Bind pins and ADC to the MCU cycle clock, including reset and warp. | Verified |
| CS03 | CS02 | Test driven, floating, pulled and conflicting digital nets. | Verified |
| CS04 | CS03 | Reproduce closed-loop AVR feedback and RP2 PWM filtering. | Verified |
| CS05 | CS04 | Launch the same simulation from a separate Clay and SDL3 application. | Pending |
| CS06 | CS05 | Edit, wire, save and reopen the same JSON. | Pending |
| CS07 | CS06 | Inspect voltage and logic traces by simulation time. | Pending |
| CS08 | CS07 | Test optional UART, SPI and I²C devices with firmware. | Pending |
| CS09 | CS08 | Exercise headless regression tests, timing and build profiles. | Pending |
| CS10 | CS09 | Verify native Windows, Linux and macOS builds. | Pending |
| CS11 | CS10 | Future SPICE adapter, subject to a separate decision. | Deferred |

## CS01 · JSON document

Use `make CIRCUIT=1`, then `python3 tests/test_circuit.py`. The two
document tests passed on Linux, including same-path rewrites, UTF-8,
unknown versions, duplicate keys and preservation of the prior output on
failure. `node tests/test_circuit_schema.mjs` passed against the pinned
JarenJS checkout. It checks the example, a generated form field and valid
and invalid edits at `/components/C1/value`. Run after `npm ci`.

## CS02–CS04 · Worker

The [guide](circuits.md) lists the reproduction commands. All six
`python3 -B tests/test_circuit.py` tests passed on Linux. Identical normal
and warp samples covered 47, 100 and 220 nF on the ATmega328P, plus 24
GP10 transitions on each RP2 target. Reset at 6 ms resumed oscillation.
Switch, pull, floating input, conflict and overwrite controls passed.
The 1 kΩ divider produced 2.5 V and a 1 H inductor discharged the tap
to within 40 mV of 5/e V after 1 ms. The two PWM and sleep regression
pairs and the AVR alias suite passed. Changing from AVR-only to digital
only to both backends without cleaning kept the disabled models out.
