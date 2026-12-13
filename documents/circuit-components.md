# Circuit components and datasheets

Start with a temperature reading. The simulated Uno asks a TMP102 for two
bytes, selects a colour, writes the reading to UART and draws the thermometer
on an OLED. Change the temperature, then compare all three outputs.

![An Uno displays 23.5 °C while the green die conducts](circuit-weather.png)

From the Protosim checkout, follow the [build instructions](circuits.md#desktop-circuit-editor)
and run these commands.

```sh
make -j4 GUI=1
make -C examples
python3 scripts/circuit-examples.py --example weather --open
```

Select **TMP102**, click **Temp (°C)**, type `-6.25` and press Enter.
This restarts the simulation. The [firmware](../examples/weather/station.h)
rounds the result to −6.3 °C. Watch the green die turn off and the blue
one turn on. Press F2 to read the UART reply, then F2 again to return.
Pause and scrub the scope to watch the display fill page by page.

Why is the green current about 8.70 mA at 23.5 °C? The output is at
5 V and the green die has a 3 V knee. Divide the remaining 2 V by the
220 Ω series resistor plus the 10 Ω slope resistance. Select **Aurora** and set
**Each (Ω)** to 470. Predict the new current, then check its magnitude
in the inspector. Current leaving the common cathode has a negative sign.

For Pico and Pico 2, build the [RP2 examples](../examples/rp2/build.sh).
The [Pico lesson](../examples/rp2/pico_weather/pico_weather.circuit.json)
selects RP2350. Pass the RP2040 ELF directly to run the same circuit on
the original Pico.

```sh
python3 scripts/circuit-examples.py --example pico_weather --open
bin/protosim-circuit examples/rp2/pico_weather/pico_weather.circuit.json examples/rp2/out/rp2040/pico_weather.elf
```

## Choosing parts

The selection from [SparkFun Originals](https://www.sparkfun.com/special-categories/sparkfun-originals.html)
and [Seeed Studio](https://www.seeedstudio.com/) covers four common tasks.
Read a sensor, switch a load, send timed data and draw a result. The
[discrete semiconductor kit](https://learn.sparkfun.com/tutorials/discrete-semiconductor-kit-identification-guide/kit-contents)
informed the choice of complementary transistors. The
[Qwiic temperature sensor](https://www.sparkfun.com/sparkfun-digital-temperature-sensor-tmp102-qwiic.html)
and [Grove thermistor](https://wiki.seeedstudio.com/Grove-Temperature_Sensor_V1.2/)
let students compare I²C with an ADC using the same quantity.

Select **Parts 1/2** or scroll on the left palette. The second page has
14 new models. Click a component, then the canvas. Click an existing
terminal and then its destination to connect the two. I²C devices attach
to controllers and appear to the right of the circuit. Click a device to
edit the port or address. Delete removes the selection. Undo restores it.

Use the [schema](../schemas/protosim-circuit.schema.json) for field types
and the [worker](circuits.md#circuit-json-01) for electrical checks.
The parameters below are nominal teaching approximations. The linked
data sheets give the manufacturer's test conditions, ranges and limits.
No thermal failure, optical calibration, reverse recovery or parasitic
charge model is included. Physical board measurements remain a separate task.

## Switch a load

![A Schottky diode conducts after the MOSFET switches off](circuit-flyback.png)

```sh
python3 scripts/circuit-examples.py --example terrarium --open
bin/protosim-circuit examples/circuits/bipolar.circuit.json examples/terrarium/terrarium.elf
mkdir -p build/circuit
avr-gcc -mmcu=atmega328p -Os examples/circuits/feedback.c -o build/circuit/feedback.elf
bin/protosim-circuit examples/circuits/hold.circuit.json build/circuit/feedback.elf
```

In [Terrarium](../examples/terrarium/terrarium.circuit.json), the
[firmware](../examples/terrarium/terrarium.c) reads ADC0 and pulses
PB1. Select the NTC and compare 5 and 32 °C. The higher temperature
brings the divider output up and increases on-time. At switch-off the
inductor still carries current. D1 conducts back into VCC and the
drain briefly rises above the supply. Read its peak with the scope.
The coil and winding resistance model an electrical load only.

At 32 °C in the recorded Uno example, D1 carries about 65.5 mA at
0.750 ms. Its model gives a drop of 0.25 V + 0.35 Ω × 0.0655 A.
Add the 5 V supply to predict 5.273 V at the drain. Try the same
calculation closer to the falling edge, where the peak reaches 5.282 V.

In [Fire and ice](../examples/circuits/bipolar.circuit.json), both lamps
share a control signal. Increase one base resistor to 220 kΩ. Compare
the current through the base resistor with the collector current in the
inspector. In [Catch a charge](../examples/circuits/hold.circuit.json),
the P-channel MOSFET turns on with a low gate. D1 blocks current from
flowing back into the switch and Z1 limits the peak.

| JSON kind | Terminals | Model and data sheet |
| --- | --- | --- |
| `npn`, `pnp` | `a` collector, `b` emitter, `control` base | [2N3904](https://cdn.sparkfun.com/assets/7/9/2/7/6/2N3904.pdf) and [2N3906](https://cdn.sparkfun.com/assets/learn_tutorials/4/2/3/2N3906.PDF). Gain `value` defaults to 100. A 0.65 V base junction with a 100 Ω slope sets base current. A 10 Ω collector slope models saturation. Forward operation only. |
| `nmos`, `pmos` | `a` drain, `b` source, `control` gate | [FQP30N06L](https://cdn.sparkfun.com/datasheets/Components/General/FQP30N06L.pdf) and [NDP6020P](https://cdn.sparkfun.com/datasheets/Components/General%20IC/NDP6020P.pdf). Threshold magnitude `value` defaults to 1.75 or 0.7 V. Channel conductance ramps to 35 mΩ at +5 V or 41 mΩ at −4.5 V gate-to-source. Each has a body diode. |
| `diode` | `a` anode, `b` cathode | [1N4148](https://www.vishay.com/docs/81857/1n4148.pdf). The 0.62 V knee plus an 8 Ω slope gives 0.70 V at 10 mA. |
| `schottky` | Same | [1N5819](https://www.vishay.com/docs/88525/1n5817.pdf). A 0.25 V knee with 0.35 Ω slope. |
| `zener` | Same | [BZX55C3V3](https://www.vishay.com/docs/85604/bzx55.pdf). Reverse reference `value` defaults to 3.3 V at 5 mA with a 15 Ω slope. Forward conduction uses a 0.65 V knee. |
| `ntc` | `a` and `b` are interchangeable | [NCP18WF104F03RC](https://files.seeedstudio.com/wiki/Grove-Temperature_Sensor_V1.2/res/NCP18WF104F03RC.pdf). 100 kΩ at 25 °C with a 4275 K beta approximation. Set `value` in °C, from −40 through 125. |

A controlled part measures the potential difference to its emitter or
source. Connecting the gate to a net named `gate` does not drive it.
Connect a GPIO, switch or source to that net. The nodal solver allows up
to 64 iterations per step. It updates inductor current and capacitor
voltage only after convergence. It reports an error on failure. Use
smaller ticks to check time resolution.

## Mix light

![Three clocks and an independent white channel drive an RGBW LED](circuit-rgbw.png)

```sh
bin/protosim-circuit examples/circuits/prism.circuit.json examples/terrarium/terrarium.elf
python3 scripts/circuit-examples.py --example pixels --open
```

[Moonrise](../examples/circuits/prism.circuit.json) uses three clocks
and a real GPIO. Stop when green and blue conduct. Switch the white
channel on and off by moving the cursor across a PB1 edge. The displayed
hex numbers separate RGB and white.

- **Parallel LEDs.** `rgb` and `rgbw` have a common terminal `a`, default
  cathode. Set `anode` to true for a common anode. Connect each of
  `red`, `green`, `blue` and, for RGBW, `white` to a net. Each die has
  an independent series resistance of `value` Ω. The default 220 Ω is
  part of the virtual module. Set it to zero to use separate external
  resistors. The [SparkFun RGB LED](https://cdn.sparkfun.com/assets/8/a/f/e/8/YSL-R596CR4G3B5W-F12.pdf)
  and [four-die RGBW LED](https://www.quelighting.com/proimage/control_page/qlsp08rgbw.pdf)
  informed the voltage ranges. The simplified model uses a 1.8 V knee for
  red, 3.0 V for the other dies and 10 Ω dynamic resistance. The renderer
  maps the square root of each current fraction to brightness, saturating
  at 20 mA. This mapping is illustrative.
- **Addressable LEDs.** [Firefly parade](../examples/pixels/pixels.circuit.json)
  uses [timed AVR writes](../examples/pixels/pixels.c). Attach a probe to
  `a` for each pixel to view. Index `value` starts at zero. Up to 16
  probes may each select an index between 0 and 1023. Two probes can watch
  the same wire. Each latches its word after a low reset interval.

![One GRB stream and a second RGBW stream](circuit-pixels.png)

| Kind | Format, most significant bit first | Nominal high time for 0 and 1 | Reset low |
| --- | --- | --- | --- |
| [ws2812b](https://cdn.sparkfun.com/datasheets/BreakoutBoards/WS2812B.pdf) | 24-bit GRB | 400 ns, 800 ns | 50 µs |
| [sk6812-rgbw](https://cdn-shop.adafruit.com/product-files/2757/p2757_SK6812RGBW_REV01.pdf) | 32-bit RGBW per revision 01. Use `"order": "grbw"` for GRBW strips. | 300 ns, 600 ns | 80 µs |

The decoder uses cycle-stamped edges, a ±150 ns high-time window and
a 650–1850 ns bit-period check. It ignores incomplete words and invalid
bursts. Reset is observed on the next sample or edge. Use direct GPIO
outputs whose transitions are exposed by the simulator. The probes do
not drive a cascaded output or estimate LED strip supply current.

## I²C modules

The [Qwiic OLED](https://docs.sparkfun.com/SparkFun_Qwiic_OLED_1.3in/hardware_overview/)
uses the SSD1306. Its default address is 0x3D. The examples use
0x3C, the other address supported by the module. Change both the
firmware and the JSON address to use 0x3D. The [Grove 0.96-inch display](https://wiki.seeedstudio.com/Grove-OLED_Display_0.96inch/)
documents compatibility for an [SSD1308](https://files.seeedstudio.com/wiki/Grove_OLED_Display_0.96/resource/SSD1308_1.0.pdf)
variant. Check the actual controller on a module before selecting a driver.
The implemented controller is the SSD1306.

```json
{
  "$circuit": "0.1",
  "vcc": 3.3,
  "components": {},
  "devices": {
    "Air": {"kind":"tmp102","port":0,"address":72,"temperature":23.5},
    "Sky": {"kind":"ssd1306","port":0,"address":60}
  }
}
```

- [TMP102 data sheet](https://cdn.sparkfun.com/assets/2/6/8/0/c/tmp102-Datasheet.pdf).
  Use a unique address from 0x48 to 0x4B. Register 0 returns signed
  sixteenths of a degree, high byte first. The model supports normal and
  extended packing, the register pointer, configuration and limit storage.
  The temperature input defaults to 25 °C. It does not simulate conversion
  time, shutdown, ALERT signalling or thermal lag.
- [SSD1306 data sheet](https://docs.sparkfun.com/SparkFun_Qwiic_OLED_1.3in/assets/board_files/SSD1306.pdf).
  Attach one display per worker at 0x3C or 0x3D. The model accepts I²C
  control bytes, horizontal, vertical and page addressing, display start
  and offset, segment and COM remap, inversion, force-on and blanking.
  The initial orientation is A0/C0. Display RAM survives an MCU reset.
  Hardware scrolling, analog brightness, charge-pump timing, alternate
  panel sizes and SPI operation are outside this model.

I²C simulation takes place at the controller interface. The device port
is independent of the voltage on a GPIO. The 5 V Uno example is a logical
bus simulation. The [SparkFun board](https://docs.sparkfun.com/SparkFun_Qwiic_OLED_1.3in/hardware_overview/#power)
has a 3.3 V supply limit. The simulator does not check supply
compatibility or level shifting.

## Reading traces

Use `--circuit-flow` with `--circuit-trace`. The current column for
a transistor is current into its collector or drain. For colour LEDs it
is signed common-terminal current. Each wire's animation accounts for
its individual lead current, including base current. The inspected signed
value is independent of the electron-motion toggle.

The optional records below precede the sample they affect. Firmware
without these devices retains the previous trace format.

```json
{"$pixel":[1793,"First",255,24,0,0]}
{"$oled":[929440,"Sky",1012,"01"]}
```

The first two fields are the cycle and the JSON identifier. A pixel
record carries red, green, blue and white bytes in that order. For an
OLED, start with 1024 zero bytes. Decode the hex string into bytes and
replace the span at the given offset. For pixel (x,y), read byte
`128 * floor(y/8) + x`, bit `y % 8`. The bytes represent visible pixels
after remap and inversion. The [regression tests](../tests/test_circuit_components.py)
show how to reconstruct a frame and check it against UART data.
