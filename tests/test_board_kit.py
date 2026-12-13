"""Replay the eleven UART images in a Protoduino board kit without touching hardware."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "libraries/protoduino/tools"))
import board_uart


def read_member(kit, name, limit):
    if kit.namelist().count(name) != 1 or not 0 < kit.getinfo(name).file_size <= limit:
        raise ValueError(f"{name}: expected one nonempty file of at most {limit} bytes")
    return kit.read(name)


def replay(kit, command, folder, chip, rate, peer):
    name = f"board_uart-{chip}-{rate}-p{peer}"
    avr = chip == "atmega2560"
    image = folder / (name + (".hex" if avr else ".uf2"))
    capture = folder / (name + ".bin")
    expected = read_member(kit, f"references/{capture.name}", 2048)
    board_uart.decode(expected, rate, peer, chip)
    image.write_bytes(read_member(kit, f"firmware/{chip}/{image.name}", 2 * 1024 * 1024))
    args = ["-m", chip, "-f", "16000000"] if avr else []
    # Keep paths relative for Wine. A Wine service can outlive the process
    # and keep an inherited pipe open, so log to a file.
    with tempfile.TemporaryFile(dir=folder) as log:
        run = subprocess.run([*command, str(image), *args, "--warp", "--run-ms", "4000",
                              "--exit-on-uart", "<DONE>", "--uart0-out", str(capture)],
                             stdout=log, stderr=subprocess.STDOUT, timeout=120)
        if run.returncode:
            log.seek(0)
            raise ValueError(f"{name}: {log.read().decode(errors='replace')[-1000:]}")
    actual = capture.read_bytes()
    if actual != expected:
        first = next((i for i, (x, y) in enumerate(zip(expected, actual)) if x != y),
                     min(len(actual), len(expected)))
        raise ValueError(f"{name}: UART differs from the ELF reference at byte {first}")
    print(f"PASS {image.name} ({len(actual)} bytes)")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("archive", type=Path)
    parser.add_argument("--wine", action="store_true")
    parser.add_argument("--exe", help="path to the combined AVR and RP2 executable")
    args = parser.parse_args()
    default = "bin/protosim.exe" if args.wine or os.name == "nt" else "bin/protosim"
    command = (["wine"] if args.wine else []) + [args.exe or default]
    try:
        with zipfile.ZipFile(args.archive) as kit, tempfile.TemporaryDirectory(dir=".") as scratch:
            folder = Path(os.path.relpath(scratch))
            for chip in ("atmega2560", "rp2040", "rp2350"):
                dual = int(chip != "atmega2560")
                for rate in (9600, 115200, 1000000):
                    replay(kit, command, folder, chip, rate, dual)
                if dual:
                    replay(kit, command, folder, chip, 115200, 0)
    except (OSError, ValueError, zipfile.BadZipFile, subprocess.TimeoutExpired) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
