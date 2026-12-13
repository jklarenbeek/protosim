"""Verify MCU selection by observing Timer 0 overflow on the selected AVR."""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from test_avr_images import EOF, record


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", nargs="+", help="simulator command, optionally prefixed by wine")
    args = parser.parse_args()
    # Both families share TIMSK0 and TCCR0B but use different vector tables.
    # Enable overflow at clk/1, then spin. Each vector also spins in place.
    loop = b"\xff\xcf"
    code = bytes.fromhex("01 e0 00 93 6e 00 05 bd 78 94")  # ldi, sts, out, sei
    with tempfile.TemporaryDirectory(dir=".") as scratch:
        folder = Path(scratch).resolve().relative_to(Path.cwd())
        image = folder / "timer.hex"
        image.write_bytes(record(0, code + loop) + record(0x40, loop) + record(0x48, loop) + EOF)
        command = [*args.command, image, "--max-steps", "200", "-t", "1",
                   "--uart0-out", folder / "uart.bin"]
        for expected, names in [(0x48, ("atmega324", "atmega324p", "atmega324a", "atmega324pa")),
                                (0x40, ("atmega328", "atmega328p", "atmega328pb", None))]:
            for name in names:
                options = ["-m", name] if name else []
                with tempfile.TemporaryFile(dir=folder) as stream:
                    subprocess.run(command + options, stdout=stream, stderr=subprocess.STDOUT,
                                   check=True, timeout=30)
                    stream.seek(0)
                    pcs = re.findall(rb"TRACE PC=0x([0-9a-fA-F]+)", stream.read())
                last = int(pcs[-1], 16) if pcs else None
                if last != expected:
                    actual = f"{last:#06x}" if last is not None else "no trace"
                    raise RuntimeError(f"{name or 'default'}: expected PC {expected:#06x}, got {actual}")
        with tempfile.TemporaryFile(dir=folder) as stream:
            proc = subprocess.run(command + ["-m", "atmega328px"], stdout=stream, stderr=subprocess.STDOUT,
                                  timeout=30)
            stream.seek(0)
            if proc.returncode != 1 or b"Cannot create AVR core for atmega328px" not in stream.read():
                raise RuntimeError("expected an unknown MCU error for atmega328px")
        print("PASS ATmega324 and ATmega328 aliases and default Timer 0 vectors")


if __name__ == "__main__":
    main()
