"""CS09. Interleave modes and report median wall time including startup."""
import argparse
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time


def measure(directory, elf, schematic, duration, repeats):
    cmd = [os.environ.get("PROTOSIM", "bin/protosim"), elf, "--warp", "--run-ms",
           str(duration), "--uart0-out", directory / "uart.bin"]
    circuit = ["--circuit", f"examples/circuits/{schematic}.circuit.json"]
    trace = directory / "trace.jsonl"
    recorded = circuit + ["--circuit-trace", trace]
    modes = [[], circuit, recorded, recorded + ["--circuit-flow"]]
    elapsed = [[] for _ in modes]
    for i in range(repeats + 1):
        for j in range(len(modes)):
            index = (i + j) % len(modes)
            trace.unlink(missing_ok=True)
            start = time.perf_counter_ns()
            result = subprocess.run(cmd + modes[index], capture_output=True, timeout=60)
            wall = (time.perf_counter_ns() - start) / 1e6
            if result.returncode or b'"reason":"run_ms"' not in result.stdout:
                raise RuntimeError((result.args, result.stdout[-256:], result.stderr[-256:]))
            if index >= 2 and trace.stat().st_size == 0:
                raise RuntimeError("empty trace")
            if i:
                elapsed[index].append(wall)
    return [round(statistics.median(values), 2) for values in elapsed]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ms", type=int, default=100)
    parser.add_argument("--repeat", type=int, default=9)
    args = parser.parse_args()
    if min(args.ms, args.repeat) < 1:
        parser.error("duration and repeat count must be positive")
    cases = [("atmega328p", "build/circuit/feedback.elf", "feedback")]
    for chip in ("rp2040", "rp2350"):
        cases.append((chip, f"examples/rp2/out/{chip}/pwm_probe.elf", "pwm"))
    with tempfile.TemporaryDirectory() as tmp:
        print(f"{args.repeat} runs of {args.ms} ms, median host milliseconds")
        print("target      firmware  circuit    volts     flow")
        for chip, elf, schematic in cases:
            times = measure(Path(tmp), elf, schematic, args.ms, args.repeat)
            print(f"{chip:11}", *(f"{value:8.2f}" for value in times))
