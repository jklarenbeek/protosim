# Protosim on Windows

Choose the toolchain for the PC running Protosim. Both builds can run
AVR, RP2040 and RP2350 Arm firmware. They use the same pinned simavr
and Bramble sources.

| Host | MSYS2 environment | Compiler | Directory under `C:\Tools\msys64` |
|---|---|---|---|
| Windows x64 | UCRT64 | GCC | `ucrt64\bin` |
| Windows 11 Arm64 | CLANGARM64 | Clang | `clangarm64\bin` |

The [native tests](documents/optimization-campaign.md#09b-windows-11-arm64)
passed on Windows 11 Enterprise Arm64 and Windows Server 2025 x64.
Earlier Windows 11 testing covered AVR. RP2 on Windows 11 x64 remains
unverified.

## Step 1 — Install MSYS2

Install [MSYS2](https://www.msys2.org/) and Git for Windows. These
examples use `C:\Tools\msys64`. For another installation directory,
adjust `MSYS2_ROOT` in step 2.

Open the MSYS2 shell for your host. Run `pacman -Syu` and follow any
restart instructions before installing the matching packages.

**x64** users run this in the UCRT64 shell.

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc \
  mingw-w64-ucrt-x86_64-make mingw-w64-ucrt-x86_64-libelf \
  mingw-w64-ucrt-x86_64-python
```

**Arm64** users run this in the [CLANGARM64 shell](https://www.msys2.org/docs/arm64/).

```bash
pacman -S --needed mingw-w64-clang-aarch64-clang \
  mingw-w64-clang-aarch64-make mingw-w64-clang-aarch64-libelf \
  mingw-w64-clang-aarch64-python
```

## Step 2 — Clone and initialise the repo

Run the remaining commands in one Windows Command Prompt. Use a fresh
checkout when switching host architectures because Protosim object
files share a build directory.

```bat
git clone https://github.com/jklarenbeek/protosim.git
cd protosim
git submodule update --init libraries/simavr libraries/bramble
set "MSYS2_ROOT=C:\Tools\msys64"
```

## Step 3 — Build libsimavr.a

Choose one block. The script builds the archive in
`libraries\simavr\simavr\obj-<compiler target>`. The Makefile uses the
same compiler's `-dumpmachine` output to find it.

**x64**

```bat
set "PATH=%MSYS2_ROOT%\ucrt64\bin;%PATH%"
scripts\build-simavr-win.bat
```

**Arm64**

```bat
set "PATH=%MSYS2_ROOT%\clangarm64\bin;%PATH%"
scripts\build-simavr-win.bat clangarm64
```

## Step 4 — Build protosim.exe

Use `mingw32-make BRAMBLE=1` on **x64**. On **Arm64**, use
`mingw32-make CC=clang BRAMBLE=1`. Include `CC=clang` on every
subsequent Arm64 Make command, including the register tests below.

```bat
bin\protosim.exe --version
bin\protosim.exe --help
```

Check the Protosim revision and both backend revisions. An AVR-only
build reports `bramble disabled`.

## Step 5 — First run

Build the [demo firmware](#compiling-test-firmware-optional) or use the
prebuilt examples from a [Native Windows run](https://github.com/jklarenbeek/protosim/actions/workflows/native-windows.yml).
For prebuilt examples, use a fresh checkout, initialize the decoder
with `git submodule update --init libraries/protoduino`, then extract
the matching `verified-firmware` artifact at the checkout root. Check
that `examples\demo\demo.elf` exists before running the demo.

```bat
bin\protosim.exe examples\demo\demo.elf -m atmega328p -f 16000000 --warp --run-ms 75 --uart0-out ready.bin --exit-on-uart "protosim-demo ready"
```

The program exits successfully when the marker reaches `ready.bin`.
Check for `"reason":"uart_match"` in the result.

## Optional circuit editor

The same compiler and architecture must be used for both programs.
Install the extra libraries in the matching MSYS2 shell. For UCRT64 run

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-{sdl3,cairo,pkgconf}
```

For CLANGARM64 run

```bash
pacman -S --needed mingw-w64-clang-aarch64-{sdl3,cairo,pkgconf}
```

Return to the Command Prompt from step 4, with the corresponding MSYS2
bin directory on PATH for the SDL3 and Cairo DLLs. On Arm64 add
`CC=clang` to the Make command. The first build fetches pinned Clay and
yyjson sources. Use `CIRCUIT=1` in place of `GUI=1` for the worker alone.

```bat
mingw32-make -j4 GUI=1
bin\protosim.exe --circuit-check examples\circuits\feedback.circuit.json --save build\oscillator.json
bin\protosim-circuit.exe build\oscillator.json build\circuit\feedback.elf --ms 32
```

The feedback image is in the workflow's `verified-firmware` artifact.
Omit the firmware path to edit a circuit on its own. See the
[circuit guide](documents/circuits.md) for wiring, probes and JSON.

## RP2040 and RP2350 on Windows

The [Native Windows workflow](.github/workflows/native-windows.yml)
builds the AVR demo and RP2 firmware once and verifies them on Linux.
The Windows 11 Arm64 and Windows Server 2025 x64 jobs download the same
files. Each runner installs its own MSYS2 tools, builds AVR alone, enables
Bramble without cleaning and runs the demo again. The workflow checks the
Windows edition and OS architecture and reads the machine type from the
executable's PE header. It requires an Arm64 executable on Windows 11.

Each job checks ELF stack reservations, PWM and SPI registers, both RP2
targets and the [Protoduino simulation controls](documents/optimization-campaign.md#09a-protoduino-replay).
With the files from step 5 in place, run these checks.

```bat
python -B tests\test_avr_aliases.py bin\protosim.exe
python -u tests\test_windows_rp2.py
python -Bu tests\test_board_kit.py libraries\protoduino\tools\out
```

The first test distinguishes ATmega324 and ATmega328 aliases by their
Timer 0 vectors. The second covers RP2040 and RP2350 execution, including
simultaneous loopback connections and reconnects. The last compares 11
UART and 12 bus model recordings with Linux byte for byte.

Select **Actions → Native Windows → Run workflow** to rebuild the
firmware and run both Windows jobs. Pushes to `main` that touch the
listed inputs also run them.

Use `mingw32-make` for the Windows build. The Makefile selects
`cmd.exe` even when Git Bash is on PATH. It uses backslashes to launch
the test programs because the command interpreter treats a forward slash
in an unquoted command name as the start of an option.

The same `bin\protosim.exe` runs AVR, RP2040 and RP2350 Arm images. Make
enables Bramble when its submodule is present. Use `mingw32-make BRAMBLE=0`
for AVR alone or `mingw32-make BRAMBLE=1` to require both backends.
The Windows build links the MinGW runtime libraries statically.

```bat
bin\protosim.exe --help
bin\protosim.exe examples\rp2\out\rp2040\uart_echo.elf --wait-tcp
bin\protosim.exe examples\rp2\out\rp2350\uart_echo.elf --uart0-in-file input.bin --uart0-baud 115200 --uart0-out reply.bin --run-ms 100
```

For the file example, end the input line with CR or LF. For an interactive
session, connect a raw TCP terminal to the printed address. The simulator
binds only to loopback and tries ports 4000 through 4009. `--wait-tcp`
keeps the initial greeting available until a client connects. File mode
bypasses the listener.

Build the examples with `examples/rp2/build.sh` in a Pico SDK build
environment or copy the generated `rp2040` and `rp2350` directories into
`examples/rp2/out`. Run `python tests/test_windows_rp2.py` on Windows or
`python3 tests/test_windows_rp2.py --wine` on Linux. Use `--images DIR` to
choose another directory containing both sets of firmware. Rebuild older
image sets to include these regression tests.

- `mingw32-make BRAMBLE=1 test-rp2-sram` loads both SDK `uart_echo.elf`
  files before boot. It checks the stack reservations in the last SRAM
  bank of each chip, adjacent bytes and the first CPU register.
- `uart_tx_irq.elf` checks RX while the TX FIFO is full and sleep
  between 9,600-baud refills on both chips.
- `gpio_probe.elf` checks SIO latches and interrupt status on both chips.
  The RP2350 run adds the GPIO coprocessor and high pins. The tests also
  check GP25 after a timer alarm, GP15 on core 1 and GP2 edge interrupts.
- `sleep_timers.elf` compares ordinary stepping and `--warp` at four
  core step ratios. It checks each core's SysTick and simultaneous
  TIMER1 interrupts across counter wrap on RP2350. The blink control
  compares UART bytes, pin times, duty and sleep reports.
- `pwm_probe.elf` checks GP10 at 25% and GP11 at 75% with wrap interrupts.
  `pwm_control.elf` checks buffered updates, pin selection, peripheral
  and watchdog resets, and the second wrap interrupt on RP2350. Both
  probes must agree with and without `--warp`. Run
  `mingw32-make BRAMBLE=1 test-pwm-clock` for the register checks.
- `mingw32-make BRAMBLE=1 test-spi-loopback` checks both PL022 ports,
  frame widths, independent controller resets and device callbacks.
- `rp2350/sdk_startup.elf` checks UART timing, RAM vectors and timer
  interrupts on both sides of a watchdog reset. The reset must clear
  TIMER1's pause bit, armed alarms and interrupt enables.
- `rp2350/high_irq.elf` checks interrupt masks, priorities and UART0
  refills beyond the 32-byte FIFO.
- `rp2350/exclusive_byte.elf` checks competing byte stores and a restart
  of core 1 at three different core step ratios.
- `rp2350/halfword_multiply.elf` checks signed products, high registers,
  overlapping operands and conditional execution.
- `rp2350/layout_ops.elf` checks the display tree walk, byte order within
  halfwords, register shifts and the condition flags.

Keep the selected MSYS2 Python on PATH for `mingw32-make`, including AVR-only
builds. Make generates the version information and builds the
[local GDB listener](scripts/prepare-gdb.py) before linking the
simavr archive. The
[Bramble adapter](scripts/prepare-bramble.py) checks the pinned sources
and writes the adjusted headers, CPU, instruction, NVIC, GPIO, PWM, SPI and memory bus files to `build/bramble`.
The resulting executable runs without Python.

The Windows build uses the same deterministic core scheduling, IRQ and
peripheral models as the Unix driver. Its adapter omits the standalone
Bramble host services for virtual networking, inter-instance wires, GDB,
wall-clock alarms, SPI flash files and host-thread scheduling. Protosim
provides its own time limits and UART. RP2350 remains experimental with
the [same limitations](README.md#rp2040-and-rp2350) as on Unix. The
[campaign](documents/optimization-campaign.md#09-native-windows) records
the native and Wine results separately.

## How the Windows compatibility works

simavr uses several POSIX APIs with different behavior on Windows.
Protosim injects a compatibility header into each simavr compile unit.

```
gcc -include include/win32_compat.h -c simavr/sim/sim_avr.c ...
```

### What `include/win32_compat.h` shims

| # | Problem | Fix |
|---|---------|-----|
| 1 | `sim_gdb.c` calls `close(socket_fd)` | `close()` → `closesocket()` — only active when compiled with `-DSIM_GDB_COMPILE` |
| 2 | `sim_avr.c` uses `clock_gettime(CLOCK_MONOTONIC_RAW, …)` | `#undef CLOCK_MONOTONIC_RAW` so it falls into the `gettimeofday()` branch (provided by MSYS2) |
| 3 | `ssize_t` may not be defined in all MSYS2 build modes | Typedef guard: `typedef long ssize_t` under `_SSIZE_T_DEFINED` |
| 4 | `protosim.c` includes `<libgen.h>` for `basename()` — not available in MinGW | Inline `basename()` implementation |

Both MSYS2 toolchains provide `usleep()`, `gettimeofday()`, `pthread.h` via winpthreads, `sys/time.h` and `unistd.h`.

### `close()` disambiguation detail

`sim_gdb.c` calls `close()` on **socket** file descriptors — this must map to `closesocket()`.
Other simavr files call `close()` on **regular file** descriptors — this must stay as POSIX `close()`.

The build script compiles `sim_gdb.c` separately with `-DSIM_GDB_COMPILE`:

```bat
gcc %CFLAGS% -DSIM_GDB_COMPILE -c sim_gdb.c -o sim_gdb.o
```

The final link resolves these functions from `build/sim_gdb_local.o`
ahead of `libsimavr.a`. It uses the same socket compatibility flag,
binds to loopback with exclusive address use and reports the port only
after a successful listen. Use `--gdb-port 0` for concurrent sessions.
Check the executable with `bin\protosim.exe --version`. See the
[CLI result format](README.md#reading-the-result) for automation.

The shim activates the `close()` → `closesocket()` remap only when that macro is defined, leaving all other files unaffected.

### Windows UART

On Windows, `src/uart_com.c` bridges AVR UART0 through Winsock. Bramble uses
`src/tcp_line.c` to poll a loopback socket from the simulation loop.

Connect to the virtual UART from a second terminal:

```bat
putty.exe -raw 127.0.0.1 4000
```

---

## Compiling test firmware (optional)

To compile the demo firmware included in `examples/demo/`:

```bat
rem Using PlatformIO's bundled avr-gcc:
set AVRGCC=%USERPROFILE%\.platformio\packages\toolchain-atmelavr\bin\avr-gcc.exe
%AVRGCC% -mmcu=atmega328p -DF_CPU=16000000UL -Os -g -o examples\demo\demo.elf examples\demo\demo.c

rem Or avr-gcc from https://www.tindie.com/products/tinyavr/avr-gcc-for-windows/:
avr-gcc -mmcu=atmega328p -DF_CPU=16000000UL -Os -g -o examples\demo\demo.elf examples\demo\demo.c
```

---

## Troubleshooting

| Symptom | Fix |
|---|---|
| Compiler missing in `build-simavr-win.bat` | Check `MSYS2_ROOT` and install the matching packages from step 1. |
| `libsimavr.a` missing | Repeat step 3 and use the same compiler in step 4. On Arm64, pass `CC=clang` to Make. |
| `avr-gcc` missing | Install the AVR toolchain to compile firmware or use a prebuilt ELF. |
| Wrong machine type at link time | Check `gcc -dumpmachine` or `clang -dumpmachine`. Use a separate checkout per host architecture. |
| Undefined `pthread_*` or `elf_*` symbols | Use the compiler, winpthreads and libelf from the same MSYS2 environment. |
