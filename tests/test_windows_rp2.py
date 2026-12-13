"""Run against the Windows binary, either on Windows or with --wine on Linux."""
import argparse
from contextlib import contextmanager
from pathlib import Path
import re
import socket
import subprocess
import tempfile
import time
from test_pwm import check_pwm
from test_sleep import check_sleep


def check(condition, message):
    if not condition:
        raise RuntimeError(message)
    print("PASS", message)


def trace(log, pin):
    return b"".join(re.findall(rb"\[PIN\] " + pin + rb"=([01]) at ", log))


@contextmanager
def listener(command, image, path):
    """Keep the UART waiting until the test connects to the advertised port."""
    with path.open("wb") as stream:
        proc = subprocess.Popen(command + [str(image), "--wait-tcp", "--run-ms", "15000"],
                                stdout=stream, stderr=subprocess.STDOUT)
        try:
            deadline = time.monotonic() + 30
            while time.monotonic() < deadline and proc.poll() is None:
                match = re.search(rb"listening on TCP 127\.0\.0\.1:(\d+)", path.read_bytes())
                if match:
                    yield ("127.0.0.1", int(match[1]))
                    return
                time.sleep(0.05)
            raise RuntimeError(path.read_text(errors="replace"))
        finally:
            if proc.poll() is None:
                proc.terminate()
                proc.wait(timeout=10)


def echo(address, line):
    with socket.create_connection(address, timeout=10) as client:
        client.sendall(line + b"\r")
        reply = b""
        while b"> " + line.upper() + b"\r\n" not in reply:
            chunk = client.recv(256)
            if not chunk:
                raise RuntimeError(f"TCP connection closed during echo: {reply!r}")
            reply += chunk
        return reply


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wine", action="store_true")
    parser.add_argument("--exe", default="bin/protosim.exe")
    parser.add_argument("--images", type=Path, default=Path("examples/rp2/out"))
    args = parser.parse_args()
    command = (["wine"] if args.wine else []) + [args.exe]
    pico = args.images / "rp2040"
    pico2 = args.images / "rp2350"

    # Use relative paths so both the native executable and Wine can read them.
    with tempfile.TemporaryDirectory(dir=".") as scratch:
        tmp = Path(scratch)
        data = tmp / "input.bin"
        data.write_bytes(b"discard\0here\rfile replay\r")
        output = tmp / "output.bin"

        def run(image, *options, status=0):
            # A persistent Wine service may inherit a pipe and keep it open
            # after Protosim exits. Wait only for this process.
            with tempfile.TemporaryFile(dir=tmp) as stream:
                proc = subprocess.run(command + [str(image), "--warp", "--uart0-out", str(output),
                                                 *map(str, options)], timeout=45,
                                      stdout=stream, stderr=subprocess.STDOUT)
                stream.seek(0)
                log = stream.read()
            if proc.returncode != status:
                raise RuntimeError(log.decode(errors="replace"))
            return log, output.read_bytes()

        for chip in (pico, pico2):
            marker = "> FILE REPLAY"
            log, uart = run(chip / "uart_echo.elf", "--uart0-in-file", data, "--uart0-baud",
                            115200, "--exit-on-uart", marker, "--run-ms", 100)
            check(marker.encode() in uart and chip.name.upper().encode() in log,
                  chip.name + " auto-detection and binary UART replay")
            payload = "abcdefghijklmnop"
            log, uart = run(chip / "uart_tx_irq.elf", "--uart0-in", payload,
                            "--uart0-baud", 9600, "--run-ms", 125)
            check(uart == b"0123456789abcdef" * 2 + payload.encode() * 3 + b"ok" and
                  re.search(rb"\[SLEEP\] asleep 9[0-9]\.", log),
                  chip.name + " UART0 RX with a full TX FIFO, timed refills and sleep between IRQs")
            extra = ("--pin-pull", "GP39:1", "--pin-log", "GP47", "--pin-log", "GP7") if chip == pico2 else ()
            log, uart = run(chip / "gpio_probe.elf", "--pin-log", "GP15", "--pin-log", "GP25",
                            *extra, "--run-ms", 12)
            check(uart == b"gpio ok\r\n" and trace(log, b"GP15") == b"101010" and
                  trace(log, b"GP47") == (b"10" if chip == pico2 else b"") and
                  not trace(log, b"GP7") and not trace(log, b"GP25"),
                  chip.name + " SIO readback, direction, edge masks and bank isolation")
            check_sleep(command, chip, tmp)
            print("PASS", chip.name, "alarm wake order, per-core SysTick, sleep traces and warp step budget")
            check_pwm(command, chip, tmp)
            print("PASS", chip.name, "PWM edges, duty, wrap IRQs, pin selection, reset and warp parity")
            log, _ = run(chip / "blink_sleep.elf", "--pin-log", "GP25", "--pin-duty", "GP25:100",
                         "--run-ms", 125)
            check(trace(log, b"GP25") == b"10" and b"[PIN] GP25=0 at 101.9" in log and
                  b"[DUTY] GP25 98.1% at 100.000 ms" in log and b"[SLEEP] asleep 98." in log,
                  chip.name + " GP25 turns off after the 100 ms alarm")
            log, uart = run(chip / "multicore.elf", "--pin-log", "GP15", "--run-ms", 50)
            check(trace(log, b"GP15") == b"10101" and b"5 squared on core 1: 25" in uart,
                  chip.name + " multicore FIFO and GPIO")
            _, uart = run(chip / "inputs.elf", "--pin-wave", "GP2:10", "--adc", "0:1650",
                          "--adc", "0:3000@250", "--adc", "temp:706", "--run-ms", 450)
            check(b"200 ms: 20 edges, adc0 1650 mV, temp 705 mV" in uart and
                  b"300 ms: 30 edges, adc0 2999 mV, temp 705 mV" in uart,
                  chip.name + " ADC and edge interrupts")
        _, uart = run(pico2 / "thumb_return.elf", "--exit-on-uart", "thumb return 42", "--run-ms", 100)
        check(b"thumb return 42" in uart, "RP2350 Thumb return")
        _, uart = run(pico2 / "paired_store.elf", "--exit-on-uart", "paired stores ok", "--run-ms", 100)
        check(b"paired stores ok" in uart, "RP2350 paired transfers, IT conditions and writeback")
        _, uart = run(pico2 / "halfword_multiply.elf", "--run-ms", 10)
        check(uart == b"halfword multiply ok\r\n",
              "RP2350 signed halfword products, overlapping registers and IT conditions")
        _, uart = run(pico2 / "layout_ops.elf", "--run-ms", 10)
        check(uart == b"layout operations ok\r\n",
              "RP2350 sibling walk, REV16.W, register shifts and flags")
        log, uart = run(pico2 / "sdk_startup.elf", "--run-ms", 25)
        check(log.count(b"[RST]") == 1 and
              uart == b"UART 115200 baud test\r\n" * 2 + b"sdk startup ok\r\n",
              "RP2350 SDK clocks, UART timing, RAM vectors and alarm delivery across a watchdog reset")
        _, uart = run(pico2 / "high_irq.elf", "--run-ms", 25)
        check(uart == (b"0123456789abcdef0123456789abcdefABCDEFGHIJKLMNOPQRSTUVWXYZ012345"
                       b"abcdefghijklmnopqrstuvwxyz6789\r\nhigh IRQ ok\r\n"),
              "RP2350 high IRQ masking, nesting, priority, return and 96-byte UART burst")
        for skew in ("1:1", "1:13", "13:1"):
            _, uart = run(pico2 / "exclusive_byte.elf", "--core-skew", skew, "--run-ms", 10)
            check(uart == b"exclusive byte ok\r\n",
                  f"RP2350 byte reservations, competing stores and core reset ({skew})")
        _, uart = run(pico / "watchdog.elf", "--run-ms", 1000)
        check(b"watchdog: that is enough" in uart, "watchdog reboots")
        log, _ = run(pico / "uart_echo.elf", "--exit-on-uart", "unreachable", "--run-ms", 20, status=1)
        check(b"condition not met" in log, "failed UART assertion")

        # Both processes bind before either firmware starts. A reconnect
        # must preserve the running firmware, without a second greeting.
        with listener(command, pico / "uart_echo.elf", tmp / "pico.log") as first, \
             listener(command, pico2 / "uart_echo.elf", tmp / "pico2.log") as second:
            check(first != second and b"uart_echo: ready" in echo(second, b"hello pico2"),
                  "separate RP2350 loopback listener")
            check(b"uart_echo: ready" in echo(first, b"hello pico"), "interactive TCP UART")
            check(b"uart_echo: ready" not in echo(first, b"again"), "reconnect to running RP2040")


if __name__ == "__main__":
    main()
