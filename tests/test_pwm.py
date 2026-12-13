"""Use the same PWM trace checks for native and Wine runs."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def check_pwm(command, chip, tmp):
    def replay(name, *pins):
        image = chip / (name + ".elf")
        uart = tmp / "pwm.uart"
        args = [str(image), "--run-ms", "12", "--uart0-out", str(uart), *pins]
        results = []
        for mode in ([], ["--warp"]):
            with tempfile.TemporaryFile(dir=tmp) as stream:
                proc = subprocess.run(command + args + mode, stdout=stream, stderr=subprocess.STDOUT,
                                      timeout=45)
                stream.seek(0)
                log = stream.read().decode(errors="replace").splitlines()
            if proc.returncode or not any("[DBG] stopped at 12.000 ms" in line for line in log):
                raise RuntimeError(f"{image} {mode} did not finish\n" + "\n".join(log[-12:]))
            results.append((uart.read_bytes(), [s for s in log if s.startswith(("[PIN]", "[DUTY]", "[SLEEP]", "[RST]"))]))
        if results[0] != results[1]:
            raise RuntimeError(f"{image} differs under --warp\n{results}")
        return results[0]

    def edges(pin):
        # Integer microseconds, including leading zeroes in the fractional part.
        return [(int(value), int(ms) * 1000 + int(us))
                for value, ms, us in re.findall(rf"\[PIN\] GP{pin}=([01]) at (\d+)\.(\d{{3}}) ms", text)]

    uart, lines = replay("pwm_probe", "--pin-log", "GP10", "--pin-log", "GP11",
                         "--pin-duty", "GP10:2", "--pin-duty", "GP11:2")
    text = "\n".join(lines)
    sleep = re.search(r"\[SLEEP\] asleep ([\d.]+)%", text)
    if (uart != b"wraps 5 count 250\r\n" or "function 4" in text or not edges(10) or
            not sleep or float(sleep[1]) < 50):
        raise RuntimeError(f"{chip} PWM counter, wrap IRQ or sleep\n{uart!r}\n{text}")
    start = edges(10)[0][1]
    for pin, high in ((10, 250), (11, 750)):
        expected = [(level, start + k * 1000 + delay)
                    for k in range(12) for level, delay in ((1, 0), (0, high))]
        duty = [f"[DUTY] GP{pin} {high // 10}.0% at {t}.000 ms" for t in range(2, 13, 2)]
        if edges(pin) != expected or [s for s in lines if s.startswith(f"[DUTY] GP{pin} ")] != duty:
            raise RuntimeError(f"{chip} GP{pin} PWM waveform\n{text}")

    high_bank = chip.name == "rp2350"
    extra = ("--pin-log", "GP39", "--pin-log", "GP47", "--pin-log", "GP7") if high_bank else ()
    uart, lines = replay("pwm_control", "--pin-log", "GP10", "--pin-log", "GP11", "--pin-log", "GP26",
                         "--pin-log", "GP12", "--pin-duty", "GP12:1", *extra)
    text = "\n".join(lines)
    a, b = edges(10), edges(11)
    if (uart != b"pwm control ok\r\n" or len(a) != 6 or a != edges(26) or len(b) != 4 or
            a[1][1] - a[0][1] != 750 or a[3][1] - a[2][1] != 150 or
            b[1][1] - b[0][1] != 250 or b[3][1] - b[2][1] < 1200 or
            a[-1][0] != 0 or a[-1][1] - a[-2][1] >= 150):
        raise RuntimeError(f"{chip} PWM update, freeze, pin mux or reset\n{uart!r}\n{text}")
    if high_bank and (edges(39) != edges(47) or len(edges(47)) != 6 or edges(7)):
        raise RuntimeError(f"{chip} PWM high bank\n{text}")
    resets = re.findall(r"\[RST\] watchdog reset at (\d+\.\d+) ms", text)
    duty = [s for s in lines if s.startswith("[DUTY] GP12 ")]
    if (len(resets) != 1 or [v for v, _ in edges(12)] != [1, 0, 1, 0] or
            f"[PIN] GP12=0 at {resets[0]} ms" not in lines or len(duty) != 12 or
            any(not line.endswith(f" at {i}.000 ms") for i, line in enumerate(duty, 1)) or
            abs(sum(float(s.split()[2][:-1]) for s in duty) - 50) > 0.2 or
            any(" 0.0% " not in s for s in duty[-2:])):
        raise RuntimeError(f"{chip} watchdog reset did not end PWM\n{text}")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        check_pwm([sys.argv[1]], Path(sys.argv[2]), Path(work))
