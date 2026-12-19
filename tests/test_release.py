"""Verify a release build against its tag, tracked manifests and pinned backends."""
import argparse
import json
from pathlib import Path
import subprocess


def git(*args):
    return subprocess.check_output(["git", *args], text=True).strip()


def verify(tag):
    version = json.loads(Path("package.json").read_text())["version"]
    if tag != f"v{version}":
        raise ValueError(f"{tag} does not match package.json version {version}")
    # Allow a preflight before tagging. Never accept a tag on a different commit.
    head = git("rev-parse", "HEAD")
    if git("tag", "--list", tag) and git("rev-parse", f"refs/tags/{tag}^{{commit}}") != head:
        raise ValueError(f"{tag} already points to a different commit")
    for folder in (Path("."), Path("mcp-server")):
        manifest = json.loads((folder / "package.json").read_text())
        lock = json.loads((folder / "package-lock.json").read_text())
        if any(v != version for v in (manifest["version"], lock["version"], lock["packages"][""]["version"])):
            raise ValueError(f"{folder}: package and lock versions must all match {version}")

    changes = git("status", "--porcelain", "--untracked-files=no", "--ignore-submodules=untracked")
    if changes:
        raise ValueError(f"release build changed tracked files:\n{changes}")
    expected = [
        f"protosim {version} (revision {head})",
        f"simavr {git('rev-parse', 'HEAD:libraries/simavr')}",
        f"bramble {git('rev-parse', 'HEAD:libraries/bramble')}",
    ]
    actual = subprocess.check_output(["bin/protosim", "--version"], text=True).splitlines()
    # The toolchain line names the host's avr-gcc, so check its frame only.
    toolchain = f"toolchain avr-gcc {version}: "
    plugin = f"(plugin {Path('bin/plugins/avr-gcc.so').resolve()}, MIT)"
    if (actual[:3] != expected or len(actual) != 4
            or not actual[3].startswith(toolchain) or not actual[3].endswith(plugin)):
        raise ValueError(f"expected {expected} and the avr-gcc toolchain plugin, got {actual}")
    print("PASS", tag, *actual, sep="\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tag", help="expected tag, e.g. v1.0.13")
    try:
        verify(parser.parse_args().tag)
    except (KeyError, OSError, ValueError, subprocess.CalledProcessError) as error:
        parser.error(str(error))
