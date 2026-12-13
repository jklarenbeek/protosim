"""CS23–29. Test the physics and the MCU decisions, including counterexamples."""
import json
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
    return sum(a < level <= b for a, b in zip(values, values[1:]))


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


if __name__ == "__main__":
    unittest.main()
