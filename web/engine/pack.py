"""Package the same example inventory and firmware used by the desktop tests."""
import argparse
import concurrent.futures
import hashlib
import json
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile
from types import SimpleNamespace

ROOT = Path(__file__).resolve().parents[2]
examples = runpy.run_path(str(ROOT / "scripts/circuit-examples.py"))
OUT = ROOT / "build/web"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def package(job):
    key, source, image, path, doc, project, verify = job
    avr = doc["lesson"]["target"] in examples["AVR"]
    dest = OUT / "lessons" / (key + ".elf")
    subprocess.run(["avr-objcopy" if avr else "llvm-objcopy", "--strip-all", image, dest], check=True)
    shutil.copyfile(path, dest.with_suffix(".json"))
    repo = ROOT if project == "Protosim" else ROOT / "libraries/protoduino"
    row = dict(id=key, project=project, source=source, circuit=path.relative_to(repo).as_posix(), title=doc["title"],
               target=doc["lesson"]["target"], question=doc["lesson"]["question"],
               sha256=digest(dest), document=digest(path))
    reference = {}
    if verify:
        with tempfile.TemporaryDirectory() as tmp:
            trace, tx = Path(tmp) / "trace", Path(tmp) / "tx"
            examples["simulate"](ROOT / "bin/protosim", image, path, doc, trace, tx)
            reference = dict(trace=digest(trace), uart=digest(tx))
    return row, reference


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sketches", type=Path, default=ROOT / "libraries/protoduino/tools/out")
    parser.add_argument("--verify", action="store_true", help="produce reference digests from native Linux")
    parser.add_argument("--avr-only", action="store_true")
    parser.add_argument("--jobs", type=int, default=3)
    args = parser.parse_args()
    lessons = OUT / "lessons"
    lessons.mkdir(parents=True, exist_ok=True)
    jobs = {}
    for project, root in [("Protosim", ROOT), ("Protoduino", ROOT / "libraries/protoduino")]:
        pd = project == "Protoduino"
        opts = SimpleNamespace(protoduino=root if pd else None, elf_dir=args.sketches)
        for source, path, doc in examples["inventory"](root, pd):
            target = doc["lesson"]["target"]
            rp = target not in examples["AVR"]
            if args.avr_only and rp:
                continue
            key = ("pd-" if pd else "rp-" if rp else "") + path.name.removesuffix(".circuit.json")
            if key in jobs:
                raise ValueError(f"Duplicate lesson {key}")
            image = examples["firmware"](source, target, opts)
            if not image.is_file():
                raise FileNotFoundError(image)
            jobs[key] = (key, source.relative_to(root).as_posix(), image, path, doc, project, args.verify)
    with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
        rows, refs = zip(*pool.map(package, jobs.values()))
    (OUT / "catalog.json").write_text(json.dumps(rows, ensure_ascii=False, indent=2) + "\n")
    if args.verify:
        (OUT / "reference.json").write_text(json.dumps(dict(zip(jobs, refs)), indent=2))
    print(f"Packaged {len(rows)} lessons")


if __name__ == "__main__":
    main()
