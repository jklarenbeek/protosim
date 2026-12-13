# protosim 🚀

**Run AVR, RP2040 and RP2350 Arm firmware on a desktop.**

Protosim runs AVR `.elf` and `.hex` images with simavr. [Bramble](https://github.com/Night-Traders-Dev/Bramble) runs [RP2040 and RP2350 Arm firmware](#rp2040-and-rp2350) from `.elf` or `.uf2` files. Both backends support UART, GPIO, ADC, sleep and simulated time limits. Breakpoints, watches, register dumps, profiling, call graphs and coverage are AVR features. The [optimization campaign](documents/optimization-campaign.md) tracks tests, limitations and remaining work.

> **LLM quick-start:** skip to [Capability Reference](#capability-reference) — one table covers everything. Then look at [Worked Examples](#worked-examples) to see real output.

---

## Table of Contents

1. [Prerequisites](#prerequisites)
2. [Getting Started](#getting-started)
3. [How It Works](#how-it-works)
4. [Capability Reference](#capability-reference)
5. [Worked Examples](#worked-examples)
6. [UART / Serial Output](#uart--serial-output)
7. [Troubleshooting](#troubleshooting)

---

## Prerequisites

| Platform | Toolchain |
|----------|-----------|
| **Linux / macOS** | `gcc`, `make`, `git`, `avr-gcc`, `avr-libc` |
| **Windows 11** | MSYS2 UCRT64 — see [WINDOWS.md](WINDOWS.md) |

Building the Bramble backend also requires Python 3. Set `PYTHON` for
Make if the interpreter has a different name from `python3` on Unix or
`python` on Windows. The [Bramble adapter](scripts/prepare-bramble.py)
generates four C files in `build/bramble` and checks that the pinned
source still matches. Prebuilt simulators need no Python runtime.

Building AVR firmware requires `avr-gcc`. The RP2 examples use `arm-none-eabi-gcc`, CMake and the [Pico SDK](https://github.com/raspberrypi/pico-sdk) 2.x. Prebuilt firmware runs without either cross-compiler, including on Windows.

---

## Getting Started

### Linux / macOS

```bash
git clone https://github.com/jklarenbeek/protosim.git
cd protosim
git submodule update --init libraries/simavr libraries/bramble
# No npm install is needed for the native simulator.
npm run setup      # builds libsimavr.a
npm run build      # compiles protosim → bin/protosim, with Bramble when it is checked out
```

`make BRAMBLE=0` builds without Bramble; without the submodule it is left out by itself.

### Windows

See **[WINDOWS.md](WINDOWS.md)** for a step-by-step guide. Short version:

```bat
git clone https://github.com/jklarenbeek/protosim.git
cd protosim
git submodule update --init libraries/simavr libraries/bramble
scripts\build-simavr-win.bat
mingw32-make
```

### Verify the build

```
bin/protosim --help          # Linux
bin\protosim.exe --help      # Windows
```

---

## How It Works

```
your firmware (.elf / .hex)
        │
        ▼
  avr_init() + avr_load_firmware()     ← simavr creates a virtual ATmega328P
        │
        ▼
  loop: avr_run()                      ← one instruction per call
        │  after each call:
        ├─ avr->pc, avr->cycle         ← exact program counter + cycle count
        ├─ avr->flash[pre_pc]          ← opcode read for CALL/RET detection
        ├─ avr->data[0..0x8FF]         ← full register file + SRAM
        └─ breakpoint / watch / profile hooks fire here
        │
        ▼
  virtual UART0
    Linux: PTY at /tmp/simavr-uart0    ← connect picocom / minicom / screen
    Windows: TCP 127.0.0.1:4000        ← use the printed port in PuTTY raw mode
```

The AVR profiler attributes simulated cycles at instruction boundaries.
It can show short functions even if they only run once. Symbol ranges,
interrupts and the emulator's timing model affect attribution. See the
[measurement limits](documents/optimization-campaign.md#memory-and-runtime-evidence).

Use an AVR `.elf` for named breakpoints, coverage and profiling. Intel HEX
files (`.hex` or `.ihex`) carry flash data without a symbol table. Include
the EOF record and omit EEPROM and fuse sections when exporting flash.
Protosim checks the record lengths, digits, checksums and addresses. A gap
between records leaves flash erased (`0xff`). Execution starts at the
lowest data address. Start segment and start linear records are checked
and ignored on AVR.

With `--bootloader`, Protosim writes the boot image over the application.
Only the bootloader's flash ranges change. For example, an explicit `ff`
replaces an application byte, while a gap leaves it intact. The lowest
bootloader flash address becomes the startup and reset vector unless
`--reset-vector` overrides it. File-based UART runs skip the STK500 upload
thread because they have no serial bridge.

---

## Targets

protosim is a driver with a backend per emulator (`include/sim.h`): the driver
reads the options all targets share, runs the loop and writes the shared
reports; the backend runs the chip.

| Target | Backend | Firmware | Chosen when |
|--------|---------|----------|-------------|
| AVR (ATmega328P, ATmega2560, ATtiny85, ...) | simavr | `.elf`, `.hex`, `.ihex` | an AVR ELF file or Intel HEX (the default) |
| RP2040, RP2350 (Arm cores) | Bramble | `.elf`, `.uf2` | an Arm ELF file or a `.uf2` |

`--target avr|rp2040|rp2350` chooses by hand. The options for UART0, pins, the
ADC, `--warp`, `--run-ms`, `--max-steps` and the `[SLEEP]` share work on both;
the reset, bootloader, EEPROM, soft line, supply, GDB, breakpoint and profiling
options are AVR only, and protosim stops with an error when one is given for an
RP2040.

---

## Capability Reference

```
protosim <firmware.elf|.hex|.ihex|.uf2> [options]
```

### Core

| Flag | Argument | Effect |
|------|----------|--------|
| `-m` | `<mcu>` | MCU name (default: `atmega328p`) |
| `-f` | `<hz>` | CPU frequency (default: `16000000`) |
| `-d` | — | Start GDB server on port 1234 |
| `-v` | — | Verbose simavr peripheral log |
| `--bootloader` | `<file>` | Overlay an AVR ELF or Intel HEX bootloader and start there. |

### Debug (ELF or HEX)

| Flag | Argument | Effect |
|------|----------|--------|
| `--max-steps` | `<n>` | Exit after N `avr_run()` calls. **Always use this** to prevent hanging. |
| `-b` | `<symbol\|0xaddr>` | Breakpoint — fires every time `avr->pc` equals the address. Supports `*` wildcard substring matching for symbols (e.g., `*do_event*`). Repeatable. |
| `-w` | `<addr:sz:name>` | Watch 1 to 4 bytes in AVR data memory at each breakpoint. |
| `--dump-regs` | — | Dump all 32 registers + SP + SREG at every breakpoint hit. |
| `--dump-sram` | `<addr:len>` | Hex+ASCII dump of a SRAM range at every breakpoint hit. |
| `-t` | `<cycles>` | Print PC + watches every N CPU cycles (time-series trace). |
| `-s` | — | Print PC after every single instruction (use with a small `--max-steps`). |

Use byte addresses in the chip's data space for `-w` and `--dump-sram`,
including registers and I/O. For `--dump-eeprom` start at EEPROM offset
zero. The full range must fit the selected chip. On an ATmega328P,
`--dump-sram 0x8ff:1` reaches the last SRAM byte. Requesting two bytes
there fails before execution, even if the breakpoint would never fire.

### Testing & CI (Headless Operations)

| Flag | Argument | Effect |
|------|----------|--------|
| `--uart0-in` | `<string>` | Replay literal bytes into UART0 RX. Default spacing is one millisecond. |
| `--uart0-in-file` | `<file>` | Stream a binary file, including embedded zero bytes. Choose one input source. |
| `--uart0-baud` | `<baud>` | Pace either input source at ten bits per byte (8N1). |
| `--uart0-out` | `<file>` | Capture raw UART0 TX directly to a file (bypasses TCP/PTY). |
| `--exit-on-uart` | `<string>` | Match a nonempty output marker. An unmet marker at any stop returns a failure status. |
| `--wait-tcp` | — | Wait for a client before the first step of an interactive run. On Windows this also works with Bramble. |

```sh
bin/protosim firmware.elf --uart0-in-file packet.bin --uart0-baud 115200 \
    --uart0-out reply.bin --exit-on-uart 'DONE' --warp --run-ms 250
```

Replay holds one pending byte when RX is disabled or full and resumes at
the current stream position after a reset. The selected baud rate controls
the offered input. Firmware still sets its own UART rate. This mode exercises
byte streams with flow control, so it cannot reproduce physical overruns.
With `--soft-uart`, headless I/O uses the simulated pins and the line's own
frame spacing also applies. Use separate input and output files. An AVR
crash, a failed capture, or a missing marker returns nonzero. A time or step
limit alone is a normal stop. Profiling reports are written before the verdict.

### Reset and reset cause

An AVR records why it was reset in `MCUSR`, and firmware and bootloaders branch on it: a
bootloader may wait for an upload only after a reset through the pin, an application may
want to know that the watchdog stopped it. protosim records the cause as a chip does: a
power-on sets `PORF` and clears the other flags (and RAM); any other reset adds its own
flag to those that firmware has not cleared. That also holds for a watchdog reset made by
the simulated watchdog and for `monitor reset` in GDB.

| Flag | Argument | Effect |
|------|----------|--------|
| `--reset-cause` | `<cause>` | Cause the first start reports (default: `power`). |
| `--reset-at` | `<ms>[:cause]` | Reset the part at that simulated time, counted from the start across earlier resets. Repeatable. The cause is `pin` when none is given. |
| `--reset-vector` | `<addr>` | Even byte address in AVR flash for startup and reset, e.g. `0x7800` for a boot section selected by `BOOTRST`. By default a reset goes to address 0 or the entry of `--bootloader`. |

`<cause>` is one of `power`, `pin`, `brownout`, `watchdog`. On Linux and macOS a running
simulation also takes `kill -USR1 <pid>` as a pull on the reset pin and `kill -USR2 <pid>`
as a power cycle. Every reset is logged as `[RST] pin reset at 20.000 ms → PC=0x0000 MCUSR=0x02`.
`--uart0-in` goes on after a reset.

```bash
make -C examples/reset_cause
bin/protosim examples/reset_cause/reset_cause.elf --uart0-out out.txt --max-steps 3000000 \
    --reset-at 20 --reset-at 40:brownout --reset-at 60:power
cat out.txt
# start 01: MCUSR=01 power-on
# start 02: MCUSR=02 pin
# start 03: MCUSR=04 brown-out
# start 01: MCUSR=01 power-on        (a power-on clears RAM, so the counter starts again)
```

### Pins and analog inputs

A part without a USART talks on port pins, and what small firmware does is mostly
seen on pins. These options are the outside world for it. Times are simulated time in
ms; a pin is a port letter and a bit, `B3`.

| Flag | Argument | Effect |
|------|----------|--------|
| `--soft-uart` | `<rx>,<tx>[,<baud>[,<gap>]]` | A serial line on two pins, bridged to the PTY in place of UART0: `B0,B1,9600`. `<rx>` is the pin the part receives on. `<gap>` is the idle time between two bytes sent to the part, in bit times (default 20): firmware that takes a byte in an interrupt handler needs it. |
| `--pin-set` | `<pin>:<0\|1>[@<ms>]` | Level of an input pin, from the start or from a time. |
| `--pin-wave` | `<pin>:<period>[:<from>[:<to>]]` | Square wave into a pin, e.g. a heartbeat that stops: `B2:200:0:6000`. |
| `--pin-pull` | `<pin>:<0\|1>` | External pull on a pin: what an open-drain output reads when it is released. |
| `--pin-log` | `<pin>` | Print every change of a pin: `[PIN] B3=0 at 10016.758 ms`. |
| `--pin-duty` | `<pin>[:<window>]` | Print the share of time a pin was high, per window (default 100 ms): `[DUTY] B4 37.5% at 500.000 ms`. |
| `--adc` | `<channel\|temp>:<mV>[@<ms>]` | Voltage at an ADC input or at the temperature sensor, from the start or from a time. Repeatable. |
| `--vcc` | `<mV>[@<ms>]` | Supply voltage, as the ADC sees it. |
| `--warp` | | A sleeping part costs no real time: hours of a part that sleeps run in seconds. Also switches off simavr's short sleep on every read of a UART status register, which makes firmware that sends with polled writes run about 80 times slower than real time. |
| `--run-ms` | `<ms>` | Stop after this much simulated time. |
| `--dump-eeprom` | `<addr>:<len>` | Print that part of EEPROM when the run ends. |

When the run ends and the part has slept, the share is printed:
`[SLEEP] asleep 99.99% of 640000.000 ms, awake 42.077 ms`. `SIGTERM` ends a run like the
end of `--run-ms`, with its reports.

```bash
# an ATtiny85 that watches a board: the heartbeat on B2 stops after 6 s, the supply sags at 20 s
bin/protosim keeper.elf -m attiny85 -f 8000000 --soft-uart B0,B1,9600 --warp \
    --pin-pull B3:1 --pin-log B3 --vcc 5000 \
    --pin-wave B2:200:0:6000 --vcc 4000@20000 --vcc 5000@24000 --run-ms 30000
# [PIN] B3=0 at 10016.758 ms      the reset line, 4 s after the last heartbeat
# [PIN] B3=1 at 10112.757 ms
# [PIN] B3=0 at 20242.602 ms      held while the supply is low
# [PIN] B3=1 at 24082.594 ms
```

Two things protosim corrects in simavr here: the flags of the external and pin change
interrupts are cleared by writing a one, as on a chip (simavr sets them, or drops the
write); and the last byte of flash of an ELF file is loaded. Two things it does not:
simavr does not tell sleep modes apart, so a timer wakes a part that is powered down,
and it does not make the PWM of timer 1 of an ATtiny at its pin.

`tests/test_reset_cause.sh` checks all of this.

### Profiling (ELF only — requires symbol table)

| Flag | Argument | Effect |
|------|----------|--------|
| `--coverage` | — | Per-function code coverage % at end of run. |
| `--profile` | — | Cycle-exact flat profile sorted by self-cycles. |
| `--callgraph` | — | Call graph: per-edge call counts + cycle costs + hot path. |
| `--profile-out` | `<file>` | Write profiling reports to a file instead of stdout. |

> `--profile` and `--callgraph` always enable each other — they share the same call-stack tracking.

### Step budget guidance

| Goal | `--max-steps` |
|------|---------------|
| Does this function get called at all? | `100 000` |
| One full `loop()` iteration | `500 000` |
| Profiling with real workload | `1 000 000 – 10 000 000` |
| Startup + init only | `50 000` |

---

## Worked Examples

All output below was captured from a real `protosim.exe` run against `examples/demo/demo.elf`
(ATmega328P, 16 MHz, 5 named functions: `uart_init`, `uart_tx`, `uart_send`, `compute`, `main`
plus `unused_handler` which is dead code).

Compile the demo yourself with avr-gcc:

```bash
# Linux/macOS
cd examples/demo && make

# Windows (avr-gcc from PlatformIO or MSYS2)
avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -Os -g -o examples/demo/demo.elf examples/demo/demo.c
avr-objcopy -O ihex -R .eeprom examples/demo/demo.elf examples/demo/demo.hex
```

---

### HEX load (no symbol table)

```
bin\protosim.exe examples\demo\demo.hex -m atmega328p -f 16000000 --max-steps 5000

Loaded HEX: 324 bytes at 0x0000
uart_com_init listening on TCP 127.0.0.1:4000
uart_com_connect: UART0 is connected to TCP port 4000

protosim running examples\demo\demo.hex on atmega328p at 16000000 Hz
[DBG] Will exit after 5000 steps.
[DBG] MAX-STEPS (5000) reached — stopping.
[DBG] Final PC=0x00b4  cycle=8365
[DBG] === Simulation Summary ===
[DBG]   Total steps : 5000
[DBG]   Total cycles: 8365
[DBG] ==============================
```

---

### Named breakpoints + variable watches

Symbol names are resolved from the ELF at startup.

```
bin\protosim.exe examples\demo\demo.elf \
  -b uart_init -b compute \
  -w 0x96:1:r24_arg \
  --max-steps 300000

[DBG] Breakpoint 'uart_init' → PC=0x0096
[DBG] Breakpoint 'compute'   → PC=0x00d4
...
[DBG] BREAKPOINT HIT: uart_init  PC=0x0096  cycle=351
[DBG] --- Watched Variables ---
  r24_arg              @ SRAM[0x0096] size=1 = 0x00 (0)
[DBG] BREAKPOINT HIT: compute  PC=0x00d4  cycle=366636
[DBG] --- Watched Variables ---
  r24_arg              @ SRAM[0x0096] size=1 = 0x00 (0)
...
[DBG] === Simulation Summary ===
[DBG]   Total steps : 300000
[DBG]   Total cycles: 499808
[DBG]   BP 'uart_init' hit 1 time(s)
[DBG]   BP 'compute' hit 8 time(s)
[DBG] ==============================
```

**Tip:** find variable SRAM addresses with:
```bash
avr-nm --demangle firmware.elf | grep -E " [dDbB] " | sort
```

---

### Register dump at breakpoint

```
bin\protosim.exe examples\demo\demo.elf -b main --dump-regs --max-steps 50000

[DBG] BREAKPOINT HIT: main  PC=0x00f6  cycle=347
[DBG] === Register Dump @ PC=0x00f6 (cycle=347) ===
  r0  = 0x00    0  .
  ...
  r24 = 0x00    0  .
  r25 = 0x00    0  .
  r26 = 0x24   36  $
  r27 = 0x01    1  .
  r28 = 0xff  255  .
  r29 = 0x08    8  .
  X=0x0124  Y=0x08ff  Z=0x0144
  SP=0x08fd
  SREG: I:0 T:0 H:0 S:0 V:0 N:0 Z:0 C:0
[DBG] =========================================
```

AVR-GCC calling convention: `r24`/`r25` = first integer argument (or return value), `r22`/`r23` = second. Break on a function and read `r24` to see what was passed in.

---

### Code coverage

```
bin\protosim.exe examples\demo\demo.elf --coverage --max-steps 1000000 \
  --profile-out coverage.txt

cat coverage.txt
```

```
[COV] ════════════════════════════════════════════════════════
[COV]  Code Coverage Report
[COV] ════════════════════════════════════════════════════════
[COV]  Function                           Words     Hit  Coverage
[COV]  --------------------------------  ------  ------  --------
[COV]  uart_init                             12       8     66.7%
[COV]  uart_tx                                7       5     71.4%
[COV]  uart_send                             12      11     91.7%
[COV]  compute                               13      13    100.0%
[COV]  unused_handler                         4       0      0.0%  ← NEVER REACHED
[COV]  main                                  19      12     63.2%
[COV]  --------------------------------  ------  ------  --------
[COV]  TOTAL                              16432      98      0.6%
[COV]
[COV]  Simulated time : 103.987 ms @ 16000000 Hz  (1663787 cycles)
[COV] ════════════════════════════════════════════════════════
```

`← NEVER REACHED` means zero flash words in that function were executed in this run. Either it is dead code, or the simulation step budget did not reach the conditions that invoke it. Increase `--max-steps` or add input via the virtual UART.

---

### Flat profile + call graph

```
bin\protosim.exe examples\demo\demo.elf \
  --profile --callgraph --max-steps 1000000 \
  --profile-out profile.txt

cat profile.txt
```

**Flat profile:**
```
[PROF] ═══════════════════════════════════════════════════════════════════
[PROF]  Flat Performance Profile  (cycle-exact — firmware unmodified)
[PROF] ═══════════════════════════════════════════════════════════════════
[PROF]  Rank  Function                Self Cycles   Self %   Calls   Cyc/Call
[PROF]  ----  ----------------------  -----------  -------  ------  ---------
[PROF]     1  uart_tx                    1645845    98.92%      92      17889  ◄ HOT
[PROF]     2  compute                      16330     0.98%      71        230
[PROF]     3  main                          1002     0.06%       1       1002
[PROF]     4  uart_send                      248     0.01%       1        248
[PROF]     5  uart_init                       15     0.00%       1         15
[PROF]
[PROF]  Total cycles   : 1663787
[PROF]  Simulated time : 103.987 ms @ 16000000 Hz
[PROF] ═══════════════════════════════════════════════════════════════════
```

**Call graph (edge summary):**
```
[CG]  Edge Summary (sorted by total cycles consumed):
[CG]  Caller           Callee           Calls  Total Cycles  % Time  Avg Cycles
[CG]  ---------------  ---------------  -----  ------------  ------  ----------
[CG]  main             uart_tx             70       1279835  76.92%       18283  ◄ HOT
[CG]  uart_send        uart_tx             21        366010  22.00%       17429  ◄ HOT
[CG]  main             uart_send            1        366258  22.01%      366258  ◄ HOT
[CG]  main             compute             71         16330   0.98%         230
[CG]  main             uart_init            1            15   0.00%          15
```

**Call tree + hot path:**
```
[CG]  Call Tree:
[CG]   main
[CG]     → uart_tx      70 calls  1279835 cyc  76.92%
[CG]     → uart_send     1 calls   366258 cyc  22.01%
[CG]       → uart_tx    21 calls   366010 cyc  22.00%
[CG]     → compute      71 calls    16330 cyc   0.98%
[CG]     → uart_init     1 calls       15 cyc   0.00%
[CG]
[CG]  Hot Path: main → uart_tx
[CG]  (hottest single edge: 100.0% of total runtime)
[CG]
[CG]  Total cycles : 1663787  (103.987 ms @ 16000000 Hz)
```

`Self cycles` = time spent inside that function's own instructions, excluding callees.
`Total cycles` in the call graph = time including everything that function called.

---

### Periodic trace

```
bin\protosim.exe examples\demo\demo.elf -t 200000 --max-steps 700000

[DBG] TRACE PC=0x00b4  cycle=200000
[DBG] TRACE PC=0x00ae  cycle=400001
[DBG] TRACE PC=0x00b2  cycle=600002
[DBG] TRACE PC=0x00b4  cycle=800002
```

Use trace to find *when* a variable changes, then switch to `-b` breakpoints to zoom in.

---

## RP2040 and RP2350

```bash
PICO_SDK_PATH=~/pico-sdk examples/rp2/build.sh
bin/protosim examples/rp2/out/rp2040/blink_sleep.elf --pin-log GP25 --pin-duty GP25:1000 --warp --run-ms 3000
bin/protosim examples/rp2/out/rp2350/blink_sleep.elf --pin-log GP25 --pin-duty GP25:100 --warp --run-ms 125
tests/test_bramble.sh
```

- Both chips accept `GP0` to `GP29`. The RP2350 model also exposes the
  RP2350B lines through `GP47`. Check which pins your board brings out.
  The ADC model uses `--adc 0:<mV>` through `--adc 3:<mV>` for GP26 to
  GP29 and `--adc temp:<mV>` for the temperature sensor (12 bits of 3.3 V).
- Interactive UART0 uses `/tmp/simavr-uart0` on Unix or the printed
  loopback TCP port on [Windows](WINDOWS.md). Use `--uart0-out` for a file.
  A byte leaves when its frame is over, at
  the baud rate the firmware set (87 us at 115200).
- The clock is 125 MHz on the RP2040 and 150 MHz on the RP2350 (`-f` changes it).
- On both Arm chips, `--warp` skips complete rounds while all active
  cores sleep. It leaves the next wake, PWM edge, UART frame, watchdog
  expiry or external input to ordinary stepping. RP2350 tracks TIMER0
  and TIMER1 separately. Each core's SysTick follows its own step ratio.
  Active PIO, an unresolved receive timeout or another unknown wake
  deadline keeps the simulator stepping. Use `--uart0-out` for repeatable
  headless timings. Live UART connections still require host polling.
- Both cores: core 1 starts with `multicore_launch_core1()` and is stepped in
  turn with core 0, the same way every run. `--core-skew <n>:<m>` lets core 0
  take n steps, then core 1 m, so that what crosses between the cores is
  tried in other orders (protoduino's multicore test runs nine).
- A watchdog reset keeps its reason and scratch registers, as on a chip.

**What Protosim fixes in Bramble.** Protosim keeps the pinned submodule
unchanged and supplies the main loop. Core 1 waits for its launch sequence
after a reset. Releasing a spinlock sends no event, and only interrupts
wake a core in WFI. The UART models receive timeouts and a 32-byte TX FIFO.
The watchdog counts on the Arm cores, including the RP2040's doubled rate.

On the RP2350 the Cortex-M33 obeys IT blocks, fetches code from RAM,
decodes the linker's `ldr.w pc, [pc, #-0]` veneer, aligns the return
address after `ldr.w pc, [sp], #4` and finds the TIMER0 interrupt registers.
The [paired-transfer test](examples/rp2/paired_store/paired_store.c) covers
large offsets and storing the same register twice with `STRD`, as GCC
does when clearing two adjacent fields.

The M33 adapter handles all four signed halfword products, wide
`REV16` and shifts by a register. The [terminal regression](documents/optimization-campaign.md#08e-rp2350-layout-traversal)
compares all eleven frames of the Protoduino display demo against
RP2040, including the bytes sent for short UTF-8 lines.

The [Pico 2 startup test](examples/rp2/sdk_startup/sdk_startup.c) checks
SDK 2.2 clocks, UART0 timing at 115200 baud, RAM vectors, TIMER0 and
`sleep_ms()` before and after a watchdog reset. UART timing assumes the
SDK's default peripheral clock of 150 MHz on RP2350 and 125 MHz on RP2040.

The [UART refill test](examples/rp2/uart_tx_irq/uart_tx_irq.c) checks
both chips at 9,600 baud. Input must wake the receiver while the TX
FIFO is full. The core sleeps while the UART sends 24 frames
between refills. See the [run commands and timings](documents/optimization-campaign.md#08h-repeated-tx-interrupts).

The [high IRQ test](examples/rp2/high_irq/high_irq.c) checks UART0 IRQ 33
in isolation, with interrupts masked, and alongside a timer IRQ. It
also checks IRQ 51, nesting and a 96-byte transmission that requires
multiple FIFO refills. On Linux and Windows under Wine the Protoduino
dashboard now reaches `mcurses ready` with the same 1,219 bytes on
RP2350 and RP2040. See the [replay and measurements](documents/optimization-campaign.md#rp2350-shell-follow-up).

The [byte lock test](examples/rp2/exclusive_byte/exclusive_byte.c) starts
both cores on Pico 2. When they reserve the same byte, only the first
store succeeds. The losing core must retry after a fresh load. Run the
test after building the RP2 examples. Look for `exclusive byte ok` in
`locks.txt`.

```sh
bin/protosim examples/rp2/out/rp2350/exclusive_byte.elf --core-skew 1:13 --run-ms 10 --uart0-out locks.txt
```

The [reservation model](documents/optimization-campaign.md#08f-rp2350-exclusive-byte-stores)
covers SDK byte locks in shared SRAM. The simulator alternates cores
deterministically. Simultaneous execution still needs hardware testing.

**The RP2350 is experimental.** The Arm model supports Pico SDK GPIO
coprocessor instructions and memory-mapped SIO. In the 125 ms example,
GP25 rises at about 1.9 ms and falls 100 ms later. The first 100 ms
window reads 98.1% high. The [GPIO tests](documents/optimization-campaign.md#08-rp2-gpio)
also exercise core 1 output and core 0 input interrupts. The
[sleep tests](documents/optimization-campaign.md#08g-rp2350-sleep-performance)
compare both timers, per-core SysTick and LED traces with and without
`--warp`. Core 1 GPIO interrupts and RISC-V images remain unsupported.

### PWM on RP2040 and RP2350

Both Arm targets route SIO and free-running PWM outputs to `--pin-log`
and `--pin-duty`. The [PWM example](examples/rp2/pwm_probe/pwm_probe.c)
uses a 1 MHz counter and a 1 ms period. Run it with either chip directory.

```sh
bin/protosim examples/rp2/out/rp2350/pwm_probe.elf --warp --run-ms 12 \
  --pin-log GP10 --pin-log GP11 --pin-duty GP10:2 --pin-duty GP11:2 \
  --uart0-out pwm.txt
```

GP10 stays high for 250 µs per period and GP11 for 750 µs. The 2 ms
windows report 25% and 75%. The UART file reports five wrap interrupts
and a counter value of 250 after 5,250 µs. Stopping a slice freezes its
counter and output. Select SIO to take the pin back.

The [timing checks](documents/optimization-campaign.md#08i-pwm-on-gp10-and-gp11)
cover divided clocks, buffered compare and wrap updates, both RP2350
interrupt lines, sleep and reset. The simulator samples pins between
execution steps. It can miss pulses shorter than a step, especially with
large `--core-skew` values. PWM modes clocked or gated by input B, PWM
DMA requests and PIO output routing remain unsupported.

---

## UART / Serial Output

The simulated UART0 is bridged to your host:

| Platform | Connection |
|----------|-----------|
| Linux / macOS | PTY at `/tmp/simavr-uart0` — use `picocom -b 9600 /tmp/simavr-uart0` |
| Windows | TCP `127.0.0.1:4000` by default. Use `putty.exe -raw 127.0.0.1 4000` with the printed port. |

The bridge starts automatically when protosim launches. Your firmware's `uart_tx()` writes flow there in real time; anything you type there becomes data available to `uart_rx()`.

---

## Troubleshooting

| Symptom | Cause | Fix |
|---------|-------|-----|
| `Cannot create AVR core for <mcu>` | Unknown MCU name | Use `atmega328p`, `atmega2560`, etc. |
| `symbol 'X' not found — skipping` | Symbol not in ELF | Check with `avr-nm firmware.elf \| grep X` |
| Profiling reports show raw addresses | HEX input used | Recompile to ELF; HEX has no symbol table |
| Simulation never stops | No `--max-steps` | Always pass `--max-steps <n>` |
| `[DBG] CPU CRASHED` | Stack overflow or illegal opcode | Add `--dump-sram 0x0800:64` and `--dump-regs` at the last known good breakpoint |
| UART output garbled | Wrong baud | Match `BAUD` in firmware to consumer — baud is virtual, but rates must match |

## GitHub Pages website

The website source is in [`web/`](web/README.md). It uses JarenJS directly from
the pinned `libraries/jarenjs` Git submodule, with no JarenJS registry packages.
Website development needs Node.js 24 or newer:

```bash
git submodule update --init --depth 1 libraries/jarenjs libraries/protoduino
npm ci --ignore-scripts
npm run site:dev
```

Open `http://127.0.0.1:4173/protosim/`. `npm run site:build` creates `dist/site/`;
`npm run site:check` validates it. The Pages workflow builds and publishes this
directory on pushes to `main`. The native simulator still uses `npm run build`.

The documentation library at `docs.html` renders the Markdown guides and
examples from both repositories with `@jarenjs/md`, with full-text search,
section links and JarenJS Mermaid diagrams. Edit the original Markdown and
rebuild to update the published documentation.
