"""Circuit worker regression suite. Run from the repository root."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

BIN = os.environ.get("PROTOSIM", "bin/protosim")
EX = Path("examples/circuits")
DEMO = EX / "feedback.circuit.json"

def run(*args, ok=True):
    p = subprocess.run([BIN, *map(str, args)], capture_output=True, timeout=15)
    if (p.returncode == 0) != ok or p.returncode not in (0, 1):
        raise AssertionError((p.args, p.returncode, p.stdout[-512:], p.stderr[-512:]))
    return p

class Circuit(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.tmp = Path(tmp.name)
        self.file = self.tmp / "test bench.json"
        self.data = json.loads(DEMO.read_text())

    def write(self, data):
        self.file.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
        return self.file

    def test_roundtrip(self):
        self.data["title"] = "回路 ⚡ · 100 nF"
        self.data["extensions"] = {"integration": {"path": "/components/C1/value", "enabled": False}}
        self.data["components"]["C1"]["extensions"] = {"label": "容量"}
        self.write(self.data)
        p = run("--circuit-check", self.file, "--save", self.file)
        self.assertEqual(json.loads(p.stdout)["components"], 4)
        self.assertEqual(self.data, json.loads(self.file.read_bytes()))

    def test_reject(self):
        out = self.tmp / "saved.json"
        out.write_bytes(b"untouched")
        for raw in [b"{}", b"\xff", b'{"a":1,"a":2}', b"x"*1048577, DEMO.read_bytes()+b"!",
                    DEMO.read_bytes().replace(b'"tickUs": 10',b'"tickUs": 5,"tickUs": 10'),
                    DEMO.read_bytes().replace(b'"PB1"',br'"PB1\u0000x"')]:
            self.file.write_bytes(raw)
            run("--circuit-check", self.file, "--save", out, ok=False)
            self.assertEqual(out.read_bytes(), b"untouched")
        for bad in [{"$circuit":"0.2"}, {"tickUs":0}, {"tickUs":1.5}, {"vcc":-1}, {"command":"run"}]:
            run("--circuit-check", self.write(self.data | bad), ok=False)
        for bad in [{"value":0}, {"b":"sense"}, {"kind":"script"}, {"pin":"B1"}, {"x":0.1}]:
            self.data["components"]["C1"] = json.loads(DEMO.read_text())["components"]["C1"] | bad
            run("--circuit-check", self.write(self.data), ok=False)

if __name__ == "__main__":
    unittest.main()
