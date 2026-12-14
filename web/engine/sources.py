"""Publish the precise engine sources, build recipe and license notices beside Wasm."""
from pathlib import Path
import shutil
import subprocess
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[2]


def files(repo, paths):
    names = subprocess.check_output(["git", "ls-files", "-z", "--", *paths], cwd=repo)
    for name in names.decode().split("\0"):
        p = repo / name
        if name and p.is_file() and not p.is_symlink():
            yield p


with ZipFile(ROOT / "build/web/sources.zip", "w", ZIP_DEFLATED) as archive:
    versions = []
    for name, paths in [
        (".", ["Makefile", "package.json", "LICENSE", "scripts", "include", "src", "web/engine", "examples", "web/README.md", ".github/workflows/pages.yml"]),
        ("libraries/simavr", ["simavr", "COPYING", "Makefile.common", "Makefile"]),
        ("libraries/bramble", ["src", "include", "LICENSE"]),
        ("libraries/protoduino", ["src", "tools", "examples", "library.properties", "LICENSE"]),
    ]:
        repo = ROOT / name
        rev = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=repo, text=True).strip()
        versions.append(f"{name} {rev}")
        for path in files(repo, paths):
            archive.write(path, path.relative_to(ROOT))
    for file in ("build/circuit/yyjson.c", "build/circuit/yyjson.h", "build/version.h"):
        archive.write(ROOT / file, file)
    emsdk = Path(shutil.which("emcc")).resolve().parent
    for name in ("LICENSE", "system/lib/libc/musl/COPYRIGHT"):
        archive.write(emsdk / name, "emscripten/" + name)
    archive.writestr("REVISIONS.txt", "\n".join(versions) + "\n")
