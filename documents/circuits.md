# Simulating circuits

Build the optional circuit worker to load a schematic alongside a firmware
image. Each simulation owns an MCU clock and a circuit. No board is needed.
The [campaign](circuit-campaign.md) tracks availability by module and host.

## Run the feedback oscillator

Follow the [build guide](../README.md) to prepare simavr. These commands
run from the repository root. The first circuit build fetches the two
[yyjson](https://github.com/ibireme/yyjson/tree/0.12.0) source files into
`build/circuit` and checks their SHA-256 digests. For offline use, populate
that directory in advance with `python3 scripts/circuit-deps.py yyjson.c yyjson.h`.

```sh
make -j4 CIRCUIT=1
avr-gcc -mmcu=atmega328p -Os examples/circuits/feedback.c -o build/circuit/feedback.elf
bin/protosim --circuit-check examples/circuits/feedback.circuit.json --save build/oscillator.json
bin/protosim build/circuit/feedback.elf --circuit build/oscillator.json --run-ms 16 --warp --pin-log B1 --circuit-trace build/scope.jsonl
```

Choose a fresh trace path for each run. Circuit runs use headless UART.
In this [example](../examples/circuits/feedback.circuit.json), the
[firmware](../examples/circuits/feedback.c) controls PB1 from ADC0.
Change C1 from 100 nF to 220 nF by setting `/components/C1/value` to
`2.2e-7`. The output should switch more slowly. For Pico and Pico 2, use
the [pwm_probe image](../examples/rp2/pwm_probe/pwm_probe.c) with
[pwm.circuit.json](../examples/circuits/pwm.circuit.json) for 12 ms.

Plain `make` omits the circuit loader and solver. Add `BRAMBLE=0` for AVR
only, or combine `CIRCUIT=1 ANALOG=0` for digital simulation. A disabled
component model fails at attachment. Loading or saving a valid document
does not require the component model to be enabled.

## Circuit JSON 0.1

```json
{
  "$circuit": "0.1",
  "vcc": 5,
  "tickUs": 10,
  "components": {
    "D2": { "kind": "input", "pin": "D2", "a": "key" },
    "R1": { "kind": "pullup", "a": "key" },
    "S1": { "kind": "switch", "a": "key", "b": "GND", "value": 0 }
  }
}
```

The [JSON Schema](../schemas/protosim-circuit.schema.json) describes the
document shape. Equal terminal names connect. `VCC` and `GND` are fixed
rails. Coordinates `x` and `y` only affect layout. IDs and net names
use 1–31 ASCII letters, digits, hyphens or underscores. Use UTF-8 for
`title` and labels in `extensions`. Documents allow 96 components, 64
nets including rails, 1 MiB, 32 levels and 1024 keys per object. Avoid
embedded NUL and duplicate keys. The compiler checks electrical references,
distinct terminals and unique MCU bindings. The worker checks the target.

| Kind | Connection and units |
| --- | --- |
| output | MCU `pin` drives `a` while enabled. |
| input | MCU `pin` reads `a` at a threshold of half the supply. |
| drain | MCU `pin` drives low or releases `a` and reads the resulting level. |
| adc | Numbered `channel` reads `a` in rounded millivolts clamped to the rails. |
| led | High-impedance logic indicator on `a`. |
| switch | `value` 1 shorts `a` to `b`, 0 opens the switch. |
| source | Fix `a` at `value` volts between ground and the supply. |
| pullup, pulldown | Weak logic drive, modelled as 50 kΩ in passive networks. |
| resistor, capacitor, inductor | Between `a` and `b`. Positive `value` in Ω, F or H. |

Use `vcc` in volts, 3.3 for RP2. Select direction explicitly. Avoid other
CLI stimuli on the same pins or channels. Floating digital nodes appear as
JSON null and sample as zero. Conflicting ideal drivers stop the run.
The linear solver uses backward Euler, a 1 TΩ leakage path on free passive
nodes and a finite capacitor conductance at a zero-time edge. Start with
`tickUs` much smaller than the shortest time constant and halve it to
check convergence. The default is 10 µs. A net change takes effect after
a backend step. Output-enable changes without an edge may take a tick.
Short pulses inside one step can be missed. Reset re-arms the sample timer
and preserves external capacitor and inductor state. This is an idealised
model without pad current limits, nonlinear semiconductor models or SPICE.

## Exchange with other tools

Keep firmware paths and executable commands outside the schematic. Use
`extensions` on a component or document for namespaced application data.
It is preserved as JSON values and never executed. Use JSON Pointers
against the stable component IDs. The [JarenJS test](../tests/test_circuit_schema.mjs)
builds form controls, edits a value and compiles the schema. Future Flow,
Contract or TangleAI callers can exchange the same documents without
a JavaScript runtime in the simulator.

The trace is newline-delimited JSON. The first line contains `$trace`
version `0.1`, clock frequency `hz` and an ordered array `nets`.
Subsequent lines are arrays with the cycle count followed by one voltage
per net in header order. Divide the cycle count by `hz` for seconds.
Multiple records can share a timestamp. Simulation time includes resets.
