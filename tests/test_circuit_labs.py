"""CS23–29. Test the physics and the MCU decisions, including counterexamples."""
import json
import math
from pathlib import Path
import tempfile
import unittest

from test_circuit import run


class Trial:
    def __init__(self, name, *, family=None, send=None, **changes):
        root = Path("examples") / (family or name)
        doc = json.loads((root / (name + ".circuit.json")).read_bytes())
        spec = doc["lesson"]
        if send is not None:
            spec["send"] = send
        for key, value in changes.items():
            doc["components"][key]["value"] = value
        with tempfile.TemporaryDirectory() as folder:
            circuit, trace, uart = (Path(folder) / k for k in ("trial.json", "trace.jsonl", "tx.bin"))
            circuit.write_text(json.dumps(doc))
            run(root / (root.name + ".elf"), "--warp", "--circuit", circuit, "--run-ms", spec["ms"],
                "-m", spec["target"], "-f", spec["hz"], "--circuit-trace", trace,
                "--circuit-flow", "--uart0-out", uart, *(["--circuit-replay"] if spec.get("send") else []))
            self.tx = uart.read_text(encoding="utf-8")
            self.header, *rows = map(json.loads, trace.read_bytes().splitlines())
            self.data = [r for r in rows if isinstance(r, list)]
            self.events = [r for r in rows if isinstance(r, dict)]

    def volts(self, name):
        col = 1 + self.header["nets"].index(name)
        return [r[col] for r in self.data]

    def amps(self, part):
        col = 1 + len(self.header["nets"]) + self.header["amps"].index(part)
        return [r[col] for r in self.data]


def rises(values, level=1):
    return sum(a is not None and b is not None and a < level <= b for a, b in zip(values, values[1:]))


class Labs(unittest.TestCase):
    def test_solar_engine(self):
        normal = Trial("beam")
        store, motor = normal.volts("store"), normal.volts("motor")
        self.assertGreater(rises(motor), 5)
        for k in range(1, len(store)):
            if (motor[k] > 0) != (motor[k-1] > 0):
                self.assertAlmostEqual(store[k], 2.4 if motor[k] else 1.2, delta=.03)
        self.assertLess(rises(Trial("beam", Tank=20e-6).volts("motor")), rises(motor))
        self.assertEqual(max(Trial("beam", Panel=2).volts("motor")), 0)
        roller = Trial("solarroller", family="beam")
        self.assertLess(min(roller.volts("motor")), -.24)
        self.assertGreater(max(roller.amps("Return")), .001)

    def test_eyes(self):
        head = lambda **edits: Trial("head", family="beam", **edits).amps("Neck")[-1]
        self.assertGreater(head(), 0)
        self.assertAlmostEqual(head(), -head(EyeL=4700, EyeR=1000))
        self.assertAlmostEqual(head(EyeL=4700), 0)
        for name in ("photopopper", "pet"):
            def bias(**edits):
                t = Trial(name, family="beam", **edits)
                return rises(t.volts("west")) - rises(t.volts("east"))
            self.assertGreater(bias(), 0, name)
            self.assertLess(bias(SunL=3600, SunR=2400), 0, name)

    def test_autonomous_motors(self):
        ant = Trial("beamant", family="beam")
        for part in ("Left", "Right"):
            current = ant.amps(part)
            self.assertLess(min(current), 0)
            self.assertGreater(max(current), 0)
            self.assertTrue(any(i < 0 and not hit for i, hit in zip(current, ant.volts("hit"))))
        gait = Trial("walker", family="beam")
        crossed = list(zip(gait.volts("footL"), gait.volts("footR")))
        self.assertTrue(any(l > 1 and r < 1 for l, r in crossed))
        self.assertTrue(any(r > 1 and l < 1 for l, r in crossed))
        dusk = Trial("pummer", family="beam")
        self.assertGreater(max(dusk.volts("lamp")), 3)
        # The second gate sees the first gate's output on the following tick.
        day = dusk.volts("day")
        self.assertFalse(any(prev and now and lamp > .1 for prev, now, lamp in
                             zip(day, day[1:], dusk.volts("lamp")[1:])))

    def test_sensing(self):
        for cap in (100e-9, 220e-9):
            t = Trial("touche", Leaf=cap)
            peak = int(t.tx.split("peak Hz ")[1])
            expected = 1 / (2 * math.pi * math.sqrt(.047 * cap))
            self.assertLess(abs(peak - expected), 151)
            self.assertEqual(t.volts("near")[-1], 5 if cap > 150e-9 else 0)
        mat = Trial("proximity")
        self.assertIn("present", mat.tx)
        self.assertIn("clear", mat.tx)
        self.assertNotIn(5, Trial("proximity", Hand=5e-12).volts("lit"))
        self.assertIn("present", Trial("proximity", Rpad=1100000, Rref=1100000).tx)
        self.assertIn("pads AEH\npads AEHL", Trial("foil").tx)
        self.assertIn("pads EH", Trial("foil", send="a").tx)

    def test_shell(self):
        desk = Trial("tinyunix")
        self.assertIn("/lab\n", desk.tx)
        self.assertIn("run go\n1\n65", desk.tx)
        self.assertEqual(desk.volts("pin")[-1], 5)
        cycle = Trial("tinyunix", send="echo run loop > loop\rrun loop\rwrite 1\rread\r")
        self.assertIn("error", cycle.tx)
        self.assertIn("read\n1\n", cycle.tx)
        bad = Trial("tinyunix", send="write 1" + " " * 76 + "\rread\r")
        self.assertIn("error", bad.tx)
        self.assertEqual(bad.volts("pin")[-1], 0)

    def test_time(self):
        race = Trial("pinrace")
        slow, bit, fast = [int(s.split()[1]) for s in race.tx.splitlines()]
        self.assertTrue(slow > bit > fast >= 64)
        self.assertEqual(rises(race.volts("pin")), 96)
        clock = Trial("madclock")
        self.assertGreater(max(clock.amps("Coil")), .002)
        self.assertLess(min(clock.amps("Coil")), -.002)
        self.assertGreater(rises(clock.volts("north")), rises(Trial("madclock", Tempo=5).volts("north")))

    def test_map(self):
        normal = Trial("cartographer", Slip=0)
        slipped = Trial("cartographer")
        self.assertIn("steps 28 fixes 0 pose 1,1", normal.tx)
        self.assertIn("steps 29 fixes 1 pose 1,1", slipped.tx)
        self.assertEqual(normal.tx.splitlines()[-8:], slipped.tx.splitlines()[-8:])
        self.assertIn("#+...#.##.+#", slipped.tx)
        self.assertEqual(slipped.volts("tape")[-1], 5)
        self.assertTrue(any("$oled" in row for row in slipped.events))

    def test_balance(self):
        good = Trial("balance")
        self.assertIn("balanced", good.tx)
        self.assertLess(abs(int(good.tx.split("mdeg ")[-1])), 500)
        self.assertIn("fell", Trial("balance", Gain=.5).tx)
        weak = Trial("brownout")
        self.assertIn("4 caught\n6 dropped", weak.tx)
        self.assertEqual(weak.volts("fell")[-1], 5)
        strong = Trial("brownout", Battery=5)
        self.assertIn("12 caught", strong.tx)
        self.assertEqual(strong.volts("ok")[-1], 5)

    def test_pump(self):
        air = Trial("knudsen")
        self.assertIn("release", air.tx)
        self.assertIn("lift", air.tx)
        self.assertGreater(int(air.tx.split("peak Pa ")[1]), 8000)
        self.assertNotIn(5, Trial("knudsen", Load=5).volts("lift"))
        reverse = Trial("knudsen", Cold=5)
        self.assertEqual(reverse.volts("reverse")[-1], 5)
        self.assertNotIn("lift", reverse.tx)

    def test_training(self):
        learn = Trial("learn")
        self.assertIn("learned 10/10", learn.tx)
        errors = [int(s.split()[1]) for s in learn.tx.splitlines()[1:-1]]
        self.assertGreater(errors[0], 64)
        self.assertLess(errors[-1], 24)
        self.assertEqual(learn.volts("ready")[-1], 5)
        intact = Trial("digits")
        self.assertIn("correct 10", intact.tx)
        damaged = Trial("digits", Fault=5)
        self.assertIn("8 63 0", damaged.tx)
        self.assertNotIn("correct 10", damaged.tx)

    def test_wheels(self):
        for left, right, wheels, label in ((4, 1, (5, 0), "right"), (1, 4, (0, 5), "left"),
                                           (1, 1, (5, 5), "forward"), (4, 4, (0, 0), "stop")):
            t = Trial("lightbot", SightL=left, FrontL=left, SightR=right, FrontR=right)
            self.assertIn("patterns 16", t.tx)
            self.assertIn(label, t.tx)
            self.assertEqual((t.volts("west")[-1], t.volts("east")[-1]), wheels)


if __name__ == "__main__":
    unittest.main()
