"""Fetch only the libraries selected for an optional circuit build."""
import hashlib
from pathlib import Path
import sys
import urllib.request

SOURCES = {
    "yyjson.c": ("ibireme/yyjson/0.12.0/src/yyjson.c", "ac2e9bbb2e2d9149d90878d40506a1d624fa0b33c979a11b61075c54782c6d6a"),
    "yyjson.h": ("ibireme/yyjson/0.12.0/src/yyjson.h", "175867c5493a5df648cec566717fa1c29aa2f6096f5f0cf1efad0b65e1f6d7b3"),
    "clay.h": ("nicbarker/clay/v0.14/clay.h", "c97241cc423af3fa11267978adce9cbb46274a2ad0709a5d4b2b1092dc27599d"),
}
for name in sys.argv[1:]:
    source, expected = SOURCES[name]
    path = Path("build/circuit") / name
    if path.exists() and hashlib.sha256(path.read_bytes()).hexdigest() == expected:
        continue
    path.parent.mkdir(parents=True, exist_ok=True)
    with urllib.request.urlopen("https://raw.githubusercontent.com/" + source, timeout=45) as response:
        data = response.read()
    if hashlib.sha256(data).hexdigest() != expected:
        sys.exit(f"Unexpected digest for {source}")
    path.write_bytes(data)
