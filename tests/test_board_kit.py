"""Replay a Protoduino UART kit or the UART and bus model ELFs from a Linux build."""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import zipfile

tools = Path(__file__).resolve().parents[1] / "libraries/protoduino/tools"
if not (tools / "board_uart.py").is_file():
    sys.exit("Initialize the decoder with git submodule update --init libraries/protoduino")
sys.path.insert(0, str(tools))
import board_uart


def read_member(kit, name, limit):
    if kit.namelist().count(name) != 1 or not 0 < kit.getinfo(name).file_size <= limit:
        raise ValueError(f"{name}: expected one nonempty file of at most {limit} bytes")
    return kit.read(name)


def uart_cases():
    for chip in ("atmega2560", "rp2040", "rp2350"):
        dual = int(chip != "atmega2560")
        for rate in (9600, 115200, 1000000):
            yield chip, rate, dual
        if dual:
            yield chip, 115200, 0


def replay(command, image, chip, expected, duration):
    capture = image.with_suffix(".bin")
    args = ["-m", chip, "-f", "16000000"] if chip.startswith("atmega") else []
    # Keep paths relative for Wine. A Wine service can outlive the process
    # and keep an inherited pipe open, so log to a file.
    with tempfile.TemporaryFile(dir=image.parent) as log:
        run = subprocess.run([*command, str(image), *args, "--warp", "--run-ms", str(duration),
                              "--exit-on-uart", "<DONE>", "--uart0-out", str(capture)],
                             stdout=log, stderr=subprocess.STDOUT, timeout=120)
        if run.returncode:
            log.seek(0)
            raise ValueError(f"{image.name}: {log.read().decode(errors='replace')[-1000:]}")
    actual = capture.read_bytes()
    if actual != expected:
        first = next((i for i, (x, y) in enumerate(zip(expected, actual)) if x != y),
                     min(len(actual), len(expected)))
        raise ValueError(f"{image.name}: UART differs from the ELF reference at byte {first}")
    print(f"PASS {image.name} ({len(actual)} bytes)")


def replay_archive(kit, command, folder):
    for chip, rate, peer in uart_cases():
        name = f"board_uart-{chip}-{rate}-p{peer}"
        image = folder / (name + (".hex" if chip == "atmega2560" else ".uf2"))
        expected = read_member(kit, f"references/{name}.bin", 2048)
        board_uart.decode(expected, rate, peer, chip)
        image.write_bytes(read_member(kit, f"firmware/{chip}/{image.name}", 2 * 1024 * 1024))
        replay(command, image, chip, expected, 4000)


def replay_controls(source, command, folder):
    # Only use the named simulator models. Pin harnesses need physical wiring.
    for chip, rate, peer in uart_cases():
        image = folder / f"board_uart-{chip}-{rate}-p{peer}.elf"
        expected = (source / image.with_suffix(".bin").name).read_bytes()
        board_uart.decode(expected, rate, peer, chip)
        shutil.copyfile(source / image.name, image)
        replay(command, image, chip, expected, 4000)
    for chip in ("atmega328p", "atmega2560", "rp2040", "rp2350"):
        for bus in ("I2C", "SPI", "GPIO"):
            image = folder / f"board_bus-{chip}-{bus}-model.elf"
            expected = (source / image.with_suffix(".bin").name).read_bytes()
            payload = "3 165 195 90 60" if bus == "I2C" else "8 150"
            prefix = f"MODEL {chip} {bus} {payload} ".encode()
            if not re.fullmatch(prefix + rb"[0-9]+\nPASS\n<DONE>", expected):
                raise ValueError(f"{image.name}: invalid bus model reference")
            shutil.copyfile(source / image.name, image)
            replay(command, image, chip, expected, 700)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="kit ZIP or directory of simulator .elf and .bin pairs")
    parser.add_argument("--wine", action="store_true")
    parser.add_argument("--exe", help="path to the combined AVR and RP2 executable")
    args = parser.parse_args()
    default = "bin/protosim.exe" if args.wine or os.name == "nt" else "bin/protosim"
    command = (["wine"] if args.wine else []) + [args.exe or default]
    try:
        with tempfile.TemporaryDirectory(dir=".") as scratch:
            folder = Path(os.path.relpath(scratch))
            if args.source.is_dir():
                replay_controls(args.source, command, folder)
            else:
                with zipfile.ZipFile(args.source) as kit:
                    replay_archive(kit, command, folder)
    except (OSError, ValueError, zipfile.BadZipFile, subprocess.TimeoutExpired) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
