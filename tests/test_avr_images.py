#!/usr/bin/env python3
"""Exercise the AVR loader and debug ranges with avr-gcc and avr-objcopy."""

import argparse
from pathlib import Path
import struct
import subprocess
import tempfile


def record(address, data=b"", kind=0):
    body = struct.pack(">BHB", len(data), address, kind) + data
    return b":" + (body + bytes([-sum(body) & 255])).hex().encode() + b"\r\n"


EOF = record(0, kind=1)
LOOP = record(0, b"\xff\xcf")  # rjmp to itself


def build(tmp, name, layout, source):
    elf = tmp / (name + ".elf")
    subprocess.run(["avr-gcc", "-mmcu=atmega328p", "-nostdlib", "-Wl," + layout,
                    "-x", "assembler", "-", "-o", elf], input=source.encode(), check=True)
    return elf


def fixtures(tmp):
    # Read four flash bytes into SRAM. A bootloader replaces the first two
    # and the last, leaving the third inside the gap between its segments.
    app = build(tmp, "app", "--section-start=.markers=0x7804,--section-start=.final=0x7ffe", """
        .text
        ldi r30, 4
        ldi r31, 0x78
        lpm r16, Z+
        lpm r17, Z
        ldi r30, 0xfe
        ldi r31, 0x7f
        lpm r18, Z+
        lpm r19, Z
        sts 0x100, r16
        sts 0x101, r17
        sts 0x102, r18
        sts 0x103, r19
    1:  rjmp 1b
        .section .markers,"a",@progbits
        .byte 0x11, 0x22
        .section .final,"a",@progbits
        .byte 0x33, 0x44
    """)
    boot = build(tmp, "boot", "--section-start=.text=0x7800,--section-start=.last=0x7fff", """
        .text
        jmp 0
        .byte 0xff, 0
        .section .last,"a",@progbits
        .byte 0x55
    """)
    # A branch whose first byte is 0xff is a real entry, even after
    # stripping all the symbols. Non-flash data belongs to the application.
    entry = build(tmp, "entry", "--section-start=.text=0x7800,--section-start=.extra=0x8103ff", """
        .text
    1:  rjmp 1b
        .section .extra,"a",@progbits
        .byte 0x37
    """)
    subprocess.run(["avr-objcopy", "--strip-all", entry], check=True)
    for elf in (app, boot, entry):
        subprocess.run(["avr-objcopy", "-O", "ihex", "-R", ".extra", elf, elf.with_suffix(".hex")],
                       check=True)
    subprocess.run(["avr-objcopy", "-O", "ihex", "-j", ".text", app, tmp / "text.HEX"], check=True)
    build(tmp, "data", "--section-start=.ram=0x8008ff,--section-start=.saved=0x8103ff", """
        .text
    1:  rjmp 1b
        .section .ram,"a",@progbits
        .byte 0x5a
        .section .saved,"a",@progbits
        .byte 0xa5
    """)
    for name, addr in (("ram", 0x8008ff), ("eeprom", 0x8103ff),
                       ("fuses", 0x820005), ("lock", 0x830000)):
        build(tmp, name, f"--section-start=.extra={addr:#x}", """
            .text
        1:  rjmp 1b
            .section .extra,"a",@progbits
            .byte 1, 2
        """)
    build(tmp, "too-big", "--section-start=.text=0x8000", ".text\n1: rjmp 1b\n")
    return app, boot


def check(command, tmp, app, boot):
    runs = 0

    def run(image, *args, error=None):
        nonlocal runs
        uart = tmp / "output.bin"
        uart.unlink(missing_ok=True)
        # A Wine service can inherit capture pipes and outlive Protosim.
        # Wait for the simulator itself, as in test_windows_rp2.py.
        with tempfile.TemporaryFile(dir=tmp) as stream:
            p = subprocess.run([*command, image, "--max-steps", "50", "--uart0-out", uart, *args],
                               stdout=stream, stderr=subprocess.STDOUT, timeout=30)
            stream.seek(0)
            log = stream.read().decode(errors="replace")
        if error:
            if p.returncode != 1 or error not in log or uart.exists():
                raise AssertionError((image, args, error, p.returncode, log))
        elif p.returncode or "overflow buffer" in log or not uart.exists():
            raise AssertionError((image, args, p.returncode, log))
        runs += 1
        return log

    watch = ("-w", "0x100:4:markers")
    for image in (app, app.with_suffix(".hex")):
        log = run(image, *watch)
        assert "= 0x44332211 " in log, log
        for overlay in (boot, boot.with_suffix(".hex")):
            log = run(image, "--bootloader", overlay, *watch, "--reset-at", "1:pin", "--max-steps", "12000")
            assert "Initial PC set to bootloader entry 0x7800" in log, log
            assert any("pin reset at 1.000 ms" in line and "PC=0x7800" in line
                       for line in log.splitlines()), log
            assert "= 0x553300ff " in log, log
            assert "[STK]" not in log, log
    print("PASS sparse ELF/HEX images, boot overlays, last flash byte and reset entry")

    for ext in (".elf", ".hex"):
        log = run(tmp / "data.elf", "--bootloader", tmp / ("entry" + ext),
                  "-w", "0x8ff:1:last", "--dump-eeprom", "0x3ff:1")
        assert "entry 0x7800" in log and "size=1 = 0x5a " in log, log
        assert "[EEPROM] 0x03ff: a5" in log, log
    for name, space in (("ram", "data memory"), ("eeprom", "EEPROM"),
                        ("fuses", "fuses"), ("lock", "lock bits")):
        run(tmp / (name + ".elf"), error=space)
    print("PASS ELF load limits and application SRAM and EEPROM under overlays")

    sample = tmp / "sample.ihex"
    # Segment and offset share a bit here. The entry must use addition.
    sample.write_bytes(record(0, b"\x10\x01", 2) + record(0x10, b"\xff\xcf") +
                       record(0, bytes(4), 3) + EOF.rstrip())
    log = run(sample, "-m", "atmega2560", "-s")
    assert "PC=0x10020" in log, log
    sample.write_bytes(record(0, b"\x00\x02", 4) + record(0x10, b"\xff\xcf") +
                       record(0, bytes(4), 5) + EOF)
    log = run(sample, "-m", "atmega2560", "-s")
    assert "PC=0x20010" in log, log
    # The first line is the maximum size. The reset code comes last.
    sample.write_bytes(record(0x7f01, bytes(range(255))) + LOOP + EOF)
    log = run(sample, "-s")
    assert "PC=0x0000" in log, log
    # Empty flash in the gaps remains erased in a standalone image.
    log = run(tmp / "text.HEX", *watch)
    assert "= 0xffffffff " in log, log
    # Cross several input blocks, including the boundary between two
    # digits. A checksum error near the end must still stop startup.
    prefix = b"".join(record(0x100 + i * 16, bytes(range(16))) for i in range(100))
    sample.write_bytes(prefix + LOOP + EOF.rstrip())
    log = run(sample, "-s")
    assert "PC=0x0000" in log and "1602 bytes" in log, log
    sample.write_bytes(prefix + b":01000000AA00\n" + EOF)
    run(sample, error=":101: bad checksum")
    print("PASS segment and linear bases, start records, block boundaries and out-of-order data")

    for data in (
        b":01000000AA00\n" + EOF, b":0200000011\n" + EOF, b":01000000ZZ00\n" + EOF,
        LOOP + EOF + LOOP, LOOP + EOF + EOF, LOOP, EOF, LOOP + b"\x00\n" + EOF, b"\r" + LOOP + EOF,
        LOOP + b":" + b"0" * 522 + b"\n" + EOF, LOOP + record(0, b"AB", 6) + EOF,
        LOOP + record(0, b"A", 1), LOOP + record(1, kind=1),
        LOOP + record(0, b"A", 2) + EOF, LOOP + record(1, b"AB", 4) + EOF,
        LOOP + record(0, b"AB", 3) + EOF, LOOP + record(0, b"AB", 5) + EOF,
        LOOP + record(0x7fff, b"AB") + EOF, LOOP + record(0x8000, b"A") + EOF,
        LOOP + record(0, b"\xff\xff", 4) + record(0xffff, b"AB") + EOF,
    ):
        sample.write_bytes(data)
        run(sample, error="HEX")
        run(app, "--bootloader", sample, error="HEX")
    run(app, "-m", "attiny85", error="flash")
    run(app, "--bootloader", tmp / "too-big.elf", error="flash")
    run(app, "--bootloader", error="--bootloader")
    print("PASS bad digits, lengths, checksums, types, EOF, crossing and overflowing addresses")

    log = run(app, "-b", "0x20", "-w", "0x8ff:1:last", "--dump-sram", "0x8ff:1",
              "--dump-eeprom", "0x3ff:1")
    for marker in ("SRAM[0x08ff]", "SRAM 0x08ff .. 0x08ff", "[EEPROM] 0x03ff:"):
        assert marker in log, log
    for flag, values in (
        ("-w", ["0x8ff:2:x", "0x100:0:x", "0:5:x", "1:257:x", "1:1:", "0:1x:a", "1::a"]),
        ("--dump-sram", ["0x8ff:2", "0:0", "-1:1", "1:-1", "0x100000000:1", "0:4294967295",
                         "0:1junk", "1:1:0", ":2", "7" * 150 + ":2"]),
        ("--dump-eeprom", ["0x3ff:2", "65536:1", "0:-1", "0:0", "x:1"]),
        ("--reset-vector", ["0x100000000", "-1", "1234x", "0x8000", "0x7fff", "1"]),
    ):
        run(app, flag, error=flag)
        for value in values:
            run(app, flag, value, error=flag)
    print("PASS final SRAM and EEPROM bytes, malformed or missing arguments and invalid ranges")
    print(f"PASS {runs} runs with {command[-1]}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", default="bin/protosim")
    parser.add_argument("--wine", metavar="EXE", help="repeat with a Windows build and the same files")
    options = parser.parse_args()
    with tempfile.TemporaryDirectory(dir=".") as scratch:
        tmp = Path(scratch).resolve().relative_to(Path.cwd())
        app, boot = fixtures(tmp)
        check([options.exe], tmp, app, boot)
        if options.wine:
            check(["wine", options.wine], tmp, app, boot)


if __name__ == "__main__":
    main()
