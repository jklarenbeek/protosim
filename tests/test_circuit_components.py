"""CS16–CS19. Compare loaded circuits against hand calculations and MCU responses."""
import json
from pathlib import Path
import tempfile
import unittest
from test_circuit import ELF, run

class Bench(unittest.TestCase):
    def trace(self, parts, *, devices=None, ms=1, elf=ELF, **kw):
        hz=kw.pop("hz",16000000)
        doc = {"$circuit": "0.1", "vcc": 5, "components": parts, "devices": devices or {}, **kw}
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "probe.json"
            trace = Path(tmp) / "measurements.jsonl"
            path.write_text(json.dumps(doc), encoding="utf-8")
            run("--circuit-check", path, "--save", path)
            self.assertEqual(json.loads(path.read_bytes()), doc)
            run(elf, "-f", hz, "--circuit", path, "--circuit-trace", trace, "--circuit-flow", "--warp", "--run-ms", ms)
            head, *rows = map(json.loads, trace.read_bytes().splitlines())
            self.events = [r for r in rows if isinstance(r, dict)]
            self.signals = [dict(zip(head["nets"]+head["amps"], r[1:])) for r in rows if isinstance(r,list)]
            return self.signals[-1]

    def test_junctions(self):
        for kind, drop, slope, reverse in (("diode",.62,8,False),("schottky",.25,.35,False),
                                             ("diode",0,0,True),("zener",3.225,15,True)):
            r = self.trace({"R":dict(kind="resistor",a="VCC",b="node",value=1000),
                            "D":dict(kind=kind,a="GND" if reverse else "node",b="node" if reverse else "GND")})
            amps = 0 if not drop else (5-drop)/(1000+slope)
            self.assertAlmostEqual(r["D"], -amps if reverse else amps, places=9)
            self.assertAlmostEqual(r["node"], 5-1000*amps)

    def test_bipolar(self):
        for kind, sign, emitter, rail in (("npn",1,"GND","VCC"),("pnp",-1,"VCC","GND")):
            for rb in (1000, 200000):
                r = self.trace({"Load":dict(kind="resistor",a=rail,b="collector",value=1000),
                               "Rb":dict(kind="resistor",a=rail,b="base",value=rb),
                               "Q":dict(kind=kind,a="collector",b=emitter,control="base")})
                ib = sign*(5-.65)/(rb+100)
                self.assertAlmostEqual(r["Rb"],ib,places=9)
                self.assertAlmostEqual(r["Q"],sign*min(5/1010,100*abs(ib)),places=9)
                self.assertAlmostEqual(r["Load"],r["Q"],places=9)
            self.trace({"Clock":dict(kind="clock",a="in",value=1000),
                        "Rb":dict(kind="resistor",a="in",b="base",value=4700),
                        "R":dict(kind="resistor",a=rail,b="tap",value=1000),
                        "Q":dict(kind=kind,a="tap",b=emitter,control="base")})
            self.assertLess(min(s["tap"] for s in self.signals),.06)
            self.assertGreater(max(s["tap"] for s in self.signals),4.94)
            for s in self.signals:
                self.assertAlmostEqual(s["Clock"],-s["Rb"],places=9)

    def test_mosfet(self):
        for kind, source, rail, ron in (("nmos","GND","VCC",.035),("pmos","VCC","GND",.041)):
            for gate, on in ((source,False),(rail,True)):
                r=self.trace({"R":dict(kind="resistor",a=rail,b="d",value=100),
                              "M":dict(kind=kind,a="d",b=source,control=gate)})
                self.assertAlmostEqual(abs(r["M"]),5/(100+ron) if on else 0,places=8)
            r=self.trace({"R":dict(kind="resistor",a=source,b="d",value=100),
                          "M":dict(kind=kind,a="d",b=rail,control=rail)})
            self.assertAlmostEqual(abs(r["M"]),4.32/100.08,places=8)

    def test_thermistor(self):
        for temp in (-20,25,70):
            r=self.trace({"Probe":dict(kind="ntc",a="VCC",b="in",value=temp),
                          "R":dict(kind="resistor",a="in",b="GND",value=100000)})
            if temp==25: self.assertAlmostEqual(r["in"],2.5,places=6)
            elif temp<25: self.assertLess(r["in"],.5)
            else: self.assertGreater(r["in"],4)

    def test_rgb(self):
        for kind in ("rgb","rgbw"):
            for anode in (True,False):
                common,drive=("VCC","GND") if anode else ("GND","VCC")
                extra={"white":drive} if kind=="rgbw" else {}
                r=self.trace({"Mix":dict(kind=kind,a=common,red=drive,green="blue",blue="blue",
                                         anode=anode,**extra),
                              "Enable":dict(kind="source",a="blue",value=0 if anode else 5)})
                self.assertAlmostEqual(r["Mix"],(1 if anode else -1)*(3.2+(6 if extra else 4))/230)
                self.assertAlmostEqual(r["Enable"],(1 if anode else -1)*4/230)

    def test_addressable(self):
        doc=json.loads(Path("examples/pixels/pixels.circuit.json").read_bytes())
        parts=doc["components"]
        elf="examples/pixels/pixels.elf"
        self.trace(parts,ms=2,elf=elf)
        self.assertEqual([e["$pixel"][1:] for e in self.events[:6]],[
            ["First",255,24,0,0],["Second",0,200,120,0],["Lantern",0,0,0,255],
            ["First",70,0,255,0],["Second",255,184,0,0],["Lantern",230,0,112,24]])
        # Third pixel does not have a complete word. Swap R/G on a GRBW variant.
        parts["Second"]["value"]=2
        parts["Lantern"]["order"]="grbw"
        self.trace(parts,ms=2,elf=elf)
        self.assertNotIn("Second",[e["$pixel"][1] for e in self.events])
        self.assertIn(["Lantern",0,230,112,24],[e["$pixel"][1:] for e in self.events])
        self.trace(parts,ms=1,elf=elf,hz=8000000)
        self.assertFalse(self.events)

    def test_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            path=Path(tmp)/"bad.json"
            for bad in (dict(kind="npn",a="out",b="GND"),dict(kind="rgb",a="GND",red="VCC"),
                        dict(kind="ntc",a="VCC",b="GND",value=-273),dict(kind="led",a="GND",red="VCC"),
                        dict(kind="diode",a="A",b="B",control="gate"),dict(kind="pnp",a="A",b="B",control="x",value=0)):
                path.write_text(json.dumps({"$circuit":"0.1","vcc":5,"components":{"X":bad}}))
                run("--circuit-check",path,ok=False)

if __name__ == "__main__":
    unittest.main()
