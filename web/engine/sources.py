"""Publish the precise engine sources, build recipe and license notices beside Wasm."""
from pathlib import Path
import os
import sys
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
        (".", ["Makefile", "package.json", "LICENSE", "scripts", "include", "src", "web/engine", "web/lab", "tests/test_circuit_edits.c", "schemas", "documents/circuit-api.md", "examples", "web/README.md", ".github/workflows/pages.yml"]),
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

# The desktop view is optional. Its complete graphics dependencies are a
# separate download so neither the lab nor its source ZIP needs those bytes.
if "--workbench" in sys.argv:
    deps = Path(os.environ.get("WORKBENCH_DEPS", ROOT / "build/workbench"))
    ports = Path(os.environ.get("EM_CACHE", emsdk / "cache")) / "ports"
    with ZipFile(ROOT / "build/web/workbench-sources.zip", "w", ZIP_DEFLATED) as archive:
        archive.write(ROOT / "build/circuit/clay.h", "build/circuit/clay.h")
        for file in ("cairo-1.18.4.tar.xz", "pixman-0.44.2.tar.gz", "fonts.tar.bz2",
                     "cairo-1.18.4/COPYING", "cairo-1.18.4/COPYING-MPL-1.1",
                     "cairo-1.18.4/COPYING-LGPL-2.1", "pixman-0.44.2/COPYING",
                     "dejavu-fonts-ttf-2.37/LICENSE"):
            archive.write(deps / file, ("licenses/" if "/" in file else "build/workbench/") + file)
        for file in ("sdl3.4.2.zip", "sdl3/SDL-release-3.4.2/LICENSE.txt",
                     "freetype.zip", "freetype/freetype-VER-2-14-3/docs/FTL.TXT",
                     "zlib.4.tar.gz", "zlib/zlib-1.4/LICENSE"):
            archive.write(ports / file, "emscripten-ports/" + file)
        archive.writestr("README.txt", "Use with the matching engine source ZIP. "
                         "See web/README.md for rebuilding and relinking the optional Workbench.\n")
