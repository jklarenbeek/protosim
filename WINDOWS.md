# protosim on Windows 11 — Setup Guide

Build with **MSYS2 UCRT64 + MinGW**. The AVR port has run on Windows 11.
The combined AVR and RP2 executable passed on
[native Windows Server 2025](documents/optimization-campaign.md#09-native-windows)
and in a separate Wine run. The RP2 suite has yet to run on Windows 11.
Protosim keeps both emulator checkouts at their pinned revisions.

---

## Quick reference

| Component | Path |
|-----------|------|
| MSYS2 root | `C:\Tools\msys64` |
| gcc / make | `C:\Tools\msys64\ucrt64\bin` |
| libsimavr.a | `libraries\simavr\simavr\obj-x86_64-w64-mingw32\libsimavr.a` |
| Win32 shim | `include\win32_compat.h` |
| Build script | `scripts\build-simavr-win.bat` |
| Binary | `bin\protosim.exe` |

---

## Step 1 — Install MSYS2

Download and run the installer from [msys2.org](https://www.msys2.org/). Install to **`C:\Tools\msys64`**.

Open the **UCRT64** shell and install dependencies:

```bash
pacman -Syu
pacman -S mingw-w64-ucrt-x86_64-gcc \
          mingw-w64-ucrt-x86_64-make \
          mingw-w64-ucrt-x86_64-libelf \
          mingw-w64-ucrt-x86_64-python
```

> [!IMPORTANT]
> Use the **UCRT64** variant — not MINGW64 or MSYS. The shell shortcut is "MSYS2 UCRT64".

---

## Step 2 — Clone and initialise the repo

Use a Windows Command Prompt for the following commands. In PowerShell,
prefix local scripts with `.\` and set `$env:Path` using PowerShell syntax.

```bat
git clone https://github.com/jklarenbeek/protosim.git
cd protosim
git submodule update --init libraries/simavr libraries/bramble
```

---

## Step 3 — Build libsimavr.a

```bat
scripts\build-simavr-win.bat
```

Expected output:

```
==========================================
 Building simavr core on Windows...
==========================================
Generating sim core headers...
[1/3] Compiling sim/*.c files...  (13 files + sim_gdb.c)
[2/3] Compiling avr/*.c files...  (15 files)
[3/3] Compiling cores/sim_*.c ... (40 AVR MCU cores)
Archiving libsimavr.a...
==========================================
 SUCCESS: simavr built
 > libraries\simavr\simavr\obj-x86_64-w64-mingw32\libsimavr.a
==========================================
```

---

## Step 4 — Build protosim.exe

Add the UCRT64 bin directory to your PATH (needed for `mingw32-make` and `gcc`):

```bat
set PATH=C:\Tools\msys64\ucrt64\bin;%PATH%
mingw32-make
```

Expected output:

```
gcc ... -o bin/protosim.exe src/protosim.c src/uart_com.c ...
```

Verify:

```bat
bin\protosim.exe --help
```

Check for `bramble` in the list of backends. If you also build on Linux
or WSL, keep separate build directories or clean the objects before
switching host compilers.

---

## Step 5 — First run

```bat
bin\protosim.exe examples\demo\demo.elf -m atmega328p -f 16000000 --max-steps 50000
```

Expected:

```
uart_com_init listening on TCP 127.0.0.1:4000
uart_com_connect: UART0 is connected to TCP port 4000

To connect:
  putty.exe -telnet 127.0.0.1 4000

protosim running examples\demo\demo.elf on atmega328p at 16000000 Hz
[DBG] Will exit after 50000 steps.
[DBG] MAX-STEPS (50000) reached — stopping.
[DBG] Final PC=0x00b4  cycle=83389
[DBG] === Simulation Summary ===
[DBG]   Total steps : 50000
[DBG]   Total cycles: 83389
[DBG] ==============================
```

---

## RP2040 and RP2350 on Windows

The [Native Windows workflow](.github/workflows/native-windows.yml)
builds the AVR demo and RP2 firmware once and verifies them on Linux.
A fresh Windows Server 2025 runner downloads the same ELF files and
installs MSYS2 UCRT64. It builds AVR alone, enables Bramble without
cleaning, then checks the demo, ELF stack reservations, PWM and SPI
registers and both RP2 targets. It also compares the
[Protoduino simulation controls](documents/optimization-campaign.md#09a-protoduino-replay)
against the exact UART bytes recorded on Linux. To repeat that step with
the downloaded `verified-firmware` artifact, initialize the pinned
`libraries/protoduino` submodule and pass the extracted controls directory
to the replay script from the Protosim root.

```bat
python -Bu tests\test_board_kit.py path\to\verified-firmware\libraries\protoduino\tools\out
```

The [Windows Server 2025 run](https://github.com/jklarenbeek/protosim/actions/runs/49147823211/job/151189161085)
matched all eleven UART and twelve bus model recordings from Linux.
The log records the OS build, compiler and source revisions.
Select **Actions → Native Windows → Run workflow** to repeat the checks
on demand. Pushes to `main` that touch the listed inputs also run them.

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

Keep UCRT64 Python on PATH for `mingw32-make`, including AVR-only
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
| 2 | `sim_avr.c` uses `clock_gettime(CLOCK_MONOTONIC_RAW, …)` | `#undef CLOCK_MONOTONIC_RAW` so it falls into the `gettimeofday()` branch (already provided by MSYS2 UCRT64) |
| 3 | `ssize_t` may not be defined in all MSYS2 build modes | Typedef guard: `typedef long ssize_t` under `_SSIZE_T_DEFINED` |
| 4 | `protosim.c` includes `<libgen.h>` for `basename()` — not available in MinGW | Inline `basename()` implementation |

MSYS2 UCRT64 already provides everything else simavr needs: `usleep()`, `gettimeofday()`, `pthread.h` (via winpthreads), `sys/time.h`, `unistd.h`. Far less shimming was required than expected.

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
|---------|-----|
| `gcc not found` in `build-simavr-win.bat` | Run `set PATH=C:\Tools\msys64\ucrt64\bin;%PATH%` first |
| `libsimavr.a not found` when running `mingw32-make` | Run `scripts\build-simavr-win.bat` first |
| `avr-gcc` not found | Install from PlatformIO (`pio pkg install -g -t toolchain-atmelavr`) or WinAVR |
| MSYS2 wrong variant | Use UCRT64 shell — not MINGW64 |
| `undefined reference to pthread_*` | Add `-lpthread` (already in Makefile `LDFLAGS`) |
| `undefined reference to elf_*` | Install `mingw-w64-ucrt-x86_64-libelf` and check that `gcc` comes from the same UCRT64 installation. |
