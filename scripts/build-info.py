"""Record the actual source revisions, including nonstandard submodule checkouts."""
import json
import os
from pathlib import Path
import subprocess


def revision(directory, override):
    if os.environ.get(override):
        return os.environ[override]

    def git(*args):
        return subprocess.check_output(
            ["git", "-C", directory, *args], stderr=subprocess.DEVNULL, text=True
        ).strip()

    try:
        # git -C in a source archive inside a checkout can find the parent.
        if Path(git("rev-parse", "--show-toplevel")).resolve() != Path(directory).resolve():
            return "unknown"
        head = git("rev-parse", "HEAD")
        dirty = git("status", "--porcelain", "--untracked-files=no")
        return head + ("-dirty" if dirty else "")
    except (OSError, subprocess.CalledProcessError):
        return "unknown"


Path("build").mkdir(exist_ok=True)
with Path("build/version.h").open("w", encoding="utf-8") as out:
    version = json.loads(Path("package.json").read_text(encoding="utf-8"))["version"]
    print("#define PROTOSIM_VERSION", json.dumps(version), file=out)
    for name, path in (("PROTOSIM", "."), ("SIMAVR", "libraries/simavr"), ("BRAMBLE", "libraries/bramble")):
        key = name + "_REVISION"
        print("#define", key, json.dumps(revision(path, key)), file=out)
