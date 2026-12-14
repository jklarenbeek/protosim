# Simulating circuits

Use **protosim-circuit** to connect virtual parts to AVR or RP2 firmware.
The desktop editor and the [headless worker](#run-the-feedback-oscillator)
share a circuit file and an MCU clock. No board is required.

- [Open Workbench in your browser](https://jklarenbeek.github.io/protosim/play.html?lesson=marquee&mode=workbench) or [compare the two views](circuit-lessons.md#learn-and-workbench).
- [Edit circuits with JavaScript, JarenJS Flow or MCP](circuit-api.md).
- [Build the desktop editor](#desktop-circuit-editor) on Linux, macOS or [Windows](../WINDOWS.md#optional-circuit-editor).
- [Browse all 106 lessons](circuit-lessons.md) or start with [21 touch and robotics labs](circuit-labs.md).
- [Find a component or datasheet](circuit-components.md), [read the scope](#see-current-and-voltage) or [connect the serial terminal](#talk-to-firmware).
- [Read the circuit JSON reference](#circuit-json-01) or [check test results and host coverage](circuit-campaign.md).

## Open your first circuit

[Watch the eight-second recording](https://jklarenbeek.github.io/protosim/assets/circuit-marquee.mp4)
of a simulated Uno reading four colors from an SD card and lighting 144 RGBW LEDs.
After [building the editor](#desktop-circuit-editor), run these commands
from the repository root with the AVR toolchain and Python 3 installed.

```sh
make -C examples marquee
python3 scripts/circuit-examples.py --example marquee --open
```

On Windows use `mingw32-make` and `python`. Click the last LED to inspect
its white channel. Press F2 to read the palette, then F2 again to return
to the scope. [Change the palette](circuit-components.md#sd-cards-and-rgbw-strips)
or try the [mapping car](circuit-labs.md#start-with-the-missing-step).

![Night train running in protosim-circuit with the last LED selected](circuit-marquee.png)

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
only, or combine `CIRCUIT=1 ANALOG=0` for digital simulation. Use
`PIXELS=0` to omit the timed pixel decoders and `BUS=0` to omit controller
devices including the OLED and TMP102. Use `SD=0` to omit the virtual
SDHC card while retaining other bus devices. A disabled
component model fails at attachment. Loading or saving a valid document
does not require the component model to be enabled.

## Test controller devices

The [peripheral example](../examples/circuits/bus.circuit.json) uses the
optional `devices` object. Set up to eight named devices in JSON. The
editor preserves them when saving. The worker attaches them to emulated
controllers, so these tests exercise firmware transactions without modelling
the electrical waveform on each wire. Use `BUS=0` to omit the adapters.

| Kind | Configuration and behaviour |
| --- | --- |
| uart-echo | Hardware UART `port` 0. Return one queued byte per simulation update when RX is ready. Overflow of the 64-byte queue stops the run. |
| sd-spi | FAT32 SDHC on one SPI `port`, with active-low `cs` pin, optional `inserted`, `readOnly` and UTF-8 `text`. |
| spi-loopback | One peer per `port`. Return the transmitted byte XORed with `xor` (0 by default). |
| ssd1306 | One 128 × 64 OLED. Set `port` and 7-bit `address` 60 or 61. |
| tmp102 | Set `port`, `address` 72 through 75 and `temperature` from −40 through 125 °C. |
| i2c-memory | Choose a `port` and 7-bit `address` from 8 through 119. Supply up to 256 `initial` bytes. A write starts with a register index. Reads and subsequent writes advance the index, wrapping at 256. |

Use port 0 or 1 where supported. The memory starts at zero outside the
initial bytes and survives an MCU reset within one run. Start a new run to
reload it. Keep UART input replay disabled when testing the echo device.

```sh
avr-gcc -mmcu=atmega328p -Os examples/circuits/bus.c -o build/circuit/bus.elf
bin/protosim build/circuit/bus.elf --circuit examples/circuits/bus.circuit.json --run-ms 10 --warp --exit-on-uart USI
```

For either Pico, substitute the corresponding `bus_probe.elf` built by
`examples/rp2/build.sh`. The probe sends U, waits for its echo, checks the
SPI reply, sends S, then reads, updates and rereads the I²C memory before
sending I. The simulator exits successfully only if it sees all three bytes.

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
| lamp | Resistive load between `a` and `b`, `value` in ohms. The glow follows the magnitude of the voltage drop. |
| clock | Square wave driving `a`, `value` in Hz. Use at least two ticks per period and preferably twenty or more. |
| tx-bit | Drive `a` from bit `value` (0–7) of the last byte sent on UART0. The virtual latch starts at zero. |
| switch | `value` 1 shorts `a` to `b`, 0 opens the switch. |
| schmitt | Normally open contacts `a` and `b`. A ground-referenced `control` at or above `value` (default 2.4 V) closes a 5 Ω path. At or below half that voltage it opens. The switch retains its state between thresholds. |
| source | Fix `a` at `value` volts between ground and the supply. |
| pullup, pulldown | Weak logic drive, modelled as 50 kΩ in passive networks. |
| diode, schottky, zener | Anode `a`, cathode `b`. Optional `value` is the forward knee or Zener voltage in V. |
| npn, pnp | Collector `a`, emitter `b`, base `control`. Optional `value` is forward current gain. |
| nmos, pmos | Drain `a`, source `b`, gate `control`. Optional `value` is threshold magnitude in V. |
| ntc | 100 kΩ at 25 °C between `a` and `b`. Set `value` in °C. |
| rgb, rgbw | Common `a` with `red`, `green`, `blue` and for RGBW, `white`. Use `anode: true` for common anode. Each die has a series resistor of `value` Ω, default 220. |
| ws2812b, sk6812-rgbw | Data net `a`. Set `value` to the first zero-based index and `count` to the number of LEDs. SK6812 accepts `order` as `rgbw` or `grbw` and `timing` as `strict` or `neopixel`. |
| resistor, capacitor, inductor | Between `a` and `b`. Positive `value` in Ω, F or H. |

The [autonomous robots](circuit-labs.md#eight-robots-with-no-firmware-in-the-control-loop)
use the Schmitt switch. The worker samples all controls together once per
simulation tick. A chain advances at most one stage per tick, independent
of component order. The model requires `ANALOG=1`.

Use `vcc` in volts, 3.3 for RP2. Select direction explicitly. Avoid other
CLI stimuli on the same pins or channels. Floating digital nodes appear as
JSON null and sample as zero. Conflicting ideal drivers stop the run.
The nodal solver uses backward Euler, a 1 TΩ leakage path on free passive
nodes and a finite capacitor conductance at a zero-time edge. Start with
`tickUs` much smaller than the shortest time constant and halve it to
check convergence. The default is 10 µs. A net change takes effect after
a backend step. Set `traceEdges` to false to sample the scope only on ticks
while still decoding pin transitions between them. Output-enable changes without an edge may take a tick.
Short pulses inside one step can be missed. Reset re-arms the sample timer
and preserves external capacitor and inductor state. This is an idealised
model without pad current limits. Semiconductor circuits use bounded
nonlinear iterations with simplified static characteristics. Check the
model assumptions before drawing conclusions about physical hardware.

## Exchange with other tools

Keep firmware paths and executable commands outside the schematic. Use
`extensions` on a component or document for namespaced application data.
It is preserved as JSON values and never executed. Use JSON Pointers
against the stable component IDs. Device entries also allow `extensions`.
For example, a host can attach annotations without changing the model.

```json
{
  "extensions": {
    "example.integration": { "revision": 1, "label": "回路", "target": "/components/C1/value" }
  }
}
```

The [JarenJS example](../examples/circuits/jarenjs.mjs) uses Forms to
change the capacitance, Flow to invoke a caller-supplied task and Contract
to validate the circuit at both ends. The [test](../tests/test_circuit_schema.mjs)
provides a task that calls the real worker and reads the saved file back.
Run it from a checkout with the worker built.

```sh
git submodule update --init libraries/jarenjs
npm ci --ignore-scripts
node tests/test_circuit_schema.mjs bin/protosim
```

Schema validation checks the document shape. Keep `--circuit-check` in the
task to catch invalid electrical references, then run with the intended
firmware to check pin and controller support. A future TangleAI caller
could propose a value change through this same interface. The example runs
locally and needs no external service. JavaScript is optional on the host
and never runs in the simulator.

The default worker trace is newline-delimited JSON. The first line contains `$trace`
version `0.1`, clock frequency `hz` and an ordered array `nets`.
Subsequent lines are arrays with the cycle count followed by one voltage
per net in header order. Divide the cycle count by `hz` for seconds.
Multiple records can share a timestamp. Simulation time includes resets.

## Desktop circuit editor

![The feedback oscillator running in the desktop editor](circuit-editor.png)

Install SDL3 (3.2 or newer), Cairo and pkg-config with development headers.
`make GUI=1` builds the separate `protosim-circuit` executable beside the
worker and fetches the pinned [Clay header](https://github.com/nicbarker/clay/tree/v0.14).
Clay lays out the panes. SDL3 creates windows and the child process. Cairo
renders the schematic and scope. No graphical dependencies are needed for
`make CIRCUIT=1`. Override `GUI_CFLAGS` and `GUI_LIBS` to use a local SDK.
The Linux release packages include the headless worker and the schema.
Build the desktop executable from source. On Windows follow the
[MSYS2 instructions](../WINDOWS.md#optional-circuit-editor).
On Linux with only the SDL3 runtime installed, place compatible SDL3
headers in `build/circuit/SDL3/` so `SDL.h` is directly inside it.
If pkg-config cannot find SDL3, Make will use those headers and link
`libSDL3.so.0`. Cairo development files are still required.

On macOS the native test builds the pinned simavr with Homebrew's libelf.
From the repository root, with the simavr and Bramble submodules checked
out, prepare the build in the same terminal as follows.

```sh
brew install libelf cairo sdl3 pkgconf
export CPATH="$(brew --prefix libelf)/include:$(brew --prefix libelf)/include/libelf${CPATH:+:$CPATH}"
export LIBRARY_PATH="$(brew --prefix libelf)/lib${LIBRARY_PATH:+:$LIBRARY_PATH}"
make -C libraries/simavr/simavr -j4 HOMEBREW_PREFIX= C_LIBELF=-DHAVE_LIBELF=1 LD_LIBELF=-lelf
```

With the oscillator JSON and firmware from the first example, run

```sh
make -j4 GUI=1
bin/protosim-circuit build/oscillator.json build/circuit/feedback.elf --ms 32
bin/protosim-circuit build/new.json --new
```

Open an existing document without firmware to edit it. Provide firmware as
the second argument to simulate. Use `--worker PATH` to select a different
worker, or `-m` and `-f` for AVR chip and frequency. The editor uses the lesson duration or 16 ms if no lesson is present.
Choose a longer time window to operate switches. Run restarts the simulation.
Space pauses and resumes between batches. After completion, an eight-second
replay loops over the retained samples. Press Space to freeze or resume.
Use + and − to change playback speed. Run starts a fresh simulation.

- Click a component type, then click the canvas. Drag parts to reposition.
  Right-drag pans, the wheel zooms and Home restores the initial view.
- Click **Parts 1/2** to switch palettes or scroll over it. The second page
  includes transistors, diodes, LEDs, sensors, the OLED, the SD card and
  the Schmitt switch.
  Click an I²C device on the canvas to edit its address, port or temperature.
  Select **SDHC** to choose the SPI controller and chip select, remove
  the card, protect it against writes or edit the initial file. Click an
  individual LED on a strip to inspect its channels. Try the
  [SD and RGBW lessons](circuit-components.md#sd-cards-and-rgbw-strips).
- Click a terminal, then the destination terminal to assign the first net
  name to the second terminal. Change the name in the inspector to disconnect.
  The editor draws orthogonal connections. Only matching names connect.
  Wire crossings do not join nets. Move parts to clear overlapping wires.
- Click a field, enter the replacement in SI units and press Return. Esc
  cancels. Set pin names explicitly for the intended chip. A switch toggles
  on click in the inspector. It can change during a run. Other electrical
  edits restart a recorded run and reset simulated time.
- Click either probe to cycle nets. Click Oscilloscope to show the logic
  analyser at half the supply. Click the plot to freeze the cursor and move it to read
  the nearest preceding sample. The display retains 16,384 samples.
- Delete removes a part. Ctrl+Z undoes up to 16 edits. Ctrl+S writes the
  open file via a sibling temporary file. On macOS, Command also works.
  Close twice to discard unsaved changes.

For offline comparisons, add `--snapshot NEW.png --trace NEW.jsonl` to
the desktop command. Both paths must be new. The trace covers the entire
run even if the scope has wrapped. On hosts without a display set the
environment variable `SDL_VIDEODRIVER=dummy` first.

## See current and voltage

Green is positive, red negative and slate grey near ground. A pale
line indicates an undriven node. The scale follows the board voltage.
Amber arrows follow conventional current. Press E to reverse the visual
convention to electron motion. V hides the arrows. The measured sign always
uses terminal A to B, or into the part at A for a single-ended component.
A pin sourcing a load therefore has negative current. Marker speed grows
logarithmically with absolute current and is capped to avoid apparent
reversals. Below 1 nA no arrow is drawn. Use the inspector for quantitative current. No markers cross the dielectric of a capacitor.
Use `--no-flow` to start without markers and `--frame 0.25` with
`--snapshot` for the first quarter of the captured time span.

The desktop's new trace export and the worker's `--circuit-flow` switch use
`$trace` version `0.2`. Each sample starts with the cycle and net voltages
as before. Signed currents in amperes follow, in the order of component
IDs in the header's `amps` array. The solver uses branch equations, then
current conservation at each junction. An indeterminate split between
ideal drivers is JSON null. Separate `{"$tx":[cycle,byte]}` records preserve
the exact UART0 bytes. Addressable LEDs, SD cards and the OLED emit
[time-stamped updates](circuit-components.md#reading-traces).
A TX bit indicator is a decoded byte monitor. It
does not reproduce start, stop and data transitions on the physical pin.

## Talk to firmware

![A simulated Mega sends one temperature to two subscribers](circuit-terminal.png)

Press F2 to swap the schematic and the 80 by 24 terminal. A normal run
shows recorded UART0 output. **Connect** (F3 in the terminal) restarts
the firmware without the lesson's canned input or a time limit. Press
F2 again to follow the live circuit. F3 disconnects in terminal view.
Use Enter for CR, Shift+Enter for LF, the arrow keys to navigate, and
Ctrl+Shift+V to paste up to 2 KiB. Only transmitted firmware bytes are
displayed. A program that does not echo will not display keystrokes.

```sh
make -C examples
bin/protosim-circuit examples/uart_echo/uart_echo.circuit.json examples/uart_echo/uart_echo.elf --live
```

With the AVR echo firmware, press a key to get Ready, then type a word.
`--terminal` shows the recorded display instead. The built-in terminal
implements UTF-8, cursor motion, erasing, scrolling regions and 16 ANSI
colors. It ignores control strings such as OSC. It has no network client,
terminal subprocess or file transfer support. Use `--uart0-out` on the
worker for a complete raw transcript. Hardware and two-pin serial both
use the simulator's receive pacing. The two-pin port is half duplex.

## Lesson controls

An optional `lesson` object records the target, run length in milliseconds
(`ms`), a question and an observation. For AVR, set `hz` as well. In the
desktop, explicit `-m`, `-f` and `--ms` override the defaults. With
`soft: true`, the simulator receives on PB0 and sends on PB1. Set
`baud` for the port. The default is 9600.

If `send` is present the editor starts the worker with `--circuit-replay`.
This reads up to 512 UTF-8 bytes directly from the document, preserving
CR, LF and Unicode even on hosts with a different command-line encoding.
`sendAfterMs` optionally leaves startup time for half-duplex replies. The
first byte is scheduled one frame after that time. The delay must be
shorter than the lesson. Explicit UART input, replay and live input are
mutually exclusive. For raw data containing NUL, use `--uart0-in-file`.

When invoking the worker directly, supply board, time and soft UART flags
as usual. The [lesson runner](../scripts/circuit-examples.py) does this for you.
Replay changes only the UART input. No document can start a program.

## Local worker protocol

The editor passes the firmware path as a process argument and sends one
compact JSON document on stdin with `--circuit - --circuit-trace - --circuit-flow`.
Only stdout lines starting with `@` belong to this protocol. Remove the
prefix to read a trace header or sample. After 128 samples the worker
sends `{"$sync":"0.1"}` and waits for one newline-terminated reply.
An empty object continues. `{"switch":"SW1","value":true}` closes SW1
for the next batch. Send false to open it. Stalling at a barrier leaves
the MCU clock still. No network service runs and the desktop never sends
per-instruction events. Saved circuit files are independent of this
transport. In `--circuit-console` mode the sync object also reports the
remaining input queue space in `room`. Send `{"rx":[65,13]}` to enqueue
two bytes. Limit each reply to 48 bytes and never exceed the advertised
space. One reply can carry either a switch change or bytes.
A future alternative solver can use the same named nets and
cycle boundaries.
