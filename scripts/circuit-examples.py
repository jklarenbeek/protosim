#!/usr/bin/env python3
"""Pair example firmware with circuits. Emit one JSON object per lesson."""
import argparse
import json
import math
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
EXE = ".exe" if os.name == "nt" else ""
AVR = {"atmega328p", "atmega2560", "attiny85"}


def inventory(root, sketches):
    examples = root / "examples"
    paths = (list(examples.glob("*/*/*.ino")) if sketches else
             list(examples.glob("*/*.c")) + list(examples.glob("rp2/*/*.c")))
    if not paths:
        raise ValueError(f"No example sources under {examples}")
    lessons = [(source, source.with_suffix(".circuit.json")) for source in paths]
    if not sketches:
        # The same high-impedance voltmeter observes every autonomous BEAM circuit.
        meter = examples / "beam/beam.c"
        lessons.extend((meter, p) for p in meter.parent.glob("*.circuit.json")
                       if p != meter.with_suffix(".circuit.json"))
    for source, path in sorted(lessons):
        data = json.loads(path.read_bytes())
        lesson = data["lesson"]
        target = lesson["target"]
        if target not in AVR | {"rp2040", "rp2350"}:
            raise ValueError(f"{path}: unknown target {target}")
        if not (data["components"] and lesson["question"] and lesson["observe"]):
            raise ValueError(f"{path}: incomplete lesson")
        yield source, path, data


def firmware(source, target, args):
    if args.protoduino:
        out = args.elf_dir or args.protoduino / "tools/out"
        return out / f"{source.stem}-{target}.elf"
    if target not in AVR:
        return ROOT / "examples/rp2/out" / target / f"{source.stem}.elf"
    if source.parent.name == "circuits":
        return ROOT / "build/circuit" / f"{source.stem}.elf"
    return source.with_suffix(".elf")


def execute(command):
    result = subprocess.run(command, capture_output=True, timeout=90)
    if result.returncode:
        raise ValueError((result.stderr or result.stdout)[-800:].decode(errors="replace"))
    return result.stdout


def simulate(worker, elf, path, doc, trace, serial):
    spec = doc["lesson"]
    cmd = [worker, elf, "--warp", "--circuit", path, "--circuit-flow",
           "--circuit-trace", trace, "--uart0-out", serial, "--run-ms", str(spec["ms"])]
    if spec["target"] in AVR:
        cmd.extend(["-m", spec["target"], "-f", str(spec["hz"])])
    if spec.get("soft"):
        cmd.extend(["--soft-uart", f'B0,B1,{spec["baud"]}'])
    if spec.get("send"):
        cmd.append("--circuit-replay")
    execute(cmd)
    tx = bytearray()
    last, samples = -1, 0
    with trace.open("rb") as stream:
        header = json.loads(next(stream))
        nets, parts = header["nets"], header["amps"]
        if header["$trace"] != "0.2" or parts != list(doc["components"]):
            raise ValueError("Unexpected trace format or part order")
        levels = [[] for _ in nets]
        peaks = [0.] * len(parts)
        for raw in stream:
            row = json.loads(raw)
            if isinstance(row, dict):
                if "$tx" in row:
                    tx.append(row["$tx"][1])
                elif not row.keys() & {"$pixel", "$strip", "$oled", "$sd"}:
                    raise ValueError("Unexpected device event")
                continue
            if len(row) != 1 + len(nets) + len(parts) or row[0] < last:
                raise ValueError("Missing signals or decreasing sample time")
            last, samples = row[0], samples + 1
            for i, v in enumerate(row[1:]):
                if v is None:
                    continue
                if not math.isfinite(v):
                    raise ValueError("Non-finite measurement")
                if i < len(nets):
                    span = levels[i]
                    if not span:
                        span.extend([v, v])
                    else:
                        span[0] = min(span[0], v)
                        span[1] = max(span[1], v)
                else:
                    j = i - len(nets)
                    peaks[j] = max(peaks[j], abs(v))
    if last < (spec["ms"] * 1000 - 2 * doc["tickUs"]) * header["hz"] / 1e6:
        raise ValueError("Firmware stopped before the end of the lesson")
    if samples < 2 or samples > 16384:
        raise ValueError(f"{samples} samples outside desktop history bounds")
    if tx != serial.read_bytes():
        raise ValueError("Trace and UART file differ")
    return dict(samples=samples, txBytes=len(tx),
                volts=dict(zip(nets[2:], levels[2:])), peakA=max(peaks, default=0))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--protoduino", type=Path, help="use this Protoduino checkout instead")
    parser.add_argument("--elf-dir", type=Path, help="override Protoduino tools/out")
    parser.add_argument("--worker", default=os.environ.get("PROTOSIM", ROOT / ("bin/protosim" + EXE)))
    parser.add_argument("--example", help="source path below examples without suffix, or unique stem")
    parser.add_argument("--record", type=Path, help="keep per-lesson traces and UART in a new directory")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--check", action="store_true", help="validate circuits without firmware")
    mode.add_argument("--run", action="store_true", help="simulate the compiled firmware")
    mode.add_argument("--open", action="store_true", help="launch one --example in the editor")
    args = parser.parse_args()
    if args.open and not args.example:
        parser.error("--open needs --example")
    if args.record and not args.run:
        parser.error("--record needs --run")
    root = args.protoduino or ROOT
    found = 0
    errors = 0
    if args.record:
        args.record.mkdir(parents=True, exist_ok=False)
    lessons = list(inventory(root, bool(args.protoduino)))
    if args.example and sum(p.name == args.example + ".circuit.json" for _, p, _ in lessons) > 1:
        parser.error("ambiguous name, use the relative path from the lesson list")
    for source, path, doc in lessons:
        name = path.relative_to(root / "examples").as_posix()[:-len(".circuit.json")]
        if args.example and args.example not in (name, name.rsplit("/", 1)[-1]):
            continue
        found += 1
        spec = doc["lesson"]
        elf = firmware(source, spec["target"], args)
        result = dict(example=name, title=doc["title"], circuit=str(path), elf=str(elf),
                      target=spec["target"], ms=spec["ms"])
        try:
            if args.check or args.run:
                execute([args.worker, "--circuit-check", path])
            if args.open:
                return subprocess.call([ROOT / ("bin/protosim-circuit" + EXE), path, elf, "--worker", args.worker])
            if args.run:
                with tempfile.TemporaryDirectory() as tmp:
                    dest = args.record or Path(tmp)
                    base = dest / name.replace("/", "-")
                    result.update(simulate(args.worker, elf, path, doc,
                                           base.with_suffix(".jsonl"), base.with_suffix(".bin")))
        except (ValueError, KeyError, OSError, subprocess.SubprocessError) as error:
            result["error"] = str(error)
            errors += 1
        print(json.dumps(result, ensure_ascii=False), flush=True)
    if not found:
        parser.error("no matching lesson")
    print(f"{found} lessons, {errors} errors", file=sys.stderr)
    return int(errors > 0)


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (ValueError, KeyError, OSError) as exc:
        sys.exit(str(exc))
