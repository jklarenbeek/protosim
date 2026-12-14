# Circuit lessons

The course covers 106 lessons. Protosim pairs 46 firmware examples with
53 circuits. Protoduino adds 53 sketches with their own circuits.
Start with a question, predict the signal, then change one component
and compare the results.
[Watch eight seconds of current reversing in the feedback oscillator](https://jklarenbeek.github.io/protosim/assets/circuit-replay.mp4).
The clip uses the editor's renderer and 812 samples from the simulated AVR.

## Play in the browser

[Choose a lesson](https://jklarenbeek.github.io/protosim/play.html) by chip,
sketch or question. Only the chosen document, firmware and engine need to
load. Each circuit runs locally, including the two simulated cores on RP2.

1. Open the [oscillator](https://jklarenbeek.github.io/protosim/play.html?lesson=feedback).
   Predict how changing the capacitor will affect the output.
2. Select C1 and enter 220 nF. Choose **Run with changes**. The drive
   rises three times in 8 ms, compared with six at 100 nF.
3. Pause and scrub the recording. The dots follow conventional branch
   current. Probe A and B show net voltages. The rising edge count uses half
   the supply voltage. A floating reading or an unknown current is a dash.
4. Reset to restore the original experiment. Try the
   [Pico 2 thermometer](https://jklarenbeek.github.io/protosim/play.html?lesson=rp-pico_weather)
   or change the SD palette in
   [Night train](https://jklarenbeek.github.io/protosim/play.html?lesson=marquee).

### Learn and Workbench

**Learn** opens first and works well on phones. **Workbench** loads the same
Clay, SDL3 and Cairo editor as the desktop application. Try
[Night train in Workbench](https://jklarenbeek.github.io/protosim/play.html?lesson=marquee&mode=workbench).
Pause the recording and drag across the scope to watch white move down
the 144-pixel strip. Select the SD card to change its starting text.

Both modes use the current circuit, firmware and undo history. Switching
modes stops a live worker and starts a fresh recording. Save a JSON file
or use **Circuit files & sharing** before leaving. **Reset** restores the
lesson. Shared links remember the view and circuit and use bundled firmware.

- Drag parts, select two terminals to connect them and select a value in
  the inspector to replace it. The desktop inspector uses SI units. Type
  `2.2e-7` for 220 nF, then press Enter.
- Use the wheel or zoom buttons over the board. On a phone, choose
  **Actual size** and scroll the canvas to inspect a small detail.
  **Fit** restores the full diagram. **Pan** moves the board within the view.
- Select **Terminal** or press F2, then **Connect** or F3. Type or paste
  while the canvas has focus. On touch screens use the text field.
  F2 returns to the circuit while the live processor keeps running.
- Press E to reverse the flow convention, V to hide the dots and Space
  to pause or resume. Reduced-motion mode starts recordings paused.
  Choose **Learn** for form controls and keyboard-readable measurements.

A slow device can stop a run. Keep captures within 16 MiB and 90 seconds
of wall time. The scope retains the latest 16,384 samples. **Replay** moves
through the capture, while **Run firmware** starts the MCU from reset.
The bundled source archive includes the simulator, build instructions and
licenses. The desktop editor remains available for local workflows.

### Wire a new branch

Choose **Edit circuit**, select a lamp and press **Add part**. Tap PB1’s
terminal, then the lamp’s A terminal. The lamp’s other terminal is already
grounded. Drag the lamp to a free grid space. Run the firmware and compare
the current with the original circuit. Use Undo and Redo to compare edits.
A terminal joins the first terminal’s named net. Type a new net name in
the settings to detach it. Choose **Zoom** to reach small terminals.

Choose **Add device** for an OLED, thermometer, I²C memory, SD card, SPI
loopback or UART echo. Match the bus, address and pin to the firmware.
The chip select field uses a pin name such as D4 or GP17.

### Talk to a running board

In [the shouting tunnel](https://jklarenbeek.github.io/protosim/play.html?lesson=rp-uart_echo),
choose **Connect**, type a lowercase word and press Send with CR selected.
The Pico replies in uppercase. Focus the terminal to send individual
keystrokes or arrows. **Hex** shows the received bytes. Connect restarts
the MCU without the scripted input. Use a switch while connected or pause
to scrub the latest samples. Tap the scope to read both probes at a cycle.
**Logic** shows high and low levels using half the supply as the threshold.
Simulation speed depends on your device.

### Compile an Uno sketch

In the [feedback lesson](https://jklarenbeek.github.io/protosim/play.html?lesson=feedback),
open **Write Uno firmware**. Choose **Compile & run** to replace the bundled
firmware with the Arduino example. Try changing the upper threshold from
682 to 800. How far does the capacitor charge before PB1 switches? Compare
the result with **Use bundled firmware**. The starter uses Arduino calls,
so the timing can differ from the original register-level code.

The optional compiler accepts one C++11 translation unit for a 16 MHz
ATmega328P. Use Arduino setup and loop with Arduino.h, or select bare AVR
and supply main. Declare functions before calling them. The Arduino core,
SPI and Wire are available. For Protoduino headers, other libraries and
other chips, use the normal desktop toolchains. You can still run the
prebuilt firmware on all five targets.

Compilation downloads about 11 MB from npm on first use. Your code runs
through the compiler locally. Save the C++ and ELF separately before
leaving. The ELF includes debugging information, so its file size differs
from flash use. Files and share links reopen with bundled firmware.

### Keep a circuit

**Circuit files & sharing** can save one copy per lesson in this browser,
open or download a desktop JSON file, or copy a link up to 32 KiB.
The URL fragment contains the whole document, including serial input and
SD text. Only share data you intend the recipient to see. Files can be up
to 1 MiB. Open them from a lesson with the same target. A bare desktop
document inherits that lesson’s execution settings. The desktop parser
checks each document before it replaces your work. Reset restores the
bundled example and leaves the saved copy intact.

## Try a circuit

[Teach an Uno to recognise digits or correct a missed wheel step](circuit-labs.md).
The guide covers 21 touch, control, machine learning and robotics experiments.

[Watch a simulated Uno load its palette from an SD card and drive 144 RGBW LEDs](https://jklarenbeek.github.io/protosim/assets/circuit-marquee.mp4).
[Try Night train and Postcard](circuit-components.md#sd-cards-and-rgbw-strips)
to compare RGB mixing with a dedicated white die and see what survives a reset.

Explore the [weather station, addressable LEDs and switched-coil lessons](circuit-components.md)
for worked examples, expected measurements and the component data sheets.

Build the [desktop and worker](circuits.md#desktop-circuit-editor).
The examples use a matching source file, firmware image and JSON document.
Run the following commands in the Protosim checkout for an AVR echo lesson.

```sh
make -j4 GUI=1
make -C examples
python3 scripts/circuit-examples.py --example uart_echo/uart_echo --open
```

Look for the first exclamation mark. The firmware consumes that byte
before printing Ready. Press F2, choose Connect, press a key and type
`Aa`. Return with F2 to see how one bit changes between the two letters.

For two independent filters driven from the same Pico timer, use the
[Pico SDK build](../examples/rp2/build.sh).

```sh
bash examples/rp2/build.sh
python3 scripts/circuit-examples.py --example pwm_probe --open
```

GP10 and GP11 are high for one quarter and three quarters of each period.
The two capacitor traces start at zero. Which one should settle higher?
Choose a probe label to change the net on the scope. Space pauses playback.
Move over the paused scope to inspect a sample. E reverses the arrow
convention. It leaves the signed current in the trace unchanged.

## Learn with Protoduino

See the [course and build profiles](../libraries/protoduino/examples/README.md#circuit-lessons).
With a sibling Protoduino checkout, a Mega 2560 can demonstrate two
independent consumers receiving a single UTF-8 message.

```sh
python3 ../protoduino/tools/circuit_examples.py --build 45-messages
python3 scripts/circuit-examples.py --protoduino ../protoduino --example 45-messages --open
```

![Two message consumers in the built-in serial terminal](circuit-terminal.png)

Press F2 to inspect the recorded session. With live input, repeat the
connections shown above, type `stop log`, then `write temp xyz`. Compare
what arrives immediately with what follows `cont log`.

Some circuits read GPIO, drive ADC channels or exchange bytes with UART,
SPI and I²C devices. Others display bits of the firmware's actual serial
output. A TX bit is a virtual decoded latch with no extra MCU pin. Its
load current is the current in that teaching circuit. The simulator does
not estimate total chip power. Tests of the on-chip CPU and software buses
report their results through the firmware's own output.

The ATtiny regulator observes Timer1 on PB4. Protosim uses the emulated
counter phase and OCR1B for synchronous, non-inverting PWM with top 255
on the ATtiny25, 45 and 85. Other modes fall back to the GPIO latch. This
observation does not drive the emulated pin or alter interrupt timing.
Use several samples per period and average multiple periods.

## Headless course checks

`scripts/circuit-examples.py` prints one JSON object per lesson
with the selected target, duration, circuit and expected ELF location.
It fails on a missing companion. Run it without flags for the inventory.
Use `--check` to validate all documents without building firmware. To
test the full course, start from Protosim with fresh recording directories.

```sh
make CIRCUIT=1
make -C examples
avr-gcc -mmcu=atmega328p -Os examples/circuits/feedback.c -o build/circuit/feedback.elf
avr-gcc -mmcu=atmega328p -Os examples/circuits/bus.c -o build/circuit/bus.elf
bash examples/rp2/build.sh
python3 scripts/circuit-examples.py --run --record build/example-records
python3 ../protoduino/tools/circuit_examples.py --build
python3 scripts/circuit-examples.py --protoduino ../protoduino --run --record build/sketch-records
python3 -B tests/test_circuit_labs.py
python3 tests/test_circuit_lessons.py --examples build/example-records --sketches build/sketch-records
```

Use `--elf-dir` to select another sketch build directory. Each run checks
the sample window, signal count and timing, compares UART bytes with
trace events, and reports the voltage range of each net and the peak
absolute current in amperes. Without `--record`, the trace and UART capture
are temporary. With it, inspect the `.jsonl` and raw `.bin` for each example.
The [trace format](circuits.md#see-current-and-voltage) works directly
with analysis scripts. The outcome tests check the supplied lesson settings.
After an intentional experiment the expected output can change.

### Editing a lesson

Give a new example a sibling `<name>.circuit.json`. Use the
[document schema](../schemas/protosim-circuit.schema.json) and
[lesson controls](circuits.md#lesson-controls). Keep build procedures
in the host tools. [JarenJS](../examples/circuits/jarenjs.mjs) edits a
parameter by JSON Pointer. Its [220 nF result](../examples/circuits/jarenjs.circuit.json)
runs on the feedback ELF. The same image also provides time for the
[standalone switch](../examples/circuits/switch.circuit.json). The
[single PWM filter](../examples/circuits/pwm.circuit.json) uses the
`pwm_probe` image. Three more circuits reuse firmware.
Run the [NPN and PNP lamp pair](../examples/circuits/bipolar.circuit.json)
and [four-die RGBW mixer](../examples/circuits/prism.circuit.json)
with `examples/terrarium/terrarium.elf`. The
[peak detector](../examples/circuits/hold.circuit.json) uses the feedback ELF.

## Protosim experiments

### AVR

| Firmware | Circuit | Target | Question |
| --- | --- | --- | --- |
| [bus](../examples/circuits/bus.c) | [Peripheral loopback](../examples/circuits/bus.circuit.json) | atmega328p | Can three different buses spell USI? |
| [feedback](../examples/circuits/feedback.c) | [ATmega328P feedback oscillator](../examples/circuits/feedback.circuit.json) | atmega328p | What turns the current around? |
| [deep_callstack](../examples/deep_callstack/deep_callstack.c) | [Fibonacci lighthouse](../examples/deep_callstack/deep_callstack.circuit.json) | atmega328p | How far does 55 travel through a, b and c? |
| [demo](../examples/demo/demo.c) | [The last three bits](../examples/demo/demo.circuit.json) | atmega328p | What digit survives a sum of squares? |
| [marquee](../examples/marquee/marquee.c) | [Night train](../examples/marquee/marquee.circuit.json) | atmega328p | How does an SD file drive 144 RGBW pixels? |
| [pixels](../examples/pixels/pixels.c) | [Firefly parade](../examples/pixels/pixels.circuit.json) | atmega328p | Can two lights share a wire and show different colours? |
| [terrarium](../examples/terrarium/terrarium.c) | [Terrarium](../examples/terrarium/terrarium.circuit.json) | atmega328p | Where does coil current go after switch-off? |
| [weather](../examples/weather/weather.c) | [Pocket weather station](../examples/weather/weather.circuit.json) | atmega328p | How does an I²C reading turn into a thermometer? |
| [reset_cause](../examples/reset_cause/reset_cause.c) | [Message in a bottle](../examples/reset_cause/reset_cause.circuit.json) | atmega328p | How does a chip know it just woke up? |
| [struct_watch](../examples/struct_watch/struct_watch.c) | [One hundred hearts](../examples/struct_watch/struct_watch.circuit.json) | atmega328p | When does the last heart go dark? |
| [uart_echo](../examples/uart_echo/uart_echo.c) | [Echo cave](../examples/uart_echo/uart_echo.circuit.json) | atmega328p | Why does the first exclamation mark disappear? |
| [uart_interrupt](../examples/uart_interrupt/uart_interrupt.c) | [Interrupt post office](../examples/uart_interrupt/uart_interrupt.circuit.json) | atmega328p | Does every letter get its own reply? |

### Touch, robotics and control

See the [lab guide](circuit-labs.md) for experiments, expected results and sources.
The eight BEAM circuits share `beam.elf` as a passive meter. Use the circuit
name with `--example`, for instance `--example beamant`.

| Firmware | Circuit | Target | Question |
| --- | --- | --- | --- |
| [beam](../examples/beam/beam.c) | [Appetizer `beam`](../examples/beam/beam.circuit.json) | atmega328p | Why does the motor wait for sunlight? |
| [beam](../examples/beam/beam.c) | [Solarroller `solarroller`](../examples/beam/solarroller.circuit.json) | atmega328p | How does inductance change a motor pulse? |
| [beam](../examples/beam/beam.c) | [Pummer `pummer`](../examples/beam/pummer.circuit.json) | atmega328p | Can the lamp run after sunset? |
| [beam](../examples/beam/beam.c) | [Photopopper `photopopper`](../examples/beam/photopopper.circuit.json) | atmega328p | Which eye fires first? |
| [beam](../examples/beam/beam.c) | [Solar pet `pet`](../examples/beam/pet.circuit.json) | atmega328p | Can two oscillators fall into step? |
| [beam](../examples/beam/beam.c) | [Tracker `head`](../examples/beam/head.circuit.json) | atmega328p | Which way does the motor turn? |
| [beam](../examples/beam/beam.c) | [Walker `walker`](../examples/beam/walker.circuit.json) | atmega328p | How does one oscillator alternate two legs? |
| [beam](../examples/beam/beam.c) | [BEAMAnt `beamant`](../examples/beam/beamant.circuit.json) | atmega328p | What keeps the wheels reversing after contact? |
| [touche](../examples/touche/touche.c) | [Touché `touche`](../examples/touche/touche.circuit.json) | atmega328p | How does touch move a resonance peak? |
| [proximity](../examples/proximity/proximity.c) | [Welcome mat `proximity`](../examples/proximity/proximity.circuit.json) | atmega328p | Can a reference pad reject drift? |
| [foil](../examples/foil/foil.c) | [Cut-paper chords `foil`](../examples/foil/foil.circuit.json) | atmega328p | Can three fingers press keys at once? |
| [tinyunix](../examples/tinyunix/tinyunix.c) | [TinyUnix `tinyunix`](../examples/tinyunix/tinyunix.circuit.json) | atmega328p | Can a file turn on the lamp? |
| [pinrace](../examples/pinrace/pinrace.c) | [Photo finish `pinrace`](../examples/pinrace/pinrace.circuit.json) | atmega328p | How much time does a pin name cost? |
| [madclock](../examples/madclock/madclock.c) | [Borrowed time `madclock`](../examples/madclock/madclock.circuit.json) | atmega328p | Why do both ends of a clock coil move? |
| [cartographer](../examples/cartographer/cartographer.c) | [Cartographer `cartographer`](../examples/cartographer/cartographer.circuit.json) | atmega328p | Can a car find a missed wheel step? |
| [balance](../examples/balance/balance.c) | [Tightrope `balance`](../examples/balance/balance.circuit.json) | atmega328p | How does a controller recover after a bump? |
| [brownout](../examples/brownout/brownout.c) | [Last battery `brownout`](../examples/brownout/brownout.circuit.json) | atmega328p | Which leans can a weak motor catch? |
| [knudsen](../examples/knudsen/knudsen.c) | [Air lift `knudsen`](../examples/knudsen/knudsen.circuit.json) | atmega328p | Can a temperature difference lift the weight? |
| [learn](../examples/learn/learn.c) | [School of ten `learn`](../examples/learn/learn.circuit.json) | atmega328p | Does the worst error always shrink? |
| [digits](../examples/digits/digits.c) | [Broken segments `digits`](../examples/digits/digits.circuit.json) | atmega328p | What happens when one segment is dark? |
| [lightbot](../examples/lightbot/lightbot.c) | [Shadow seeker `lightbot`](../examples/lightbot/lightbot.circuit.json) | atmega328p | Will the robot follow or avoid a light? |

### Pico and Pico 2

| Firmware | Circuit | Target | Question |
| --- | --- | --- | --- |
| [blink_sleep](../examples/rp2/blink_sleep/blink_sleep.c) | [Sleeping lighthouse](../examples/rp2/blink_sleep/blink_sleep.circuit.json) | rp2040 | Is the lamp on for half of every second? |
| [bus_probe](../examples/rp2/bus_probe/bus_probe.c) | [Bus treasure hunt](../examples/rp2/bus_probe/bus_probe.circuit.json) | rp2040 | Which bus gives the last clue? |
| [exclusive_byte](../examples/rp2/exclusive_byte/exclusive_byte.c) | [One byte on reserve](../examples/rp2/exclusive_byte/exclusive_byte.circuit.json) | rp2350 | Did a competing store break the reservation? |
| [gpio_probe](../examples/rp2/gpio_probe/gpio_probe.c) | [Two banks of fireflies](../examples/rp2/gpio_probe/gpio_probe.circuit.json) | rp2350 | Can GP47 change without lighting GP15? |
| [halfword_multiply](../examples/rp2/halfword_multiply/halfword_multiply.c) | [Half a word, twice the fun](../examples/rp2/halfword_multiply/halfword_multiply.circuit.json) | rp2350 | Can a short signed product fit in a longer word? |
| [high_irq](../examples/rp2/high_irq/high_irq.c) | [Interrupt number 33](../examples/rp2/high_irq/high_irq.circuit.json) | rp2350 | Can the second interrupt bank wake the CPU? |
| [inputs](../examples/rp2/inputs/inputs.c) | [The tide gauge](../examples/rp2/inputs/inputs.circuit.json) | rp2040 | How many rising edges fit in half a second? |
| [layout_ops](../examples/rp2/layout_ops/layout_ops.c) | [The byte shuffle](../examples/rp2/layout_ops/layout_ops.circuit.json) | rp2350 | Do the layout operations put every bit back? |
| [multicore](../examples/rp2/multicore/multicore.c) | [Two-core square dance](../examples/rp2/multicore/multicore.circuit.json) | rp2040 | Which core flips GP15? |
| [paired_store](../examples/rp2/paired_store/paired_store.c) | [Two words at a time](../examples/rp2/paired_store/paired_store.circuit.json) | rp2350 | Will both words survive the round trip? |
| [pwm_control](../examples/rp2/pwm_control/pwm_control.c) | [The reluctant metronome](../examples/rp2/pwm_control/pwm_control.circuit.json) | rp2040 | Can a stopped PWM slice leave a pin high? |
| [pico_card](../examples/rp2/pico_card/pico_card.c) | [Postcard](../examples/rp2/pico_card/pico_card.circuit.json) | rp2040 | Which data survives a watchdog reset? |
| [pico_weather](../examples/rp2/pico_weather/pico_weather.c) | [Pocket weather station](../examples/rp2/pico_weather/pico_weather.circuit.json) | rp2350 | How do signed fractions appear on the OLED? |
| [pwm_probe](../examples/rp2/pwm_probe/pwm_probe.c) | [Quarter moon and gibbous moon](../examples/rp2/pwm_probe/pwm_probe.circuit.json) | rp2040 | Which moon holds more charge? |
| [sdk_startup](../examples/rp2/sdk_startup/sdk_startup.c) | [First light at 115200](../examples/rp2/sdk_startup/sdk_startup.circuit.json) | rp2350 | How long do 23 UART frames take? |
| [sleep_timers](../examples/rp2/sleep_timers/sleep_timers.c) | [Alarm clock race](../examples/rp2/sleep_timers/sleep_timers.circuit.json) | rp2350 | Which alarm reaches a sleeping core first? |
| [thumb_return](../examples/rp2/thumb_return/thumb_return.c) | [Return ticket](../examples/rp2/thumb_return/thumb_return.circuit.json) | rp2350 | Did the processor return to the next instruction? |
| [uart_echo](../examples/rp2/uart_echo/uart_echo.c) | [The shouting tunnel](../examples/rp2/uart_echo/uart_echo.circuit.json) | rp2040 | Can a lowercase word come back louder? |
| [uart_tx_irq](../examples/rp2/uart_tx_irq/uart_tx_irq.c) | [The 16-byte boomerang](../examples/rp2/uart_tx_irq/uart_tx_irq.circuit.json) | rp2040 | How many copies return from the FIFO? |
| [watchdog](../examples/rp2/watchdog/watchdog.c) | [Feed the dragon](../examples/rp2/watchdog/watchdog.circuit.json) | rp2040 | How many resets will the dragon remember? |

## Protoduino experiments

### 1 Protothreads

| Firmware | Circuit | Target | Question |
| --- | --- | --- | --- |
| [01-pt-wait-one-basic](../libraries/protoduino/examples/1-protothreads/01-pt-wait-one-basic/01-pt-wait-one-basic.ino) | [Three little runners](../libraries/protoduino/examples/1-protothreads/01-pt-wait-one-basic/01-pt-wait-one-basic.circuit.json) | atmega328p | Which runner gets a second turn first? |
| [02-pt-wait-one-block](../libraries/protoduino/examples/1-protothreads/02-pt-wait-one-block/02-pt-wait-one-block.ino) | [Relay race](../libraries/protoduino/examples/1-protothreads/02-pt-wait-one-block/02-pt-wait-one-block.circuit.json) | atmega328p | Can one block hold two steps together? |
| [03-pt-wait-until-while](../libraries/protoduino/examples/1-protothreads/03-pt-wait-until-while/03-pt-wait-until-while.ino) | [Traffic lights](../libraries/protoduino/examples/1-protothreads/03-pt-wait-until-while/03-pt-wait-until-while.circuit.json) | atmega328p | How do until and while differ? |
| [04-pt-finally-basic](../libraries/protoduino/examples/1-protothreads/04-pt-finally-basic/04-pt-finally-basic.ino) | [The last word](../libraries/protoduino/examples/1-protothreads/04-pt-finally-basic/04-pt-finally-basic.circuit.json) | atmega328p | Does cleanup get a turn when the thread stops? |
| [05-pt-finally-extended](../libraries/protoduino/examples/1-protothreads/05-pt-finally-extended/05-pt-finally-extended.ino) | [Second curtain call](../libraries/protoduino/examples/1-protothreads/05-pt-finally-extended/05-pt-finally-extended.circuit.json) | atmega328p | Can cleanup itself take several turns? |
| [06-pt-catch-basic](../libraries/protoduino/examples/1-protothreads/06-pt-catch-basic/06-pt-catch-basic.ino) | [Catch me if you can](../libraries/protoduino/examples/1-protothreads/06-pt-catch-basic/06-pt-catch-basic.circuit.json) | atmega328p | Where does control go after a catch? |
| [07-pt-yield-basic](../libraries/protoduino/examples/1-protothreads/07-pt-yield-basic/07-pt-yield-basic.ino) | [The value pump](../libraries/protoduino/examples/1-protothreads/07-pt-yield-basic/07-pt-yield-basic.circuit.json) | atmega328p | Can one call produce a whole sequence? |
| [08-pt-yield-foreach](../libraries/protoduino/examples/1-protothreads/08-pt-yield-foreach/08-pt-yield-foreach.ino) | [The iterator parade](../libraries/protoduino/examples/1-protothreads/08-pt-yield-foreach/08-pt-yield-foreach.circuit.json) | atmega328p | Who resumes the iterator after each value? |
| [09-pt-sem-buffer](../libraries/protoduino/examples/1-protothreads/09-pt-sem-buffer/09-pt-sem-buffer.ino) | [The hungry buffer](../libraries/protoduino/examples/1-protothreads/09-pt-sem-buffer/09-pt-sem-buffer.circuit.json) | atmega328p | Can an item be consumed before it is produced? |
| [10-pt-wait-for-timer](../libraries/protoduino/examples/1-protothreads/10-pt-wait-for-timer/10-pt-wait-for-timer.ino) | [Five-second detective](../libraries/protoduino/examples/1-protothreads/10-pt-wait-for-timer/10-pt-wait-for-timer.circuit.json) | atmega328p | When does timer 2 start counting? |

### 2 Library

| Firmware | Circuit | Target | Question |
| --- | --- | --- | --- |
| [11-lib-ringb8-basic](../libraries/protoduino/examples/2-library/11-lib-ringb8-basic/11-lib-ringb8-basic.ino) | [Ring road](../libraries/protoduino/examples/2-library/11-lib-ringb8-basic/11-lib-ringb8-basic.circuit.json) | atmega328p | What happens when the head reaches the end? |
| [12-sys-uart-echo](../libraries/protoduino/examples/2-library/12-sys-uart-echo/12-sys-uart-echo.ino) | [The mirror pool](../libraries/protoduino/examples/2-library/12-sys-uart-echo/12-sys-uart-echo.circuit.json) | atmega328p | How many bytes does one accented letter send? |
| [13-pt-basic-echo](../libraries/protoduino/examples/2-library/13-pt-basic-echo/13-pt-basic-echo.ino) | [Escape room](../libraries/protoduino/examples/2-library/13-pt-basic-echo/13-pt-basic-echo.circuit.json) | atmega328p | What does the keyboard send for an arrow? |
| [14-bus-pins](../libraries/protoduino/examples/2-library/14-bus-pins/14-bus-pins.ino) | [SPI tag team](../libraries/protoduino/examples/2-library/14-bus-pins/14-bus-pins.circuit.json) | atmega328p | Can both active-low chip selects take turns? |

### 3 Processes

| Firmware | Circuit | Target | Question |
| --- | --- | --- | --- |
| [20-process-basic](../libraries/protoduino/examples/3-processes/20-process-basic/20-process-basic.ino) | [The tiny command desk](../libraries/protoduino/examples/3-processes/20-process-basic/20-process-basic.circuit.json) | atmega328p | When does the command become a line? |
| [22-process-serial](../libraries/protoduino/examples/3-processes/22-process-serial/22-process-serial.ino) | [Capital city](../libraries/protoduino/examples/3-processes/22-process-serial/22-process-serial.circuit.json) | atmega2560 | Which bit changes when a becomes A? |

### 4 Modules

| Firmware | Circuit | Target | Question |
| --- | --- | --- | --- |
| [30-ticker-blink](../libraries/protoduino/examples/4-modules/30-ticker-blink/30-ticker-blink.ino) | [The half-second heartbeat](../libraries/protoduino/examples/4-modules/30-ticker-blink/30-ticker-blink.circuit.json) | atmega328p | Does the LED toggle or pulse for every byte? |
| [31-filter](../libraries/protoduino/examples/4-modules/31-filter/31-filter.ino) | [The caps lock factory](../libraries/protoduino/examples/4-modules/31-filter/31-filter.circuit.json) | atmega328p | Can a module replace the process in lesson 22? |
| [32-sensor](../libraries/protoduino/examples/4-modules/32-sensor/32-sensor.ino) | [Supply inspector](../libraries/protoduino/examples/4-modules/32-sensor/32-sensor.circuit.json) | atmega328p | What voltage does the chip think it is running on? |
| [33-your-own-module](../libraries/protoduino/examples/4-modules/33-your-own-module/33-your-own-module.ino) | [Dot matrix printer](../libraries/protoduino/examples/4-modules/33-your-own-module/33-your-own-module.circuit.json) | atmega328p | What does the dots module do with a digit? |
| [34-regex](../libraries/protoduino/examples/4-modules/34-regex/34-regex.ino) | [Frost detector](../libraries/protoduino/examples/4-modules/34-regex/34-regex.circuit.json) | atmega2560 | Which temperature record passes the regex? |
| [35-shared-adc](../libraries/protoduino/examples/4-modules/35-shared-adc/35-shared-adc.ino) | [Artificial sunrise](../libraries/protoduino/examples/4-modules/35-shared-adc/35-shared-adc.circuit.json) | atmega328p | When does the porch light change state? |
| [36-button](../libraries/protoduino/examples/4-modules/36-button/36-button.ino) | [Button drummer](../libraries/protoduino/examples/4-modules/36-button/36-button.circuit.json) | atmega328p | How long before a press reaches the lamp? |
| [37-i2c](../libraries/protoduino/examples/4-modules/37-i2c/37-i2c.ino) | [Thermometer in a byte](../libraries/protoduino/examples/4-modules/37-i2c/37-i2c.circuit.json) | atmega328p | Which bytes make the degree sign? |
| [38-spi](../libraries/protoduino/examples/4-modules/38-spi/38-spi.ino) | [A check mark in three acts](../libraries/protoduino/examples/4-modules/38-spi/38-spi.circuit.json) | atmega328p | How many bytes draw the tick after SPI? |
| [39-records](../libraries/protoduino/examples/4-modules/39-records/39-records.ino) | [Ticket booth](../libraries/protoduino/examples/4-modules/39-records/39-records.circuit.json) | atmega328p | Does one character always cost one byte? |
| [39a-pi](../libraries/protoduino/examples/4-modules/39a-pi/39a-pi.ino) | [Cool under pressure](../libraries/protoduino/examples/4-modules/39a-pi/39a-pi.circuit.json) | atmega328p | When does the controller reach its limit? |

### 5 Systems

| Firmware | Circuit | Target | Question |
| --- | --- | --- | --- |
| [40-shell](../libraries/protoduino/examples/5-systems/40-shell/40-shell.ino) | [Mission control](../libraries/protoduino/examples/5-systems/40-shell/40-shell.circuit.json) | atmega328p | Can a command make a lamp blink? |
| [41-shell-tiny85](../libraries/protoduino/examples/5-systems/41-shell-tiny85/41-shell-tiny85.ino) | [Shell in a nutshell](../libraries/protoduino/examples/5-systems/41-shell-tiny85/41-shell-tiny85.circuit.json) | attiny85 | How much shell fits on eight pins? |
| [42-shell-loader](../libraries/protoduino/examples/5-systems/42-shell-loader/42-shell-loader.ino) | [Empty hangars](../libraries/protoduino/examples/5-systems/42-shell-loader/42-shell-loader.circuit.json) | atmega328p | How many slots are ready for a module? |
| [43-monitor](../libraries/protoduino/examples/5-systems/43-monitor/43-monitor.ino) | [Control tower](../libraries/protoduino/examples/5-systems/43-monitor/43-monitor.circuit.json) | atmega328p | Who can observe a pipeline? |
| [44-settings](../libraries/protoduino/examples/5-systems/44-settings/44-settings.ino) | [Stored rhythm](../libraries/protoduino/examples/5-systems/44-settings/44-settings.circuit.json) | atmega328p | How long is the light on with the default settings? |
| [45-messages](../libraries/protoduino/examples/5-systems/45-messages/45-messages.ino) | [Weather newsroom](../libraries/protoduino/examples/5-systems/45-messages/45-messages.circuit.json) | atmega2560 | Can one report reach two desks? |
| [46-shell-lab](../libraries/protoduino/examples/5-systems/46-shell-lab/46-shell-lab.ino) | [The ticker workshop](../libraries/protoduino/examples/5-systems/46-shell-lab/46-shell-lab.circuit.json) | atmega2560 | Can two tickers run at different speeds? |
| [47-environment](../libraries/protoduino/examples/5-systems/47-environment/47-environment.ino) | [Greenhouse display](../libraries/protoduino/examples/5-systems/47-environment/47-environment.circuit.json) | atmega2560 | Can a display and sensor take turns on one bus? |
| [48-streams](../libraries/protoduino/examples/5-systems/48-streams/48-streams.ino) | [Signals at sea](../libraries/protoduino/examples/5-systems/48-streams/48-streams.circuit.json) | atmega2560 | What happens to a sentence with a bad checksum? |
| [49-topics](../libraries/protoduino/examples/5-systems/49-topics/49-topics.ino) | [Radio club](../libraries/protoduino/examples/5-systems/49-topics/49-topics.circuit.json) | atmega2560 | Can topic 8 stay out of topic 7? |

### 6 ATtiny

| Firmware | Circuit | Target | Question |
| --- | --- | --- | --- |
| [50-port](../libraries/protoduino/examples/6-attiny/50-port/50-port.ino) | [The tiny gatekeeper](../libraries/protoduino/examples/6-attiny/50-port/50-port.circuit.json) | attiny85 | What does the port send after a power-on? |
| [51-keeper](../libraries/protoduino/examples/6-attiny/51-keeper/51-keeper.ino) | [Heartbeat guardian](../libraries/protoduino/examples/6-attiny/51-keeper/51-keeper.circuit.json) | attiny85 | Can a steady heartbeat keep reset released? |
| [52-sentinel](../libraries/protoduino/examples/6-attiny/52-sentinel/52-sentinel.ino) | [Sleeping sentinel](../libraries/protoduino/examples/6-attiny/52-sentinel/52-sentinel.circuit.json) | attiny85 | Can the sleeping logger answer without a text shell? |
| [53-regulator](../libraries/protoduino/examples/6-attiny/53-regulator/53-regulator.ino) | [A fan for the greenhouse](../libraries/protoduino/examples/6-attiny/53-regulator/53-regulator.circuit.json) | attiny85 | How does the duty cycle depend on the sensor? |
| [54-notify](../libraries/protoduino/examples/6-attiny/54-notify/54-notify.ino) | [One bell, two doors](../libraries/protoduino/examples/6-attiny/54-notify/54-notify.circuit.json) | attiny85 | Can two listeners hear the same startup post? |

### 7 Text UI

| Firmware | Circuit | Target | Question |
| --- | --- | --- | --- |
| [21-process-mcurses](../libraries/protoduino/examples/7-text-ui/21-process-mcurses/21-process-mcurses.ino) | [Cursor playground](../libraries/protoduino/examples/7-text-ui/21-process-mcurses/21-process-mcurses.circuit.json) | atmega2560 | Can a key move the cursor without printing text? |
| [22-tui-render](../libraries/protoduino/examples/7-text-ui/22-tui-render/22-tui-render.ino) | [Painting with bytes](../libraries/protoduino/examples/7-text-ui/22-tui-render/22-tui-render.circuit.json) | atmega2560 | Which bytes paint the screen and which move the pen? |
| [23-ansi-parser](../libraries/protoduino/examples/7-text-ui/23-ansi-parser/23-ansi-parser.ino) | [Escape decoder](../libraries/protoduino/examples/7-text-ui/23-ansi-parser/23-ansi-parser.circuit.json) | atmega2560 | How many states does one function key visit? |
| [24-ansi-keys](../libraries/protoduino/examples/7-text-ui/24-ansi-keys/24-ansi-keys.ino) | [Keyboard detective](../libraries/protoduino/examples/7-text-ui/24-ansi-keys/24-ansi-keys.circuit.json) | atmega2560 | Can two escape sequences mean the same key? |
| [25-tui-robust](../libraries/protoduino/examples/7-text-ui/25-tui-robust/25-tui-robust.ino) | [Pressure chamber](../libraries/protoduino/examples/7-text-ui/25-tui-robust/25-tui-robust.circuit.json) | atmega2560 | What happens if the transmitter stops draining? |
| [26-rune-conformance](../libraries/protoduino/examples/7-text-ui/26-rune-conformance/26-rune-conformance.ino) | [Rune atlas](../libraries/protoduino/examples/7-text-ui/26-rune-conformance/26-rune-conformance.circuit.json) | atmega2560 | Do all Unicode code points take the same space? |
| [27-regex](../libraries/protoduino/examples/7-text-ui/27-regex/27-regex.ino) | [Rune hunter](../libraries/protoduino/examples/7-text-ui/27-regex/27-regex.circuit.json) | atmega2560 | Can a UTF-8 matcher step over a whole emoji? |
| [28-regex-backtrack](../libraries/protoduino/examples/7-text-ui/28-regex-backtrack/28-regex-backtrack.ino) | [The mirror maze](../libraries/protoduino/examples/7-text-ui/28-regex-backtrack/28-regex-backtrack.circuit.json) | atmega2560 | Can a capture match the same word twice? |
| [29-tui-canvas](../libraries/protoduino/examples/7-text-ui/29-tui-canvas/29-tui-canvas.ino) | [One frame at a time](../libraries/protoduino/examples/7-text-ui/29-tui-canvas/29-tui-canvas.circuit.json) | atmega2560 | How much work goes into a canvas row? |

### 8 Multicore

| Firmware | Circuit | Target | Question |
| --- | --- | --- | --- |
| [60-two-cores](../libraries/protoduino/examples/8-multicore/60-two-cores/60-two-cores.ino) | [Pico duet](../libraries/protoduino/examples/8-multicore/60-two-cores/60-two-cores.circuit.json) | rp2040 | Can one core run a shell while the other blinks? |
| [61-cross-core](../libraries/protoduino/examples/8-multicore/61-cross-core/61-cross-core.ino) | [Across the silicon bridge](../libraries/protoduino/examples/8-multicore/61-cross-core/61-cross-core.circuit.json) | rp2350 | Did every event make the crossing? |
