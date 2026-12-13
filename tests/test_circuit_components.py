"""CS16–CS19. Compare loaded circuits against hand calculations and MCU responses."""

import json
from pathlib import Path
import tempfile
import unittest
from test_circuit import ELF, run


class Bench(unittest.TestCase):
    def trace(self, parts, *, devices=None, ms=1, elf=ELF, **kw):
        hz = kw.pop("hz", 16000000)
        clock = ["-f", hz] if hz else []
        doc = {"$circuit": "0.1", "vcc": 5, "components": parts, "devices": devices or {}, **kw}
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "probe.json"
            trace = Path(tmp) / "measurements.jsonl"
            path.write_text(json.dumps(doc), encoding="utf-8")
            run("--circuit-check", path, "--save", path)
            self.assertEqual(json.loads(path.read_bytes()), doc)
            run(
                elf,
                *clock,
                "--circuit",
                path,
                "--circuit-trace",
                trace,
                "--circuit-flow",
                "--warp",
                "--run-ms",
                ms,
            )
            head, *rows = map(json.loads, trace.read_bytes().splitlines())
            self.events = [r for r in rows if isinstance(r, dict)]
            self.signals = [
                dict(zip(head["nets"] + head["amps"], r[1:])) for r in rows if isinstance(r, list)
            ]
            return self.signals[-1]

    def test_junctions(self):
        for kind, drop, slope, reverse in (
            ("diode", 0.62, 8, False),
            ("schottky", 0.25, 0.35, False),
            ("diode", 0, 0, True),
            ("zener", 3.225, 15, True),
        ):
            r = self.trace(
                {
                    "R": dict(kind="resistor", a="VCC", b="node", value=1000),
                    "D": dict(
                        kind=kind, a="GND" if reverse else "node", b="node" if reverse else "GND"
                    ),
                }
            )
            amps = 0 if not drop else (5 - drop) / (1000 + slope)
            self.assertAlmostEqual(r["D"], -amps if reverse else amps, places=9)
            self.assertAlmostEqual(r["node"], 5 - 1000 * amps)

    def test_bipolar(self):
        for kind, sign, emitter, rail in (("npn", 1, "GND", "VCC"), ("pnp", -1, "VCC", "GND")):
            for rb in (1000, 200000):
                r = self.trace(
                    {
                        "Load": dict(kind="resistor", a=rail, b="collector", value=1000),
                        "Rb": dict(kind="resistor", a=rail, b="base", value=rb),
                        "Q": dict(kind=kind, a="collector", b=emitter, control="base"),
                    }
                )
                ib = sign * (5 - 0.65) / (rb + 100)
                self.assertAlmostEqual(r["Rb"], ib, places=9)
                self.assertAlmostEqual(r["Q"], sign * min(5 / 1010, 100 * abs(ib)), places=9)
                self.assertAlmostEqual(r["Load"], r["Q"], places=9)
            self.trace(
                {
                    "Clock": dict(kind="clock", a="in", value=1000),
                    "Rb": dict(kind="resistor", a="in", b="base", value=4700),
                    "R": dict(kind="resistor", a=rail, b="tap", value=1000),
                    "Q": dict(kind=kind, a="tap", b=emitter, control="base"),
                }
            )
            self.assertLess(min(s["tap"] for s in self.signals), 0.06)
            self.assertGreater(max(s["tap"] for s in self.signals), 4.94)
            for s in self.signals:
                self.assertAlmostEqual(s["Clock"], -s["Rb"], places=9)

    def test_mosfet(self):
        for kind, source, rail, ron in (
            ("nmos", "GND", "VCC", 0.035),
            ("pmos", "VCC", "GND", 0.041),
        ):
            for gate, on in ((source, False), (rail, True)):
                r = self.trace(
                    {
                        "R": dict(kind="resistor", a=rail, b="d", value=100),
                        "M": dict(kind=kind, a="d", b=source, control=gate),
                    }
                )
                self.assertAlmostEqual(abs(r["M"]), 5 / (100 + ron) if on else 0, places=8)
            r = self.trace(
                {
                    "R": dict(kind="resistor", a=source, b="d", value=100),
                    "M": dict(kind=kind, a="d", b=rail, control=rail),
                }
            )
            self.assertAlmostEqual(abs(r["M"]), 4.32 / 100.08, places=8)

    def test_thermistor(self):
        for temp in (-20, 25, 70):
            r = self.trace(
                {
                    "Probe": dict(kind="ntc", a="VCC", b="in", value=temp),
                    "R": dict(kind="resistor", a="in", b="GND", value=100000),
                }
            )
            if temp == 25:
                self.assertAlmostEqual(r["in"], 2.5, places=6)
            elif temp < 25:
                self.assertLess(r["in"], 0.5)
            else:
                self.assertGreater(r["in"], 4)

    def test_rgb(self):
        for kind in ("rgb", "rgbw"):
            for anode in (True, False):
                common, drive = ("VCC", "GND") if anode else ("GND", "VCC")
                extra = {"white": drive} if kind == "rgbw" else {}
                r = self.trace(
                    {
                        "Mix": dict(
                            kind=kind,
                            a=common,
                            red=drive,
                            green="blue",
                            blue="blue",
                            anode=anode,
                            **extra,
                        ),
                        "Enable": dict(kind="source", a="blue", value=0 if anode else 5),
                    }
                )
                self.assertAlmostEqual(
                    r["Mix"], (1 if anode else -1) * (3.2 + (6 if extra else 4)) / 230
                )
                self.assertAlmostEqual(r["Enable"], (1 if anode else -1) * 4 / 230)

    def test_companions(self):
        for name in ("bipolar", "prism", "hold"):
            doc = json.loads(Path(f"examples/circuits/{name}.circuit.json").read_bytes())
            self.trace(
                doc["components"],
                ms=doc["lesson"]["ms"],
                tickUs=doc["tickUs"],
                elf=ELF if name == "hold" else "examples/terrarium/terrarium.elf",
            )
            if name == "bipolar":
                # Both base paths conduct until firmware enables the driver.
                self.assertAlmostEqual(self.signals[0]["signal"], 2.5)
                for r in self.signals[3:]:
                    self.assertLess(min(abs(r["Q1"]), abs(r["Q2"])), 1e-8)
                    self.assertGreater(max(abs(r["Q1"]), abs(r["Q2"])), 0.01)
            elif name == "hold":
                self.assertGreater(max(r["kept"] for r in self.signals), 3.24)
                self.assertLess(max(r["kept"] for r in self.signals), 3.31)
                self.assertTrue(any(r["D1"] == 0 and r["Store"] < -0.001 for r in self.signals))
            else:
                self.assertTrue(any(r["moon"] and r["Prism"] < -0.039 for r in self.signals))
                for r in self.signals:
                    self.assertAlmostEqual(
                        r["Prism"], sum(r[k] for k in ("Red", "Blue", "Green", "PB1")), places=7
                    )

    def test_flyback(self):
        parts = json.loads(Path("examples/terrarium/terrarium.circuit.json").read_bytes())[
            "components"
        ]
        widths = []
        for temp in (5, 32):
            parts["Heat"]["value"] = temp
            self.trace(parts, ms=5, elf="examples/terrarium/terrarium.elf", tickUs=5)
            widths.append(sum(r["gate"] == 5 for r in self.signals))
            clamp = max(self.signals, key=lambda r: r["D1"])
            self.assertEqual(clamp["gate"], 0)
            self.assertGreater(clamp["drain"], 5.25)
            self.assertLess(clamp["drain"], 5.30)
            self.assertAlmostEqual(clamp["D1"], -clamp["Coil"], places=7)
            self.assertAlmostEqual(clamp["Q1"], 0)
        self.assertGreater(widths[1], widths[0] * 2)

    def test_addressable(self):
        doc = json.loads(Path("examples/pixels/pixels.circuit.json").read_bytes())
        parts = doc["components"]
        elf = "examples/pixels/pixels.elf"
        self.trace(parts, ms=2, elf=elf)
        self.assertEqual(
            [e["$pixel"][1:] for e in self.events[:6]],
            [
                ["First", 255, 24, 0, 0],
                ["Second", 0, 200, 120, 0],
                ["Lantern", 0, 0, 0, 255],
                ["First", 70, 0, 255, 0],
                ["Second", 255, 184, 0, 0],
                ["Lantern", 230, 0, 112, 24],
            ],
        )
        # Third pixel does not have a complete word. Swap R/G on a GRBW variant.
        parts["Second"]["value"] = 2
        parts["Lantern"]["order"] = "grbw"
        self.trace(parts, ms=2, elf=elf)
        self.assertNotIn("Second", [e["$pixel"][1] for e in self.events])
        self.assertIn(["Lantern", 0, 230, 112, 24], [e["$pixel"][1:] for e in self.events])
        self.trace(parts, ms=1, elf=elf, hz=8000000)
        self.assertFalse(self.events)

    def test_light_strip(self):
        doc = json.loads(Path("examples/marquee/marquee.circuit.json").read_bytes())
        parts = doc["components"]
        parts["Tail"] = dict(kind="sk6812-rgbw", a="data", value=143, order="grbw")
        parts["Window"] = dict(kind="sk6812-rgbw", a="data", count=4, value=141, order="grbw")
        elf = "examples/marquee/marquee.elf"
        def capture(edges):
            self.trace(parts, devices=doc["devices"], elf=elf, ms=72, tickUs=50, traceEdges=edges)
            return [r["$strip"] for r in self.events if "$strip" in r]
        updates = capture(False)
        sparse = len(self.signals)
        self.assertEqual(updates, capture(True))
        self.assertGreater(len(self.signals), sparse + 2 * 144 * 32 * 2)
        frames = [bytes.fromhex(v) for _, name, v in updates if name == "Express"]
        windows = [bytes.fromhex(v) for _, name, v in updates if name == "Window"]
        tail = [bytes(r["$pixel"][2:]) for r in self.events if "$pixel" in r]
        self.assertGreaterEqual(len(frames), 2)
        self.assertEqual(windows, [f[-12:] for f in frames])
        self.assertEqual(tail, [f[-4:] for f in frames])
        self.assertEqual(tail[0], b"\0\0\0\xff")
        palette = [bytes.fromhex(w) for w in doc["devices"]["Shield"]["text"].split()[:4]]
        expected = bytes(v * (i % 12 + 5) // 16 for i in range(144) for v in palette[i // 12 % 4])
        for frame in frames:
            self.assertEqual(frame,expected)
            expected=expected[-16:]+expected[:-16]
        # Swapping the two leading wire channels changes only red and green.
        parts["Express"]["order"] = "rgbw"
        doc["devices"]["Shield"]["text"] = "FF000000 00000000 00000000 00000000 0"
        self.assertEqual(bytes.fromhex(capture(False)[0][2])[44:48],b"\0\xff\0\0")

    def test_weather(self):
        def read_display(chip, temp, expected):
            avr = chip == "uno"
            name = "weather/weather" if avr else "rp2/pico_weather/pico_weather"
            doc = json.loads(Path("examples/" + name + ".circuit.json").read_bytes())
            doc["devices"]["Air"]["temperature"] = temp
            elf = (
                "examples/weather/weather.elf"
                if avr
                else f"examples/rp2/out/{chip}/pico_weather.elf"
            )
            self.trace(
                doc["components"],
                devices=doc["devices"],
                vcc=doc["vcc"],
                elf=elf,
                ms=80,
                hz=16000000 if avr else None,
            )
            tx = bytes(e["$tx"][1] for e in self.events if "$tx" in e)
            self.assertEqual(tx, expected)
            frame = bytearray(1024)
            for e in self.events:
                if "$oled" not in e:
                    continue
                cycle, name, addr, hexdata = e["$oled"]
                data = bytes.fromhex(hexdata)
                self.assertEqual(name, "Sky")
                self.assertTrue(cycle > 0 and 0 <= addr < addr + len(data) <= 1024)
                frame[addr : addr + len(data)] = data
            self.assertEqual(frame[6], 0xC0)  # first column of AIR at row 5
            self.assertEqual(frame[7 * 128 + 93], 1)
            self.assertGreater(sum(bool(x) for x in frame), 300)
            return frame

        cool = read_display("uno", -6.25, b"-6.3C\r\n")
        warm = read_display("uno", 23.5, b"23.5C\r\n")
        self.assertNotEqual(cool, warm)
        self.assertEqual(read_display("rp2040", 23.5, b"23.5C\r\n"), warm)
        self.assertEqual(read_display("rp2350", -6.25, b"-6.3C\r\n"), cool)

    def test_devices(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "bad.json"
            for bad in (
                dict(kind="tmp102", address=60),
                dict(kind="tmp102", address=72, temperature=126),
                dict(kind="ssd1306", address=61),
                dict(kind="ssd1306", address=59),
                dict(kind="i2c-memory", address=60),
            ):
                devices = {"O": dict(kind="ssd1306", port=0, address=60), "X": dict(bad, port=0)}
                path.write_text(
                    json.dumps({"$circuit": "0.1", "vcc": 5, "components": {}, "devices": devices})
                )
                run("--circuit-check", path, ok=False)

    def test_spi_card(self):
        for target in ("uno", "rp2040", "rp2350"):
            avr = target == "uno"
            name = "marquee/marquee" if avr else "rp2/pico_card/pico_card"
            doc = json.loads(Path(f"examples/{name}.circuit.json").read_bytes())
            elf = "examples/marquee/marquee.elf" if avr else f"examples/rp2/out/{target}/pico_card.elf"
            dev = next(iter(doc["devices"].values()))
            dev["text"] = "☀ 8"
            for mode in ("normal", "readOnly", "missing", "wrong pin"):
                device = dict(dev, readOnly=mode == "readOnly", inserted=mode != "missing")
                if mode == "wrong pin":
                    device["cs"] = "C3" if avr else "GP17"
                self.trace(doc["components"], devices={"Slot": device}, vcc=doc["vcc"], elf=elf,
                           ms=80, tickUs=25, hz=16000000 if avr else None)
                tx = bytes(e["$tx"][1] for e in self.events if "$tx" in e)
                blocks = [e["$sd"] for e in self.events if "$sd" in e]
                if mode in ("missing", "wrong pin"):
                    self.assertFalse(blocks)
                    self.assertIn(b"SD unavailable",tx)
                    continue
                self.assertIn("☀ 8".encode(),tx)
                self.assertEqual([r[3] for r in blocks[:4]], [0,2048,18464,18472])
                self.assertTrue(all(r[1]=="Slot" and len(bytes.fromhex(r[4]))==512 for r in blocks))
                self.assertEqual(bytes.fromhex(blocks[1][4])[82:90], b"FAT32   ")
                if mode == "readOnly":
                    self.assertTrue(all(r[2]=="read" for r in blocks))
                    self.assertIn(b"write rejected",tx)
                    continue
                self.assertEqual(blocks[4][2:], ["write",18472,blocks[5][4]])
                self.assertTrue(bytes.fromhex(blocks[4][4]).startswith("☀ 9".encode()))
                self.assertIn(b"SD verified 9",tx)
                if not avr:
                    self.assertIn("☀ 9".encode(),tx)
                    self.assertIn(b"SD verified 0",tx)
                    self.assertEqual(len(blocks),12)

    def test_card_validation(self):
        card = {"kind": "sd-spi","port":0,"cs":"D4"}
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/"bad.json"
            for devices in ({"S":dict(card,cs=None)}, {"S":dict(card,inserted=1)},
                            {"S":dict(card,text="x"*129)}, {"S":dict(card,address=66)},
                            {"S":card,"L":{"kind":"spi-loopback","port":0}}):
                path.write_text(json.dumps({"$circuit":"0.1","vcc":5,"components":{},"devices":devices}))
                run("--circuit-check",path,ok=False)

    def test_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "bad.json"
            for bad in (
                dict(kind="sk6812-rgbw", a="wire", count=0),
                dict(kind="sk6812-rgbw", a="wire", timing="unknown"),
                dict(kind="ws2812b", a="wire", count=289),
                dict(kind="ws2812b", a="wire", count=1.5),
                dict(kind="led", a="wire", count=1),
                dict(kind="npn", a="out", b="GND"),
                dict(kind="rgb", a="GND", red="VCC"),
                dict(kind="ntc", a="VCC", b="GND", value=-273),
                dict(kind="led", a="GND", red="VCC"),
                dict(kind="diode", a="A", b="B", control="gate"),
                dict(kind="pnp", a="A", b="B", control="x", value=0),
            ):
                path.write_text(json.dumps({"$circuit": "0.1", "vcc": 5, "components": {"X": bad}}))
                run("--circuit-check", path, ok=False)


if __name__ == "__main__":
    unittest.main()
