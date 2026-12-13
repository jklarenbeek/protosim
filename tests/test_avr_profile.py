#!/usr/bin/env python3
"""Build once with avr-gcc, check each profile on Linux and optionally Wine."""

import argparse
from pathlib import Path
import re
import subprocess
import tempfile


def build(tmp, name, source, mcu="atmega328p", *defines):
    image = tmp / (name + ".elf")
    subprocess.run(["avr-gcc", "-mmcu=" + mcu, "-nostdlib", *defines,
                    "-x", "assembler-with-cpp", "-", "-o", image],
                   input=source.encode(), check=True)
    return image, mcu


def run_one(cmd, firmware, steps, *args):
    image, chip = firmware
    report = image.with_suffix(".txt")
    report.unlink(missing_ok=True)
    # Wine services can keep inherited output pipes open after exit.
    with tempfile.TemporaryFile(dir=image.parent) as log:
        proc = subprocess.run([*cmd, image.name, "-m", chip, "-f", "16000000", "--warp",
                               "--max-steps", str(steps), "--uart0-out", "uart.bin",
                               "--coverage", "--profile", "--profile-out", report.name, *args],
                              stdout=log, stderr=subprocess.STDOUT, cwd=image.parent, timeout=45)
        log.seek(0)
        trace = log.read().decode(errors="replace")
    assert proc.returncode == 0 and report.exists(), (cmd, image, proc.returncode, trace[-500:])
    return report.read_bytes().replace(b"\r\n", b"\n"), trace


def run(commands, firmware, steps, *args):
    reference = None
    traces = []
    for cmd in commands:
        report, trace = run_one(cmd, firmware, steps, *args)
        if reference is None:
            reference = report
        else:
            assert report == reference, (firmware, args, "different Linux and Windows reports")
        traces.append(trace)
    return reference.decode(errors="replace"), traces


def edges(report):
    return {(a, b): (int(n), int(t)) for a, b, n, t in
            re.findall(r"^\[CG\] +(\w+) +(\w+) +(\d+) +(\d+) +[\d.]+%", report, re.M)}


def interrupts(report):
    return {int(v): (int(n), int(t)) for v, n, t in
            re.findall(r"^\[IRQ\] +(\d+) +(\d+) +(\d+)$", report, re.M)}


def check_irq(commands, fw, expected, irqs, *extra):
    report, traces = run(commands, fw, 64, *extra)
    assert edges(report) == expected, (fw, edges(report), expected)
    assert interrupts(report) == irqs, (fw, interrupts(report), irqs)
    charged = sum(map(int, re.findall(r"^\[PROF\] +\d+ +\w+ +(\d+) ", report, re.M)))
    assert charged == int(re.search(r"\[PROF\] +Total cycles +: (\d+)", report)[1]), report
    if extra:
        assert all("pin reset" in trace for trace in traces), traces


def exercise(tmp, commands):
    irq = Path(__file__).with_name("profile_interrupt.S").read_text()
    normal = {("main", "outer"): (1, 35), ("outer", "inner"): (1, 6),
              ("outer", "tail"): (1, 5), ("irq_handler", "irq_helper"): (1, 5)}
    # Interrupt the CALL itself. Both the return PC width and cycle costs
    # differ across the two cores. No foreground -> handler edge exists.
    small = build(tmp, "small", irq)
    large = build(tmp, "large", irq, "atmega2560")
    nested = build(tmp, "nested", irq, "atmega328p", "-DNESTED")
    on_ret = build(tmp, "on_ret", irq, "atmega328p", "-DON_RETURN")
    check_irq(commands, small, normal, {16: (1, 17)})
    wide_pc = {("main", "outer"): (1, 40), ("outer", "inner"): (1, 7),
               ("outer", "tail"): (1, 6), ("irq_handler", "irq_helper"): (1, 6)}
    check_irq(commands, large, wide_pc, {23: (1, 20)})
    check_irq(commands, nested, {**normal, ("timer1", "tail"): (1, 5)},
              {13: (1, 18), 16: (1, 33)})
    check_irq(commands, on_ret, {**normal, ("outer", "inner"): (1, 7)}, {16: (1, 17)})
    # At cycle 32 the first IRQ helper has executed its NOP. The
    # interrupted inner call has started but executed zero cycles.
    reset = {("main", "outer"): (2, 51), ("outer", "inner"): (2, 6),
             ("outer", "tail"): (1, 5), ("irq_handler", "irq_helper"): (2, 6)}
    check_irq(commands, small, reset, {16: (2, 26)}, "--reset-at", "0.002:pin")
    print("PASS interrupted CALL and RET, nested interrupts, reset, two- and three-byte PCs")

    repeat = build(tmp, "repeat", irq, "atmega328p", "-DREPEAT")
    # One reset jump followed by 100,000 identical 28-instruction loops.
    report, _ = run(commands, repeat, 2800001)
    assert interrupts(report) == {16: (100000, 1700000)}, interrupts(report)
    assert edges(report) == {pair: (100000, cost * 100000)
                             for pair, (_, cost) in normal.items()}, edges(report)
    assert re.search(r"\[PROF\] +Total cycles +: 5900003\b", report)
    print("PASS 100,000 preempted calls, identical per-entry costs and total cycles")

    flags = [0, 0x80, 2, 1, 0x83, 0x5a, 0xa5, 0xff]
    source = ".text\n.global __vectors\n__vectors:\n"
    for value in flags:
        source += f"ldi r16, {value}\nout 0x3f,r16\nin r20,0x3f\nnop\n"
    sreg = build(tmp, "flags", source + "1: rjmp 1b\n")
    _, traces = run(commands, sreg, 4 * len(flags), "-t", "4", "--dump-regs")
    for log in traces:
        core = [int(x, 16) for x in re.findall(r"r20 += 0x([0-9a-f]+)", log)]
        dumps = re.findall(r"SREG: +([^\r\n]+)", log)
        assert core == flags, core
        assert [x.split() for x in dumps] == [
            [f"{letter}:{(v >> i) & 1}" for i, letter in reversed(list(enumerate("CZNVSHTI")))]
            for v in core], dumps
    print("PASS all SREG flags against firmware register reads")

    coverage = build(tmp, "coverage", """
        .text
        .global __vectors, skipped, target, halt, action
    __vectors: jmp target
    skipped:   lds r16,0x100
               sts 0x100,r16
               ret
    target:    call action
    halt:      rjmp halt
    action:    ret
    """)
    sleep = build(tmp, "sleep", """
        .text
        .global __vectors, wait, next, action
    __vectors: sei
               nop
    wait:      sleep
    next:      call action
               rjmp next
    action:    ret
    """)
    report, _ = run(commands, coverage, 10)
    assert re.search(r"\[COV\] +TOTAL +11 +4 +36\.4%", report), report
    assert "Symbols reached: 4 / 5 (80.0%)" in report, report
    assert "Instruction starts (linear estimate): 4 / 7 (57.1%)" in report, report
    assert edges(report) == {("target", "action"): (1, 4)}, report
    report, _ = run(commands, sleep, 7)
    assert re.search(r"\[COV\] +next +3 +0 ", report) and not edges(report), report
    assert "Unattributed cycles" in report and not re.search(r"\[PROF\] +\d+ +next ", report)
    print("PASS symbol, flash-word and instruction coverage, sleep before a CALL")

    # Fill each table independently, then check the first omitted item
    # cannot change a retained symbol or pop a real foreground frame.
    symbols = build(tmp, "symbols", ".text\n.global __vectors\n__vectors: call s512\n" +
                    "".join(f".global s{i}\ns{i}: nop\n" for i in range(1, 512)) +
                    ".global s512\ns512: rjmp s512\n")
    depth = build(tmp, "depth", """
        .text
        .global __vectors, main, recurse, last
    __vectors: rjmp main
    main:      ldi r16,130
               rcall recurse
               rcall .+0
               pop r17
               pop r17
               rcall last
    1:         rjmp 1b
    recurse:   dec r16
               breq 2f
               rcall recurse
    2:         ret
    last:      ret
    """)
    source = ".text\n.global __vectors, main\n__vectors: rjmp main\nmain:\n"
    source += "".join(f"call f{i}\n" for i in range(64))
    source += "1: rjmp 1b\n"
    for i in range(64):
        source += f".global f{i}\nf{i}:\n" + "".join(f"call g{j}\n" for j in range(64)) + "ret\n"
    source += "".join(f".global g{i}\ng{i}: ret\n" for i in range(64))
    graph = build(tmp, "edges", source)
    report, _ = run(commands, symbols, 10)
    assert "symbol table truncated at 512" in report and "unresolved caller or callee" in report
    assert re.search(r"\[COV\] +s511 +1 +0 ", report) and "s512" not in report
    assert not edges(report)
    report, _ = run(commands, depth, 600)
    assert "call stack truncated at 128" in report, report
    calls = edges(report)
    assert calls["main", "recurse"] == (1, 1168) and calls["main", "last"] == (1, 4), calls
    assert calls["recurse", "recurse"][0] == 127 and len(calls) == 3, calls
    report, _ = run(commands, graph, 9000)
    assert "edge table truncated at 4096" in report and len(edges(report)) == 4096
    print("PASS symbol, depth and edge limits with retained callers intact")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sim", type=Path, nargs="?", default=Path("bin/protosim"))
    parser.add_argument("--wine", type=Path, help="also check a Windows executable under Wine")
    args = parser.parse_args()
    commands = [[str(args.sim.resolve())]]
    if args.wine:
        commands.append(["wine", str(args.wine.resolve())])
    with tempfile.TemporaryDirectory() as tmp:
        exercise(Path(tmp), commands)
    print(f"PASS 12 profiles per host on {len(commands)} host(s)")


if __name__ == "__main__":
    main()
