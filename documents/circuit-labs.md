# Touch, robotics and machine learning

Can a car with a slipping wheel still draw the right map? Can a neural
network tell an 8 from a 0 if the middle segment breaks? These 21 experiments
let you change the input, run the firmware again and inspect its decisions.
The project links below credit the ideas behind these original simulations.

## Start with the missing step

[Watch the car draw its map in eight seconds](https://jklarenbeek.github.io/protosim/assets/circuit-cartographer.mp4).
The replay uses 14,667 samples from the simulation. The bright block on the
OLED is the car, hollow squares are walls and the larger dots mark its trail.

![A simulated Uno drawing the east wall and two interior obstacles on the OLED](circuit-cartographer.png)

Open the [`cartographer`](../examples/cartographer/cartographer.circuit.json)
circuit with the [desktop editor](circuits.md#desktop-circuit-editor).
Run these commands from the Protosim checkout.

```sh
make -j4 GUI=1
make -C examples
python3 scripts/circuit-examples.py --example cartographer --open
```

1. Press F2. Look for `scan correction` and `loop steps 29 fixes 1 pose 1,1`.
   The home lamp comes on when the robot crosses the starting tape.
2. Return with F2. Select **Slip**, change the voltage from 5 to 0 and
   press Return. The simulation restarts. Predict which walls will move.
3. Compare the maps in the terminal. The route takes 28 steps and needs no
   correction. Every mapped wall stays in place. The four unobserved
   corners remain blank.

The [Arduino mapping car](https://hackaday.com/2026/10/28/slam-navigation-for-an-arduino-powered-car/) inspired this small example of
simultaneous localisation and mapping (SLAM). The [firmware](../examples/cartographer/cartographer.c)
starts with an empty 12 × 8 grid and a known heading. A simulated chassis
supplies four cardinal ranges and a floor mark. A left-wall follower steers.
With **Slip** high, the fifth move fails but odometry advances. When a scan
contradicts the map, the estimator checks the four neighbouring poses
before drawing new walls. The virtual room is confined to the chassis code.
Try moving an obstacle in `blocked()` and rebuilding with
`make -C examples cartographer`. The estimator can report `lost` if a
one-cell correction cannot explain the scan. Servo motion, ultrasonic
echo timing and uncertain heading are outside this model.

### Try another experiment

Use the short names below with `--example`. Click a probe label to choose
a net. Click the scope to inspect a moment in the replay. Use **F2** for
serial output and **F3** in the terminal to restart with live keyboard input.
Enter component values in SI units, for example `2.2e-7` for 220 nF.
Use Ctrl+Z to undo an edit. Save only if you want to change the JSON file.

For a headless run, use a fresh directory. The binary file contains the
actual UART bytes. Each JSON Lines trace starts with its signal names.

```sh
python3 scripts/circuit-examples.py --example touche --run --record build/leaf
cat build/leaf/touche-touche.bin
python3 -B tests/test_circuit_labs.py
```

The [lesson index](circuit-lessons.md#touch-robotics-and-control) links
each circuit to its source. All use a 16 MHz ATmega328P. Use the default
worker for the full set. Passive networks need `ANALOG=1`. I²C devices
including the OLED need `BUS=1`. The examples use virtual inputs and
loads. They are teaching models, with no board or body connection required.

## Touch three ways

![The measured ADC waveform grows and shrinks as the drive frequency sweeps past resonance](circuit-touche.png)

**[`touche`](../examples/touche/touche.circuit.json) · Sweep the frequency.** Inspired by
[Touché for Arduino](https://www.instructables.com/Touche-for-Arduino-Advanced-touch-sensing/). PB1 drives a series circuit at 15
frequencies from 1,100 through 3,200 Hz. ADC0 measures the peak-to-peak
swing across a biased shunt after a settling period. Look at the widest
part of the blue envelope. With a 47 mH coil, changing **Leaf** from
100 nF to 220 nF moves the measured peak from 2,300 to 1,550 Hz and
lights the touch indicator. Compare with `1 / (2π √(LC))`. The frequency
and capacitance scales make the sweep easy to inspect.

**[`proximity`](../examples/proximity/proximity.circuit.json) · Reject drift.** The
[long-range capacitive sensor discussion](https://forum.arduino.cc/t/long-range-capacitive-proximity-sensor-for-human-body-detection/62633) raises the question
of distinguishing a small change from background drift. Two 1 MΩ resistors
charge two 100 pF pads together. Timer1 compares their half-supply crossing
times in 0.5 µs units. A clock switches **Hand** into the sensing path.
At 50 pF, look for alternating `present` and `clear` messages. At 5 pF
the lamp stays dark. Raise both resistances by 10% and repeat. Filtering
and separate on/off thresholds suppress chatter. The input describes
capacitance, so no detection distance is implied.

**[`foil`](../examples/foil/foil.circuit.json) · Play a chord.** In the spirit of
[paper and foil keys](https://hackaday.com/2015/11/30/conjuring-capacitive-touch-sensors-from-paper-and-aluminum-foil/), read 12 simultaneous keys over I²C.
The lesson starts on A, E and H, then adds L. Connect in the terminal
and use lowercase `a` through `l` to toggle individual keys. Space
restores the original chord. The [MPR121 register map](https://cdn.sparkfun.com/assets/8/5/c/b/6/MPR121.pdf)
defines the two touch-status bytes. A memory device at `0x5A` supplies
these bytes. Firmware combines them with the keyboard mask. Electrode
calibration, raw capacitance and the controller's filters are omitted.

## A shell, a sprint and a clock

**[`tinyunix`](../examples/tinyunix/tinyunix.circuit.json) · Turn a file into a program.** Inspired by
[KernelUNO](https://github.com/Arc1011/KernelUNO), this [RAM shell](../examples/tinyunix/tinyunix.c)
has eight entries shared by files and directories. Use F2 and F3 to start
fresh, then enter one command per line.

```text
mkdir lab
cd lab
echo write 1;read;adc > go
cat go
run go
```

The pin reads 1, the ADC reads about 654 at 3.2 V and the D13 lamp lights.
Try `write 0` and run the file again. Use `help` for more commands.
Names fit nine bytes, contents fit 63. A script runs from a snapshot
and cannot call another script. Reset clears the entire file system.
Set `SLOTS` to 1–12 at compile time. All files remain in AVR RAM.

**[`pinrace`](../examples/pinrace/pinrace.circuit.json) · Measure the cost of a pin number.** Try the
[Arduino speed experiment](https://hackaday.com/2025/05/18/speed-up-arduino-with-clever-coding/) on PB5. Each burst has 32 complete
pulses. Timer1 runs at the CPU clock. These are simulated cycle counts
for the whole burst, including the loop and timer overhead.

| Build | Runtime pin | Fixed bit | Unrolled AVR OUT |
| --- | ---: | ---: | ---: |
| Standalone C, avr-gcc 15.3 | 3,746 | 226 | 70 |
| Arduino AVR core 1.8.6, avr-gcc 7.3 | 3,810 | 226 | 66 |

The first build uses a small runtime port lookup. The second calls the
core's `digitalWrite`. The unrolled version spends more flash and writes
the whole port from precomputed values. Other simultaneous changes on
that port can be lost. Reproduce the Arduino row with the Uno core installed.

```sh
mkdir -p build/Pinrace
cp examples/circuits/lab.h build/Pinrace/
sed 's,../circuits/lab.h,lab.h,' examples/pinrace/pinrace.c > build/Pinrace/pinrace.c
touch build/Pinrace/Pinrace.ino
arduino-cli compile --fqbn arduino:avr:uno --output-dir build/race build/Pinrace
bin/protosim-circuit examples/pinrace/pinrace.circuit.json build/race/Pinrace.ino.elf
```

**[`madclock`](../examples/madclock/madclock.circuit.json) · Reverse the field.** The
[runaway clock](https://hackaday.com/2025/03/09/clock-mechanism-goes-crazy-for-arduino/) uses a polarised drive. Follow current through
**Coil** as PB0 and PB1 exchange roles every tick. The winding model
has 1.8 H and 1,800 Ω. Increasing **Tempo** lengthens the rest between
opposite 2 ms pulses. The current crosses both +2 and −2 mA.
The electrical model ends at the winding, before the rotor and gears.

## Balance, lose power and try again

![The OLED traces an eight-degree lean, a return to centre and the small bump halfway through the run](circuit-balance.png)

**[`balance`](../examples/balance/balance.circuit.json) · Catch a fall.** Start with the [two-wheel balancing robot](https://hackaday.io/project/202589-arduino-two-weel-self-balancing-robot).
At the default **Lean** of 2.67 V, the robot starts 8° from vertical.
The trace on the OLED shows its tilt. Forward and reverse pulses on PB0
and PB1 show the controller's response. Halfway through, a bump adds
22°/s. At the default **Gain** of 3 V the final angle is
−0.239°. Reduce it to 0.5 V and watch the robot fall.

**[`brownout`](../examples/brownout/brownout.circuit.json) · Find the limit.** The
[second balance project](https://hackaday.com/2021/09/20/self-balancing-robot-needs-a-little-work/) suggests a different experiment.
Hold the controller settings fixed and limit the available motor
acceleration. With **Battery** at 0.5 V the simulated wheels catch a 4° lean but
lose a 6° lean. At 5 V they catch all six trials through 12°. F2 shows the
results and the count of steps at full drive. The OLED repeats the 8° trial.

Both run [the same inverted pendulum model](../examples/circuits/pendulum.h)
on the Uno. Each step represents 10 ms in the model. The replay runs at
the speed of the firmware, so the 128 steps represent 1.28 s of motion.
A complementary filter integrates a quantised gyro reading and corrects
it using an accelerometer estimate. The PID controller pauses integration
when the drive saturates. Tune `KI` and `KD` separately. The sensor readings,
battery limit and chassis are mathematical models. The pins and OLED
receive actual firmware output.

## Can heat lift a weight?

**[`knudsen`](../examples/knudsen/knudsen.circuit.json) · Reverse a pressure difference.** Inspired by the
[solid-state air pump](https://hackaday.com/2026/12/12/solid-state-pump-can-pump-air-and-some-iron/). A pulsed heater charges an RC network
that represents thermal inertia. ADC readings map to 293–373 K. The
[firmware](../examples/knudsen/knudsen.c) uses the ideal free-molecular
no-flow pressure ratio `√(T_hot / T_cold)` as its target, then applies
a delay and a leak. See the [thermal transpiration paper](https://gianchandani.engin.umich.edu/wp-content/uploads/sites/360/2018/01/APL_Thermal_Transpiration_in_Zeolites.pdf)
for the underlying effect.

At the default **Load** of 1.67 V, about 500 g, a virtual 10 cm² piston
lifts, releases and lifts again. F2 reports a peak of about 9.6 kPa above
ambient. Set **Load** to 5 V for 1,500 g. The piston stays down. Restore
the load and set **Cold** to 5 V. Watch the pressure sign indicator.
Change `AREA_CM2` to explore how force scales with area. These numbers
illustrate the model only. They do not predict the capacity of an
aerogel pump or account for pore geometry and material properties.

## Train on the Uno

![The OLED shows a seven-segment 9 next to the predicted 9, with the binary output on four pins](circuit-digits.png)

**[`learn`](../examples/learn/learn.circuit.json) · Watch error rise and fall.** The
[DIY Life demonstration](https://the-diy-life.com/running-an-artificial-neural-network-on-an-arduino-uno/) and
[Hobbizine tutorial](http://robotics.hobbizine.com/arduinoann.html) explore learning digits from seven
segments. Seven inputs feed eight hidden units and four binary outputs.
In this run the worst output error rises from 93 to 113 after the second
pass. It falls to 16 by pass 16. The firmware then checks all ten known
digits. Each bar on the OLED represents one pass.

**[`digits`](../examples/digits/digits.circuit.json) · Take away evidence.** The network trains from scratch on
the intact digits. The left display shows the observed segments and the
right one shows the predicted digit. With **Fault** at 0 V the network gets
all ten right. At 5 V the middle bar fails. An 8 becomes mask 63, exactly
the input for a 0. The UART prints `8 63 0`. Correct answers on the
training set tell us little about an unfamiliar fault.

**[`lightbot`](../examples/lightbot/lightbot.circuit.json) · Hide from the light.** In this adaptation of the
[neural network robot](https://www.instructables.com/Arduino-Neural-Network-Robot/), four eyes drive two wheel enables.
A 4–8–2 network learns all 16 binary lighting patterns. Voltages above
half the supply count as bright. Use **SightL** and **FrontL** on one
side and **SightR** and **FrontR** on the other.

| Left pair | Right pair | Result |
| --- | --- | --- |
| 4 V | 1 V | Left wheel on, turn right |
| 1 V | 4 V | Right wheel on, turn left |
| 1 V | 1 V | Drive forward |
| 4 V | 4 V | Stop |

The [shared trainer](../examples/circuits/net.h) uses fixed-point
backpropagation. It shuffles examples with a repeatable seed, clips
activation to ±64 and updates bounded weights on the AVR. No weights
are downloaded. The default limit is 64 epochs. Each lab supplies its
own dimensions and training pairs. Try reducing `EPOCHS` to 4, rebuilding
and watching for `training limit` before drawing conclusions about accuracy.

## Eight robots with no firmware in the control loop

![The solar engine capacitor charges to 2.4 V, then discharges through the motor until the trigger releases](circuit-beam.png)

The [BEAM circuit library](http://solarbotics.net/library/circuits/bot.html) groups robots by behaviour.
Here the circuitry determines when each motor or lamp gets power.
The editor still needs a clock, so all eight schematics share a
[passive meter](../examples/beam/beam.c) on ADC0 and ADC1. The AVR prints
millivolts on UART and drives no actuator. Resistances represent light
levels, lamps show resistive loads and arrows show signed current.
The model stops at the electrical terminals. There is no wheel traction
or mechanical animation in these eight experiments.

```sh
make -C examples beam
python3 scripts/circuit-examples.py --example beamant --open
```

| Example | Change one thing | Watch for |
| --- | --- | --- |
| [`beam`](../examples/beam/beam.circuit.json) · [Appetizer](https://www.robotroom.com/Appetizer.html) | Double **Tank** to `2e-5` F. | Fewer motor pulses. The switch closes at 2.4 V and opens at 1.2 V. With **Panel** at 2 V it never fires. |
| [`solarroller`](../examples/beam/solarroller.circuit.json) | Raise **Rotor** from 0.01 to 0.1 H. | Winding current persists after switch-off. The **Return** diode carries the flyback current. |
| [`pummer`](../examples/beam/pummer.circuit.json) | Double **Tank** to `9.4e-5` F. | The reservoir charges during daylight. At dusk stored energy powers the flash. |
| [`photopopper`](../examples/beam/photopopper.circuit.json) | Reduce **SunR** to 1,200 Ω. | The right eye charges faster. Count motor bursts on each side. |
| [`head`](../examples/beam/head.circuit.json) | Exchange **EyeL** and **EyeR**, then make them equal. | Current through **Neck** reverses, then falls to zero. |
| [`walker`](../examples/beam/walker.circuit.json) | Increase **Pace** to 4,700 Ω. | One oscillator and a second switch drive the two feet in alternating phases at a slower pace. |
| [`beamant`](../examples/beam/beamant.circuit.json) · [Junkbots special project](http://junkbots.solarbotics.com/_specialproject/) | Double **Hold** to `2e-6` F. | Both motors reverse on contact. Charge in **Hold** prolongs reversal after the feeler opens. |
| [`pet`](../examples/beam/pet.circuit.json) · [Robot pet](https://www.hackster.io/news/building-a-robot-pet-without-a-microcontroller-d14fe431e6e1) | Lower **Link** from 8,200 to 330 Ω. | Two light-driven oscillators exchange charge. Compare the spacing of their pulses. |

To make your own, choose **Schmitt** on the second palette. Wire the two
contacts into the load and connect **Sense** to the control net. The
[component reference](circuits.md#circuit-json-01) describes how the
switch remembers its state between thresholds.
