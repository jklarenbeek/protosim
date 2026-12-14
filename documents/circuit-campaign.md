# Protosim circuit campaign

## Router

Start at Protosim 1.0.14. Take the first ready order, test the changed
modules and their disabled builds, then record evidence here. Keep the
editor a separate executable. The MCU and electrical state share the
worker's cycle clock. The same document and firmware must work headless.
Do not require a board. Distinguish Linux, Wine and native Windows or macOS.

CS01–CS10 and CS12–CS49 passed their software checks. CS11 remains
a separate solver decision and is independent of these work orders.
Physical board measurements stay in the
[board verification campaign](../libraries/protoduino/docs/board-verification.md).

| Order | Depends on | Acceptance gate | Status |
| --- | --- | --- | --- |
| CS01 | — | Round-trip a versioned UTF-8 schematic and reject invalid documents. | Verified |
| CS02 | CS01 | Bind pins and ADC to the MCU cycle clock, including reset and warp. | Verified |
| CS03 | CS02 | Test driven, floating, pulled and conflicting digital nets. | Verified |
| CS04 | CS03 | Reproduce closed-loop AVR feedback and RP2 PWM filtering. | Verified |
| CS05 | CS04 | Launch the same simulation from a separate Clay and SDL3 application. | Verified |
| CS06 | CS05 | Edit, wire, save and reopen the same JSON. | Verified |
| CS07 | CS06 | Inspect voltage and logic traces by simulation time. | Verified |
| CS08 | CS07 | Test optional UART, SPI and I²C devices with firmware. | Verified |
| CS09 | CS08 | Exercise headless regression tests, timing and build profiles. | Verified on Linux |
| CS10 | CS09 | Verify native Windows, Linux and macOS builds. | Verified |
| CS11 | CS10 | Future SPICE adapter, subject to a separate decision. | Deferred |
| CS12 | CS10 | Measure signed branch currents and UART events. Preserve the voltage trace format. | Verified |
| CS13 | CS12 | Replay voltage and current with a scrubber and an interactive serial terminal. | Verified |
| CS14 | CS13 | Provide a matching interactive circuit for each example in both repositories. | Verified on Linux |
| CS15 | CS14 | Compile and run the examples, verify trace physics, document host checks and publish. | Verified on Linux |

## Component expansion

| Order | Depends on | Acceptance gate | Status |
| --- | --- | --- | --- |
| CS16 | CS15 | Check forward and reverse conduction, gain, saturation, gate polarity, temperature and branch balance. | Verified |
| CS17 | CS16 | Verify independent LED dies and decode timed RGB and RGBW GPIO transmissions. | Verified |
| CS18 | CS17 | Run firmware against an I²C temperature sensor and OLED on AVR and RP2. | Verified |
| CS19 | CS18 | Wire components in the editor, replay pixels, verify lean builds and publish the component guide. | Verified |

## Storage and strip campaign

| Order | Depends on | Acceptance gate | Status |
| --- | --- | --- | --- |
| CS20 | CS19 | Read and write a virtual SPI SDHC card on AVR and RP2. Check chip select, CRC, removal, write protection and FAT32. | Verified |
| CS21 | CS17, CS20 | Read a palette from the card and decode complete 144-pixel RGBW frames. Preserve single-probe behavior. | Verified |
| CS22 | CS20, CS21 | Inspect and edit both models, replay, check module switches, verify hosts and publish. | Verified |

## Robot and sensing campaign

Use the [lab guide](circuit-labs.md) to run each example. Keep the
existing JSON version, allow headless replay and make each experiment
independently buildable. MCU programs run on the simulated ATmega328P.
Physical tests remain separate. These orders depend on CS22, independently
of the optional solver in CS11.

| Order | Depends on | Acceptance gate | Status |
| --- | --- | --- | --- |
| CS23 | CS22 | Add a hysteretic switch. Test the five BEAM families, Appetizer, reversing ant and solar pet with a passive meter. | Verified |
| CS24 | CS23 | Measure swept resonance, differential proximity and chords on twelve foil pads. | Verified |
| CS25 | CS24 | Exercise serial files and scripts, measure three GPIO paths and reverse coil current. | Verified |
| CS26 | CS25 | Match scans against a growing map, navigate and compare two balance controllers under disturbance and limited torque. | Verified |
| CS27 | CS26 | Compare temperature gradient, pressure and load in a Knudsen pump model. | Verified |
| CS28 | CS27 | Train a network, decode seven segments and steer a light-avoiding robot. | Verified |
| CS29 | CS23–CS28 | Verify signal changes, memory limits, module switches and cross-host replay, then publish. | Verified |

## Circuit guide and homepage

| Order | Depends on | Acceptance gate | Status |
| --- | --- | --- | --- |
| CS30 | CS29 | Showcase editor recordings on the home page. Link the guide from the main menu and library. Verify search, playback, mobile access and static links. | Verified |
| CS30a | CS30 | Upgrade a warm mobile cache and keep the preview in the first screen. | Verified |
| CS31 | CS30a | Run the existing simulator in an isolated Web Worker with optional board and device modules. | Verified |
| CS32 | CS31 | Package the pinned examples and compare their traces and serial bytes with Linux. | Verified |
| CS33 | CS32 | Play every lesson from Pages, vary inputs, measure results and replay. | Verified |
| CS34 | CS33 | Place, move, wire and edit components in the browser. | Verified |
| CS35 | CS34 | Drive the serial terminal and inspect analog and digital signals by cycle. | Verified |
| CS36 | CS35 | Render display, storage and pixel events at the playhead. | Verified |
| CS37 | CS36 | Round-trip circuit files, save locally and share a link. | Verified |
| CS38 | CS37 | Offer optional local firmware compilation in the browser. | Verified |
| CS39 | CS38 | Share component and peripheral definitions, defaults and pin allocation. Preserve explicit values. | Verified |
| CS40 | CS39 | Isolate transactions and bounded undo and redo from platform services. | Verified |
| CS41 | CS40 | Validate versioned editor commands in C and expose them to Learn. | Verified |
| CS42 | CS41 | Share UTF-8 terminal, measurement and cycle cursor rules. | Verified |
| CS43 | CS42 | Separate trace playback, file I/O and worker transport from window events. | Verified |
| CS44 | CS43 | Build Clay, SDL3 and Cairo with a reproducible WebAssembly profile. | Verified |
| CS45 | CS44 | Run real firmware and stream trace and peripheral events into the browser Workbench. | Verified |
| CS46 | CS45 | Exercise scoped keyboard, pointer, touch, wheel, paste and text input. | Verified |
| CS47 | CS46 | Switch Learn and Workbench without losing edits or history. Keep downloads lazy. | Verified |
| CS48 | CS47 | Compare edit sequences, output and browser resource use across hosts. | Verified |
| CS49 | CS48 | Publish a bounded API, schema, Flow adapter and tool examples for agents. | Verified |

## CS01 · JSON document

Use `make CIRCUIT=1`, then `python3 tests/test_circuit.py`. The two
document tests passed on Linux, including same-path rewrites, UTF-8,
unknown versions, duplicate keys and preservation of the prior output on
failure. `node tests/test_circuit_schema.mjs` passed against the pinned
JarenJS checkout. It checks the example, a generated form field and valid
and invalid edits at `/components/C1/value`. Run after `npm ci`.
With the optional worker argument,
`node tests/test_circuit_schema.mjs bin/protosim` also ran the
[JarenJS exchange](../examples/circuits/jarenjs.mjs) against the native
file writer. The 220 nF edit and UTF-8 annotation survived, the original
100 nF document stayed unchanged, and Contract rejected a negative value
before the task ran and an invalid result after it ran. The release
workflow repeats this with the pinned JarenJS checkout.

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

## CS05–CS07 · Desktop

The SDL dummy driver and X11 under Xvfb passed the native editor test
with Clay 0.14, SDL 3.2 headers, the SDL 3.4.20 runtime and Cairo.
The test places, wires and moves a component, refuses an invalid edit,
deletes, undoes, saves, reopens and toggles a live switch with a pause
at sample 128. It checks the resulting level at sample 129. The captured
16 ms traces matched the headless outputs byte for byte for ATmega328P
(41,310 bytes), RP2040 (48,324) and RP2350 (48,479). The test compares
like builds, without assuming that text sizes are portable. Run
`SDL_VIDEODRIVER=dummy make GUI=1 test-circuit-gui` after compiling the AVR
example and both Pico examples and the AVR UART echo firmware. Native platform results belong to CS10.
An X11 run with `--ms 220` also matched all 22,296 samples and the header
byte for byte after the 16,384-sample display buffer wrapped.

## CS08 · Controller devices

The same JSON document and separate AVR and Pico SDK probes returned
`USI` on ATmega328P, RP2040 and RP2350 in normal and warp mode. Removing
the UART or SPI peer left only `U`. Removing the I²C memory left `US`.
The tests also check a missing hardware port, duplicate addresses,
invalid bytes, save and reload. See the [device guide](circuits.md).
With the AVR probe and `--run-ms 10 --reset-at 5:pin` the UART captured
`USIUS`. On the second boot the probe saw the value written by the first
boot instead of its initial memory byte. This check is AVR-specific.

## CS09 · Regression and performance

Run `python3 -B tests/test_circuit.py` and `python3 tests/bench_circuit.py`
with both backends and the compiled examples. All seven tests passed.
The benchmark rotates three modes after warmup. These are median wall
milliseconds including process startup on a Linux Ryzen 9 5900HX for
nine runs of 100 ms in warp mode. The same firmware runs in each column.
The bare AVR has no feedback, so its instruction sequence can differ.

| Target | Bare firmware | Circuit | Circuit with JSONL trace |
| --- | ---: | ---: | ---: |
| ATmega328P | 25.30 | 26.35 | 29.96 |
| RP2040 | 16.45 | 19.28 | 21.19 |
| RP2350 | 19.04 | 20.67 | 24.19 |

The worker reuses formatted supply levels and skips solving unchanged
digital nets. All three 100 ms traces matched the original bytes. In the
paired run before changing the JSON library flags, median traced time
changed from 30.36 to 26.44, 23.60 to 20.78 and 27.34 to 22.65 ms
respectively. Treat timings as observations subject to host load.

Linux GNU `size` in bytes, rebuilt without cleaning. Digital uses
`CIRCUIT=1 ANALOG=0 BUS=0`. Both digital profiles rejected the passive
network and controller devices. AVR-only also passed the full bus probe.
Removing unused incremental, nonstandard and patch features reduced
yyjson object text from 249,333 to 154,318 bytes.

| Backends | Models | Text | Data | BSS |
| --- | --- | ---: | ---: | ---: |
| AVR | Off | 204852 | 791512 | 68736 |
| AVR | Digital | 381192 | 791600 | 68872 |
| AVR | All | 385248 | 791600 | 69184 |
| AVR and RP2 | Off | 486688 | 792464 | 21172656 |
| AVR and RP2 | Digital | 662665 | 792512 | 21172816 |
| AVR and RP2 | All | 666881 | 792512 | 21173104 |

All models run on the host. No circuit library is linked into firmware.
The AVR feedback and bus images have 194 and 388 text bytes and zero
static RAM. The Pico SDK bus images have 13,576 and 12,628 text bytes,
zero data and 1,212 and 824 BSS bytes for RP2040 and RP2350 respectively.
These counts exclude runtime stack and heap.

## CS10 · Native hosts

The [native workflow](../.github/workflows/native-windows.yml) builds
the test firmware once on Linux. Each host compiles its own worker and
editor. The SDL dummy video driver runs the editor tests without a display.
The [first desktop run](https://github.com/jklarenbeek/protosim/actions/runs/49158796850)
exposed a hidden declaration of `cfmakeraw` in the RP2 terminal bridge
on macOS. Selecting Darwin's native feature set in that translation unit
fixed the build.

The [full native run](https://github.com/jklarenbeek/protosim/actions/runs/49159868352)
at `1d34ce5` passed on Ubuntu 24.04, macOS 15, Windows 11 Enterprise Arm64
and Windows Server 2025 x64. All four passed the seven worker tests,
editor events and three byte-for-byte GUI comparisons. Both Windows jobs
verified the executable architecture and passed the eleven UART and twelve
bus replays against the same Linux controls. Windows 11 x64 was not tested.

The UCRT64 worker from this run also passed all seven tests with the
added AVR reset check under Wine 11.23 Staging in a private prefix.
Wine ran the worker only. X11 under Xvfb exercised the Linux window.
No native desktop session was required on the hosted runners.

The [extended checks](https://github.com/jklarenbeek/protosim/actions/runs/49160535161)
at `9dd956d` include the AVR reset and a desktop edit that must preserve
both host metadata and an SPI device. The
[package checks](https://github.com/jklarenbeek/protosim/actions/runs/49160535024)
also exercise the JarenJS exchange. See the [guide](circuits.md) for
the Linux, macOS and Windows build commands.

## CS11 · Deferred solver backend

Keep the document, simulation clock and transport independent of the
solver. A future adapter can compile named electrical nodes once, advance
to the next worker timestamp and provide a new set of voltages. Keep
device adapters and MCU callbacks in the worker. Before enabling a
second solver, compare its divider, RC, RL and firmware feedback traces
with CS04 at several step sizes and verify an unchanged standalone build.

## CS12 · Current and serial events

Build the examples with `make -C examples` and the worker with `make CIRCUIT=1`.
`python3 -B tests/test_circuit_flow.py` checks signed currents during charge
and discharge, a clock-driven switch with two loads, inductor current,
ambiguous parallel voltage sources and a paced keyboard exchange including
a NUL byte. All five passed alongside the seven original worker tests.
The original voltage trace remains the default. `--circuit-flow` opts into
version 0.2 with signed amperes in component order and UART events.

## CS13 · Playback and terminal

The SDL event test types into the ATmega328P echo firmware over the
worker pipes and reads back Ready and Hi. It also checks UTF-8, ANSI
positioning, color, scrolling, control-string suppression, replay, freeze
and direction selection. All three GUI traces including branch currents
matched the worker output byte for byte. Run `make -C examples` before
the GUI and CS12 tests.

The [CircuitJS renderer](https://github.com/pfalstad/circuitjs1/blob/602b43ac2c3b17ca7afcd6a2649ead84bec6054f/ts/CircuitElm.ts#L1219-L1289)
separates signed motion from voltage color and handles fast motion.
The [wire calculation](https://github.com/pfalstad/circuitjs1/blob/602b43ac2c3b17ca7afcd6a2649ead84bec6054f/ts/SimulationManager.ts#L1741-L1777)
sums branch injections. The [capacitor](https://github.com/pfalstad/circuitjs1/blob/602b43ac2c3b17ca7afcd6a2649ead84bec6054f/ts/CapacitorElm.ts#L137-L160)
animates the two leads separately. Protosim uses its own C implementation,
layout, trace replay and bounded marker displacement.

## CS14 · Matching example circuits

The [catalog](circuit-lessons.md) links all 26 C examples and all 53
sketches at Protoduino v0.0.16. Three additional documents cover the
JarenJS edit, a switch and the single PWM filter. JarenJS and the worker
accepted all 82 documents. The scripts match each source to a document
by name, never by position in a list.

The first run revealed three problems. The Uno core expected a 32-bit
argument to `delay` in the C debug printer. Including the Arduino header
fixed the startup wait. With the Arduino AVR toolchain the buffer example
grew from 2,334 to 2,338 flash bytes. Static RAM remained at 205 bytes.
The tiny shell lost the first byte during its prompt. The example now
leaves 40 ms before UART replay. Finally the ATtiny85 compare register
reached 255 while its plain GPIO latch stayed low. The read-only Timer1
adapter now observes this OC1B mode. ADC3 at 1, 2.5 and 4.5 V gave
sampled duty of 0%, 59.45% and 100% in the final 2,000 samples.

## CS15 · Classroom verification

The standalone AVR builder, Arduino CLI and the Pico SDK produced all
53 sketches twice with identical images. The 79 Linux runs yielded
590,070 samples and 15,709 UART bytes. Each recorded byte matched
the raw output. All 79 [outcome checks](../tests/test_circuit_lessons.py)
passed, including the dual message delivery, timer expiration, two
listener pins, 3,000 cross-core messages and the Pico divider at 1,650 mV.
Follow [the reproduction commands](circuit-lessons.md#headless-course-checks).

The seven worker and six flow tests passed. The latter include UTF-8
input with CRLF and delayed replay. The X11 editor test ran on an isolated
Xvfb display. Its keyboard test drove the real AVR echo program. The
interactive worker test typed `ps` on the ATtiny85 and sent a line to
both Pico UARTs. The default worker, AVR digital only, analog only,
bus only and full builds were exercised. The serial, SPI and I²C
loopback example completed without the analog solver.

Median host time in milliseconds from
`python3 tests/bench_circuit.py --repeat 7` for 100 simulated ms,
including startup, on this Linux host.

| Target | Firmware | Circuit | Voltage trace | Voltage, current and UART trace |
| --- | ---: | ---: | ---: | ---: |
| ATmega328P | 27.26 | 27.54 | 34.48 | 40.90 |
| RP2040 | 19.15 | 21.41 | 25.47 | 30.68 |
| RP2350 | 21.76 | 24.49 | 28.11 | 33.91 |

[Run 49165530167](https://github.com/jklarenbeek/protosim/actions/runs/49165530167)
verified the CS12–13 release on Windows 11 Arm64, Windows Server 2025 x64,
Ubuntu and macOS 15. The same Windows x64 worker passed seven worker and
five flow tests under Wine. The [native workflow](../.github/workflows/native-windows.yml)
also exercises the lesson replay, live keyboard and sampled PWM controls
on the CS14–15 release. View the run for the exact revision in Actions.

## CS16–CS19 · Component expansion

Build the new examples with `make -C examples` and the Pico SDK build
from CS15. Run `python3 -B tests/test_circuit_components.py` and
`SDL_VIDEODRIVER=dummy make GUI=1 test-circuit-gui`. The eleven worker
checks and eleven desktop comparisons passed on Linux. The X11 editor
also passed on Xvfb. Separate builds verified the original worker without
circuits, minimal digital mode and isolated analog, bus and pixel modules.

The paired bipolar lamp test initially failed before firmware enabled PB1.
An intermediate trial overshot the supply and dropped the PNP saturation
conductance. Extending the saturation slope across zero during iteration
let the two base paths settle to 2.5 V. The terrarium exercise exposed
a clipped scope. The plot now expands to include its 5.28 V flyback peak.

JarenJS accepted all 89 documents. All 83 firmware lessons passed their
outcome checks, with 609,846 samples and 15,723 UART bytes on this host.
The 79 original JSONL traces and raw UART files matched the preceding
release byte for byte. The weather station displayed the same frame
on AVR and RP2 for a common sensor input. The OLED tests cover all
three addressing modes, mirroring, inversion and display blanking.

For datasheets and model boundaries see the [component guide](circuit-components.md).
The [native checks](https://github.com/jklarenbeek/protosim/actions/runs/49171089979)
passed on Ubuntu 24.04, macOS 15, Windows 11 Arm64 and Windows Server
2025 x64. All four hosts used the same firmware for component tests and
desktop comparisons.

The x64 UCRT64 worker from that run also passed seven worker, six flow
and eleven component checks in an isolated Wine 11.23 Staging prefix.
All 83 local firmware images produced byte-identical UART files and
JSONL traces on Linux and under Wine. Live input worked on the ATtiny85
and both Pico targets. The regulator duty measurements were 0%, 59.45%
and 100% at simulated inputs of 1, 2.5 and 4.5 V.

The Uno weather station used 1,806 flash bytes and 227 bytes of static
RAM with avr-gcc 15.3.0.
The Pico SDK builds with Arm GCC 14.2 used 15,720 bytes of text and
1,344 bytes of BSS for RP2040. RP2350 used 14,996 bytes of text and
956 bytes of BSS.
The display firmware uses a 129-byte page packet including its control byte.

A local comparison alternated v1.0.19 and 3f42d36 for 15 measured runs
per cell after warm-up. These medians are host milliseconds including
startup, for 100 simulated ms with the unchanged CS09 circuits.
Timing varied with host load. Faster and slower cells both occurred.

| Chip | Circuit before | Circuit after | Full trace before | Full trace after |
| --- | ---: | ---: | ---: | ---: |
| ATmega328P | 34.90 | 31.51 | 44.69 | 45.59 |
| RP2040 | 27.25 | 28.61 | 38.98 | 38.21 |
| RP2350 | 27.05 | 28.99 | 39.82 | 42.09 |

On this host the full worker gained 15,888 bytes of text, 2,112 bytes
of data and 512 bytes of BSS. The desktop allocates an extra 16 MiB
history only for an OLED and 1 MiB only for timed pixel probes.

## CS20–CS22 · SD storage and full strips

The [lessons and Arduino sketch](circuit-components.md#sd-cards-and-rgbw-strips)
use the Seeed XIAO expansion base and Uno SD shield pin assignments.
The 144 LED/m reference is the retired [SparkFun COM-14614](https://news.sparkfun.com/2663). The
decoder also accepts 24-bit RGB streams when configured as WS2812B.

- **CS20.** Run `make GUI=1 test-circuit-sd` and
  `python3 -B tests/test_circuit_components.py` after building the examples.
  The byte tests cover command and data CRC, multi-block transfers, block
  limits and deselection before the last CRC byte. The firmware tests on
  ATmega328P, RP2040 and RP2350 check UTF-8 data, wrong chip select,
  removal, read-only media and sector contents. Both Pico builds read back
  the changed file across a watchdog reset. A sparse export of the initial
  partition passed `fsck.fat -n` and `mtype`. A separate Uno sketch using
  Arduino SD 1.3.0 mounted the card, read `DEMO.TXT`, created `LESSON.TXT`,
  closed it and reopened it to check the contents.
- **CS21.** The 16 MHz Uno transmitter uses 20 clocks per bit, with 5 or
  10 clocks high. A stock Adafruit NeoPixel 1.12.3 sketch needed 13 high
  for a one. The strict window rejects that pulse. The optional NeoPixel
  window accepts it and rejects 16 clocks. The guide sketch built with
  Arduino CLI 1.4.1 and Arduino AVR core 1.8.6. Its SD read and GRBW
  transmission reproduced all 576 expected bytes in RGBW order. Separate
  288-pixel tests covered both GRB and GRBW. Changing the fourth word
  from `000000FF` to `FFFFFF00` changed the last LED from white only
  to an RGB mix.
- **CS22.** Run `SDL_VIDEODRIVER=dummy make GUI=1 test-circuit-gui`.
  Fourteen editor and worker traces matched. Linux X11 under Xvfb also
  passed pixel selection, timing mode, card controls, UTF-8 edits and undo.
  The [recording](https://jklarenbeek.github.io/protosim/assets/circuit-marquee.mp4)
  uses 13,601 samples with 50 strip updates in 680 simulated ms. The
  separate Postcard run contains 4,155 samples and two verified writes.
  `SD=0` retained the other bus devices. `ANALOG=0 PIXELS=0` ran Postcard.
  `BUS=0 ANALOG=0` retained timed LEDs. Each disabled model rejected its
  circuit at attachment. The AVR-only worker without circuits and the
  full desktop rebuilt in sequence without cleaning.

The schema and JarenJS checks covered 91 documents. The 32 Protosim and
53 Protoduino firmware runs recorded 627,602 samples and 15,890 UART bytes.
The 83 lessons carried forward from v1.0.20 produced identical UART and
JSONL files. The [course instructions](circuit-lessons.md) reproduce
the recordings.

The [native checks](https://github.com/jklarenbeek/protosim/actions/runs/49175765468)
at `c340d48` passed on Ubuntu 24.04, macOS 15, Windows 11 Arm64 and
Windows Server 2025 x64. These jobs exercised the same firmware in the
desktop and headless tests. The x64 worker from this run also passed
seven worker, six flow and fourteen component checks under Wine
11.23 Staging in a private prefix. All 85 local firmware images gave
byte-identical UART files and JSONL traces on Linux and under Wine.
The standalone SD, NeoPixel and combined Arduino sketches passed in
both environments. Native Windows 11 x64 remains untested.

### Cost of the new models

Night train used 2,336 bytes of flash and 1,204 bytes of static RAM on
ATmega328P with avr-gcc 15.3.0. The buffers account for 512 bytes of
sector data and 576 bytes of GRBW. With Arm GCC 14.2, Postcard used
14,880 bytes of text and 1,728 bytes of BSS for RP2040, and 14,124
bytes of text and 1,340 bytes of BSS for RP2350.

The full Linux worker gained 8,936 bytes of text and 1,312 bytes of BSS.
Data size was unchanged. Each inserted card allocates 128 writable
sectors plus metadata on the host. The desktop allocates colour history
only for circuits with timed pixels, adding a snapshot on a latch
followed by a sample. A strip with 144 lights costs 576 bytes per snapshot.

The unchanged CS09 full traces ran for 100 simulated ms. These are medians
of nine alternating local runs after warm-up, including startup. Host load
affects the differences.

| Chip | v1.0.20 (ms) | c340d48 (ms) |
| --- | ---: | ---: |
| ATmega328P | 47.17 | 42.23 |
| RP2040 | 37.03 | 35.43 |
| RP2350 | 39.40 | 38.07 |

For 72 simulated ms of Night train, five alternating runs gave 48.02 ms
with edge recording and 37.37 ms with periodic sampling. JSONL shrank
from 979,293 to 48,638 bytes. All four strip updates matched, including
their cycle timestamps. Use edge recording to inspect individual pulses.

CS11 remains independent, only if a separate solver is requested.
Physical UART and bus measurements belong to the board campaign. None
of these simulations qualifies as a hardware capture.

## CS23–CS29 · Robot and sensing labs

The [lab guide](circuit-labs.md) connects 17 distinct references to 21
experiments. The new circuits use 14 independent AVR programs. Eight
autonomous circuits share the high-impedance meter. These are software
experiments. See the [course instructions](circuit-lessons.md) for all
106 recordings.

### Behaviour and controls

After `make -C examples` and the [desktop build](circuits.md#desktop-circuit-editor),
run `python3 -B tests/test_circuit_labs.py`. All 11 tests passed on Linux
with firmware built by avr-gcc 15.3 and the Arduino toolchain's avr-gcc 7.3.

- **CS23** discharged the solar engine between 2.4 and 1.2 V with a peak
  motor current of 12.98 mA. Doubling the reservoir slowed the pulses.
  Setting the panel to 2 V stopped them. The ant reversed both motor
  currents and held reverse after release. Reversing JSON component order
  preserved the meter output for the walker, ant, night light and pet.
- **CS24** measured a peak shift from 2,300 to 1,550 Hz. A 50 pF step
  triggered the proximity detector after a 10% common resistance change.
  A 5 pF step stayed below threshold. The live foil console accepted
  `a`, `k` and space, ending on the original three keys.
- **CS25** exercised RAM files, nested directories, pin control, input
  overflow and recursive script rejection. The clock coil crossed ±2 mA.
  Timer1 measured 3,810 cycles for 32 Arduino `digitalWrite` pulses,
  226 for fixed-bit writes and 66 for unrolled OUT instructions on
  Arduino AVR core 1.8.6. See the guide for the separate standalone run.
- **CS26** mapped the same room in 28 steps with perfect traction and
  29 with one corrected slip. Both stopped at (1,1). The 8° balance
  trial recovered after a 22°/s disturbance. Low gain failed. Limited
  torque recovered a 4° tilt and failed at 6°. Raising the limit
  restored all six trials.
- **CS27** produced a peak pressure difference of 9,592 Pa in the
  thermal model. Pressure reversed with the cold input at 5 V. Increasing
  the load to 1,500 g prevented lift.
- **CS28** trained a 7–8–4 network in 16 passes. Ten intact digits passed.
  With the middle segment missing, 8 and 0 generated the same input.
  The light-avoiding robot learned all 16 patterns and responded to
  changes on both sides.
- **CS29** ran with `ANALOG=0 BUS=0 BRAMBLE=0`. TinyUnix ran and the
  solar engine reported the missing analog module. Rebuilding with
  `CIRCUIT=0 BRAMBLE=0` and then `GUI=1` succeeded without cleaning.
  A separate build with `SLOTS=1` exhausted the shell directory cleanly,
  `SLOTS=12` ran the script, `EPOCHS=4` reached the training limit and
  `AREA_CM2=4` left the piston down.

### Footprint and timing

Use `avr-size` on each example ELF. Flash includes initialised data.
Static RAM excludes stack usage. These figures use avr-gcc 15.3 with
`-Os` on ATmega328P. The new examples use no dynamic allocation.

| Firmware | Flash (bytes) | Static RAM (bytes) |
| --- | ---: | ---: |
| Passive BEAM meter | 590 | 0 |
| Touché | 856 | 0 |
| TinyUnix | 2,736 | 749 |
| Cartographer | 1,852 | 116 |
| Balance | 2,004 | 0 |
| Training | 2,532 | 240 |
| Digit decoder | 2,700 | 240 |
| Lightbot | 2,308 | 146 |

The full Linux worker gained 352 bytes of text compared with v1.0.21.
Data and BSS sizes stayed the same. The existing CS09 controls ran for
200 simulated ms with current and voltage tracing. Medians include process
startup and file output over 32 alternating pairs after warm-up, pinned
to one logical CPU. Local elapsed times rose by 3–4% in this run.

| Target | v1.0.21 (ms) | dec4467 (ms) |
| --- | ---: | ---: |
| ATmega328P | 76.35 | 79.61 |
| RP2040 | 48.45 | 50.08 |
| RP2350 | 55.72 | 57.38 |

### Replay evidence

The schema and JarenJS checks covered 112 documents. The 53 Protosim
lessons and 53 Protoduino sketches recorded 820,201 samples and 19,282
UART bytes, including 192,599 samples and 3,392 bytes from the new labs.
All 85 previous lessons reproduced v1.0.21 UART and JSONL files byte for
byte with the same firmware. The Linux editor passed the dummy and X11
checks and all 19 standard desktop traces matched their headless runs. Separate
snapshot runs also matched the headless recordings for all 21 new lessons.
A build with GCC's undefined behaviour traps enabled in the electrical
solver, document reader, current calculations and worker passed all 11
lab and 14 component tests. The
[map replay](https://jklarenbeek.github.io/protosim/assets/circuit-cartographer.mp4)
uses the editor renderer with 14,667 samples from the slipped run.

The [native checks](https://github.com/jklarenbeek/protosim/actions/runs/49180013760)
for `dec4467` passed on Ubuntu 24.04, macOS 15, Windows 11 Arm64 and
Windows Server 2025 x64. These jobs built the desktop and exercised
the firmware from the common Linux build. The x64 worker also passed
seven worker, six flow, fourteen component and eleven lab tests in a
private Wine 11.23 Staging prefix. Live foil and shell input worked.
The separate Arduino core build gave the same three pin timing counts.
Using the same local ELFs, all 106 UART recordings and all 106 JSONL
traces matched Linux byte for byte. Native Windows 11 x64 remains untested.

## CS30 · Discover the editor

The homepage shows recordings from [protosim-circuit](circuits.md) for
Night train, Cartographer and the feedback oscillator. Each recording
opens the matching instructions. The main navigation and documentation
library link directly to the guide. The former guide URL and section
links still resolve.

Use `npm run site:build` and `npm run site:check` to check the rendered
homepage, media, links and search order. The 51-page build passed all
18 tests. Chrome played and scrubbed each eight-second clip. Switching
chips retained the playback position. The menu, library searches, bookmarked
queries and guide links passed at widths of 320, 390, 680, 701, 768, 820,
1101 and 1360 pixels. The guide opened without JavaScript at 390 pixels.
The first lesson ran with `python3 scripts/circuit-examples.py --example marquee --run`.

CS11, the optional solver adapter, remains independent.
Physical measurements stay in the board campaign.

## CS30a · Keep mobile navigation consistent across releases

With v1.0.22 in the browser cache, new HTML loaded the old site.js,
which restored the previous illustration and menu. Documentation had
its own newer script. Each generated page now references its matching
content-hashed CSS and JS. Links remain usable while scripts load.

On a cached upgrade in Chrome, the guide and the homepage kept Circuits.
At 390 × 664 the video moved from y=614 to y=267. The preview was visible
at 320, 390, 412, 680, 701, 768 and 1360 pixels. All 19 site tests passed.
Next take CS31. Keep the existing desktop editor and JSON format usable.

## CS31–CS32 · Run the desktop worker on the web

Each instance owns one board and executes at most 32,768 complete backend
steps per call. The browser only supplies transport, files and presentation.
The console still uses the desktop sync protocol. A live echo test accepted
UTF-8 input bytes through the UART queue. No host PTY or network is opened.

The compact ELF loader keeps the AVR fuse segments. A flash-only conversion
changed two bytes in the ATtiny85 port response. With the fuses retained,
`web/engine/verify.mjs` matched both the complete JSONL and UART SHA-256
digests for 84 AVR and 22 RP2 lessons against native Linux. Use the build
recipe in [the website guide](../web/README.md). Next take CS33.

## CS33 · Play every example

The Pages build adds a lab when PROTOSIM_PLAY=1. Each lesson has a
stable query parameter, a question and a measurement challenge. The
homepage recordings open the corresponding experiments. With Chrome
at phone width, all 106 lessons ran with no page overflow. Changing
C1 from 100 nF to 220 nF halved the number of rising edges in 8 ms
from six to three. Test mobile playback, desktop measurements, reset,
and the documentation-only build separately. Next take CS34.

## CS34–CS37 · Edit and share browser experiments

The Pages reference build now uses separate multiplication and addition.
With x86-64-v3 fusion enabled the first different beam current in the local
reproduction was at cycle 708,400. Disabling fusion restored the trace
digest. All 106 firmware pairs passed in Pages before the guided lab went
live. Chrome on the public homepage measured six and three rising edges
at 100 and 220 nF. The UCRT64 worker under Wine matched the native Linux
feedback trace. Native Windows x64, Windows 11 ARM64, Linux and macOS
jobs passed separately.

The JarenJS editor uses a shared net name for each connection. In Chrome,
add a lamp to feedback, wire it to PB1, undo, redo, move and run it.
The C parser accepted all 28 components and six bus devices. The live AVR
and RP2040 echo lessons received input and paused on command. Check
the signed dots, strip, SD access and OLED with feedback, marquee and
cartographer. A phone-sized Chrome session saved, restored, linked and
downloaded a changed circuit, preserved a UTF-8 extension and rejected a
duplicate key and mismatched target. Firefox also ran feedback and Pico 2
weather and passed the editor undo test. Repeat the module tests with
`npm run site:check`. Next take CS38.

## CS38 · Optional local firmware builds

The 62 Uno lessons offer a separate compiler worker when
`PROTOSIM_COMPILE=1`. Chrome compiled an Arduino oscillator, printed
`Hola` over UART from a second sketch and reported the location of a
syntax error. Bare AVR feedback reproduced six rising edges. The
downloaded Arduino ELF produced identical 57,936-byte traces in
WebAssembly and the desktop worker. Code and firmware stay out of links.

The editor ran all 106 lessons at 390 CSS pixels in Chrome. Desktop
WebKit on Linux also passed the feedback, edit, Pico 2 weather and live
UART checks. A warm public Chrome tab re-ran feedback while offline.
First load still needs the site. Browser tests are in
[the build guide](../web/README.md). Every course row links directly to
its packaged circuit. Keep CS11 as a separate solver decision. A future
Clay build can reuse the engine, file format and worker interface.

## CS39–CS43 · Shared editing and playback

CS39 now derives the add menu, defaults, bus addresses and free pins from
the same C definitions as the desktop editor. Existing values survive
loading. CS40 commits a change only after the circuit parser accepts the
whole candidate. Each open editor keeps up to `CS_HISTORY` snapshots
(default 32). A rejected edit leaves both stacks intact.

CS41 exposes the transactions to Learn in a separate WebAssembly module.
Use `$edit` version `0.1` for serialized commands. The in-process command
form can omit it. Layout changes keep the trace, live switch changes go to
the running worker and electrical edits invalidate the trace. CS42 shares
the cycle cursor, probe statistics, playback rate and UTF-8/CSI decoder.
CS43 feeds both transports through a bounded C trace reader for the
desktop view. Subprocesses and trace capture stay in the native adapter.

Linux dummy-video GUI tests matched 19 headless traces. The eight lab
tests exercised the component and device catalog, rejected connections,
bounded undo, UTF-8 and probe measurements. Chrome at 390 CSS pixels
passed the packaged lesson, edit, share, live terminal and RP2 checks.
Next take CS44 with the optional graphics profile disabled by default.

## CS44–CS47 · Browser Workbench

CS44 builds the native Clay view with SDL3, Pixman, Cairo and FreeType.
The graphics libraries rebuilt from clean, checksum-verified archives.
CS45 uses an isolated simulation worker and the C trace reader. Long
recordings yield between complete records. Live batches wait for a frame
acknowledgement. Native bounded workers can also accept a switch change
at their next acknowledgement. A browser file recording restarts for
that edit. Live browser runs accept the switch in place.

CS46 and CS47 passed in Chrome, Firefox and WebKit on Linux. Tests cover
dragging, wheel zoom, typing, paste, serial echo on AVR and RP2, switching
views and undo in both directions. Chrome also passed touch editing at
390 CSS pixels. Changing C1 to 220 nF reduced the oscillator from six to
three rises. Undo restored 812 samples. Learn fetched no desktop graphics.
All 106 lessons ran in Chrome Workbench. The Linux native GUI suite
passed its paused switch test and 19 trace comparisons after the split.
See [build and test instructions](../web/README.md). Next take CS48.

## CS48 · Native and browser parity

`make -f web/engine/Makefile check-web-edits` compares the C writer’s
bytes, acceptance, effect and availability of undo and redo after each
command. Linux and WebAssembly matched on 1,034 results across the
106 lessons, including invalid requests, history eviction, wiring and
UTF-8 card text. `node web/engine/verify.mjs` matched all 106 native
trace and UART hashes. Pages runs both checks before publication.

| Measurement | Result |
| --- | ---: |
| Headless editor Wasm, gzip level 9 | 59,595 bytes |
| Optional Workbench Wasm including fonts, gzip level 9 | 1,789,390 bytes |
| Workbench renderer heap in the oscillator | 32 MiB |
| Largest renderer heap observed in 106 local Chrome runs | 49,872,896 bytes |

These heap figures measure the renderer’s WebAssembly linear memory.
The simulation worker, JS heap, canvas and browser use additional memory.
The size checks allow 100,000 and 2,100,000 compressed bytes respectively.
The Chrome, Firefox and WebKit tests observed zero canvas repaints across
six idle animation frames in a paused recording. The same test exercises
a drag without discarding the recording and live AVR and RP2 serial echo.
Next take CS49.

## CS49 · Editor API and host integrations

The [API guide](circuit-api.md) accompanies a stable browser entry point,
a local Node module, edit schema 0.1 and a JarenJS Flow task. Each batch
loads a fresh document. A rejected operation reports its index and no
partial result escapes. Tests cover the pinned JarenJS validator and DAG,
cancellation, unsupported versions and operations, UTF-8 byte limits,
128-command limit and history isolation. The existing Forms, Contract
and native worker example still passes. The optional MCP tool passed
stdio tests in the TypeScript build and standalone bundle. With the
option disabled, both servers list the original three tools.

CS39–CS49 are complete. CS11 remains an independent solver decision.
Physical verification stays in the board campaign.
