# Protosim optimization campaign

## Router

The [technical report](report/part3.html) and [recorded checks](checks/results.txt)
describe earlier builds. The checks start at `6fadc6f`. This campaign
rechecks findings against source starting at `ec69c2e` on 12 December
2026. Preserve historical results. Record new evidence alongside each
work order. The companion Protoduino campaign lives at
`docs/optimization-campaign.md` in that repository.

Take the first ready order that can be verified. Keep AVR-only builds
working, retain the pinned backend revisions and test the same ELF on
each supported host. Check the [Windows guide](../WINDOWS.md) for the
UCRT64 and CLANGARM64 builds and the [CLI guide](../README.md) for option semantics.

Protoduino library **04** verified bounded UTF-8 records. [Order 07](#07-cli-and-mcp-diagnostics)
verified startup, stop reasons and caller behavior. Protoduino library
**05** then replayed interrupted EEPROM writes on both hosts.
[Order 10](#10-mcp-and-linux-packages) verified all three Linux packages
and compared the CLI and MCP results on Linux and under Wine. Protoduino
library **07** verified fixed-point PI control on seven simulated targets.
Protoduino SH01–SH10 passed on simulated AVR and RP2. Each target emitted
the same 77-byte autostart and update transcript on Linux and under Wine.
See the [shell campaign](../libraries/protoduino/docs/shell-campaign.md)
for configuration, examples and scheduler measurements.
Protoduino library **06**, **08–10** and **11b** passed with simulated
input, and TUI **05–07** passed the terminal and simulator checks.
[Order 08j](#08j-spi-loopback-and-controller-reset) supports the native
SPI driver tests. [Protoduino 10 and TUI 08](../libraries/protoduino/docs/optimization-campaign.md#10-board-and-uart-comparison)
compared the same UART workloads on Linux and Windows under Wine.
All eleven transcripts matched, including three baud rates on ATmega2560,
RP2040 and RP2350 and two single-core controls. Board measurements remain
open. [Order 09](#09-native-windows) passed on Windows Server 2025.
[Order 09a](#09a-protoduino-replay) confirmed that all eleven UART and
twelve bus model transcripts also matched on native Windows.
[Order 09b](#09b-windows-11-arm64) corrected AVR device selection and
verified the same suite on Windows 11 Arm64 and Windows Server 2025 x64.
The [board verification campaign](../libraries/protoduino/docs/board-verification.md)
provides test images and digital trace checks for Protoduino optimization
**10**, TUI **08** and library **03a** and **03c**. The next gate is a
set of physical recordings with the board and instrument settings.

The [circuit campaign](circuit-campaign.md) tracks the optional worker
and desktop application separately. Its virtual devices and trace checks
do not replace the board measurements.

Protosim v1.0.13 and v1.0.14 pin Protoduino v0.0.15 at `62e18ef` for the
[AVR compiler and replay checks](#09a-protoduino-replay). The Pages
tests check every guide's Protoduino source links against this checkout,
including the two sketches moved into `examples/7-text-ui`. Protosim
v1.0.12 used v0.0.14 at `9cbfd8a`, which changed only the version
relative to the v0.0.14-rc.1 probes in Protosim v1.0.11.

The UART2 probe identifies the chip and clock and counts core 1 passes
during the foreground UTF-8 scans. With Protosim v1.0.10 the eleven ELF
reports matched on Linux and Windows under isolated Wine 11.23. The
three Intel HEX and eight UF2 UART images also matched their ELF reports
byte for byte on both hosts. This includes the extra RP2350 compatibility
block emitted by picotool 2.2.0. Replay a kit from the repository root.

```sh
python3 tests/test_board_kit.py path/to/board-kit.zip
python3 tests/test_board_kit.py path/to/board-kit.zip --wine
```

The [replay](../tests/test_board_kit.py) selects the UART workloads
from the ZIP. [Order 09a](#09a-protoduino-replay) compares both UART
and bus models from a build directory. The pin images require wiring
and captures. The first Windows Server run in **09** predates these workloads.

| Order | Depends on | Status | Work and acceptance gate |
|---|---|---|---|
| 01 | None | Verified | Address the crash exit in PS01 and replay in PS15. Preserve reports on a failed marker. Check input containing NUL, late RX, flow control, baud pacing, reset, overlap and markers over 511 bytes. |
| 02 | 01 | Verified | Fix Arm Thumb returns through `ldr.w pc, [sp], #4` on RP2350. Run the focused firmware and both portable and native Protoduino UTF-8 fixtures. |
| 03 | 01–02 | Verified under Wine | Enable Bramble with MinGW. Require both RP2 images, live loopback UART, multicore FIFO, GPIO, ADC, watchdog and a failing assertion. Switch between AVR-only and dual-backend builds without cleaning. |
| 04 | 01 | Verified | Remove the 32 KiB coverage/profile limit (PS03). Exercise a sparse ATmega2560 image at `0x20000`, aliases, resets and totals. |
| 05 | 01, 04 | Verified under Wine and Linux | Recheck PS05, PS08 and the HEX findings PS09/10/14. Validate data and flash extents before copying. Use fixtures for discontiguous sections, checksums, address overflow, final flash byte, overlays and malformed ranges. Require diagnostics and unchanged app bytes outside the overlay. |
| 06 | 04 | Verified under Wine and Linux | [Reproduce PS04 and PS06](#06-avr-interrupt-attribution) with an interrupted foreground call, nested calls and known SREG values. Check RETI attribution and reset boundaries. Separate symbol coverage from instruction coverage and expose table truncation. |
| 07 | 01 | Verified under Wine and Linux | Finish [PS01 and PS12 diagnostics](#07-cli-and-mcp-diagnostics). Help works before firmware selection. Add version and backend provenance, distinguish every stop reason and verify caller behavior in CLI and MCP tests. Check PS07 startup error handling. |
| 08a | 02–03 | Verified in simulation | Resolve paired stores on the Cortex-M33. Run the register probe and Protoduino pipe test below on Linux and Windows under Wine. Cover conditional execution, offsets, writeback and adjacent memory. Recheck shell startup separately. |
| 08b | 08a | Verified under Wine and Linux | Restore [Pico SDK 2.2 startup](#rp2350-shell-follow-up) on RP2350. Trace ROM lookup and clock setup. Require a working RAM vector table, a nonzero UART divisor, one alarm interrupt and the existing paired-transfer and UTF-8 results on both hosts. Recheck simulated time after clock setup. |
| 08c | 08b | Verified under Wine and Linux | Exercise [IRQ 33](#08c-high-interrupt-delivery) alone, masked and alongside a lower IRQ. Verify entry, acknowledgement and return. Preserve the full `ps` response, drain more than 32 bytes of uninterrupted dashboard TX and retain the RP2040 control. |
| 08f | 08b–08c | Verified under Wine and Linux | Fix [competing byte stores](#08f-rp2350-exclusive-byte-stores). Require one winner, an unchanged neighbour, correct status and a successful retry. Check the same firmware on Linux and Windows under isolated Wine. |
| 08h | 08c, Protoduino 13 | Verified under Wine and Linux | Trace [UART0 interrupts with a full FIFO](#08h-repeated-tx-interrupts). Require bounded interrupt counts on both RP2 chips, byte-exact output, preserved RX and baud pacing, and sleep between refills. Repeat on Linux and Windows under isolated Wine. |
| 08d | 02–03 | Verified under Wine and Linux | Reproduce the [M33 halfword multiply failure](#08d-rp2350-halfword-multiply). Check signed low halves, nonzero upper halves, register operands, IT conditions and four-byte PC advance. Retain the ordinary multiply control and run the same ELF on both hosts. |
| 08e | 08b, 08d | Verified under Wine and Linux | Trace the [polled layout stall](#08e-rp2350-layout-traversal). Check child indices, address arithmetic and memory against a small reference tree. Require all eleven frames and the end marker for the RP2350 demo on both hosts, with RP2040 as the control. |
| 08 | 08a | BR16 verified, BR06 PWM verified in 08i | Recheck [GPIO, alarms and multicore](#08-rp2-gpio) on both chips and hosts. Require pin traces and interrupt tests before enabling the pin recipe. Track PWM in 08i. |
| 08i | 08 | Verified under Wine and Linux | Model [PWM slice timing and output](#08i-pwm-on-gp10-and-gp11) on RP2040 and RP2350. Check wrap IRQs, both duty cycles, output selection, reset and warp parity. Keep PIO separate. |
| 08g | 08, 08f | Verified under Wine and Linux | Accelerate [sleeping RP2350 cores](#08g-rp2350-sleep-performance) under warp. Preserve both timers, per-core SysTick, wake ordering and elapsed time on Linux and Windows. |
| 08j | 08, Protoduino 03b | Verified under Wine and Linux | Check PL022 internal loopback and per-controller reset. Retain external device behavior and compare the AVR and RP2 firmware transcripts on both hosts. |
| 08k | 08b | Verified under Wine and Linux | [Load the RP2350 stack](#08k-shared-rp2-sram) in a fortified build. Check the last bank of each chip, preserve adjacent bytes and run the same ELF files on each host. |
| 09 | 03, 08k | Verified on Windows Server 2025 | Repeat the [Windows suite](#09-native-windows) in a fresh UCRT64 environment, including reconnects and simultaneous loopback instances. Record the Windows version, compiler and exact backend revisions. |
| 09a | 09, Protoduino 10 simulator controls | Verified on Linux, Wine and Windows Server 2025 | Compare [eleven UART and twelve bus workloads](#09a-protoduino-replay) byte for byte with the same ELFs on native Windows. |
| 09b | 09, 09a | Verified on Windows 11 Arm64 and Windows Server 2025 x64 | Verify the [Windows 11 Arm64 build](#09b-windows-11-arm64) and repeat the same checks on Windows Server x64. |
| 10 | 05–08 | Verified on Linux with Windows CLI checks under Wine | [Recheck MCP and packaging](#10-mcp-and-linux-packages). Gate packaging on identical CLI and MCP results, explicit unsupported operations and tests that propagate failed runs. |
| 10a | 10 | Verified on Fedora and Ubuntu | [Build on Fedora and Ubuntu](#10a-release-revisions) and verify that the tag, manifests, compiled binary and both backend revisions agree before publishing packages. |

PS11 and the reset and PTY fixes already present in the checkout have
regression coverage. Keep the existing reset tests. The Bramble UART FIFO
and dual-core ordering fixes also predate this campaign. RP2350 remains
experimental. The current tests establish execution of selected Arm images,
polled UART, Thumb returns, paired transfers, the scan fixtures and default
Pico 2 SDK startup. IRQ 33 refills UART0 independently. Two cores
can contend for the SDK byte locks in shared SRAM. Wider
peripheral support and hardware cycle accuracy remain open.

## 05 · AVR images and debug ranges

On 12 December 2026 the [image test](../tests/test_avr_images.py) compared
`f61b6b2` with the revised loader. An ATmega328P sketch reads flash at
`0x7804`, `0x7805`, `0x7ffe` and `0x7fff` into SRAM. A bootloader jumps
to the application, writes explicit image bytes `ff 00` and `55` at three
of those addresses and leaves a gap over `0x7ffe`.

| Input | Original bytes read | Current bytes read |
|---|---|---|
| Sparse application ELF | `11 22 33 44` with an overflow diagnostic | `11 22 33 44` |
| Same application as HEX | `ff ff ff ff` | `11 22 33 44` |
| Either application with ELF overlay | Application never populated SRAM | `ff 00 33 55` |
| Either application with HEX overlay | `ff 00 00 55` | `ff 00 33 55` |

Both overlays enter at `0x7800` on startup and after a pin reset. The
loader validates simavr's physical ELF chunks before copying, retains
application symbols and peripheral settings and tracks the exclusive
end of loaded flash. It no longer creates a second AVR for an ELF
overlay. An interactive STK500 upload takes one copy of the application.
File-based UART runs take none.

The original HEX reader accepted a bad checksum and put segment
`0x1001` plus offset `0x10` at `0x10010`. Both HEX paths now use one
reader with a 1,024-byte input block and a 260-byte record. Each record
is checked before writing. A later error aborts startup and discards
the instance. The standalone [section 29 driver](checks/hex_driver.c)
uses the same reader and reports `0x10020`. The archived results are
unchanged. An invalid `--dump-sram 0x8ff:2` previously returned success
without a breakpoint. Invalid ranges now exit with status 1 before
opening the UART, including on the last SRAM and EEPROM bytes.

| Simulator host | HEX parse ms, before → after | Text B change | Data B change | BSS B change |
|---|---:|---:|---:|---:|
| Linux GCC 16.2.1 | 2.20 → 1.46 | +1415 | −8 | −736 |
| MSYS2 UCRT64 GCC 16.2.0 under Wine 11.23 | 7.66 → 2.11 | +1196 | 0 | −736 |

GNU `size` measured the combined executables. The isolated parser comparison
used the old boot HEX reader and the new reader at `-O2`. Each trial read a
valid 256 KiB image 100 times with a warm file cache. The table gives the
median of five trials using each C runtime's `clock()`. Compare within a
host. The file used uppercase hex, CRLF, a type-04 base for each of four
64 KiB banks and 16 bytes per line. Each byte was the low byte of its
address plus the bank number modulo 256. The old reader allocated a full
image each time. The new reader writes directly to the simulator buffer.
The [AVR fixture](checks/firmware.c) reached `main` at cycle 451 both
times with `counter=0x1234`, identical UART output, 334 flash bytes and
60 static RAM bytes. No device firmware changed.

Run `python3 tests/test_avr_images.py` with avr-gcc and avr-objcopy.
Add `--wine bin/protosim.exe` with an isolated `WINEPREFIX` to repeat
the same images on Windows. The 94 cases passed on each host with
`BRAMBLE=0` and `BRAMBLE=1`, including switching builds without cleaning.
They also passed on Linux with undefined-behavior traps in Protosim.
The Linux rerun passed six UART groups, high-flash profiling, 29 reset
checks and 29 Bramble checks. All 11 Windows RP2 checks passed. The
Protoduino memory and module-loading tests passed on Linux, including
the ATtiny85, ATmega328P and ATmega2560 stack probes. Native Windows
verification remains order **09**.

## 06 AVR interrupt attribution

On 13 December 2026 the [interrupt fixture](../tests/profile_interrupt.S)
made Timer 0 overflow while interrupts were masked. The pending interrupt
arrived at the end of `call inner`. At cycle 23 on ATmega328P, simavr had
pushed the destination `0x006c` onto the stack and set the PC to vector
16 at `0x0040`. At `8f80aa3` the profiler recorded a call from `outer` to
`irq_handler`. It lost the real `inner` call. The next `RET` closed the
wrong foreground frame. The simulator still executed the expected code.

The [profiler](../src/profiling.c) now follows simavr's running interrupt
stack. It resolves a call interrupted at dispatch from the saved two- or
three-byte word address. Each interrupt level has its own cycle counter
and stack boundary. A call or return completes before a newly dispatched
interrupt starts. `RETI` resumes the interrupted clock. Reset and stop
charge only the observed portion of open calls. A jump across symbols
keeps the existing frame. The profiler skips GCC's `rcall .+0` stack
allocation idiom and recognizes extended indirect calls.

| Target | Earlier false edge | Restored `outer → inner` | `main → outer` cycles before → after | Separate interrupt cycles |
|---|---|---:|---:|---:|
| ATmega328P | `outer → irq_handler` | 6 | 39 → 35 | 17 |
| ATmega2560 | `outer → irq_handler` | 7 | 44 → 40 | 20 |

With Timer 1 preempting Timer 0 on ATmega328P, vectors 13 and 16 recorded
18 and 33 cycles respectively. The interrupted foreground call still took
35 cycles. A pin reset at cycle 32 interrupted the first ISR helper after
one cycle. Across both starts the two helper calls accumulated six cycles,
the two `inner` calls six cycles and the two interrupts 26 cycles. The
[regression](../tests/test_avr_profile.py) also dispatches at a `RET`.

The register dump used to report only carry. For `0x83` the firmware
read `0x83` into r20 while the dump showed `0x01`. The dump now uses
simavr's `READ_SREG_INTO`. All eight patterns (`00 80 02 01 83 5a a5 ff`)
matched r20 on both hosts. A separate Linux probe invoked the pinned
GDB implementation's `gdb_read_register` for register 32 on the same
firmware. All eight values matched.

### Coverage and limits

The coverage fixture reached four of five symbols and four of seven
estimated instructions. The existing `[COV] TOTAL` stayed at four of
eleven flash words, preserving the MCP percentage. The estimate skips
operand words of long jumps, calls and direct loads and stores. Embedded
data and padding still affect the denominator. The 513th symbol, 129th
active frame and 4,097th edge now produce explicit warnings. The last
retained symbol ends at the next address. Excess returns leave the
retained frames intact.

The sleeping control parked the PC on a `CALL`. Previously four sleep
advances charged 4,004 cycles to that symbol and created a spurious edge.
It now has zero hits and zero calls. A stopped debugger with no cycle
advance also skips instrumentation. The outer loop's step budget during a
debugger pause remains a separate PS02 issue. The first sleep interval can
still be bundled into the instruction that entered sleep by simavr.

### Cost and verification

Build both hosts with the pinned backends. Run the same images under
an isolated Wine prefix with the Windows executable.

```sh
python3 tests/test_avr_profile.py bin/protosim --wine bin/protosim.exe
avr-gcc -mmcu=atmega328p -nostdlib -DREPEAT tests/profile_interrupt.S -o repeat.elf
bin/protosim repeat.elf -m atmega328p --warp --max-steps 2800001 \
  --uart0-out uart.bin --profile --coverage --profile-out report.txt
```

The repeated fixture used 132 flash bytes and zero static RAM bytes.
Both versions executed 5,900,003 simulated cycles at 16 MHz. The corrected
report counted 100,000 calls to `inner` (600,000 cycles) and 100,000
interrupts (1,700,000 cycles). Host times below are median milliseconds
including startup from seven alternating trials after warmup. The spread
between runs exceeded the change in medians. These measurements establish
correctness without a demonstrated speedup.

| Dual-backend build | Profile and coverage ms before → after | Both off ms before → after | Text B change | Data B change | BSS B change |
|---|---:|---:|---:|---:|---:|
| Linux GCC 16.2.1 | 215.09 → 215.95 | 114.00 → 114.07 | +2160 | 0 | −98208 |
| MSYS2 UCRT64 GCC 16.2.0 under Wine 11.23 | 164.18 → 164.27 | 164.26 → 164.30 | +1988 | 0 | −98208 |

The edge and vector tables allocate 98,304 and 4,096 bytes only when
profiling is enabled. Linux GCC `-O2 -fstack-usage` reported a reduction
from 98,400 to 112 bytes per call-tree display level. The graph summary
fell from 99,936 to 1,632 bytes and the flat report from 49,248 to 4,192.
One sorted edge table now serves both views. Equal costs sort by flash
address so ties yield the same reports on both hosts.

All 12 reports matched byte for byte after CRLF normalization on Linux
and Windows under Wine, in both AVR-only and dual-backend builds. The
Linux undefined behavior checks passed. Both hosts passed all 94 image
invocations. Linux also passed the high-flash test, six UART replay
groups and 30 reset checks. The local dual-backend executables passed
the 12 report comparisons again. Protoduino's SPI suite passed all 21
host and AVR checks. The ATmega328P and ATmega2560 loopback and timing
sketches gave identical UART bytes on both simulator hosts. Native
Windows and physical AVR timing remain unverified.

## 07 CLI and MCP diagnostics

On 13 December 2026 at `c025f7d`, `--help` alone and the AVR crash status
already worked. The driver tried to load `--version` as firmware and
ignored an unknown AVR option. With TCP port 1234 occupied, `-d` still
announced a listener and returned 0 at the step limit. A missing UART
marker returned 1 in the CLI and an ordinary success response in MCP.

The [CLI result](../README.md#reading-the-result) separates the stop
reason from the assertion and file errors. A failed assertion keeps
its reports. The [GDB adapter](../scripts/prepare-gdb.py) requires a
single match for each modification to the pinned source. A busy port
now fails before the capture file opens. Two simultaneous sessions on
`--gdb-port 0` reported distinct, reachable loopback ports on both hosts.
The [build metadata](../scripts/build-info.py) records the package version
and each checkout. The archive builds used Protosim `c025f7d-dirty`,
simavr `a6fc4cc` and Bramble `b4380de`.

The [diagnostics test](../tests/test_diagnostics.py) passed with AVR-only
and dual builds on Linux and UCRT64 under isolated Wine 11.23. It checks
startup errors, completion, crash, budgets, UART markers and report
failures, plus Linux signals and capture errors. Both Arm targets reject
AVR profiling. The host MCP stdio tests passed against the TypeScript
build and release bundle. A 50,000-step trace previously stopped when
Node exhausted its output buffer. Streaming counted over 49,000 hits
and retained coverage and the final record with the truncation flag.
The pinned Bramble integration leaves semihosting disabled. Its two
reserved exit reasons remain unexercised. Native Windows remains open.

```sh
npm --prefix mcp-server run build
python3 tests/test_diagnostics.py bin/protosim --images examples/rp2/out \
    --wine bin/protosim.exe --mcp mcp-server/build/index.js
```

Use the isolated Wine prefix from order 03. Omit `--wine` for Linux
alone. Both hosts passed 94 AVR image invocations and 12 profile
comparisons each. Linux also passed six UART replay groups, high-flash
profiling, 30 reset checks and 53 RP2 checks. The Windows executable
passed all 30 RP2 checks after rebuilding the missing sleep timer ELF.
The dual binaries grew by 3,752 bytes on Linux and 4,008 bytes on
Windows in the sum of text, data and BSS reported by GNU size.
Firmware, target RAM and the emulator revisions stayed unchanged.
The documentation site built 42 pages with the local Protoduino
guides. All 12 site tests passed.

## 10 MCP and Linux packages

On 13 December 2026 the local order 07 server already propagated CLI
failures, counted breakpoints and retained bounded logs. In a separate
checkout of those inputs, `npm run package:ubuntu` succeeded with a
deliberately invalid TypeScript file that failed `tsc`. Both servers
advertised version 1.0.0 for Protosim 1.0.5. An initialization request
replaced a Mega configuration with an Uno and overwrote the sketch.
Missing input and an unknown tool returned literal template placeholders.

| Report ID | Check and outcome |
|---|---|
| MC01, MC04 | PlatformIO now receives separate arguments and an explicit working directory. Checked a directory containing spaces, an independent Mega board and environment, missing files, existing UTF-8 content and explicit overwrite. A local stand-in checked the PlatformIO command, missing output, compiler failure and timeout. No PlatformIO toolchain download was needed. |
| MC02, MC03, MC05 | Compared the final JSON result, status, stdout, stderr and UART bytes against direct runs. A matching marker produced one `main` hit, coverage and a hot path. The default UART bridge completed a bounded run. Missing markers, crashes, missing input, missing executables, invalid bounds and unsupported requests surfaced as errors. Interactive debugger and TCP waits direct callers to the CLI. |
| MC06 | The existing local bundle reproduced byte for byte from the order 07 source before retiring generated files. TypeScript now compiles once and esbuild consumes that output. The handshake uses the root package version. All three extracted launchers matched the fresh tool schemas and the simulator beside each launcher. |
| MC07 | The compiler and simulator have finite wall-clock limits and bounded log tails. The 50,000-step trace retained its hit count and terminal record. The timeout check returned an error with `timed_out` and the next request completed. |

With Node 24.22.1, avr-gcc 15.3 and nFPM 2.35.3,
[`npm run package`](../scripts/package.sh) passed for DEB, RPM and
Arch. The same compiler error now blocked the single-format DEB
command. Substituting an older MCP bundle in a scratch RPM failed the
extracted-file comparison and left the output directory empty.
The [package test](../tests/test_mcp.py) unpacks into temporary directories
without installing packages. The release workflow uses the same checks.

```sh
npm --prefix mcp-server ci --ignore-scripts
npm run package
python3 tests/test_mcp.py --images examples/rp2/out --wine bin/protosim.exe
```

See the [build requirements](../README.md#package-checks) and use the
isolated Wine prefix from order 03 for the last command. With both
`uart_echo.elf` images, the nine comparisons per server included
successful step limits and refused AVR profiling on both RP2 chips.
The Linux Node server drove the Windows executable under Wine 11.23.
Only text line endings were normalized. UART bytes were compared directly.
The same nine cases passed through each extracted Linux launcher.
The simulator binaries and firmware sources were unchanged. All 12
website checks passed against the 42-page local documentation build.

Native Windows, an actual PlatformIO build and distribution installs
remain untested. Breakpoint, coverage and hot-path summaries still
depend on the human trace format. A versioned metrics record and
seekable long traces remain possible follow-ups.

### 10 release check, 13 December 2026

The [previous package job](https://github.com/jklarenbeek/protosim/actions/runs/49120498948)
timed out waiting for an AVR debugger to stop. On Linux, sending
`SIGTERM` while the simulator waited for a connection reproduced the hang.
An interrupted `select()` could leave the listener marked in the input
set and lead to a blocking `accept()`. The [simavr adapter](../scripts/prepare-gdb.py)
now checks for a positive ready count before reading that set. Ten
consecutive idle shutdowns returned zero and reported `sigterm`. The
[diagnostics suite](../tests/test_diagnostics.py) checks this case and
reaps stalled children if a test times out.

The 1.0.6 builds passed the CLI and MCP checks on Linux and with the
Windows executable under isolated Wine 11.23. All three extracted
Linux packages passed. The [IPC shell](../libraries/protoduino/docs/messages.md)
and [PI replay](../libraries/protoduino/docs/pi.md) from Protoduino
0.0.4 produced identical UART bytes on both hosts for ATmega328P and
ATmega2560. The documentation build generated 44 pages and passed
13 tests. Chromium opened both guides from the homepage and search
results at 390, 768 and 1440 pixels without horizontal page overflow.

## 10a Release revisions

The v1.0.12 Linux executables reported the tagged commit with a
`-dirty` suffix. Repeating the workflow's permission change on the
tagged scripts changed `generate_compdb.sh` from 0644 to 0755. The
build already has executable setup scripts. The tag job now leaves
tracked files alone and runs [the release check](../tests/test_release.py)
before packaging. The branch job still sets snapshot versions.

Fedora's GCC built simavr under `obj-x86_64-redhat-linux`, while the
linker and the library check looked in `obj-x86_64-linux-gnu`.
Both now use the compiler target reported by `-dumpmachine`. The
AVR-only build and the switch to both backends passed without cleaning.
The SRAM, PWM and SPI tests passed on this host.

For v1.0.13, the [Ubuntu package build](https://github.com/jklarenbeek/protosim/actions/runs/49147823092)
and local Fedora build passed. On Fedora the extracted DEB, RPM and
Arch launchers each matched the CLI, including RP2040 and RP2350 cases.
The regression suites passed 94 AVR image runs, 12 profiles, UART
replay and 53 RP2 checks. The release check rejected tracked edits,
a stale executable, a version mismatch and a tag on a different commit.
Run `python3 tests/test_release.py v1.0.13` on a clean build of this tag.

## 08a evidence from Protoduino 05–06

The scheduler benchmark worked on all three targets. In the separate
pipe test the RP2350 failed immediately after `ipc_pipe_init`, before
the first transfer. This occurred before and after the Protoduino edits.
Reproduce from the sibling Protoduino checkout with Arm GNU 14.2 and
Pico SDK 2.2.0 using `bash tools/test_process_lifecycle.sh rp2350-pipe`.
Before 08a the check printed `FAIL pipe init` and exited nonzero. The same
ELF gave identical output with Linux and Windows Protosim under Wine.

An isolated register probe narrowed the issue down to the stores
below. Point `r9` at six aligned SRAM words initially holding
`0 0 0 0 55 66`. Load `r1=11`, `r2=22`, `r4=33` and `r5=44` in decimal.

```asm
strd r1, r2, [r9]
strd r4, r4, [r9, #8]
ldrd r3, r5, [r9, #16]
```

The six words should read `11 22 33 33 55 66`. Both Linux and Windows
under Wine printed `11 11 0 268436035 55 66` with the original probe.
The control load returned `55 66`. The first store (`e9c9 1200`) was
correct. Bramble treated the second (`e9c9 4402`) as a register list
because the two sources matched. It wrote r1, r10 and LR starting one
word too early. The LR value changes with the link address. GCC emits
the same pattern to zero the head and tail in `ipc_pipe_init`.

The [decoder adapter](../src/bramble_thumb32.c) recognizes M33 register-based
doubleword transfers by the opcode and addressing bits, then calls the
pinned implementation inside the normal CPU step. The [fixture](../examples/rp2/paired_store/paired_store.c)
checks the six words, both outcomes of an IT block, negative pre-indexing,
positive post-indexing and writeback. Offset 636 encodes `imm8=0x9f`, which
also triggered Bramble's halfword acquire/release check. Separate load and
store probes failed before the change and passed afterwards on both hosts.

On 12 December 2026 the same RP2350 ELF passed on Linux and Windows under
an isolated Wine 11.23 prefix. The unchanged Protoduino pipe sketch used
11,896 flash bytes and 2,924 static RAM bytes. It completed 512 write/read
pairs in 815 simulated µs for one byte and 1,063 µs for seven bytes. The
scheduler delivered its queued event on turn one. Native UTF-8, scheduler
and pipe captures matched byte for byte. The simulator's text size changed
by −16 bytes on Linux and +52 bytes on Windows per GNU `size`, with data
and BSS unchanged on both hosts.

## 08f RP2350 exclusive byte stores

On 13 December 2026 the Protoduino order 12 mailbox tests passed on
both hosts. Running the previously build-only RP2350 `61-cross-core`
example found a separate problem. At 1:1, all three counts reached
3,000, the event sum was 4,501,500 and the pipe sum was 376,060, but
the pool message sum was **737,953,746**. The pre-12 firmware happened
to return 4,501,500. Both images use the same SDK lock around the pool.

The [standalone regression](../examples/rp2/exclusive_byte/exclusive_byte.c)
needs no Protoduino checkout. Build it with Arm GNU 14.2 and Pico SDK
2.2.0. Use the same ELF on both hosts. Each capture must contain exactly
`exclusive byte ok` followed by CRLF.

```bash
bash examples/rp2/build.sh rp2350
for skew in 1:1 13:1 1:13; do
  bin/protosim examples/rp2/out/rp2350/exclusive_byte.elf --warp --core-skew "$skew" \
    --run-ms 10 --uart0-out "examples/rp2/out/lock-${skew/:/_}.txt"
done
```

Core 0 reserves a byte with `LDAEXB`. Core 1 reserves the same byte,
writes 1 with `STREXB` and signals completion. Core 0 then tries to
write 2 with its earlier reservation. At 1:1 the Linux and Windows 08c
binaries both printed `FAIL stale store`. An independent Protoduino
probe reproduced this at 1:1, 13:1 and 1:13.

The [08b adapter](../src/bramble_thumb32.c) decoded the status register,
then Bramble `b4380de` reported success unconditionally. A Linux trace
counted 414 conflicting successful stores to lock `0x20000587` before
order 12 and 34 after it at 1:1. One came from `ipc_msg_free_to_pool`
at `0x100022ae` after `ipc_msg_alloc_from_pool` won at `0x10002266`.
These addresses describe this link only.

The decoder now reads the actual byte, records one reservation per
core and consumes it on every exclusive store attempt. A failed
`STREXB` or `STLEXB` returns 1 without writing. A successful one
returns 0. Byte, halfword and word writes to SRAM invalidate every
reservation they overlap, even when the value stays the same. The
[build adapter](../scripts/prepare-bramble.py) inserts these checks
after address translation. A core also drops its reservation at
`CLREX`, exception entry, exception return and reset. The model
covers byte locks. Wider exclusive operations remain unverified.

The new fixture passed at 1:1, 1:13, 13:1, 1:64 and 64:1 on Linux and
the UCRT64 Windows executable under isolated Wine 11.23. It checks
the losing store, retry, an unrelated write, adjacent bytes, an IT
block, status register r8, the release store, IRQ 51 and a restart of
core 1. It also checks that `LDAB` makes no reservation and a failed
store leaves the other core's reservation intact. Removing the reset,
interrupt, halfword, word or `CLREX` hook individually made the Linux
fixture fail at the corresponding check.

To repeat the end-to-end check, build in the companion Protoduino
repository. The triggering image used its order 12 scheduler. The
pinned `68563b2` version is an additional control and can also be
built from `libraries/protoduino`.

```bash
bash tools/build_rp2.sh rp2350 examples/8-multicore/61-cross-core/61-cross-core.ino -DPROCESS_CONF_CORES=2
"$PROTOSIM" tools/out/61-cross-core-rp2350.elf --warp --core-skew 1:1 \
  --run-ms 100 --exit-on-uart PASS --uart0-out tools/out/cross-rp2350.txt
```

Both fixed executables reached `PASS` in 41.506 simulated ms at 1:1
using the unchanged order 12 firmware. All four pool blocks returned,
the event and message sums were 4,501,500 each and the pipe sum was
376,060. The RP2040 control and both pinned firmware images returned
the same counts and sums.

All eight 3,000-message runs per host produced byte-identical UART
captures. Allow 6,000 simulated ms per run for the slower ratios.
Use the same ELF and compare each capture against the 1:1 result.

```bash
for skew in 1:3 3:1 7:2 2:7 13:1 1:13 64:1; do
  out="tools/out/cross-rp2350-${skew/:/_}.txt"
  "$PROTOSIM" tools/out/61-cross-core-rp2350.elf --warp --core-skew "$skew" \
    --run-ms 6000 --exit-on-uart PASS --uart0-out "$out" || exit 1
  cmp tools/out/cross-rp2350.txt "$out" || exit 1
done
```

At 1:64 the two long runs ended before producing a verdict. Rebuilding
with `-DCROSS_N=128` and running at 1:1 and 1:64 gave identical output
on both hosts. All sums were 8,256 and all four blocks returned. The
1:64 run took 41 seconds on Linux and 42 seconds under Wine. Keep the
full 1:64 run as a performance check for 08g.

## 08 RP2 GPIO

On 13 December 2026 the same Pico SDK 2.2.0 images built with Arm GNU
14.2 ran on Linux and the UCRT64 Windows executable under isolated
Wine 11.23. With Protosim `711aa68`, the RP2350 alarm woke the core and
the FIFO returned all five squares. Both pin traces were empty.

| Firmware and observation | RP2040 control | RP2350 before | RP2350 after |
|---|---|---|---|
| `blink_sleep` GP25 high → low | 1.930 → 101.929 ms | No edges | 1.907 → 101.907 ms |
| GP25 high in first 100 ms | 98.1% | 0% | 98.1% |
| `multicore` GP15 on core 1 | `10101` | No edges | `10101` |
| `inputs` core 0 rising IRQ count at 100 and 200 ms | 10, 20 | 0, 0 | 10, 20 |
| Protoduino `35-shared-adc` GP25 after 240 and 480 ms | 240.509, 480.509 ms | No edges | 240.445, 480.445 ms |

The [Thumb adapter](../src/bramble_thumb32.c) decodes the GPIO
coprocessor transfers emitted by default for Pico 2. In `blink_sleep`
the SDK uses `mcrr p0, 4` for direction and output. Core 1 uses
`mcr p0, 1` for XOR. Both paths now use the same SIO operations as
ordinary loads and stores. The [bus adapter](../scripts/prepare-bramble.py)
accounts for the interleaved high words. For example, RP2350 OE_SET
is at offset `0x38` and RP2040 OE_SET is at `0x24`. IO_BANK0 interrupt
aliases now use the active chip's base and span. The existing NVIC
already routes the GPIO IRQ to the right vector.

The [probe](../examples/rp2/gpio_probe/gpio_probe.c) originally reported
`FAIL latch` on RP2350 and `FAIL acknowledge` on RP2040. A write to
clear a rising edge could also clear the live high level. Each register
now retains live levels and unacknowledged edges. The probe checks GP15
for `101010`, GP47 for `10` and a high input on GP39 without driving GP7.
Both hosts also passed the four GPIO fixtures rebuilt with
`PICO_USE_GPIO_COPROCESSOR=0`. Pin sequences and UART bytes matched
the default SDK build. The tests cover core 0 GPIO interrupts. Core 1
has a separate set of interrupt registers still outside the model.

```sh
examples/rp2/build.sh rp2040 rp2350
bin/protosim examples/rp2/out/rp2350/gpio_probe.elf --pin-pull GP39:1 \
  --pin-log GP15 --pin-log GP47 --pin-log GP7 --pin-log GP25 --warp --run-ms 12 --uart0-out gpio.txt
bin/protosim examples/rp2/out/rp2350/inputs.elf --pin-wave GP2:10 --adc 0:1650 \
  --adc 0:3000@250 --adc temp:706 --warp --run-ms 450 --uart0-out inputs.txt
```

### Cost and verification

The [event detector](../src/bramble_gpio.h) visits set bits in the XOR
of two 64-bit samples. Bramble previously scanned every pin and shifted a
32-bit word past its width on RP2350. The [host benchmark](../tests/bench_gpio.c)
times one million GP15 toggles through the internal GPIO register decoder,
with tracing and IRQ delivery disabled. It checks the latched edges after
each batch. Times are median milliseconds from five trials after warmup,
using each runtime's `clock()`. These measure only the GPIO handler.

| Host at `-O2` | RP2040 pinned → adapted | RP2350 pinned → adapted | Executable text change |
|---|---:|---:|---:|
| Linux GCC 16.2.1 | 41.251 → 9.618 | 59.752 → 10.143 | +1,560 B |
| UCRT64 GCC 16.2.0 under Wine | 48 → 11 | 75 → 11 | +1,148 B |

```sh
make BRAMBLE=1
gcc -O2 -Ilibraries/bramble/include -Isrc tests/bench_gpio.c libraries/bramble/src/gpio.c -o build/pinned
gcc -O2 -Ilibraries/bramble/include -Isrc tests/bench_gpio.c build/bramble/gpio.c -o build/adapted
build/pinned
build/adapted
```

GNU `size` reported unchanged data and BSS sizes on each host. The high
input latch uses four bytes. Firmware stayed identical across the simulator
change. The GPIO probe uses 8,552 flash and 1,596 static RAM bytes on RP2040,
8,452 and 1,240 on RP2350. In 125 ms of `blink_sleep` the two targets
still spent 1.945 and 1.920 ms awake. Delivering the missing GP2 interrupts
raised RP2350 awake time in the 215 ms input control from 9.187 to 9.388 ms.

Pin, duty, sleep and UART results matched across hosts for twelve ELFs
and four memory-mapped controls before and after the change. A temporary
full-scan reference checked 100,000 mixed register writes, inputs, resets
and acknowledgements per chip with undefined-behavior traps on both hosts.
The adapter produced matching C from LF and CRLF, and rejected changed
sites in all five sources. Both builds switched to AVR-only and back.
All 50 Linux Bramble checks, 26 Windows RP2 checks under Wine, 94 AVR
image cases per host, six Linux UART groups, high-flash profiling, 29
reset checks and 15 Protoduino ADC checks passed. Native Windows and
physical boards remain unverified.

The Protoduino `e73b094` native UTF-8, pipe and buffered TUI controls
kept byte-identical UART output on both chips and hosts. The idle frame
still sent zero bytes in 59 µs on RP2040 and 38 µs on RP2350. The longest
calls took 9 and 6 µs. The one-byte and seven-byte pipe batches took
1,300 and 1,830 µs on RP2040 and 815 and 1,063 µs on RP2350.
The 37-page site passed 11 tests. Its RP2350 pin command stopped at
125 ms on both hosts and captured both GP25 edges before the step limit.

## 09 Native Windows

The [13 December 2026 run](https://github.com/jklarenbeek/protosim/actions/runs/49136674441)
passed on Ubuntu and native Windows Server 2025 Datacenter, build
`10.0.26100`. The [Windows job](https://github.com/jklarenbeek/protosim/actions/runs/49136674441/job/151152605445)
used fresh MSYS2 UCRT64 packages with GCC 16.2.0 Rev7, GNU Make 4.4.1
and Python 3.14.11.

| Source | Tested revision |
|---|---|
| Protosim | `9610f359515db6add88a785d7ec2af516456423e` |
| simavr | `a6fc4cc754ebf4ffb1e615ba7c2ab8a6d6f8b967` |
| Bramble | `b4380de55429f3b543d0dafc0c41d45736e80923` |

The [workflow](../.github/workflows/native-windows.yml) builds the AVR
demo and 27 RP2 ELFs on Ubuntu 24.04 with the Pico SDK 2.2.0 and Arm GNU
14.2.Rel1 for RP2. It runs the AVR demo, SRAM, PWM and SPI tests and
53 Bramble checks before handing the same files to a fresh Windows host.
See the [Windows guide](../WINDOWS.md#rp2040-and-rp2350-on-windows)
for the commands and the list of firmware probes.

On Windows the AVR demo printed `protosim-demo ready` at 329,990 cycles
with `BRAMBLE=0` and again after enabling `BRAMBLE=1` without cleaning.
The SRAM, PWM and SPI tests passed, followed by all 30 checks in the
[RP2 suite](../tests/test_windows_rp2.py). RP2040 and RP2350 listened
on separate loopback ports at the same time. Both echoed input. An
RP2040 reconnect continued the running program without a second greeting.
The same 30 checks passed separately under isolated Wine 11.23. The
native run covers the simulator examples. The Protoduino UART replays
in [08k](#08k-shared-rp2-sram) used Linux and Wine.

The Linux stage first exposed [the SRAM fault](#08k-shared-rp2-sram).
Two more failures occurred only on the native runner. In the
[first Windows build](https://github.com/jklarenbeek/protosim/actions/runs/49135065513),
MinGW Make found Bash on PATH and sent it a Windows `if not exist`
command. The Makefile now selects `cmd.exe` on Windows. The
[next build](https://github.com/jklarenbeek/protosim/actions/runs/49135825431)
passed both AVR checks, then `cmd.exe` tried to execute `build` when
given `build/bramble/test_rp2_sram.exe`. The three test commands now
use native path separators.

## 09a Protoduino replay

Rebuild from the pinned Protoduino checkout with the toolchains from
**09** and Node.js. Use a fresh output directory or preserve previous
builds before regenerating them. Run from the Protosim root with
`PICO_SDK_PATH` set.

```sh
git submodule update --init libraries/protoduino
export PROTOSIM="$PWD/bin/protosim"
bash libraries/protoduino/tools/test_board_uart.sh avr rp2
BOARD_PEER=0 BOARD_RATES=115200 bash libraries/protoduino/tools/test_board_uart.sh rp2
bash libraries/protoduino/tools/test_board_bus.sh avr rp2
python3 -Bu tests/test_board_kit.py libraries/protoduino/tools/out
```

The [Windows workflow](../.github/workflows/native-windows.yml) transfers
only the eleven UART and twelve bus model pairs from these builds. Run
the same Python command on Windows, or add `--wine` on Linux. The
replay checks the chip, speed and peer activity on UART, the model
label and response on each bus, then compares every byte including
timings. Physical pin probes stay out of this comparison.

The v0.0.14 controls passed on Linux and under isolated Wine 11.23.
Negative checks rejected a mismatched chip, a pin report, a changed
SPI reply, a missing model ELF and a one-byte difference.

The [first Ubuntu run](https://github.com/jklarenbeek/protosim/actions/runs/49146484104)
passed the 53 RP2 checks, then AVR GCC 7.3 stopped at the UART
probe's border initializer. The [Protoduino fix](../libraries/protoduino/docs/optimization-campaign.md#10a-avr-sketch-compatibility)
at `62e18ef` keeps the standard compiler on Ubuntu. All 23 simulated
transcripts matched v0.0.14 with AVR GCC 15.3 and Arm GNU 14.2.
The eleven new HEX and UF2 UART images also passed on Linux and
under Wine 11.23.

The [Ubuntu 24.04 job](https://github.com/jklarenbeek/protosim/actions/runs/49147823211/job/151187527899)
built the 23 simulator controls with AVR GCC 7.3, Arm GNU 14.2 and
Pico SDK 2.2.0. Every flash image and UART reference matched a local
build with the same tools. We compared flash bytes with `objcopy -O binary`
because the RP2 ELF files include build-specific data. The downloaded
artifact passed all 23 replays on Linux and under isolated Wine 11.23.

The [native Windows job](https://github.com/jklarenbeek/protosim/actions/runs/49147823211/job/151189161085)
ran Protosim `468d69d` on Windows Server 2025 Datacenter build
`10.0.26100` with UCRT64 GCC 16.2.0 Rev7, GNU Make 4.4.1 and
Python 3.14.11. The AVR demo, all 30 RP2 checks and the 23 additional
Protoduino replays passed. The UART bytes matched Linux exactly.
Windows 11 has its own check in [09b](#09b-windows-11-arm64).

## 09b Windows 11 Arm64

Run the [native workflow](../.github/workflows/native-windows.yml) with
the same firmware on both Windows hosts. Require a Windows 11 workstation
with an Arm64 OS and an Arm64 Protosim executable. Record the OS build,
toolchain and backend revisions. Repeat the AVR demo before and after
enabling Bramble, the SRAM, PWM and SPI checks, all 30 RP2 checks and
the 23 Linux reference comparisons. Keep the Windows Server x64 control
separate from Windows 11 x64.

The [first Windows 11 run](https://github.com/jklarenbeek/protosim/actions/runs/49150738170/job/151198406860)
on Enterprise build 26200 used Clang 23.1.7. The AVR demo, all 30 RP2
checks and eleven UART images passed. The ATmega328P I²C output differed
from Linux at byte 21. A separate x64 Clang build under Wine reproduced
the mismatch and timed out on the ATmega328P SPI and GPIO models.

At cycle 17,588 the Timer 0 overflow went to `0x0048` (ATmega324)
instead of `0x0040` (ATmega328P). The pinned simavr lookup searched for
a null terminator after all four ATmega324 aliases. With adjacent core
descriptors it could match the next chip's name and construct the wrong
core. Protosim now bounds the search by the alias array length.
The [Timer 0 regression](../tests/test_avr_aliases.py) checks all four
ATmega324 names, the ATmega328 family, the default and an unknown name.
With that fix, the x64 Clang build under Wine matched all 135,000 traced
steps from Linux and the three ATmega328P bus recordings.

The [Ubuntu rerun](https://github.com/jklarenbeek/protosim/actions/runs/49151886285/job/151200418971)
at `f2fc32c` passed the alias test, all 53 RP2 checks and the 23
Protoduino comparisons. All 51 ELF files and 23 reference recordings
were byte-identical to the first run after extraction. The SHA-256 of
the second `verified-firmware` archive was
`ea7c47d3cc0392bbdbde0445897b4bbdab1c05d057cd747fd7511180ce8c46db`.
Native Linux and the Windows x64 Clang build under isolated Wine 11.23
each passed 94 AVR image runs, 12 profiles and all 23 comparisons.
The Windows executable also passed the 30 RP2 checks under Wine.

On 13 December 2026 both native jobs passed on the same revision and
firmware. Each used GNU Make 4.4.1 and Python 3.14.11 with simavr
`a6fc4cc`, Bramble `b4380de` and Protoduino `62e18ef`.

| Windows host | MSYS2 toolchain | Protosim executable |
|---|---|---|
| [Windows 11 Enterprise 10.0.26200](https://github.com/jklarenbeek/protosim/actions/runs/49151886285/job/151202066883) | CLANGARM64, Clang 23.1.7 | Arm64 |
| [Windows Server 2025 Datacenter 10.0.26100](https://github.com/jklarenbeek/protosim/actions/runs/49151886285/job/151202066858) | UCRT64, GCC 16.2.0 Rev7 | AMD64 |

Both jobs passed the alias test and reached the AVR demo marker at
329,990 cycles with and without Bramble. The four SRAM, PWM and SPI
checks, 30 RP2 checks and 23 byte comparisons all passed, including
the three ATmega328P cases. These results cover simulated peripherals.
Windows 11 on x64 hardware remains unverified for RP2.

## 08k Shared RP2 SRAM

The [first Ubuntu 24.04 run](https://github.com/jklarenbeek/protosim/actions/runs/49134176539)
failed 19 checks before reaching Windows. The loader accepted the 520 KiB
RP2350 address range but wrote to the 264 KiB RP2040 array. The Pico SDK
reserves 2048 bytes at `0x20081000` for the stack in the RP2350 UART example.
The host C library stopped the load while clearing this segment. An
ordinary local build had appeared to pass. A clean Linux build with
`make -j4 BRAMBLE=1 CC='gcc -D_FORTIFY_SOURCE=3'` reproduced exit 134.

The [build adapter](../scripts/prepare-bramble.py) now gives the CPU a
single 520 KiB backing array. Direct and nested includes use the same
generated header tree. The RP2040 still maps 264 KiB. On RP2350 the ELF
loader, instruction fetch and both cores use the same bytes. This removes
the second array and the four-byte copy before instructions in low SRAM.
The pinned sources and host compiler checks are unchanged.

After building the examples, run `make BRAMBLE=1 test-rp2-sram` or
`mingw32-make BRAMBLE=1 test-rp2-sram`. The [test](../tests/test_rp2_sram.c)
loads both SDK UART images over a known fill pattern and checks all
2048 stack bytes, their neighbors and register state before boot. All
53 fortified Linux and 30 isolated Wine checks passed. All eleven
[Protoduino UART references](../libraries/protoduino/docs/optimization-campaign.md#10-board-and-uart-comparison)
also matched on both hosts.

GNU `size` reported Linux BSS of 21,443,024 → 21,172,656 bytes and
Windows BSS of 21,409,248 → 21,138,880 bytes. Each executable saved
270,368 bytes including alignment. The guest firmware stayed identical.
For a 50 ms `uart_echo` replay with `hello` and CR, the ordinary builds
before and after the change produced identical bytes, steps and simulated
cycles. Nine alternating, CPU-pinned Linux runs after warm-up gave median
host times of 294 → 300 ms for RP2040 and 429 → 436 ms for RP2350.
These measurements establish a memory saving. They show no speedup.

## 08j SPI loopback and controller reset

The [Protoduino controller test](../libraries/protoduino/docs/library-campaign.md#03a-and-03c-controller-checks)
set SSPCR1 to 3 and sent `96 53` in hex. Both RP2 targets returned
`ff ff` before the fix. Bramble recorded LBM but always requested an
external transfer. Its clock model also left unread FIFO data in place
across peripheral reset. The build adapter now loops back only the
configured data bits. The reset handler clears the selected port and
preserves the external device. Neither change alters the pinned sources.

Run `make BRAMBLE=1 test-spi-loopback test-pwm-clock` or use
`mingw32-make` under UCRT64. Both SPI ports passed all 4–16 bit widths,
FIFO ordering, independent reset without a spurious interrupt, idle MISO
and an attached device with CS and data callbacks. Both PWM controls
passed. The Linux suite (`bash tests/test_bramble.sh`) passed 53 checks.
The Windows build with UCRT64 GCC 16.2 passed all 30 checks in
`python3 tests/test_windows_rp2.py --wine` under isolated Wine 11.23.

On ATmega328P, ATmega2560, RP2040 and RP2350 the three bus configurations
and shell startup/update example produced 16 byte-identical UART captures
across hosts. Both RP2 targets returned `96 53` after cancelling a byte.
SPI still completes immediately. Actual bus waveforms and cancellation
mid-byte need the board tests in Protoduino **03c**.

## 08i PWM on GP10 and GP11

The [BR06 diagnostic](../examples/rp2/pwm_probe/pwm_probe.c) runs slice 5
at a 1 MHz counter clock with TOP 999 and compare values 250 and 750.
Both chips on both hosts printed `wraps 0 count 0` after 5,250 µs.
Both pins read 0% with a function 4 diagnostic. The original backend
initialized PWM registers but never advanced the counters or drove the pins.

```sh
for chip in rp2040 rp2350; do
  bin/protosim "examples/rp2/out/$chip/pwm_probe.elf" --warp --run-ms 12 \
    --pin-log GP10 --pin-log GP11 --pin-duty GP10:10 --pin-duty GP11:10 --uart0-out "$chip-pwm.txt"
done
```

### PWM verification, 13 December 2026

The [PWM clock](../src/bramble_pwm.c) schedules the next compare edge
or wrap across enabled slices. Reads and writes first account for elapsed
system clocks. Fractional dividers carry their remainder across events.
TOP and compare changes take effect at wrap. The pin selector shares
levels with SIO reads, GPIO edge detection and the CLI watches. RP2040
sleep jumps stop at PWM deadlines even when the interrupt is masked.

Both chips now printed `wraps 5 count 250`. In 12 ms the
[trace test](../tests/test_pwm.py) checked all twelve 1 ms periods,
250 and 750 µs high times, and six 2 ms duty windows at 25% and 75%.
The [control](../examples/rp2/pwm_control/pwm_control.c) changed both
compares and TOP, stopped the counter with GP11 high, selected SIO and
resumed counting. GP26 matched GP10. A PWM block reset ended the pulse.
On RP2350 the second wrap line delivered two interrupts for slice 11
while GP39 and GP47 matched and GP7 stayed low.

Resetting the whole chip exposed two more errors. A high GP12 lost its
falling edge and RP2040 warp reported the watchdog reset a microsecond
late. The backend now publishes reset levels and subtracts the partial
microsecond from the watchdog deadline. GP12 fell at the reset on both
hosts, at 5.042 ms on RP2040 and 7.111 ms on RP2350. Duty windows now
keep their original boundaries across resets. The AVR control with
resets at 15 and 33 ms previously reported at 10, 25 and 43 ms. Both
hosts now report at 10, 20, 30 and 40 ms with identical UART bytes.

| Target and image | Flash B | Static RAM B | Awake ms | Steps | Steps with warp |
|---|---:|---:|---:|---:|---:|
| RP2040 probe | 18588 | 1600 | 1.876 | 1407340 | 141873 |
| RP2040 control | 9448 | 1600 | 3.657 | 1334876 | 291979 |
| RP2350 probe | 15664 | 2140 | 1.843 | 1690535 | 1690535 |
| RP2350 control | 8980 | 1248 | 3.601 | 1604687 | 1604687 |

These are complete SDK images built with Arm GNU 14.2 and Pico SDK
2.2.0. The probe's flash image was byte-identical to the original on
each chip. Each step count is the smallest `--max-steps` that still reached
`--run-ms 12` with the trace test flags. Both hosts agreed on the counts,
pin, duty, sleep and reset lines, and UART bytes. On RP2040 the probe
took 85.45 ms with ordinary stepping and 15.92 ms with warp on Linux,
130.07 and 52.63 ms under Wine. RP2350 took 97.32 and 95.50 ms on
Linux, 152.65 and 151.46 ms under Wine. These are medians of five
alternating runs after warmup, including process startup. RP2350 still
steps through sleep. Against the local order 08 build, GNU `size` showed
3384 additional text bytes on Linux and 3340 on UCRT64, 128 additional
BSS bytes on each host and unchanged data sizes.

```sh
make BRAMBLE=1 test-pwm-clock
examples/rp2/build.sh rp2040 rp2350
bash tests/test_bramble.sh
python3 tests/test_windows_rp2.py --wine
```

The [clock reference](../tests/test_pwm_clock.c) checked 14.4 million
system clocks per host, including inversion, phase correction, fractional
division and 32-bit rollover. Linux also passed with undefined-behavior
traps. The build adapter accepted LF and CRLF and rejected a changed
site in each of six pinned sources. Both builds switched to AVR-only
and back. Linux passed 52 Bramble checks, six UART groups, high-flash
profiling and 30 reset checks. The Windows build passed 28 RP2 checks
under isolated Wine 11.23. All 94 AVR image cases passed on each host.
The 31 Protoduino button and 15 ADC checks passed on Linux. All 12 site
tests passed. The generated PWM commands for both targets reached 12 ms
and reported both duty cycles before their two-million-step limit.

Pin observations occur between execution steps. Very short pulses can
fall between samples. Input B clock modes, PWM DMA and PIO routing
remain outside these checks. Native Windows and physical boards remain
unverified.

## 08g RP2350 sleep performance

The 08f example also exposes a host performance problem. At 1:13 it
spent 99.17% of 3,206.246 simulated ms asleep. At 1:64 the Linux
build took 543 seconds of host time during concurrent testing for
3,206.644 simulated ms with 99.12% sleep. The [backend](../src/backend_bramble.c)
disables `quiet_cycles()` on RP2350. Each step still checks core 1
64 times while both cores are asleep.

Use the 08f firmware with `-DCROSS_N=128` for a short timing control.
At 1:64 the Linux build reached `PASS` in 136.836 simulated ms, with
6.599 ms awake and all sums equal to 8,256. Benchmark on an idle host
and compare to stepping without jumps. Before allowing a jump, account
for both hardware timers and the skew of each core's SysTick. Retain
single stepping whenever a wake deadline is unknown. Check the SDK
alarm, watchdog reset and interrupt fixtures, UART transcripts and
the full 3,000-value workload against ordinary stepping.

After **08h**, rebuild the same control with Protoduino orders 13
and 13a. The 1:64 RP2350 run now reaches `PASS` in 134.795 simulated
ms with 1.387 ms awake. Linux and Windows under Wine agreed on all
three sums, pool recovery and UART bytes on both chips at 1:1, 1:13,
13:1, 1:64 and 64:1. Keep this firmware fixed during the jump comparison.

### Sleep verification, 13 December 2026

The [timer probe](../examples/rp2/sleep_timers/sleep_timers.c) reproduced
two timing errors before enabling RP2350 jumps. On both hosts TIMER1
called TIMER0's handler. The trace read `alarms 22 128 900` and failed.
On RP2040 at 1:13, ordinary stepping woke core 1 after 12 µs, while
`--warp` took 150 µs. At 13:1 the same comparison gave 1976 and 152 µs.
The old jump added the same cycle count to both cores.

The [backend](../src/backend_bramble.c) now skips complete scheduling
rounds. For a sleeping pair at `a:b`, shared time advances by `a` cycles
per round. Each enabled SysTick counts its own core's steps. The first
round that could contain a wake runs normally so interrupts can still
arrive partway through a burst. When a sleeping core has no clock to
advance and no pending wake, its remaining checks in the same burst
are redundant even in ordinary mode.

Each timer uses its own low word and armed alarms. The
[clock helper](../src/bramble_timers.h) advances TIMER1 during awake
execution and sleep. The [build adapter](../scripts/prepare-bramble.py)
signals all matching TIMER1 vectors directly. Watchdog reset clears
TIMER1. UART sampling keeps its ordinary round number across jumps and
live input caps a jump at the next host poll. Unknown wake deadlines
still force ordinary stepping.

The corrected trace was `alarms 12 370 900`. TIMER1 crossed its 32-bit
low-word wrap, delivered two simultaneous interrupts and woke the core
before TIMER0. The [sleep test](../tests/test_sleep.py) checks SysTick
at 1:1, 1:13, 13:1 and 3:7 on both chips. The last case runs at 133 MHz.
It compares UART bytes, sleep reports and the 125 ms GP25 trace against
ordinary stepping and limits each accelerated run to 850,000 steps.

Build the two `61-cross-core` controls from Protoduino `e73b094` with
Arm GNU 14.2 and Pico SDK 2.2.0. Use the same ELF for both modes on
each host. Set `PROTOSIM` to the Linux executable. For Windows use
`wine /path/to/protosim.exe` with the same relative firmware path.

```bash
for n in 128 3000; do
  bash tools/build_rp2.sh rp2350 examples/8-multicore/61-cross-core/61-cross-core.ino \
    -DPROCESS_CONF_CORES=2 -DCROSS_N="$n"
  for mode in ordinary warp; do
    flags=()
    if [[ $mode == warp ]]; then flags+=(--warp); fi
    time "$PROTOSIM" tools/out/61-cross-core-rp2350.elf --core-skew 1:64 \
      --run-ms 6000 --exit-on-uart PASS --uart0-out "tools/out/$n-$mode.uart" \
      "${flags[@]}" > "tools/out/$n-$mode.log" 2>&1
  done
  cmp "tools/out/$n-ordinary.uart" "tools/out/$n-warp.uart"
  cmp "tools/out/$n-ordinary.log" "tools/out/$n-warp.log"
done
```

#### Host time at 1:64

The short control used three alternating runs per mode on an otherwise
idle host. The values are medians in seconds including process startup.
The earlier build had the local **08i** changes. Its RP2350 path
ignored the sleep jump even with `--warp`. The updated ordinary mode
still visits every scheduling round.

| Host | 128 earlier warp | 128 ordinary | 128 warp | 3000 ordinary | 3000 warp |
|---|---:|---:|---:|---:|---:|
| Linux | 11.381 | 0.834 | 0.022 | 19.670 | 0.349 |
| UCRT64 under Wine 11.23 | 12.046 | 0.962 | 0.039 | 22.448 | 0.389 |

For 3000 values the table uses one ordinary run and the median of
three accelerated runs. The earlier ordinary runs took 282.898 seconds
on Linux and 296.046 seconds under Wine during other build work. The
timed comparison uses the updated build for both modes.

All modes returned the same UART bytes and log lines on both hosts.
The short run took 134.795 simulated ms, including 1.387 ms awake.
The full run took 3204.644 simulated ms, including 22.080 ms awake.
Both event and message sums were 4,501,500. The pipe sum was 376,060
and all four pool blocks returned. The full accelerated run passed on
both chips and both hosts at 1:1, 3:1, 1:3, 7:2, 2:7, 13:1, 1:13,
64:1 and 1:64. The short run matched ordinary stepping on both chips
at 1:1, 1:13, 13:1, 1:64 and 64:1.

#### Memory and regression checks

The same ELF files served as controls before and after the host change.
GNU `size` reported 216 extra text bytes on Linux and 376 on UCRT64.
Both data and BSS totals stayed unchanged on each host.

| Firmware | RP2040 flash B | RP2040 static RAM B | RP2350 flash B | RP2350 static RAM B |
|---|---:|---:|---:|---:|
| `61-cross-core`, 128 values | 15696 | 2544 | 14716 | 2180 |
| `61-cross-core`, 3000 values | 15856 | 2544 | 14772 | 2180 |
| `sleep_timers` | 18716 | 1620 | 16248 | 2176 |

The [startup fixture](../examples/rp2/sdk_startup/sdk_startup.c) now
arms a paused TIMER1 before the watchdog reset. The earlier simulator
reported `FAIL TIMER1 reset`. Both modes now clear the pause bit, armed
alarms and interrupt enables. The reset occurred at 7.656 ms and the
25 ms run spent 10.726 ms awake, unchanged by adding this check. It
cost 60 flash bytes in the fixture, bringing it to 8820 flash and 1252
static RAM bytes.

```bash
make BRAMBLE=1 test-pwm-clock
examples/rp2/build.sh rp2040 rp2350
bash tests/test_bramble.sh
python3 tests/test_windows_rp2.py --wine
```

Linux passed 54 Bramble checks and the Windows build passed 30 in
an isolated Wine prefix. Both **08i** PWM probes retained their edges,
duty, reset and UART traces. The register checks passed on both hosts.
The generated blink commands reached their 3000 ms and 125 ms limits
within one million steps on both hosts. GP25 fell at 101.929 ms on
RP2040 and 101.907 ms on RP2350.

Both builds switched to AVR-only and back and passed all 94 AVR image
cases per host. Linux also passed six UART groups, high-flash profiling,
30 reset checks and the 12 site tests. The adapter accepted LF and CRLF
and rejected a changed site in each of seven pinned sources. Protoduino
passed 35 scheduler lifecycle and 25 shared I²C checks. Native Windows
and hardware cycle accuracy remain unverified.

## 08h Repeated TX interrupts

On 13 December 2026 Protoduino order 13 sent 80 bytes at 9,600 baud
on Linux with Protosim `1ae51bb`. The unmodified firmware spent
54.782 simulated ms awake on RP2040 and 54.729 on RP2350 in a
150 ms run. Both slept after the final byte. Repeated samples with
`--max-steps` during transmission landed inside `uart0_irq`.

To reproduce, build `tools/tests/serial_tx.ino` in the companion
Protoduino checkout using Arm GNU 14.2 and Pico SDK 2.2.0.

```bash
for chip in rp2040 rp2350; do
  bash tools/build_rp2.sh "$chip" tools/tests/serial_tx.ino
  image="tools/out/serial_tx-$chip.elf"
  "$PROTOSIM" "$image" --warp --run-ms 150 --uart0-out "tools/out/$chip.bin"
  arm-none-eabi-nm -S "$image" | grep uart0_irq
  for steps in 1400000 2011223 3000038; do
    "$PROTOSIM" "$image" --max-steps "$steps" --uart0-out /dev/null
  done
done
```

In a temporary firmware build, count each UART0 handler entry and
those with `UART_UARTFR_TXFF_BITS` set in `hw->fr` on entry. With
no RX input, use a 10 ms idle timeout, then snapshot both counters
and the loop count after 97 ms, before sending the results. For a
control, disable pipelines, open UART0 at 9,600 and write the same
80 bytes with `serial0_write8` in setup. All four runs delivered
the full payload and took 16 loop turns before the snapshot.

| Firmware | RP2040 entries / FIFO full | RP2350 entries / FIFO full |
|---|---:|---:|
| Serial device | 91,731 / 91,696 | 124,817 / 124,772 |
| Raw serial | 91,745 / 91,710 | 124,830 / 124,789 |

### Correction and evidence

With 32 bytes queued and TX raw status clear, writing IMSC = `0x70`
set the NVIC pending bit inside Bramble `b4380de`. The same happened
on each TXIC acknowledgement. Bramble treats TX as instantaneous.
By the time [the adapter](../src/backend_bramble.c) restored the
FIFO status, the next request was already pending. The adapter now
masks only TX during those register writes and applies the requested
TX mask to the paced FIFO. RX and receive timeout still share the IRQ.
At 16 bytes, acknowledging TX before refilling can latch another
request. The trace confirmed that servicing it at 32 bytes leaves
the pending bit clear.

The [new test](../examples/rp2/uart_tx_irq/uart_tx_irq.c) exposed a
second issue. With just the mask correction, RP2040 under `--warp`
handled the quarter-full trigger at 26,040 and 52,080 µs. A request
raised after the core step waited another ten-bit frame before the
handler ran. The simulator now checks the same wake conditions as
ordinary stepping before advancing sleeping cores. RP2350 still steps
through sleep as recorded in **08g**.

Build both targets with `examples/rp2/build.sh`. Run the following
with and without `--warp`. Under Wine substitute `wine bin/protosim.exe`
for `bin/protosim`.

```sh
for chip in rp2040 rp2350; do
  bin/protosim "examples/rp2/out/$chip/uart_tx_irq.elf" --warp --run-ms 125 \
    --uart0-in abcdefghijklmnop --uart0-baud 9600 --uart0-out "$chip.uart"
done
```

The original simulator gave the 32-byte seed and `FAIL` on both
targets under warp. Both fixed builds returned the seed, three copies
of the input and `ok`. The receiver interrupted while TX was full.
The handler refilled at 25 and 50 ms within 250 µs, with at most five
entries in total. Both modes reported 1.659 ms awake on RP2040 and
1.621 ms on RP2350. The test uses 7,468 / 1,532 and 6,680 / 1,168
bytes of flash / static RAM respectively with Pico SDK 2.2.0 and Arm
GNU 14.2.

Five Linux control builds changed one behavior at a time. Both chips
reported `FAIL` when Bramble could signal TX during an IMSC write or
during TXIC, when RX was masked out, when the adapter lost TXIM, or
when the FIFO always used the half-full trigger.

Linux and the UCRT64 executable under isolated Wine 11.23 agreed
on all counter values, simulated times and UART bytes for the same
Protoduino ELFs. The first turn includes the directed event. Last
byte time uses `--exit-on-uart DONE`. Awake time uses the full 150 ms.

| Target | Device entries / full | Raw entries / full | First turn µs | Awake ms | Last byte ms |
|---|---:|---:|---:|---:|---:|
| RP2040 | 8 / 2 | 8 / 3 | 33,339 → 68 | 54.782 → 4.913 | 88.108 unchanged |
| RP2350 | 8 / 2 | 8 / 3 | 33,339 → 52 | 54.729 → 4.828 | 88.059 unchanged |

The timed counter runs now completed 36 loop turns for the device
and 35 for raw serial. The uninstrumented firmware still uses
10,600 / 2,052 bytes on RP2040 and 9,908 / 1,688 on RP2350.
GNU `size` reported 312 more text bytes on Linux and 340 on Windows.
Data and BSS stayed constant on both hosts.

The wake check reads each core's pending and enable masks directly.
If no enabled external IRQ is pending, it can skip switching the active
core to query Bramble. In four interleaved Linux runs per build, median
host CPU time for the 150 ms burst fell from 306 to 40 ms on RP2040
and from 1,312 to 1,251 ms on RP2350. Without the shortcut the RP2350
median was 1,422 ms. These timings include startup and other tests ran
concurrently. The RP2350 ranges overlap. Keep the dedicated sleep
benchmark in **08g**.

All 37 Linux Bramble checks and 18 Windows checks passed, including
IRQ 33, watchdog resets, UART replay and byte locks. The 64-byte
`ps` reply, 1,219 bytes through `mcurses ready` and 3,000-message
pool test at 1:1 matched across chips and hosts. All 18 serial and
39 RP2 checks in Protoduino passed on Linux. Both hosts returned
identical 88-byte UTF-8 shell transcripts on both chips at 1:1, 1:3
and 3:1. The AVR image suite also passed 94 cases per host.

## 08d RP2350 halfword multiply

On 12 December 2026 an early version of the Protoduino DFA validator
stopped when Arm GNU 14.2 emitted `smulbb` for a table size calculation.
The final validator computes the full 32-bit extent once before using
16-bit offsets. All 16 regex benchmark images gave identical results on
Linux and Windows under Wine 11.23. At the time, the simulator still
failed the following independent case.

Use the Protoduino RP2350 builder with Pico SDK 2.2.0. In `setup()` open
`uart0_open(UART_BAUD_9600)`, execute this block and send `PASS` over
polled UART if `result == 56`. For the control change only `smulbb` to
`mul`. Both builds used 6,896 flash bytes and 1,156 static RAM bytes.

```c
unsigned result;
__asm__ volatile ("movs r4, #8\n"
                  "movs r5, #7\n"
                  "smulbb r0, r5, r4\n"
                  "mov %0, r0\n"
                  : "=r"(result) : : "r0", "r4", "r5", "cc");
```

With `--warp --max-steps 1472` both probes stopped at `0x10000242`.
After one more step the control (`fb05 f004`) reached `0x10000246`
and the halfword multiply (`fb15 f004`) reached `0x00000000`. SP stayed
at `0x20081fe8`. By 2,500,000 steps only the control had printed `PASS`.
Linux and the Windows build under isolated Wine agreed. Locate the
instruction again with `arm-none-eabi-objdump -d` after relinking.
This result concerns one instruction and does not establish a cause
for the SDK or UART startup problems.

### 13 December 2026 verification

The [Thumb-2 adapter](../src/bramble_thumb32.c) now recognizes `SMULBB`,
`SMULBT`, `SMULTB` and `SMULTT` on the M33. Bramble previously passed
these instructions to the load decoder, which treated the fixed field
of 15 as the destination register PC. Both 16-bit operands are now
sign-extended before multiplication. The handler reads both sources
before writing the result and leaves the flags alone. Encodings with an
accumulator still go to the pinned decoder.

With the current startup code the probe reached `0x10000242` after
470,741 steps. Step 470,742 reproduced the jump to zero on Linux and
Windows under isolated Wine 11.23. After the fix both instructions
advanced four bytes with SP unchanged at `0x20081fe8`. Both printed
`PASS` and reached 45.297 ms at 2,500,000 steps. The relinked probes
each used 6,888 flash bytes and 1,156 static RAM bytes.

An additional loop of 62,500 iterations with 16 products per iteration
took 14,583 simulated µs for either instruction on both hosts. The old
ordinary multiply control gave the same time. Both timed probes used
7,092 flash bytes and 1,156 static RAM bytes. These measurements include
the loop and timer calls. They describe the simulator's timing model.
The [permanent probe](../examples/rp2/halfword_multiply/halfword_multiply.c)
checks signs, top and bottom selection, overlapping registers, the
ordinary multiply and both arms of an IT block.

## 08e RP2350 layout traversal

On 12 December 2026 Protoduino order 09 exposed a second terminal
reproduction. Example 22 uses polled TX. Keep it separate from the
interrupt-driven example 21 in **08c**. Run in the sibling Protoduino
checkout using Arm GNU 14.2 and Pico SDK 2.2.0.

```sh
bash tools/build_rp2.sh rp2350 examples/7-text-ui/22-tui-render/22-tui-render.ino -DTUI22_BAUD=UART_BAUD_115200
elf=tools/out/22-tui-render-rp2350.elf
../protosim/bin/protosim "$elf" --warp --max-steps 12000000 --uart0-out pico2.uart
wc -c pico2.uart
arm-none-eabi-addr2line -fe "$elf" 0x100028d0
```

The original demo at 9,600 baud and both updated modes at 115,200
baud emitted the same 25 initialization bytes before the first frame.
Linux sampled the same PC at 6 and 12 million steps for each image.
At 12 million steps the Windows build under isolated Wine 11.23
matched the Linux PC, SP and bytes for each ELF. SP was `0x20081ec0`.
The original damage build reached `0x100028d4` and the updated build
reached `0x100028d0`. Adding `-DTUI_RENDER_MODE=TUI_RENDER_BUFFERED`
moved the loop to `0x10002814`. Use the reported PC after relinking.

All three addresses map to the `next_sibling` read in `_child_count`,
inlined in `_distribute_children` in `src/lib/tui/tui_layout.c`.
The loop uses `rsb r3, r3, r3, lsl #3`, a shifted add and a byte load
at offset three. It should stop at index 255. The same function also
contains `smulbb` after the loop.

### Following the first frame on 13 December 2026

The first walk was correct. With the damage renderer the base was
`0x20000848` and the stride was 28 bytes. The root visited children
1, 3 and 6. Their records at `0x20000864`, `0x2000089c` and
`0x200008f0` held links 3, 6 and 255 at offset three. The first
divergence came just afterwards. At `0x100028f6` the multiply in
**08d** jumped to zero. A later pass used an invalid base.

The multiply fix alone produced frame A. The next jump to zero was
`rev16.w r8, r8` inside `_element_sig` at `0x10003650` in the damage
build and `0x10003504` in the buffered build. It also reached the load
decoder. Implementing byte exchange within each halfword let both
builds reach `<DONE>`. Only the buffered capture matched at that point.

Frames E and F in the damage build had two NULs after the one-byte
line `x`. Newlib's `strlen` at `0x1000511e` tried to shift
`0xffffffff` right by 24 to mask the preceding byte. Bramble decoded
the operation as an arithmetic shift and returned all ones. Length
became three. The adapter now takes the shift kind from bits 6–5 of
the first halfword and the flag update from bit 4. It reuses Bramble's
barrel shifter. The [layout probe](../examples/rp2/layout_ops/layout_ops.c)
checks the three links, reversal, all four register shifts, boundary
counts and flags.

With Arm GNU 14.2 and Pico SDK 2.2.0, run `examples/rp2/build.sh`,
`bash tests/test_bramble.sh` and `python3 tests/test_windows_rp2.py --wine`.
Run `bash tools/test_tui.sh rp2` in Protoduino. Replay the same six
`tools/out/22-tui-render*.elf` images with the Windows executable,
`--warp --exit-on-uart '<DONE>' --run-ms 3500 --uart0-out capture.bin`
and compare each capture with its Linux counterpart at 115,200 baud.

Both hosts and both chips produced the same 21,661 bytes for full
redraws, 2,897 for damage tracking and 1,653 for buffered output.
All eleven screen comparisons passed for each renderer and the final
marker arrived. The four rendering benchmarks also agreed on time
and byte counts across hosts. No application firmware changes were
needed.

| RP2350 probe | Old build on both hosts | New UART output | Flash B | Static RAM B |
|---|---|---|---:|---:|
| `halfword_multiply` | Stopped after 15,559 steps | `halfword multiply ok` | 7,564 | 1,240 |
| `layout_ops` | Stopped after 15,576 steps | `layout operations ok` | 8,008 | 1,240 |

Both probes previously stopped at PC `0xffffffff` with no UART bytes.
GNU `size` reported 704 additional text bytes on Linux and 656 on
Windows with MSYS2 UCRT64 GCC 16.2.0. Data and BSS stayed constant on
both hosts.

All 39 Linux Bramble checks including the firmware build, 20 Windows
checks and 94 AVR image cases per host passed. Linux also passed six
UART replay groups, high-flash profiling and 29 reset checks.
The eight UTF-8 and eight regex firmware captures from Protoduino
matched the earlier Linux build byte for byte on both hosts, including
timings. Use `bash tools/test_utf8.sh rp2` and
`bash tools/test_regex_bench.sh rp2` to repeat those checks.
All eleven documentation tests passed with both the pinned Protoduino
guide and the local campaign changes.

## RP2350 shell follow-up

Before 08a the RP2350 `40-shell` stopped at `PC=0xffffffff` after
248,993 steps. After 08a it printed `> ` by 1.774 simulated ms. With
`--warp --uart0-in $'ps\r' --uart0-baud 115200 --run-ms 100` and UART
capture, both hosts returned just the prompt. The RP2040 returned the
process list. Disabling sleep or pacing input at 2,000 baud did not
restore the RP2350 response.

### 08b · Pico 2 SDK startup

On 12 December 2026 a Linux trace of `40-shell` built with Arm GNU 14.2
and Pico SDK 2.2.0 exposed four successive failures. The changes are in
Protosim. The pinned Bramble sources are unchanged.

1. `runtime_init_bootrom_reset` looked up `SR` (`0x5253`) at step 1,425
   and got zero. Control returned with r4 past the initializer array.
   VTOR stayed at `0x10000000` and both UART divisors stayed zero. The
   [ROM adapter](../src/backend_bramble.c) now provides a Thumb return
   stub on both cold and watchdog startup. Bramble has no boot ROM state
   for that function to clear. Both SDK lookups returned `0x731`.
2. With the stub alone, `runtime_init_clocks` still waited for
   `CLK_SYS_SELECTED` after two million steps. RP2040 PSM masked RP2350
   CLOCKS at `0x40010000`, and PLL_USB writes at `0x40058000` reached the
   watchdog. The [bus adapter](../src/bramble_peripherals.c) routes those
   addresses by chip and exposes USB and ADC generators 8 and 9 after
   HSTX. The M33 starts with 16.16 dividers. VTOR reached `0x20000000`
   at 28 simulated µs and UART0 reached IBRD 81, FBRD 24 at 41 µs.
3. The default SDK alarm handler then faulted at `vpush {d8}`. The
   [decoder adapter](../src/bramble_thumb32.c) handles VFP stack transfers
   and word-aligns the base of PC-relative `VLDR`. In `blink_sleep`,
   `strexb r8, lr, [r3]` also wrote into a neighbouring software lock.
   The adapter decodes the status register from the low nibble. At this
   stage the simulator still assumed success. Order **08f** handles contention.
4. Clearing TIMER0 INTF through the clear alias forced IRQ 3 again.
   The bus adapter preserves XOR, set and clear operations on INTE and
   INTF before the peripheral strips the alias. Raw status and disarm
   registers still accept write-one-to-clear masks.

The [startup fixture](../examples/rp2/sdk_startup/sdk_startup.c) printed
`FAIL RAM vectors` on both original binaries. It now checks clock selection,
USB PLL configuration, vector relocation, transfers and the UART divisor.
It sends 23 ten-bit frames in 1,980–2,020 µs at 115200 baud. Alarm 0
fires once 2,000–2,020 µs after arming. After acknowledgement the SDK
alarm pool completes a 2 ms sleep. The fixture repeats all checks after
one watchdog reset. Run from the repository root with the SDK configured.

```sh
examples/rp2/build.sh rp2350
bin/protosim examples/rp2/out/rp2350/sdk_startup.elf --warp --run-ms 25 --uart0-out startup.uart
```

Both hosts emitted the same 62 bytes ending in `sdk startup ok`. With
and without `--warp`, the watchdog reset at 7.656 ms and the cores spent
57.10% of 25 ms asleep. At `-f 125000000` the reset moved to 7.661 ms
and the UART bytes stayed identical. UART frame timing uses the SDK's
default peripheral frequency on each chip. Runtime clock changes and
physical board timing remain unverified.

Seven Linux control builds each disabled one correction. The test
rejected all seven, including the silent stalls when VFP stack transfers
or the INTF clear alias were missing. The other five reported failures
for misaligned literals, the high `STREXB` status register, XOR, the ADC
clock and use of 125 MHz for RP2350 UART timing.

The new fixture uses 8,760 bytes of flash and 1,252 bytes of static RAM
by Protoduino's `tools/lib/sketch_size.sh rp2`. The same 18 ELFs ran on
both hosts before and after the change. Every Linux UART capture matched
its Windows counterpart. The paired-transfer and UTF-8 checks passed,
512 one-byte and seven-byte pipe transfers still took 815 and 1,063 µs,
and the queued event still arrived on turn one. Individual RP2350 UTF-8
and scheduler timing readings shifted by at most 1 µs. GNU `size` reported
2,032 additional text bytes on Linux and 2,108 on Windows, with unchanged
data and BSS on each host. The existing firmware images were unchanged.

### 08c High interrupt delivery

After 08b the 100 ms `ps` replay returned the same 64 bytes on RP2350 and
RP2040 on both hosts. The Linux trace showed alarm IRQ 3 at 1,434 µs
with IRQ 33 pending and enabled, followed by vector 49 at 1,436 µs.
The RP2350 `21-process-mcurses` dashboard still emitted only 32 bytes
in 450 ms, against 427 on RP2040. At steps 500,000 and 1,000,000 its
enabled pending mask was `0x200000000` with no UART handler entry.

On 13 December 2026 the [Pico 2 test](../examples/rp2/high_irq/high_irq.c)
printed `FAIL IRQ 33 alone` on both original builds. An alarm could hide
the defect by making a low bit pending. The test disables those sources
and pends UART0 in the second NVIC bank. Each correction exposed the
next failure.

1. Bramble narrowed the pending mask to `int` in `cpu_step`. A 64-bit
   check restored UART0 delivery, but the active register stayed clear.
2. The CPU tracked only the first 32 active external interrupts. Entry,
   late arrival, tail-chaining and return now use 64-bit masks. Clearing
   a low bit must also preserve an interrupted high handler's bit.
3. IRQ 51 reached the handler with IPSR 3. Six bits had truncated
   vector 67. Exception entry and `MRS IPSR` now retain nine bits.
4. With IRQ 33 working, a separate probe read back `BASEPRI=0x80` yet
   still entered the priority-0x80 handler. The [priority rules](../src/bramble_irqs.h)
   now apply the per-core threshold at dispatch, late arrival and
   exception return. Priority writes retain four bits on the M33 and
   two on the M0+. `BASEPRI_MAX` can only tighten the mask.

The [build script](../scripts/prepare-bramble.py) checks the expected
sites in the pinned Bramble sources and writes CPU, instruction and NVIC
copies under `build/bramble`. Both compilers use those copies. The original
files were unchanged. A local check accepted CRLF input and rejected
changed source in each of the three files.

With Arm GNU 14.2 and Pico SDK 2.2.0 the fixture used 9,216 flash bytes
and 1,260 static RAM bytes. Run from the repository root.

```sh
examples/rp2/build.sh rp2350
bin/protosim examples/rp2/out/rp2350/high_irq.elf --warp --run-ms 25 --uart0-out irq.uart
```

The fixture checks NVIC enable, PRIMASK, FAULTMASK, BASEPRI, equal and
unequal priorities, nested handlers and pending and active bits on
return. It seeds 32 transmit bytes and lets IRQ 33 supply the next 64.
Both hosts emitted the exact 96 bytes followed by `high IRQ ok` and
CRLF. With and without `--warp`, both reported 9.631 ms awake in 25 ms.
A separate watchdog probe set BASEPRI, reset at 1.158 ms, then read
zero and passed the full test. Seven Linux builds with individual
corrections disabled each failed the relevant assertion.

#### Protoduino controls

The same ELFs ran before and after the simulator change. The shell
replay used `--warp --uart0-in $'ps\r' --uart0-baud 115200 --run-ms 100`.
The dashboard ran with `--warp --run-ms 450` and separately with
`--warp --exit-on-uart 'mcurses ready' --run-ms 2000`. Use `--uart0-out`
for each run. Linux and Windows under isolated Wine 11.23 agreed.

| Target | Dashboard bytes at 450 ms | Bytes through ready | Shell reply | Shell awake in 100 ms |
|---|---:|---:|---:|---:|
| RP2040 | 427 → 427 | 1,219 | 64 B | 3.230 → 3.230 ms |
| RP2350 | 32 → 427 | 1,219 | 64 B | 14.925 → 3.233 ms |

Both dashboard captures through the ready marker matched byte for byte.
The eight scheduler, IPC, UTF-8 scan and timing controls across both
chips also retained their exact UART output. GNU `size` reported 672
additional text bytes on Linux and 604 on Windows. BSS grew by 32
bytes on each host, including alignment, and data stayed constant.
At this point the separate polled example 22 stopped at `_child_count`
with 25 bytes on both hosts. [Order 08e](#08e-rp2350-layout-traversal)
traces the earlier instruction that led to this symptom.

## Memory and runtime evidence

* The marker matcher retains a prefix table of `strlen(marker) * sizeof(size_t)`
  bytes only when a marker is requested. It scans arbitrary TX bytes once
  without shifting a 512-byte history. Input uses buffered file I/O and
  one pending byte, independent of total file size.
* Coverage uses one bit per flash word. On ATmega328P it takes 2,048
  bytes, down from 16,384. On ATmega2560 it takes 16,384 bytes for the full
  256 KiB. Flat profiling charges elapsed cycles to the current symbol
  directly and removes the separate 131,072-byte counter allocation on
  ATmega328P. Calls in the same symbol reuse its index. A change of symbol
  uses a binary search.
* The profiler coalesces aliases and clips symbol ranges to loaded flash
  chunks. The legacy word percentage counts hits at starting words.
  [Order 06](#06-avr-interrupt-attribution) also reports symbols reached,
  estimates instruction coverage and warns when results exceed the
  512-symbol, 4,096-edge or 128-frame limits.
* The Windows executable was built with MSYS2 UCRT64 GCC 16.2.0 and
  GNU Make 4.4.1 under Wine 11.23. The pinned revisions were simavr
  `a6fc4cc` and Bramble `b4380de`. The two backends share the CPU and
  peripheral code with Linux. The optional Unix services of standalone
  Bramble remain outside the Windows driver.

## Reproduction gates

Initialize the two simulator submodules, build simavr and run `make`.
The AVR checks use avr-gcc. Set `PICO_SDK_PATH` and put Arm GNU in
`PATH` for the RP2 firmware. Run the PTY suites sequentially.

```sh
bash tests/test_uart_replay.sh
bash tests/test_profile.sh
python3 tests/test_avr_profile.py
bash tests/test_reset_cause.sh
bash tests/test_bramble.sh
```

The first pass passed six replay groups, the high-flash test, 29 reset
checks and 29 Bramble checks. With the Windows binary, run
`python3 tests/test_windows_rp2.py --wine` or run the same file on
Windows without `--wine`. All ten checks passed under Wine, including
simultaneous RP2040 and RP2350 listeners and an RP2040 reconnect. Protoduino's
`talk.mjs` also exercised the Windows ATmega328P and RP2040 shells over
loopback, starting `upper` and verifying the response `HELLO`. In a separate
comparison, the ATmega328P, RP2040 and RP2350 scan and benchmark fixtures
produced byte-identical UART transcripts on Linux and Wine.

The 08a rerun passed all six replay groups, high-flash profiling, 29
reset checks, 30 Bramble checks and 11 Windows checks. Both hosts switched
to AVR-only and back without cleaning. Wine's `where gcc` failed with a
working compiler, so the Windows simavr build now runs `gcc --version`
to check availability. See [order 09](#09-native-windows) for the later
native Windows run.

The 08b rerun passed 31 Bramble checks, six replay groups, high-flash
profiling, 29 reset checks and 12 Windows RP2 checks under an isolated
Wine 11.23 prefix. The AVR image suite passed 94 invocations per host.
Both builds switched from dual backend to AVR-only and back without
cleaning. Native Windows and real boards were unavailable.

The Windows guide, setup commands and capability table were checked by
building the 31-page documentation site with both pinned source dependencies
and running all ten tests in `web/test/site.test.mjs`.

The 08c rerun passed 32 Bramble checks, six replay groups, high-flash
profiling, 29 reset checks, 13 Windows RP2 checks under Wine and 94 AVR
image invocations per host. Both builds switched to AVR-only and back
without cleaning. A Wine service held the AVR test's output pipe open
past the 30-second timeout. The [image test](../tests/test_avr_images.py)
now captures logs in a temporary file as the Windows RP2 suite does.
The updated setup instructions and target table built into a 35-page
site. All 11 site tests passed, including links and fragment identifiers.
Physical boards and native Windows remain unverified.

The 08f rerun passed 35 Linux Bramble checks and 16 Windows RP2 checks
under isolated Wine 11.23 with MSYS2 UCRT64 GCC 16.2.0. Both suites
include the new byte lock fixture at three core ratios. All six Linux
UART replay groups, high-flash profiling and 29 reset checks passed.
Both hosts switched to AVR-only and back without cleaning. The adapter
produced the same four C files from LF and CRLF inputs and rejected
duplicate patch sites in each source. All 11 site tests passed after
building the 35-page site with the new RP2350 multicore recipe.
