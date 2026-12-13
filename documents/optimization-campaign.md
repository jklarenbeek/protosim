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
UCRT64 build and the [CLI guide](../README.md) for option semantics.

Protosim **08d–08e** restored all eleven RP2350 display frames.
Take Protoduino TUI **04** next for idle frame timing on ATmega2560
and both RP2 targets. Then return to Protosim **08** for GPIO and
PWM traces before benchmarking sleeping cores in **08g**.

| Order | Depends on | Status | Work and acceptance gate |
|---|---|---|---|
| 01 | None | Verified | Address the crash exit in PS01 and replay in PS15. Preserve reports on a failed marker. Check input containing NUL, late RX, flow control, baud pacing, reset, overlap and markers over 511 bytes. |
| 02 | 01 | Verified | Fix Arm Thumb returns through `ldr.w pc, [sp], #4` on RP2350. Run the focused firmware and both portable and native Protoduino UTF-8 fixtures. |
| 03 | 01–02 | Verified under Wine | Enable Bramble with MinGW. Require both RP2 images, live loopback UART, multicore FIFO, GPIO, ADC, watchdog and a failing assertion. Switch between AVR-only and dual-backend builds without cleaning. |
| 04 | 01 | Verified | Remove the 32 KiB coverage/profile limit (PS03). Exercise a sparse ATmega2560 image at `0x20000`, aliases, resets and totals. |
| 05 | 01, 04 | Verified under Wine and Linux | Recheck PS05, PS08 and the HEX findings PS09/10/14. Validate data and flash extents before copying. Use fixtures for discontiguous sections, checksums, address overflow, final flash byte, overlays and malformed ranges. Require diagnostics and unchanged app bytes outside the overlay. |
| 06 | 04 | Ready | Reproduce PS04 and PS06 with an interrupted foreground call, nested calls and known SREG values. Check RETI attribution and reset boundaries. Separate symbol coverage from instruction coverage and expose table truncation. |
| 07 | 01 | Ready | Finish PS01 and PS12 diagnostics. Help works before firmware selection. Add version and backend provenance, distinguish every stop reason and verify caller behavior in CLI and MCP tests. Check PS07 startup error handling. |
| 08a | 02–03 | Verified in simulation | Resolve paired stores on the Cortex-M33. Run the register probe and Protoduino pipe test below on Linux and Windows under Wine. Cover conditional execution, offsets, writeback and adjacent memory. Recheck shell startup separately. |
| 08b | 08a | Verified under Wine and Linux | Restore [Pico SDK 2.2 startup](#rp2350-shell-follow-up) on RP2350. Trace ROM lookup and clock setup. Require a working RAM vector table, a nonzero UART divisor, one alarm interrupt and the existing paired-transfer and UTF-8 results on both hosts. Recheck simulated time after clock setup. |
| 08c | 08b | Verified under Wine and Linux | Exercise [IRQ 33](#08c-high-interrupt-delivery) alone, masked and alongside a lower IRQ. Verify entry, acknowledgement and return. Preserve the full `ps` response, drain more than 32 bytes of uninterrupted dashboard TX and retain the RP2040 control. |
| 08f | 08b–08c | Verified under Wine and Linux | Fix [competing byte stores](#08f-rp2350-exclusive-byte-stores). Require one winner, an unchanged neighbour, correct status and a successful retry. Check the same firmware on Linux and Windows under isolated Wine. |
| 08h | 08c, Protoduino 13 | Verified under Wine and Linux | Trace [UART0 interrupts with a full FIFO](#08h-repeated-tx-interrupts). Require bounded interrupt counts on both RP2 chips, byte-exact output, preserved RX and baud pacing, and sleep between refills. Repeat on Linux and Windows under isolated Wine. |
| 08d | 02–03 | Verified under Wine and Linux | Reproduce the [M33 halfword multiply failure](#08d-rp2350-halfword-multiply). Check signed low halves, nonzero upper halves, register operands, IT conditions and four-byte PC advance. Retain the ordinary multiply control and run the same ELF on both hosts. |
| 08e | 08b, 08d | Verified under Wine and Linux | Trace the [polled layout stall](#08e-rp2350-layout-traversal). Check child indices, address arithmetic and memory against a small reference tree. Require all eleven frames and the end marker for the RP2350 demo on both hosts, with RP2040 as the control. |
| 08g | 08, 08f | Open | Measure [sleeping RP2350 cores](#08g-rp2350-sleep-performance) under warp. Preserve both timers, per-core SysTick, wake ordering and elapsed time on Linux and Windows. |
| 08 | 08a | Ready | Recheck BR16 and BR06. Use the same GPIO, alarm, multicore and PWM fixtures on RP2040 and RP2350. Enable additional capabilities only as observable pin traces and interrupt tests pass. |
| 09 | 03 | Needs native Windows | Repeat the Windows suite in a fresh UCRT64 environment, including reconnects and simultaneous loopback instances. Record the Windows version, compiler and exact backend revisions. |
| 10 | 05–08 | Open | Recheck the report's MCP and packaging findings against current source. Gate packaging on identical CLI and MCP results, explicit unsupported operations and tests that propagate failed runs. |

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
  chunks. The result remains a word-based estimate. In particular, a
  two-word instruction records a visit at its starting word. The existing
  512-symbol, 4,096-edge and 128-frame limits still apply.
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
to check availability. A native Windows run remains order 09.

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
