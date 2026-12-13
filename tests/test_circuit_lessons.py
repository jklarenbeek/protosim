"""CS15. Verify recorded experiments and exercise the real half-duplex shell."""
import argparse
import json
import subprocess
from pathlib import Path
import tempfile

from test_circuit import BIN, run


def request_keys(elf, doc, keys, *args):
    # Exercise the live pipe independently of any saved lesson input. The first
    # few batches let the firmware finish its startup prompt on a shared line.
    commands = [doc] + [{}] * 4 + [{"rx": list(keys)}] + [{}] * 256
    proc = subprocess.run([BIN, elf, *args, "--warp", "--circuit", "-", "--circuit-trace",
                           "-", "--circuit-flow", "--circuit-console", "--uart0-baud",
                           str(doc["lesson"]["baud"])], capture_output=True, timeout=30,
                          input=b"".join((json.dumps(c) + "\n").encode() for c in commands))
    assert proc.returncode == 0, proc.stderr[-250:]
    messages = [json.loads(line[1:]) for line in proc.stdout.splitlines() if line.startswith(b'@')]
    return bytes(m["$tx"][1] for m in messages if "$tx" in m)


def interactive():
    tiny = ["-m", "attiny85", "-f", "8000000", "--soft-uart", "B0,B1,9600"]
    base = Path("build/circuit")
    shell = json.loads((base / "shell.json").read_bytes())
    # This is deliberately different from the recorded 'mods' command.
    reply = request_keys(base / "shell.elf", shell, b"ps\r", *tiny, "--run-ms", "350")
    assert b"shell    R 2" in reply, reply
    doc = json.loads(Path("examples/rp2/uart_echo/uart_echo.circuit.json").read_bytes())
    for board in ("rp2040", "rp2350"):
        reply = request_keys(Path("examples/rp2/out") / board / "uart_echo.elf",
                             doc, b"reef\r", "--run-ms", "45")
        assert b"> REEF" in reply, (board, reply)
    print("PASS live keys on ATtiny85 software UART and both Pico UARTs")
    reg = json.loads((base / "regulator.json").read_bytes())
    with tempfile.TemporaryDirectory() as tmp:
        for i, (volts, duty) in enumerate(((1, 0), (2.5, .6), (4.5, 1))):
            reg["components"]["Heat"]["value"] = volts
            path = Path(tmp) / "probe.json"
            trace = Path(tmp) / f"{i}.jsonl"
            path.write_text(json.dumps(reg), encoding="utf-8")
            run(base / "regulator.elf", *tiny, "--warp", "--run-ms", 96,
                "--circuit", path, "--circuit-trace", trace)
            header, *points = map(json.loads, trace.read_bytes().splitlines())
            fan = 1 + header["nets"].index("fan")
            mean = sum(row[fan] for row in points[-2000:]) / (2000 * reg["vcc"])
            assert abs(mean - duty) < .025, (volts, mean)
            print(f"PASS ADC3 {volts} V, sampled PB4 duty {100*mean:.2f}%")


def recordings(directory, sketches):
    # The UART text is a firmware verdict, independent of the solver. These
    # checks catch a plausible looking trace that stopped at a startup banner.
    markers = ({
        "01": "PT_WAITING", "02": "PT_WAITING", "03": "wait while",
        "04": "finally done", "05": "finally done", "06": "PT_CATCHANY",
        "07": "value:", "08": "yielded value", "09": "Item 31 consumed",
        "10": "Timer2 expired", "11": "ABCDEFG", "12": "é", "13": "echo 'A'",
        "14": "PASS", "20": "Command: hello", "21": "mcurses ready",
        "22-process": "HELLO AVR", "22-tui": "<DONE>", "23": "U+00E9",
        "24": 'SUBMIT "echo hello"', "25": "<DONE>", "26": "fail=0",
        "27": "PASS regex", "28": "PASS backtrack", "29": "PASS",
        "31": "ROBOT 42", "32": "5.0V", "33": ".....", "34": "10", "35": "5.0V",
        "37": "24°C", "38": "SPI ✓", "39-": "124+", "39a": "200",
        "40": "ticker > blink", "41": "2 vcc -", "42": "1 (free)", "43": "vcc > keeper",
        "45": "S21°C\r\nL21°C", "46": "ms 1..65535", "47": "PASS", "48": "PASS",
        "49": "PASS", "50": b"\0\0\1\xfeZ", "52": b"\0\0\1\xff[",
        "60": "ticker   W 3", "61": "PASS",
    } if sketches else {
        **{f"beam-{name}": "High impedance probes" for name in
           ("beam", "beamant", "head", "pet", "photopopper", "pummer", "solarroller", "walker")},
        "touche": "peak Hz ", "proximity": "clear ", "foil": "pads AEHL",
        "tinyunix": "run go\r\n1\r\n65", "pinrace": "unrolled ", "madclock": "tick 10",
        "cartographer": "steps 29 fixes 1 pose 1,1", "balance": "balanced mdeg",
        "brownout": "fell mdeg", "knudsen": "release at Pa",
        "learn": "learned 10/10", "digits": "correct 10", "lightbot": "3 right",
        "marquee": "SD verified 1", "rp2-pico_card": "SD verified 2",
        "weather": "23.5C", "rp2-pico_weather": "-6.3C",
        "circuits-bus": "USI", "demo": "666", "reset_cause": "power-on",
        "uart_echo": "Ready\r\nHi!", "uart_interrupt": "Echo: T",
        "rp2-blink_sleep": "blink 2", "rp2-bus_probe": "USI", "rp2-exclusive_byte": "byte ok",
        "rp2-gpio_probe": "gpio ok", "rp2-halfword": "multiply ok", "rp2-high_irq": "IRQ ok",
        "rp2-inputs": "5 edges, adc0 1650 mV", "rp2-layout_ops": "operations ok",
        "rp2-multicore": "multicore: done", "rp2-paired_store": "stores ok",
        "rp2-pwm_control": "control ok", "rp2-pwm_probe": "wraps 5", "rp2-sdk_startup": "startup ok",
        "rp2-sleep_timers": "alarms 12", "rp2-thumb_return": "return 42", "rp2-uart_echo": "> PICO",
        "rp2-uart_tx_irq": "ABCDEFGHIJKLMNOP" * 3 + "ok", "rp2-watchdog": "that is enough"
    })
    levels = ({
        "30": ("heart",), "36": ("key", "drum"), "44": ("pulse",),
        "51": ("beat", "alive"), "53": ("fan",), "54": ("east", "west"),
        "35": ("porch",), "40": ("blink",), "60": ("beat",)
    } if sketches else {
        "circuits-feedback": ("drive",), "deep_callstack": ("eight", "two"),
        "struct_watch": ("alive", "trail"), "pixels": ("data","rgbw"), "terrarium": ("gate",), "rp2-pwm_probe": ("moona", "moonb"),
        "rp2-multicore": ("dancer",)
    })
    paths = list(directory.glob("*.bin"))
    for name in markers.keys() | levels.keys():
        prefix = f"*-{name}*" if sketches else f"{name}*"
        # Match the sketch number at the start of the folder name.
        hits = [p for p in paths if p.match(prefix)]
        if name.startswith("beam-"):
            hits = [p for p in hits if p.stem == name]
        assert len(hits) == 1, (name, hits)
        path, = hits
        if name in markers:
            msg = markers[name]
            if isinstance(msg, str):
                msg = msg.encode()
            data = path.read_bytes()
            assert msg in data and b"FAIL" not in data, (name, data[-120:])
        if name in levels:
            header, *rows = map(json.loads, path.with_suffix(".jsonl").read_bytes().splitlines())
            rows = [r for r in rows if isinstance(r, list)]
            for net in levels[name]:
                idx = header["nets"].index(net) + 1
                assert {0, rows[0][2]} <= {r[idx] for r in rows}, (name, net)
            if name == "54":
                assert not any(r[1 + header["nets"].index("error")] for r in rows)
    print(f"PASS {len(markers.keys() | levels.keys())} example outcomes")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sketches", type=Path, help="directory recorded with --protoduino")
    parser.add_argument("--examples", type=Path, help="directory recorded from Protosim examples")
    parser.add_argument("--interactive", action="store_true", help="use prepared firmware fixtures")
    opt = parser.parse_args()
    if not (opt.sketches or opt.examples or opt.interactive):
        parser.error("select examples, sketches or interactive tests")
    if opt.examples:
        recordings(opt.examples, False)
    if opt.sketches:
        recordings(opt.sketches, True)
    if opt.interactive:
        interactive()
