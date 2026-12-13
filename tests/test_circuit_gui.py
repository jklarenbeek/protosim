"""Verify the GUI consumes the actual worker trace, including RP2."""
import json
from pathlib import Path
import subprocess
import tempfile

root = Path("examples/circuits")
cases = [(root / "feedback.circuit.json", "build/circuit/feedback.elf")]
for chip in ("rp2040", "rp2350"):
    cases.append((root / "pwm.circuit.json", f"examples/rp2/out/{chip}/pwm_probe.elf"))

with tempfile.TemporaryDirectory(prefix="circuit gui ") as tmp:
    for i, (path, elf) in enumerate(cases):
        trace, reference, png = (Path(tmp) / (str(i) + name) for name in ("gui", "reference", ".png"))
        ms = str(json.loads(path.read_bytes())["lesson"]["ms"])
        subprocess.run(["bin/protosim", elf, "--warp", "--circuit", path, "--run-ms", ms,
                        "--circuit-trace", reference, "--circuit-flow"], check=True, capture_output=True, timeout=30)
        subprocess.run(["bin/protosim-circuit", path, elf, "--snapshot", png, "--trace", trace],
                       check=True, timeout=30)
        assert png.read_bytes().startswith(b"\x89PNG\r\n\x1a\n")
        assert trace.read_bytes() == reference.read_bytes(), elf
        print("PASS GUI and headless traces", elf, len(trace.read_bytes()), "bytes")
