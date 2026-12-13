"""Compare ordinary RP2 stepping and bounded sleep jumps on either host."""
from pathlib import Path
import re
import subprocess
import sys
import tempfile


def check_sleep(command, chip, tmp):
    def replay(name, ms, *options):
        image = chip / (name + ".elf")
        uart = tmp / "sleep.uart"
        args = [str(image), "--run-ms", str(ms), "--uart0-out", str(uart), *options]
        results = []
        # A cycle-by-cycle run cannot finish the 1:1 control in this budget.
        for mode in ([], ["--warp", "--max-steps", "850000"]):
            with tempfile.TemporaryFile(dir=tmp) as stream:
                proc = subprocess.run(command + args + mode, stdout=stream, stderr=subprocess.STDOUT,
                                      timeout=45)
                stream.seek(0)
                lines = stream.read().decode(errors="replace").splitlines()
            trace = [s for s in lines if s.startswith(("[SLEEP]", "[PIN]", "[DUTY]", "[RST]"))]
            if (proc.returncode or f"[DBG] stopped at {ms}.000 ms" not in lines or
                    not any(s.startswith("[SLEEP]") for s in trace)):
                raise RuntimeError(f"{args} {mode} did not finish in budget\n" + "\n".join(lines[-10:]))
            results.append((uart.read_bytes(), trace))
        if results[0] != results[1]:
            raise RuntimeError(f"{args} warp mismatch\n{results}")
        return results[0]

    pico2 = chip.name == "rp2350"
    for a, b in ((1, 1), (1, 13), (13, 1), (3, 7)):
        mhz = 133 if a == 3 else (150 if pico2 else 125)
        ratio = f"{a}:{b}"
        uart, _ = replay("sleep_timers", 12, "--core-skew", ratio, "-f", str(mhz * 1000000))
        prefix = rb"alarms 12 37[0-5] 90[0-5]\r\n" if pico2 else b""
        ticks = re.fullmatch(prefix + rb"ticks (\d+) (\d+)\r\n", uart)
        # Allow for setup and interrupt entry. During dual WFI each round
        # advances shared time by a cycles and core 1's SysTick by b.
        if (not ticks or abs(int(ticks[1]) - 24000 / mhz) > 3 or
                abs(int(ticks[2]) - 19000 * a / (mhz * b)) > 3):
            raise RuntimeError(f"{chip} timer wake order or SysTick timing at {ratio}: {uart!r}")

    _, lines = replay("blink_sleep", 125, "--pin-log", "GP25", "--pin-duty", "GP25:100")
    if not any(s.startswith("[PIN] GP25=0 at 101.") for s in lines):
        raise RuntimeError(f"{chip} missing wake after the 100 ms alarm: {lines}")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as work:
        check_sleep([sys.argv[1]], Path(sys.argv[2]), Path(work))
