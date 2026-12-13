---
name: protosim_usage
description: Instructions for LLMs on using protosim to simulate, debug, profile, and test AVR, RP2040 and RP2350 firmware on Windows and Linux.
---

# protosim Skill

You are an AI assistant helping a user develop, debug, profile, or test AVR firmware using `protosim`, a cycle-accurate AVR simulator (based on simavr). The `protosim` executable is assumed to be compiled and ready to use in the repository.

## 1. Operating System Context
Always determine the host OS before executing commands:
- **Linux/macOS**: Executable is `bin/protosim`. Virtual UART is exposed as a PTY at `/tmp/simavr-uart0`.
- **Windows** uses `bin\protosim.exe`. Read the loopback TCP port from the startup message.

You can assume the protosim executable is already compiled and ready to use in the repository and in the PATH.

## 2. Firmware Compilation
While `protosim` can run `.hex` files, **you should compile and use `.elf` files** so that symbol names are available for breakpoints, profiling, and coverage.
- To compile a C file for simulation (Linux or Windows):
  ```bash
  avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -Os -g -o app.elf app.c
  ```
- **Note**: Always use `-g` to include debugging symbols if you plan to profile or debug.

## 3. Running protosim (CRITICAL RULES)
1. **Always use `--max-steps <n>`**. If you run `protosim` without a step limit, an infinite loop in the firmware will hang the simulation and block your execution entirely. Use step budgets intelligently:
   - Startup / init only: `--max-steps 50000`
   - One loop iteration: `--max-steps 500000`
   - Profiling with real workload: `--max-steps 1000000` to `10000000`
2. **Basic Simulation Command**:
   - Linux: `bin/protosim app.elf -m atmega328p -f 16000000 --max-steps 500000`
   - Windows: `bin\protosim.exe app.elf -m atmega328p -f 16000000 --max-steps 500000`

## 4. Key Capabilities & Flags
### Debugging Features
- `-b <symbol>`: Breakpoint on a function name (e.g., `-b main`). Fires every time the function is called. Supports `*` wildcard matching (e.g., `-b *handler*`) to bypass mangled names.
- `-w <addr:size:name>`: Watch a variable in SRAM. Prints the value at every breakpoint.
  - *Tip for LLMs*: Find SRAM addresses automatically to set up watches: `avr-nm --demangle app.elf | grep -E " [dDbB] "`
- `--dump-regs`: Prints all registers, SP, and SREG at every breakpoint.
  - *Tip for LLMs*: Under the AVR-GCC ABI, the first integer argument to a function is passed in `r24`/`r25`, and the second in `r22`/`r23`.
- `--dump-sram <addr:len>`: Hex dump an SRAM range when hitting a breakpoint.
- `-t <cycles>`: Time-series trace; print PC and watches periodically.

### Profiling and Coverage (`.elf` required)
- `--coverage`: Print per-function code coverage percentage at the end of the simulation.
- `--profile`: Output a cycle-exact flat profile, sorted by self-cycles.
- `--callgraph`: Output edge call counts, cycle costs, and identify the hottest execution path.
- `--profile-out <file>`: Write reports to a file instead of stdout (highly recommended for LLMs to read without cluttering terminal output).

Example Profiling Commmand:
```bash
bin/protosim app.elf --profile --callgraph --coverage --max-steps 1000000 --profile-out report.txt
```

### Serial UART Interaction
If the firmware reads from or writes to `uart_rx()`/`uart_tx()`, `protosim` bridges this to the host:
- **Linux PTY**: You can provide stimuli by writing to `/tmp/simavr-uart0` (e.g., with Python scripts, echo, or picocom).
- **Windows TCP** uses the printed port on `127.0.0.1`. Add `--wait-tcp` to connect before the first instruction.

#### Deterministic Testing (Headless UART)
Instead of dealing with asynchronous PTYs or TCP sockets, you can instruct `protosim` to handle I/O deterministically within the main simulation loop:
- `--uart0-in <string>` replays a literal string. Use `--uart0-in-file <path>` for binary input.
- `--uart0-baud <baud>` sets the input rate in 8N1 frames. The default is one byte per millisecond.
- `--uart0-out <file>`: Capture all UART TX output to a file.
- `--exit-on-uart <string>` waits for a TX marker. A run that ends without it returns a nonzero exit status.

Example Deterministic Test:
```bash
bin/protosim app.elf --uart0-in $'hello\n' --uart0-out out.txt --exit-on-uart "SUCCESS" --max-steps 10000000
```
This is the **preferred approach** for LLMs to build self-verifying test scripts without complex asynchronous Python subprocesses.

### Reset and Reset Cause
Firmware and bootloaders read `MCUSR` to learn why the part was reset. `protosim` records the cause as a chip does (flags add up until firmware clears them; a power-on clears the others and RAM):
- `--reset-cause <power|pin|brownout|watchdog>`: Cause the first start reports (default `power`).
- `--reset-at <ms>[:cause]`: Reset at that simulated time; repeatable; the cause is `pin` when omitted.
- `--reset-vector <addr>`: Where a reset leads (e.g. `0x7800` for a boot section). With `--bootloader` it is the bootloader entry by default.
- Linux/macOS: `kill -USR1 <pid>` pulls the reset pin of a running simulation, `kill -USR2 <pid>` cycles the power.

Example: check that firmware tells a pin reset from a watchdog reset:
```bash
bin/protosim app.elf --uart0-out out.txt --max-steps 3000000 --reset-at 20:pin --reset-at 40:watchdog
```
Each reset appears in the log as `[RST] pin reset at 20.000 ms → PC=0x0000 MCUSR=0x02`.

### Pins, Analog Inputs and Sleep
For firmware that works on pins and for parts without a USART (ATtiny25/45/85). Times are simulated ms; a pin is `B3`.
- `--soft-uart <rx>,<tx>[,<baud>[,<gap>]]`: A serial line on two pins on the PTY in place of UART0 (e.g. `B0,B1,9600`; `<rx>` is where the part receives).
- `--pin-set <pin>:<0|1>[@<ms>]`, `--pin-wave <pin>:<period>[:<from>[:<to>]]`, `--pin-pull <pin>:<0|1>`: Drive input pins; give an open-drain line its pull-up.
- `--pin-log <pin>`: Log every change (`[PIN] B3=0 at 10016.758 ms`). `--pin-duty <pin>[:<window>]`: Log the duty cycle per window.
- `--adc <channel|temp>:<mV>[@<ms>]`, `--vcc <mV>[@<ms>]`: Voltages at ADC inputs and the supply; repeatable to change them over time.
- `--warp`: A sleeping part, or one that polls its UART, costs no real time (simavr otherwise sleeps on every UART status read: polled output runs ~80x slower than real time). `--run-ms <ms>`: Stop after that much simulated time. `--dump-eeprom <addr>:<len>`: Print EEPROM at the end.
- At the end of a run with sleep: `[SLEEP] asleep 99.99% of 640000.000 ms, awake 42.077 ms`.

Example: a watchdog chip whose heartbeat input stops after 6 s must pull its reset output about 4 s later:
```bash
bin/protosim keeper.elf -m attiny85 -f 8000000 --warp --pin-pull B3:1 --pin-log B3 --vcc 5000 --pin-wave B2:200:0:6000 --run-ms 15000
```

### RP2040 and RP2350 on Linux, macOS and Windows
Check `--help` for Bramble. Follow [Windows setup](WINDOWS.md) to enable it with MinGW. Interactive UART uses TCP on Windows and a PTY on Unix.
protosim picks the target from the file: an Arm `.elf` or a `.uf2` runs on Bramble, an AVR `.elf` or a `.hex` on simavr (`--target avr|rp2040|rp2350` to choose).
- Build with the Pico SDK 2.x (`arm-none-eabi-gcc`, `cmake`); `examples/rp2/build.sh` shows how. Without picotool the SDK makes `.elf` files, which run as they are.
- Shared options work: `--uart0-in/out`, `--exit-on-uart`, the PTY at `/tmp/simavr-uart0`, `--pin-set/wave/pull/log/duty`, `--adc`, `--warp`, `--run-ms`, `--max-steps` (prints the PC of both cores), `[SLEEP]`.
- Both chips accept `GP0` through `GP29`. The RP2350B model extends to `GP47`. ADC inputs 0 through 3 are GP26 through GP29 and `temp` is the sensor (12 bits of 3.3 V). Default clocks are 125 MHz on RP2040 and 150 MHz on RP2350.
- AVR-only options (`--reset-*`, `--bootloader`, `--dump-eeprom`, `--soft-uart`, `--vcc`, `-d`, `-b`, `-w`, profiling) stop with `ERROR: ... is not served on bramble`.
- Use `--warp` for sleeping RP2040 and RP2350 firmware. Each core's SysTick follows its own step ratio. Use `--uart0-out` for headless timing checks.
- Both cores are stepped in turn, the same way every run; `--core-skew <n>:<m>` gives core 0 n steps, then core 1 m, to try what crosses between the cores in other orders (e.g. `3:1`, `1:13`).
- On the experimental RP2350 Arm target, UART, both timer alarm banks, SIO outputs on both cores and core 0 GPIO edge interrupts have regression tests. The 125 ms `blink_sleep.elf` test fits in one million steps with `--warp` at 150 MHz. RISC-V images are refused.
- Both RP2 Arm chips expose SIO and free-running PWM outputs. For `pwm_probe.elf` use `--pin-log GP10 --pin-log GP11 --pin-duty GP10:2 --pin-duty GP11:2 --warp --run-ms 12 --uart0-out pwm.txt`. Expect 25% and 75%. Input B clock modes, PWM DMA and PIO pin routing remain unsupported.

Trace a minute of RP2040 LED activity with `sleep_ms()` and `--warp`.
```bash
bin/protosim blink.elf --pin-duty GP25:1000 --warp --run-ms 60000 --uart0-out out.txt
```

## 5. Troubleshooting
- If step limits are reached before target behavior occurs, **increase `--max-steps`**.
- If a function shows 0% coverage (`NEVER REACHED`), ensure your step budget is high enough and that proper UART input was provided to trigger those code paths.
- MCU defaults to `atmega328p` and the clock defaults to `16000000` Hz. Specify `-m` and `-f` flags explicitly if simulating a different target.
