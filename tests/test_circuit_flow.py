"""CS12. Check branch signs, Kirchhoff sums and the live UART path."""
import json
from pathlib import Path
import subprocess
import test_circuit as worker
from test_circuit import BIN, ELF, run
import unittest

class Flow(unittest.TestCase):
    setUp = worker.Circuit.setUp
    write = worker.Circuit.write

    def trace(self, parts=None, ms=6):
        if parts is not None:
            self.data["components"] = parts
        dest = self.tmp / "flow.jsonl"
        run(ELF, "--circuit", self.write(self.data), "--circuit-flow", "--warp",
            "--run-ms", ms, "--circuit-trace", dest)
        header, *rows = map(json.loads, dest.read_bytes().splitlines())
        self.assertEqual(header["$trace"], "0.2")
        self.assertEqual(header["amps"], list(self.data["components"]))
        return rows

    def test_feedback(self):
        rows = self.trace()
        self.assertTrue(any(r[6] > .0001 for r in rows))
        self.assertTrue(any(r[6] < -.0001 for r in rows))
        for t, gnd, vcc, drive, sense, pin, resistor, cap, adc in rows:
            self.assertAlmostEqual((drive - sense) / 10000, resistor, delta=1e-10)
            self.assertAlmostEqual(-pin, resistor, delta=1e-10)
            self.assertAlmostEqual(resistor, cap, delta=1e-8)
            self.assertEqual(adc, 0)

    def test_junction(self):
        parts = {
            "gen":{"kind":"clock","a":"src","value":500},
            "key":{"kind":"switch","a":"src","b":"lamp","value":1},
            "east":{"kind":"lamp","a":"lamp","b":"GND","value":1000},
            "west":{"kind":"resistor","a":"GND","b":"lamp","value":2000},
        }
        rows = self.trace(parts)
        self.assertTrue(any(r[-2]==0 for r in rows))
        self.assertTrue(any(r[-2]==.005 for r in rows))
        for row in rows:
            amps = .005 if row[3] else 0
            self.assertEqual(row[-4:], [-1.5*amps,1.5*amps,amps,-.5*amps])

    def test_inductor(self):
        rows = self.trace({
            "r":{"kind":"resistor","a":"VCC","b":"tap","value":1000},
            "l":{"kind":"inductor","a":"tap","b":"GND","value":1}
        })
        self.assertGreater(rows[-1][-1], .0049)
        for row in rows:
            self.assertAlmostEqual(row[-2],row[-1],delta=1e-9)

    def test_parallel_sources(self):
        rows = self.trace({id:{"kind":"source","a":"tie","value":2} for id in ("a","b")})
        self.assertEqual(rows[-1][-2:], [None, None])

    def test_lesson_replay(self):
        doc = json.loads(Path("examples/uart_echo/uart_echo.circuit.json").read_bytes())
        doc["lesson"].update(send="!λ🌍\r\n", sendAfterMs=10)
        elf = "examples/uart_echo/uart_echo.elf"
        path = self.write(doc)
        out = self.tmp / "reply.bin"
        cmd = [elf, "--circuit", path, "--warp", "--circuit-replay", "--uart0-out", out]
        run(*cmd, "--run-ms", 9)
        self.assertEqual(out.read_bytes(), b"")
        run(*cmd, "--run-ms", 40)
        self.assertEqual(out.read_bytes(), "Ready\r\nλ🌍\r\n".encode())
        run(*cmd, "--uart0-in", "unused", ok=False)
        doc["lesson"]["sendAfterMs"] = 40
        run("--circuit-check", self.write(doc), ok=False)

    def test_keyboard(self):
        doc = {"$circuit":"0.1","vcc":5,"tickUs":50,
               "components":{"mark":{"kind":"tx-bit","a":"low","value":0}}}
        keys = b"!Z\0A"
        commands = [doc, {"rx":list(keys)}] + [{}] * 16
        p = subprocess.run([BIN, "examples/uart_echo/uart_echo.elf", "--warp", "--circuit", "-",
            "--circuit-trace", "-", "--circuit-flow", "--circuit-console", "--uart0-baud", "9600",
            "--run-ms", "55"],input=b"".join((json.dumps(c)+"\n").encode() for c in commands),
            capture_output=True, timeout=10)
        self.assertEqual(p.returncode, 0, p.stderr[-300:])
        messages = [json.loads(line[1:]) for line in p.stdout.splitlines() if line.startswith(b'@')]
        tx = bytes(m["$tx"][1] for m in messages if "$tx" in m)
        self.assertEqual(tx,b"Ready\r\n"+keys[1:])
        self.assertEqual([m for m in messages if isinstance(m,list)][-1][3],5)

if __name__ == "__main__":
    unittest.main()
