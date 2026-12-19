# protosim 🚀

**Run AVR, RP2040 and RP2350 Arm firmware on your computer.**

The circuit simulator, its desktop editor and the circuit lessons moved
to [protocircuit](https://jipinx.nl/protocircuit/). Protosim keeps running
the firmware: protocircuit builds its circuit worker on Protosim's core.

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
8. [MCP and Linux packages](#mcp-and-linux-packages)

---

## Prerequisites

| Platform | Toolchain |
|----------|-----------|
| **Linux / macOS** | `gcc`, `make`, `git`, `avr-gcc`, `avr-libc` |
| **Windows** | MSYS2 UCRT64 with GCC on x64, CLANGARM64 with Clang on Arm64. See the [Windows guide](WINDOWS.md). |

All simulator builds require Python 3. Set `PYTHON` for
Make if the interpreter has a different name from `python3` on Unix or
`python` on Windows. Make records the build revisions and generates a
[loopback GDB listener](scripts/prepare-gdb.py) from the pinned simavr
source. Dual-backend builds also run the [Bramble adapter](scripts/prepare-bramble.py).
Both adapters check their inputs and leave the submodules untouched.
Prebuilt simulators need no Python runtime.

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

On Linux, install the libelf development headers (`elfutils-libelf-devel`
on Fedora or `libelf-dev` on Ubuntu). Use the same compiler for setup
and build. Both look for simavr in `obj-$(cc -dumpmachine)` under
`libraries/simavr/simavr`. If you built it elsewhere, pass
`SIMAVR_LIB=/path/to/libsimavr.a` to Make.

`make BRAMBLE=0` builds without Bramble. Without the submodule it is left out by itself.

`make` also builds `bin/plugins/avr-gcc.so`, which lets protosim build
firmware from C, C++, assembly and Arduino sources (see [Plugins](#plugins)).
`make PLUGINS=1` builds simavr and Bramble as plugins in `bin/plugins/`
instead of linking them into `bin/protosim`.

### Windows

Install the [MSYS2 packages for your PC](WINDOWS.md#step-1--install-msys2).
In Command Prompt, clone the source once.

```bat
git clone https://github.com/jklarenbeek/protosim.git
cd protosim
git submodule update --init libraries/simavr libraries/bramble
set "MSYS2_ROOT=C:\Tools\msys64"
```

For **x64**, use UCRT64.

```bat
set "PATH=%MSYS2_ROOT%\ucrt64\bin;%PATH%"
scripts\build-simavr-win.bat
mingw32-make
```

For **Windows 11 Arm64**, use CLANGARM64.

```bat
set "PATH=%MSYS2_ROOT%\clangarm64\bin;%PATH%"
scripts\build-simavr-win.bat clangarm64
mingw32-make CC=clang
```

### Verify the build

```
bin/protosim --help          # Linux
bin/protosim --version
bin\protosim.exe --help      # Windows
bin\protosim.exe --version
```

Use `-h`, `--help` or `--version` as the first argument without firmware.
The version includes the package version and the Protosim, simavr and
Bramble revisions, then one line per toolchain plugin with the compiler
it found. A tracked change adds `-dirty`. A missing backend
shows `disabled`. A source tree without Git metadata shows `unknown`.
When building from verified archives, supply `PROTOSIM_REVISION`,
`SIMAVR_REVISION` and `BRAMBLE_REVISION` in the build environment.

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
| `-d` | — | Start the AVR GDB server on `127.0.0.1:1234`. |
| `--gdb-port` | `<0..65535>` | Start the loopback AVR debugger. Use 0 for an available port. Connect to the printed address. A busy port fails startup. |
| `-v` | — | Verbose simavr peripheral log |
| `--bootloader` | `<file>` | Overlay an AVR ELF or Intel HEX bootloader and start there. |

### Debug (ELF or HEX)

| Flag | Argument | Effect |
|------|----------|--------|
| `--max-steps` | `<n>` | Stop after a positive number of backend steps. Use a step or time budget in unattended runs. |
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

### Reading the result

The last line on stdout for a firmware run starts with `[RESULT] ` followed
by JSON. Check the process exit code and read `reason` and `assertion`
separately. For example, reaching the step limit with a missing marker
produces a failed assertion even though the simulator ran its whole budget.

```text
[RESULT] {"backend":"simavr","reason":"max_steps","steps":8,"cycles":13,"assertion":"failed","uart_error":false,"report_error":false,"exit_code":1}
```

| Stop reason | Meaning |
|---|---|
| `max_steps`, `run_ms` | The requested budget expired. |
| `uart_match` | UART0 transmitted the requested marker. |
| `cpu_done`, `semihost_exit` | The backend reported normal completion. |
| `sigterm`, `sigint` | Termination requests finish the reports. An interrupt returns failure. |
| `startup_error`, `runtime_error` | Initialization failed or the backend exited during execution. |
| `cpu_crashed`, `semihost_error`, `uart_error` | CPU, semihosting or UART failure. |

`steps` counts backend calls. `cycles` measures simulated cycles.
`assertion` is `not_run` before execution, then `not_requested`, `passed`
or `failed`. A failed assertion, UART capture error or report error sets
the exit code to 1 even on a normal stop. The semihosting codes are
reserved for a backend that enables those requests. Help and version
print no result.

The MCP tool `run_simulation` returns the parsed `result`, process
`exit_code`, `signal`, output and diagnostics. A failed process or a
missing or inconsistent result sets `isError`. Supply `max_steps` once,
as an integer from 1 through 2147483647. Pass each flag and value as
separate strings, keeping spaces inside a filename or marker. For long
traces, `output_truncated` flags a shortened log. The server counts
breakpoints across the whole run and keeps the last 1,048,576 characters
of stdout and 65,536 of stderr. Set `PROTOSIM` to select a specific binary.
See [MCP and Linux packages](#mcp-and-linux-packages) for timeouts and setup.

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
| `--run-ms` | `<ms>` | Stop after a positive, finite duration in simulated milliseconds. |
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
| `--coverage` | — | Word coverage, symbols reached and estimated instruction coverage. |
| `--profile` | — | Simulated self cycles by ELF symbol and totals by interrupt vector. |
| `--callgraph` | — | Call counts, cycle costs excluding interrupts, call tree and hot path. |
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

## Plugins

At startup protosim loads the plugins in one folder:
- `plugins/` beside the executable, as in `bin/plugins/` of a build;
- otherwise `../lib/protosim/plugins/` from an executable in a `bin/`
  folder, as in `/usr/lib/protosim/plugins/` of a Linux package;
- or the absolute path in `PROTOSIM_PLUGIN_DIR`, which replaces both.

A plugin is a shared library (`.so`, or `.dylib` on macOS) that exports
one function, `protosim_plugin_v1`. It returns a descriptor with a magic
number, an ABI version, a name, a revision and an SPDX licence
([include/protosim_plugin.h](include/protosim_plugin.h)). A library that
fails these checks, or repeats a name already loaded, is skipped with
one line on stderr. A built-in backend wins over a plugin of the same
name. `--version` lists every plugin with its path and licence.
Windows builds have no plugin loader yet.

A plugin offers an emulator backend, a toolchain, or both:

| Plugin | Kind | Licence | Built by |
|---|---|---|---|
| `simavr.so` | AVR backend | GPL-3.0-or-later, like simavr | `make PLUGINS=1` |
| `bramble.so` | RP2040 and RP2350 backend | MIT | `make PLUGINS=1` |
| `avr-gcc.so` | toolchain for AVR sources | MIT | `make` |

The avr-gcc plugin runs the compiler you installed as a separate process
and adds no compiler code to protosim. It builds `.c`, `.cpp`, `.cc` and
`.S` files with `avr-gcc` and `.ino` sketches with `arduino-cli` and its
`arduino:avr` core (Uno, Mega and Leonardo, at 16 MHz). `AVR_GCC` and
`ARDUINO_CLI` choose other programs.

By default simavr and Bramble stay linked in. As a plugin the AVR
backend used about 15 to 25% more CPU time on the demo; Bramble showed
no cost. The plugin build is for distributing the emulators separately.

---

## Worked Examples

All output below was captured from a real `protosim.exe` run against `examples/demo/demo.elf`
(ATmega328P, 16 MHz, 5 named functions: `uart_init`, `uart_tx`, `uart_send`, `compute`, `main`
plus `unused_handler` which is dead code).

Run the demo straight from its source; protosim builds it with the
avr-gcc plugin into a temporary ELF and removes that after the run:

```bash
bin/protosim examples/demo/demo.c --run-ms 300
bin/protosim examples/demo/demo.c -m atmega2560 --build-only --build-out mega.elf
```

`-m` and `-f` choose the part and `F_CPU` (default `atmega328p` at 16 MHz),
`--build-out` keeps the ELF and `--build-only` stops after building.

Or compile the demo yourself with avr-gcc:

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

Build the [interrupt example](tests/profile_interrupt.S) and run it for
64 simulator steps. On Windows use `bin\protosim.exe` in place of
`bin/protosim`.

```sh
avr-gcc -mmcu=atmega328p -nostdlib tests/profile_interrupt.S -o irq.elf
bin/protosim irq.elf -m atmega328p -f 16000000 --warp --max-steps 64 \
  --uart0-out uart.bin --coverage --profile --profile-out report.txt
```

The example visits every named range. The vector table contains gaps,
and instructions such as `CALL` use two flash words. This leads to three
different coverage numbers in the same report.

```text
[COV]  ELF symbol range                   Words     Hit  Coverage
[COV]  __vectors                             34       2      5.9%  ← PARTIAL
[COV]  main                                   2       1     50.0%
[COV]  done                                   1       1    100.0%
[COV]  outer                                 17      14     82.4%
[COV]  inner                                  3       3    100.0%
[COV]  irq_handler                            4       3     75.0%
[COV]  irq_helper                             2       2    100.0%
[COV]  tail                                   2       2    100.0%
[COV]  TOTAL                                 65      28     43.1%
[COV]  Symbols reached: 8 / 8 (100.0%)
[COV]  Instruction starts (linear estimate): 28 / 58 (48.3%)
```

* `TOTAL` counts distinct executed starting words over all flash words in
  the retained ELF ranges. This is also the percentage returned by MCP.
* A symbol is reached if at least one instruction starts anywhere in its
  range. Aliases at one address share a row. `NEVER REACHED` applies only
  to this run and its inputs.
* The instruction estimate scans each range in order and skips the second
  word of `CALL`, `JMP`, `LDS` and `STS`. Padding, tables in program memory
  and self-modifying code can skew this estimate.

---

### Flat profile + call graph

In the same example, Timer 0 interrupts `outer` exactly as its `CALL`
enters `inner`. The timer handler calls `irq_helper`. After `RETI`,
`inner` runs for six cycles and returns to `outer`.

```text
[IRQ]  Vector  Entries  Cycles including callees, excluding nested IRQs
[IRQ]      16        1  17

[CG]  Caller           Callee           Calls  Total Cycles  % Time  Avg Cycles
[CG]  main             outer                1            35  26.32%          35
[CG]  outer            inner                1             6   4.51%           6
[CG]  outer            tail                 1             5   3.76%           5
[CG]  irq_handler      irq_helper           1             5   3.76%           5
```

The flat profile charges self cycles to the symbol containing the executing
PC. The 17 cycles for interrupt vector 16 include the vector jump (3),
handler (9) and helper (5). These cycles already appear in the flat profile.
The IRQ summary excludes time spent in nested interrupts. Steps that advance
a sleeping CPU without executing an instruction add no coverage or calls.
Time outside named ranges and separate idle steps appears as unattributed.

Each call edge includes the callee and its ordinary descendants, through
return, reset or the end of the run. Interrupts pause the interrupted
caller's clock. A tail jump or fall-through keeps the original frame.
The call tree shows up to eight levels below each root. The hot path
follows the most expensive outgoing edges. Recursive calls can overlap in
the edge totals.

Unresolved calls are counted separately. Warnings identify partial results
when a run exceeds 512 distinct symbol addresses, 128 call frames or 4,096
edges. See the [interrupt regression results](documents/optimization-campaign.md#06-avr-interrupt-attribution).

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

### SPI on RP2040 and RP2350

The Arm targets support internal loopback on SPI0 and SPI1. Set
`SSPCR1.LBM` and enable the controller to read each transmitted word
back at its configured width. Loopback leaves attached devices idle.
Resetting one controller clears its FIFOs and configuration and retains
the attached device. The model transfers words immediately. It cannot
measure SCK timing or verify an external wire.

Run `make BRAMBLE=1 test-spi-loopback` for the register checks or try
[the Protoduino bus example](libraries/protoduino/examples/2-library/14-bus-pins/14-bus-pins.ino)
with `-DBUS_PINS=2 -DBUS_FIXTURE=1` for a firmware test.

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

For a repeatable comparison with physical UART0, use the
[Protoduino board verification campaign](libraries/protoduino/docs/board-verification.md).
The kit pairs each UART image with a simulator reference. Run
`python3 tests/test_board_kit.py path/to/board-kit.zip` to check all
eleven HEX and UF2 images against their stored bytes without a board.
After building the [full set of simulation controls](documents/optimization-campaign.md#09a-protoduino-replay),
pass its output directory in place of the ZIP to check the eleven UART
and twelve bus model ELFs. The replay writes into a temporary directory
and leaves all reference files intact.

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
| No symbol profile | HEX input used | Use an ELF with symbols. |
| Simulation never stops | No `--max-steps` | Always pass `--max-steps <n>` |
| `[DBG] CPU CRASHED` | Stack overflow or illegal opcode | Add `--dump-sram 0x0800:64` and `--dump-regs` at the last known good breakpoint |
| UART output garbled | Wrong baud | Match `BAUD` in firmware to consumer — baud is virtual, but rates must match |

## MCP and Linux packages

Use Node.js 24 and a built simulator. In a checkout, build the stdio
server from [its TypeScript source](mcp-server/src/index.ts).

```sh
npm --prefix mcp-server ci --ignore-scripts
npm --prefix mcp-server run build
node mcp-server/build/index.js
```

In an MCP client, use `node` as the command and the absolute path to
`mcp-server/build/index.js` as its argument. From an installed Linux
package, use `protosim-mcp` directly. It runs the packaged server with
the simulator beside the launcher. Set `PROTOSIM` to override that choice.
The MCP handshake reports the Protosim package version.
To enable the optional circuit editing tool, set `PROTOSIM_CIRCUIT_API`
to the absolute path of a protocircuit editor module (`build/web/api.mjs`
in a protocircuit checkout). Protosim no longer builds it.

| Tool | Behavior |
|---|---|
| `init_arduino_project` | Create missing files under `project_path`. Select `uno` or `megaatmega2560` with `board`. The independent `env_name` labels the PlatformIO environment. Both default to `uno`. Only `overwrite: true` replaces existing `platformio.ini` and `src/main.cpp`. |
| `compile_firmware` | Run `pio run -e <env_name>` in the project directory. Install PlatformIO on PATH to use this tool. Success requires a zero exit and an ELF file at the expected location. |
| `edit_circuit` (optional) | Validate and apply a batch of edits in memory. Return the new circuit and change list. |
| `run_simulation` | Pass `elf_path`, `max_steps` and optional argument arrays. Inspect the [result](#reading-the-result). Use the CLI for interactive `-d`, `--gdb-port` and `--wait-tcp`. |

The optional integer `timeout_ms` limits elapsed time to 1 through
600,000 ms. Defaults are 30 seconds for the simulator and 120 seconds
for compilation. A simulator timeout returns `isError` and `timed_out`
even when the process stopped before writing a result. The simulated
time budget `--run-ms` remains independent.

### Package checks

For Linux x86-64, install Python 3, avr-gcc, avr-libc, bsdtar and
nFPM 2.35.3. The tests use local loopback sockets. With the simulator
and MCP dependencies in place, run the following from the repository root.

```sh
npm --prefix mcp-server test
npm run package
```

The [packaging script](scripts/package.sh) repeats the tests, bundles
the compiled JavaScript, and stages the DEB, RPM and Arch archives.
It extracts each in a temporary directory, starts its actual launcher
and compares the tool list, CLI verdicts, output and UART bytes before
moving any new archives into `dist/`. The single-format commands
`npm run package:ubuntu`, `npm run package:fedora` and `npm run package:arch`
run the same checks. No system installation is needed for the tests.

Before tagging, run `python3 tests/test_release.py vX.Y.Z` from a
clean checkout with both backends built. Replace `vX.Y.Z` with the
intended tag. The [release workflow](.github/workflows/release.yml)
checks both manifests and lockfiles, the compiled version and all
three source revisions. Branch builds keep their separate
`0.0.0-<commit>` snapshot versions.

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
