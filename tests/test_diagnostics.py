#!/usr/bin/env python3
"""Exercise the CLI, optionally the same images under Wine and the MCP stdio server."""
import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import re
import shutil
import signal
import socket
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]


def build(tmp, name, source):
    subprocess.run(["avr-gcc", "-Os", "-mmcu=atmega328p", "-x", "c", "-", "-o", tmp / name],
                   input=source.encode(), check=True)


def run(cmd, tmp, *args, status=0):
    # Wine background services can inherit a pipe and delay EOF.
    with tempfile.TemporaryFile(dir=tmp) as log:
        proc = subprocess.run([*cmd, *args], cwd=tmp, stdout=log, stderr=subprocess.STDOUT, timeout=40)
        log.seek(0)
        text = log.read().decode(errors="replace")
    assert proc.returncode == status, (cmd, args, proc.returncode, text[-800:])
    return text


def result(log, reason, status=0, assertion="not_requested"):
    rows = [line for line in log.splitlines() if line.startswith("[RESULT] ")]
    assert len(rows) == 1, log[-800:]
    r = json.loads(rows[0][9:])
    assert (r["reason"], r["exit_code"], r["assertion"]) == (reason, status, assertion), r
    return r


@contextmanager
def running(cmd, tmp, name, *args):
    log = tmp / (name + ".log")
    with log.open("wb") as stream:
        proc = subprocess.Popen([*cmd, "loop.elf", "--uart0-out", name + ".bin", *args],
                                cwd=tmp, stdout=stream, stderr=subprocess.STDOUT)
        try:
            until = time.monotonic() + 30
            while proc.poll() is None and time.monotonic() < until:
                if b"[UART] Headless" in log.read_bytes():
                    yield proc, log
                    return
                time.sleep(0.02)
            raise AssertionError(log.read_text(errors="replace"))
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    proc.kill()
                    proc.wait()
                    raise


def debugger(cmd, tmp):
    with socket.socket() as busy:
        busy.bind(("127.0.0.1", 0))
        busy.listen()
        port = str(busy.getsockname()[1])
        log = run(cmd, tmp, "loop.elf", "--gdb-port", port, "--max-steps", "1",
                  "--uart0-out", "never.bin", status=1)
        result(log, "startup_error", 1, "not_run")
        assert "Cannot start GDB" in log and "listening" not in log and not (tmp / "never.bin").exists(), log
    with running(cmd, tmp, "first", "-d", "--gdb-port", "0") as first, \
            running(cmd, tmp, "second", "--gdb-port", "0") as second:
        ports = []
        for proc, log in (first, second):
            text = log.read_text(errors="replace")
            match = re.search(r"GDB server listening on port (\d+) \(127\.0\.0\.1:\1\)", text)
            assert match and proc.poll() is None, text
            port = int(match[1])
            with socket.create_connection(("127.0.0.1", port), timeout=5):
                ports.append(port)
        assert ports[0] != ports[1]
    print("PASS busy port and two simultaneous loopback debuggers")
    if len(cmd) == 1 and os.name == "posix":
        # A stopped CPU waits in select even when no debugger has connected.
        with running(cmd, tmp, "idle", "--gdb-port", "0") as (proc, log):
            proc.terminate()
            assert proc.wait(timeout=5) == 0
            result(log.read_text(), "sigterm")
        print("PASS SIGTERM while waiting for a debugger")


def cli(cmd, tmp, images):
    for flag in ("-h", "--help"):
        log = run(cmd, tmp, flag, "missing.elf")
        assert "Usage:" in log and "--version" in log and "[RESULT]" not in log
    version = run(cmd, tmp, "--version")
    assert version.startswith("protosim ") and "revision " in version and "simavr " in version
    assert "bramble " in version and "[RESULT]" not in version
    print(version.strip())
    for args in (["missing.elf"], ["loop.elf", "--unknown"], ["loop.elf", "--target"],
                 ["loop.elf", "--target", "missing"], ["loop.elf", "--gdb-port", "65536"],
                 ["loop.elf", "--max-steps", "1x"], ["loop.elf", "--run-ms", "nan"],
                 ["loop.elf", "--run-ms", "-1"], ["loop.elf", "--max-steps"],
                 ["loop.elf", "--max-steps", "0"], ["loop.elf", "-f", "0"],
                 ["loop.elf", "--target", "avr", "--target", "avr"],
                 ["loop.elf", "--exit-on-uart", ""], ["loop.elf", "--gdb-port"],
                 ["loop.elf", "--uart0-in-file", "missing.bin"]):
        result(run(cmd, tmp, *args, status=1), "startup_error", 1, "not_run")

    def check(image, reason, *flags, status=0, assertion="not_requested"):
        log = run(cmd, tmp, image, "--warp", "--uart0-out", "out.bin", *flags, status=status)
        return result(log, reason, status, assertion)

    check("done.elf", "cpu_done", "--max-steps", "200")
    check("crash.elf", "cpu_crashed", "--max-steps", "200", status=1)
    check("crash.elf", "cpu_crashed", "--exit-on-uart", "no", "--max-steps", "200",
          status=1, assertion="failed")
    check("loop.elf", "run_ms", "--run-ms", "0.001")
    bounded = check("loop.elf", "max_steps", "--max-steps", "8", "--uart0-in", "--target")
    assert bounded["steps"] == 8 and bounded["cycles"] > 0 and bounded["backend"] == "simavr"
    check("space name.elf", "uart_match", "--exit-on-uart", "first line", "--max-steps", "50000",
          assertion="passed")
    assert (tmp / "out.bin").read_bytes() == b"first line"
    check("loop.elf", "max_steps", "--max-steps", "80", "--exit-on-uart", "absent",
          "--profile", "--profile-out", "failed.txt", status=1, assertion="failed")
    assert (tmp / "failed.txt").stat().st_size
    check("loop.elf", "run_ms", "--run-ms", "1", "--exit-on-uart", "no",
          status=1, assertion="failed")
    assert check("loop.elf", "max_steps", "--max-steps", "8", "--profile", "--profile-out",
                 "absent/report", status=1)["report_error"]

    if images and "bramble disabled" not in version:
        for chip in ("rp2040", "rp2350"):
            name = chip + ".elf"
            shutil.copyfile(images / chip / "uart_echo.elf", tmp / name)
            assert check(name, "max_steps", "--max-steps", "64")["backend"] == "bramble"
            check(name, "startup_error", "--profile", status=1, assertion="not_run")
    if len(cmd) == 1 and os.name == "posix":
        assert check("loop.elf", "uart_error", "--run-ms", "4", "--uart0-in-file", ".", status=1)["uart_error"]
        if Path("/dev/full").exists():
            assert check("loop.elf", "max_steps", "--max-steps", "8", "--profile", "--profile-out",
                         "/dev/full", status=1)["report_error"]
            assert check("space name.elf", "uart_match", "--uart0-out", "/dev/full",
                         "--exit-on-uart", "first line", "--max-steps", "50000",
                         status=1, assertion="passed")["uart_error"]
        for sig, why, status in ((signal.SIGTERM, "sigterm", 0), (signal.SIGINT, "sigint", 1)):
            with running(cmd, tmp, why, "--profile", "--profile-out", why + ".txt") as (proc, log):
                proc.send_signal(sig)
                assert proc.wait(timeout=5) == status
                result(log.read_text(), why, status)
                assert (tmp / (why + ".txt")).stat().st_size
    print("PASS metadata, startup failures, CPU stops, budgets, assertions and reports")
    debugger(cmd, tmp)


def mcp(server, simulator, tmp):
    # Real newline-delimited MCP stdio requests. Check both the protocol flag
    # and the CLI result so that a failed assertion cannot be reported as a pass.
    def call(name, steps, *flags, executable=simulator):
        args = dict(elf_path=str(tmp / name), max_steps=steps, flags=flags)
        request = dict(jsonrpc="2.0", id=1, method="tools/call",
                       params=dict(name="run_simulation", arguments=args))
        proc = subprocess.run(["node", server], cwd=tmp, env=dict(os.environ, PROTOSIM=str(executable)),
                              input=json.dumps(request) + "\n", capture_output=True, text=True,
                              timeout=20, check=True)
        return json.loads(proc.stdout)["result"]

    for name, why, status, flags in (
            ("space name.elf", "uart_match", 0, ["--exit-on-uart", "first line"]),
            ("loop.elf", "max_steps", 0, ["-b", "main", "--coverage", "--uart0-out", "with spaces"]),
            ("loop.elf", "max_steps", 1, ["--exit-on-uart", "missing", "--profile"]),
            ("crash.elf", "cpu_crashed", 1, ["--uart0-out", "empty"]),
            ("loop.elf", "startup_error", 1, ["--unknown"])):
        reply = call(name, 50000, *flags)
        parsed = json.loads(reply["content"][0]["text"])
        assert reply["isError"] == bool(status) and parsed["exit_code"] == status, parsed["stderr"][-400:]
        assert parsed["result"]["reason"] == why and "[RESULT]" in parsed["full_output"]
        if "--coverage" in flags:
            assert parsed["output_truncated"] and parsed["coverage_total"]
            assert parsed["breakpoints_hit"]["main"] > 49000
            assert (tmp / "with spaces").exists()
        if "--profile" in flags:
            assert "condition not met" in parsed["stderr"] and "[PROF]" in parsed["full_output"]
    for bad in (0, -1, 0.5):
        assert call("loop.elf", bad)["isError"]
    assert call("loop.elf", 10, "--max-steps", "40")["isError"]
    # A process that exits successfully without a result is not a successful simulation.
    if shutil.which("true"):
        assert call("loop.elf", 10, executable=shutil.which("true"))["isError"]
    print("PASS MCP stdio success, failures, reports, spaces and step bounds")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("sim", type=Path, nargs="?", default=Path(os.environ.get("PROTOSIM", ROOT / "bin/protosim")))
    parser.add_argument("--wine", type=Path)
    parser.add_argument("--images", type=Path, help="directory with rp2040 and rp2350 uart_echo.elf")
    parser.add_argument("--mcp", type=Path, help="built Node server entry point")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as work:
        tmp = Path(work)
        build(tmp, "loop.elf", "int main(void) { for (;;) {} }")
        build(tmp, "crash.elf", 'int main(void) { __asm__ volatile ("jmp 0x9000"); }')
        build(tmp, "done.elf", '#include <avr/sleep.h>\nint main(void) { sleep_mode(); }')
        build(tmp, "space name.elf", """
            #include <avr/io.h>
            int main(void) {
                UBRR0L = 8; UCSR0B = _BV(TXEN0);
                for (const char *s = "first line"; *s; s++) {
                    while (!(UCSR0A & _BV(UDRE0))) {}
                    UDR0 = *s;
                }
                for (;;) {}
            }
        """)
        cli([str(args.sim.resolve())], tmp, args.images)
        if args.wine:
            cli(["wine", str(args.wine.resolve())], tmp, args.images)
        if args.mcp:
            mcp(args.mcp.resolve(), args.sim.resolve(), tmp)


if __name__ == "__main__":
    main()
