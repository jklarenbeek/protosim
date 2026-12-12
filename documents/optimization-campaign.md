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

Protoduino **07** passed its memory checks on both hosts. Take **05**
next, then return to Protoduino **08**. The RP2350 dashboard still stops
after 32 UART bytes on Linux and under Wine. Keep that case with the
shell follow-up in **08b–08c**.

| Order | Depends on | Status | Work and acceptance gate |
|---|---|---|---|
| 01 | None | Verified | Address the crash exit in PS01 and replay in PS15. Preserve reports on a failed marker. Check input containing NUL, late RX, flow control, baud pacing, reset, overlap and markers over 511 bytes. |
| 02 | 01 | Verified | Fix Arm Thumb returns through `ldr.w pc, [sp], #4` on RP2350. Run the focused firmware and both portable and native Protoduino UTF-8 fixtures. |
| 03 | 01–02 | Verified under Wine | Enable Bramble with MinGW. Require both RP2 images, live loopback UART, multicore FIFO, GPIO, ADC, watchdog and a failing assertion. Switch between AVR-only and dual-backend builds without cleaning. |
| 04 | 01 | Verified | Remove the 32 KiB coverage/profile limit (PS03). Exercise a sparse ATmega2560 image at `0x20000`, aliases, resets and totals. |
| 05 | 01, 04 | Ready | Recheck PS05, PS08 and the HEX findings PS09/10/14. Validate data and flash extents before copying. Use fixtures for discontiguous sections, checksums, address overflow, final flash byte, overlays and malformed ranges. Require diagnostics and unchanged app bytes outside the overlay. |
| 06 | 04 | Ready | Reproduce PS04 and PS06 with an interrupted foreground call, nested calls and known SREG values. Check RETI attribution and reset boundaries. Separate symbol coverage from instruction coverage and expose table truncation. |
| 07 | 01 | Ready | Finish PS01 and PS12 diagnostics. Help works before firmware selection. Add version and backend provenance, distinguish every stop reason and verify caller behavior in CLI and MCP tests. Check PS07 startup error handling. |
| 08a | 02–03 | Verified in simulation | Resolve paired stores on the Cortex-M33. Run the register probe and Protoduino pipe test below on Linux and Windows under Wine. Cover conditional execution, offsets, writeback and adjacent memory. Recheck shell startup separately. |
| 08b | 08a | Ready | Restore Pico SDK 2.2 startup on RP2350. Trace ROM lookup and clock setup. Require a working RAM vector table, a nonzero UART divisor, one alarm interrupt and the existing paired-transfer and UTF-8 results on both hosts. Recheck simulated time after clock setup. |
| 08c | 08b | Open | Exercise interrupts above 31. Check IRQ 33 alone, masked and alongside a lower IRQ. Verify entry, acknowledgement and return before requiring a full response to `ps` from the default RP2350 shell. Retain the RP2040 control. |
| 08 | 08a | Ready | Recheck BR16 and BR06. Use the same GPIO, alarm, multicore and PWM fixtures on RP2040 and RP2350. Enable additional capabilities only as observable pin traces and interrupt tests pass. |
| 09 | 03 | Needs native Windows | Repeat the Windows suite in a fresh UCRT64 environment, including reconnects and simultaneous loopback instances. Record the Windows version, compiler and exact backend revisions. |
| 10 | 05–08 | Open | Recheck the report's MCP and packaging findings against current source. Gate packaging on identical CLI and MCP results, explicit unsupported operations and tests that propagate failed runs. |

PS11 and the reset and PTY fixes already present in the checkout have
regression coverage. Keep the existing reset tests. The Bramble UART FIFO
and dual-core ordering fixes also predate this campaign. RP2350 remains
experimental. The current tests establish execution of selected Arm images,
polled UART, Thumb returns, paired transfers and the scan fixtures. Full
SDK initialization, peripheral support and hardware cycle accuracy remain open.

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

## RP2350 shell follow-up

The unchanged RP2350 `40-shell` previously stopped at `PC=0xffffffff`
after 248,993 steps. It now prints `> ` by 1.774 simulated ms. With
`--warp --uart0-in $'ps\r' --uart0-baud 115200 --run-ms 100` and UART
capture, both hosts returned just the prompt. The RP2040 returned the
process list. Disabling sleep or pacing input at 2,000 baud did not
restore the RP2350 response.

* **08b.** A Linux trace of the Pico SDK 2.2.0 build showed that
  `runtime_init_bootrom_reset` looked up `0x5253` and got zero. The first
  initializer returned with r4 past the end of the initializer array.
  Clock setup and RAM vector installation were skipped. VTOR stayed at
  `0x10000000` and the UART divisors stayed zero. A temporary ROM return
  stub reached `runtime_init_clocks` but was still there after two million
  steps. Start with `rom_patch_rp2350_arm` and the clock register reads.
* **08c.** IRQ 33 was both pending and enabled. The quick check in
  Bramble's `cpu_step` narrows the 64-bit pending mask to `int`. Widening
  it alone entered vector 49 through the flash default handler and
  faulted. Neither diagnostic modification is in the delivered build.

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

The Windows guide, setup commands and capability table were checked by
building the 31-page documentation site with both pinned source dependencies
and running all ten tests in `web/test/site.test.mjs`.
