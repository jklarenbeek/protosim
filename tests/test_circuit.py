"""Circuit worker regression suite. Run from the repository root."""
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

BIN = os.environ.get("PROTOSIM", "bin/protosim")
ELF = Path("build/circuit/feedback.elf")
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

    def trace(self, file, *args, elf=ELF, ms=16):
        destination = self.tmp / ("trace%d.jsonl" % len(list(self.tmp.iterdir())))
        p = run(elf, "--circuit", file, "--circuit-trace", destination, "--run-ms", ms, *args)
        self.assertIn(b'"reason":"run_ms"', p.stdout)
        lines = destination.read_bytes().splitlines()
        header, *rows = map(json.loads, lines)
        self.assertEqual(header["$trace"], "0.1")
        self.assertGreater(len(rows), 4)
        self.assertTrue(all(x[0] <= y[0] for x,y in zip(rows, rows[1:])))
        return header, rows

    def test_feedback(self):
        for nf in (47, 100, 220):
            self.data["components"]["C1"]["value"] = nf*1e-9
            doc = self.write(self.data)
            header, rows = self.trace(doc)
            self.assertEqual((header,rows), self.trace(doc, "--warp"))
            self.assertEqual(header["hz"], 16000000)
            rises = [y[0] for x,y in zip(rows,rows[1:]) if x[3] == 0 and y[3] == 5]
            self.assertGreater(len(rises), 3)
            # 2 ln(2) RC plus ADC and instruction latency, after initial charge.
            period = (rises[-1]-rises[1])/(len(rises)-2)/16000
            self.assertAlmostEqual(period, 1.386*nf*.01, delta=.14)
            self.assertGreater(max(row[4] for row in rows), 3.3)
        _, rows = self.trace(DEMO, "--reset-at", "6:pin")
        self.assertGreater(sum(x[3]!=y[3] for x,y in zip(rows,rows[1:]) if x[0]>120000),6)

    def test_digital(self):
        self.data = json.loads((EX / "switch.circuit.json").read_bytes())
        parts = self.data["components"]
        parts["free"] = {"kind":"led", "a":"unused"}
        for pressed in (0, 1):
            parts["SW1"]["value"] = pressed
            h, rows = self.trace(self.write(self.data), ms=1)
            self.assertEqual(h["nets"], ["GND","VCC","key","unused"])
            self.assertEqual(rows[-1][1:], [0,5,0 if pressed else 5,None])
        parts["supply"] = {"kind":"source", "a":"key","value":5}
        p = run(ELF,"--circuit",self.write(self.data),"--run-ms",1,ok=False)
        self.assertIn(b"conflicting drivers",p.stderr)
        run(ELF,"--circuit",DEMO,"--circuit-trace",self.file,"--run-ms",1,ok=False)
        self.assertEqual(json.loads(self.file.read_bytes()),self.data)

    def test_passive(self):
        parts = self.data["components"] = {
            "R1":{"kind":"resistor","a":"VCC","b":"tap","value":1000},
            "R2":{"kind":"resistor","a":"tap","b":"GND","value":1000}}
        _, rows = self.trace(self.write(self.data), ms=1)
        self.assertAlmostEqual(rows[-1][-1], 2.5, places=5)
        parts["R2"].update(kind="inductor", value=1)
        _, rows = self.trace(self.write(self.data), ms=1)
        self.assertAlmostEqual(rows[-1][-1], 5/2.718, delta=.04)

    def test_rp2(self):
        for chip in ("rp2040", "rp2350"):
            elf = Path("examples/rp2/out") / chip / "pwm_probe.elf"
            args = dict(elf=elf,ms=12)
            h,rows = self.trace(EX/"pwm.circuit.json", **args)
            self.assertEqual((h,rows), self.trace(EX/"pwm.circuit.json","--warp",**args))
            self.assertEqual(sum(x[3]!=y[3] for x,y in zip(rows,rows[1:])),24)
            self.assertAlmostEqual(rows[-1][-1],.65,delta=.025)

    def test_bus_devices(self):
        source = EX / "bus.circuit.json"
        capture = self.tmp / "uart"
        for chip in ("avr","rp2040","rp2350"):
            elf = "build/circuit/bus.elf" if chip=="avr" else f"examples/rp2/out/{chip}/bus_probe.elf"
            for args in ([],["--warp"]):
                run(elf,"--circuit",source,"--run-ms",10,"--uart0-out",capture,"--exit-on-uart","USI",*args)
                self.assertEqual(capture.read_bytes(),b"USI")
            for device, expected in (("terminal",b"U"),("mirror",b"U"),("sensor",b"US")):
                data = json.loads(source.read_bytes())
                del data["devices"][device]
                run(elf,"--circuit",self.write(data),"--run-ms",5,"--uart0-out",capture,"--exit-on-uart","USI","--warp",ok=False)
                self.assertEqual(capture.read_bytes(),expected)
        # An MCU reset leaves the external memory powered. On the second
        # boot the probe sees 0x5a instead of the initial 0x22 at offset 1.
        run("build/circuit/bus.elf","--circuit",source,"--run-ms",10,"--warp",
            "--reset-at","5:pin","--uart0-out",capture)
        self.assertEqual(capture.read_bytes(),b"USIUS")
        data=json.loads(source.read_bytes())
        self.assertIn(b"terminal: device unavailable",
                      run("build/circuit/bus.elf","-m","attiny85","--circuit",source,
                          "--run-ms",1,ok=False).stderr)
        run("--circuit-check",source,"--save",self.file)
        self.assertEqual(json.loads(self.file.read_bytes()),data)
        dev=data["devices"]
        dev["copy"]=dev["sensor"]
        run("--circuit-check",self.write(data),ok=False)
        del dev["copy"]
        for invalid in ({"initial":[256]}, {"address":128}, {"kind":"unknown"}, {"port":2}):
            dev["sensor"] = json.loads(source.read_bytes())["devices"]["sensor"] | invalid
            run("--circuit-check",self.write(data),ok=False)

if __name__ == "__main__":
    unittest.main()
