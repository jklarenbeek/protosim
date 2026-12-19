#!/usr/bin/env python3
"""Compare the CLI, TypeScript build, bundle and optionally extracted Linux packages."""
import argparse
from contextlib import contextmanager
import json
import os
from pathlib import Path
import select
import subprocess
import shlex
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "mcp-server/build"
SIM = ROOT / "bin/protosim"
VERSION = json.loads((ROOT / "package.json").read_text())["version"]


@contextmanager
def client(command, cwd, override=None, circuit_api=None):
    # No executable override. The installed launcher must find the matching CLI.
    env = os.environ.copy()
    env.pop("PROTOSIM", None)
    env.pop("PROTOSIM_CIRCUIT_API", None)
    if circuit_api:
        env["PROTOSIM_CIRCUIT_API"] = str(circuit_api)
    if override is not None:
        env["PROTOSIM"] = str(override)
    env["PATH"] = str(cwd) + os.pathsep + env["PATH"]
    with subprocess.Popen(command, cwd=cwd, env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          text=True, encoding="utf-8") as child:
        request_id = 0

        def rpc(method, **params):
            nonlocal request_id
            request = dict(jsonrpc="2.0", method=method, params=params)
            if not method.startswith("notifications/"):
                request_id += 1
                request["id"] = request_id
            print(json.dumps(request), file=child.stdin, flush=True)
            if "id" not in request:
                return
            assert select.select([child.stdout], [], [], 40)[0], (command, method, "timeout")
            line = child.stdout.readline()
            assert line, (command, method, child.poll())
            response = json.loads(line)
            assert response.get("id") == request_id and "result" in response, response
            return response["result"]

        try:
            init = rpc("initialize", protocolVersion="2024-11-05", capabilities={},
                       clientInfo=dict(name="package-check", version="1"))
            assert init["serverInfo"] == dict(name="protosim-mcp", version=VERSION), init
            rpc("notifications/initialized")
            yield rpc
        finally:
            child.stdin.close()
            try:
                child.wait(timeout=5)
            except subprocess.TimeoutExpired:
                child.kill()
                raise
        assert child.returncode == 0


def call(rpc, tool, fail=False, **args):
    reply = rpc("tools/call", name=tool, arguments=args)
    text = reply["content"][0]["text"]
    assert reply.get("isError", False) is fail, (tool, args, text[-500:])
    return text


def project_checks(rpc, cwd):
    project = cwd / "Mega project"
    args = dict(project_path=str(project), env_name="bench-1")
    ini, source = project / "platformio.ini", project / "src/main.cpp"
    for extra in (dict(board="rp2040"), dict(overwrite="false"), dict(env_name="two words")):
        call(rpc, "init_arduino_project", True, **(args | extra))
        assert not project.exists()
    call(rpc, "init_arduino_project", **args, board="megaatmega2560")
    assert "[env:bench-1]" in ini.read_text() and "board = megaatmega2560" in ini.read_text()
    original = ini.read_bytes()
    source.write_text("// keep µ\n")
    call(rpc, "init_arduino_project", **args)
    assert ini.read_bytes() == original and source.read_text() == "// keep µ\n"
    ini.unlink()
    call(rpc, "init_arduino_project", **args)
    assert "board = uno" in ini.read_text() and source.read_text() == "// keep µ\n"
    call(rpc, "init_arduino_project", **args, board="megaatmega2560", overwrite=True)
    assert ini.read_bytes() == original and "#include <Arduino.h>" in source.read_text()

    # PlatformIO stand-in checks cwd and the three individual argv entries.
    pio = cwd / "pio"
    pio.write_text("""#!/usr/bin/env python3
from pathlib import Path
import shutil, sys, time
assert Path.cwd().name == "Mega project"
assert sys.argv[1:3] == ["run", "-e"] and len(sys.argv) == 4
if sys.argv[3] == "broken":
    sys.exit("compiler diagnostic")
if sys.argv[3] == "slow":
    time.sleep(2)
if sys.argv[3] == "bench-1":
    output = Path(".pio/build/bench-1/firmware.elf")
    output.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile("../fixture up.elf", output)
""")
    pio.chmod(0o755)
    assert "firmware.elf" in call(rpc, "compile_firmware", **args)
    assert "timed out" in call(rpc, "compile_firmware", True, project_path=str(project),
                               env_name="slow", timeout_ms=100)
    for name, why in [("broken", "compiler diagnostic"), ("empty", "Missing output"),
                      ("two words", "env_name")]:
        assert why in call(rpc, "compile_firmware", True, project_path=str(project), env_name=name)


def compare(rpc, cwd, cli, image, steps, why, status, *flags):
    elf = cwd / image
    uart = cwd / "uart output.bin"
    argv = [str(elf), "--max-steps", str(steps), "--uart0-out", uart.name, *flags]
    direct = subprocess.run([cli, *argv], cwd=cwd, text=True, capture_output=True, timeout=40)
    assert direct.returncode == status, (argv, direct.stderr)
    output = uart.read_bytes() if uart.exists() else None
    uart.unlink(missing_ok=True)
    text = call(rpc, "run_simulation", bool(status), elf_path=str(elf), max_steps=steps, flags=argv[3:])
    run = json.loads(text)
    assert str(cli) in run["command_executed"], run["command_executed"]
    assert run["exit_code"] == status and run["signal"] is None and not run["timed_out"]
    assert run["full_output"].replace("\r\n", "\n") == direct.stdout, argv
    assert run["stderr"].replace("\r\n", "\n") == direct.stderr, argv
    assert (uart.read_bytes() if uart.exists() else None) == output, argv
    uart.unlink(missing_ok=True)
    result = json.loads(direct.stdout.splitlines()[-1].removeprefix("[RESULT] "))
    assert run["result"] == result and result["reason"] == why, result
    if why == "uart_match":
        assert output == b"fixture up"
        assert run["breakpoints_hit"].get("main") == 1
        assert run["coverage_total"] and "main" in run["hot_path"], run["hot_path"]
    if status and why == "max_steps":
        assert result["assertion"] == "failed" and "[PROF]" in direct.stdout


def parity(rpc, cwd, cli, images):
    compare(rpc, cwd, cli, "fixture up.elf", 100000, "uart_match", 0,
            "-b", "main", "--coverage", "--profile", "--exit-on-uart", "fixture up")
    compare(rpc, cwd, cli, "fixture up.elf", 800, "max_steps", 1, "--exit-on-uart", "absent", "--profile")
    compare(rpc, cwd, cli, "fixture up.elf", 30, "max_steps", 0, "--uart0-in", "-d")
    compare(rpc, cwd, cli, "fixture up.elf", 50, "startup_error", 1, "--target", "rp2040", "--profile")
    compare(rpc, cwd, cli, "crash.elf", 200, "cpu_crashed", 1)
    if images:
        for chip in ("rp2040", "rp2350"):
            elf = images.resolve() / chip / "uart_echo.elf"
            compare(rpc, cwd, cli, elf, 50, "max_steps", 0)
            compare(rpc, cwd, cli, elf, 50, "startup_error", 1, "--profile")


# The feedback oscillator from protocircuit's examples/circuits, inlined: the
# circuit files and the editor that edit_circuit loads now live in protocircuit.
FEEDBACK = {
    "$circuit": "0.1", "title": "ATmega328P feedback oscillator", "vcc": 5, "tickUs": 10,
    "components": {
        "PB1": {"kind": "output", "pin": "B1", "a": "drive", "x": 1, "y": 2},
        "R1": {"kind": "resistor", "a": "drive", "b": "sense", "value": 10000, "x": 4, "y": 2},
        "C1": {"kind": "capacitor", "a": "sense", "b": "GND", "value": 1e-7, "x": 7, "y": 4},
        "ADC0": {"kind": "adc", "channel": 0, "a": "sense", "x": 1, "y": 4},
    },
}


def check_circuit_edits(command, cwd):
    # Set PROTOSIM_CIRCUIT_API to a protocircuit build/web/api.mjs to run this check.
    api = os.environ.get("PROTOSIM_CIRCUIT_API")
    if not api:
        print("SKIP optional circuit editing: PROTOSIM_CIRCUIT_API is not set")
        return
    original = json.loads(json.dumps(FEEDBACK))
    change = dict(op="set", id="C1", key="value", value=2.2e-7)
    batch = {"$edit": "0.1", "circuit": original, "commands": [change]}
    with client(command, cwd, circuit_api=api) as rpc:
        tool = rpc("tools/list")["tools"][-1]
        assert tool["name"] == "edit_circuit"
        assert tool["inputSchema"]["properties"]["commands"]["maxItems"] == 128
        edited = json.loads(call(rpc, "edit_circuit", **batch))
        assert edited["circuit"]["components"]["C1"]["value"] == 2.2e-7
        batch["commands"].append(dict(op="remove", id="missing"))
        assert "commands[1]" in call(rpc, "edit_circuit", True, **batch)
        batch["commands"] = [dict(op="undo")]
        assert "commands[0]" in call(rpc, "edit_circuit", True, **batch)
        batch["commands"] = [dict(op="set", id="C1", key="path", value="/tmp")]
        assert "Unsupported setting" in call(rpc, "edit_circuit", True, **batch)
    print("PASS optional circuit editing for", command[-1])


def check(command, cwd, cli, tools, images):
    cwd.mkdir()
    version = subprocess.check_output([cli, "--version"], text=True)
    assert version.startswith(f"protosim {VERSION} "), version
    for image in ("fixture up.elf", "crash.elf"):
        (cwd / image).write_bytes((cwd.parent / image).read_bytes())
    with client(command, cwd) as rpc:
        listed = rpc("tools/list")["tools"]
        assert [t["name"] for t in listed] == ["init_arduino_project", "compile_firmware", "run_simulation"]
        assert tools is None or listed == tools, "MCP tool schemas differ"
        assert "unknown_action" in call(rpc, "unknown_action", True)
        project_checks(rpc, cwd)
        args = dict(elf_path=str(cwd / "fixture up.elf"), max_steps=1000)
        for flag in ["--gdb-port", "-d", "--wait-tcp"]:
            assert "interactive" in call(rpc, "run_simulation", True, **args, flags=[flag])
        assert "timeout_ms" in call(rpc, "run_simulation", True, **args, timeout_ms=0)
        assert "missing.elf" in call(rpc, "run_simulation", True, elf_path="missing.elf", max_steps=100)
        timed = call(rpc, "run_simulation", True, elf_path=args["elf_path"], max_steps=2147483647,
                     timeout_ms=10, flags=["--uart0-out", "timeout.bin"])
        assert json.loads(timed)["timed_out"], timed[-200:]
        parity(rpc, cwd, cli, images)
    check_circuit_edits(command, cwd)
    print("PASS tools, projects, batch limits and exact CLI parity for", command[-1])
    return listed


def unpack(package, dest):
    dest.mkdir()
    # Extract the data only, without installing anything on the test host.
    if package.suffix == ".deb":
        payload = subprocess.check_output(["bsdtar", "-xOf", package, "data.tar.*"])
        subprocess.run(["bsdtar", "-xf", "-"], cwd=dest, input=payload, check=True)
    else:
        subprocess.run(["bsdtar", "-xf", package.resolve()], cwd=dest, check=True)
    for actual, expected in (("bin/protosim", SIM), ("bin/protosim-mcp", ROOT / "scripts/protosim-mcp.sh"),
                             ("lib/protosim/mcp/index.mjs", BUILD / "protosim-mcp.mjs")):
        assert (dest / "usr" / actual).read_bytes() == expected.read_bytes(), (package, actual)
    return dest / "usr/bin"


def main():
    if not __debug__:
        raise SystemExit("Package checks require Python assertions")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--wine", type=Path, help="Windows simulator to run in the current Wine prefix")
    parser.add_argument("--images", type=Path, help="directory with rp2040 and rp2350 uart_echo.elf")
    parser.add_argument("packages", nargs="*", type=Path)
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix="protosim check ") as tmp:
        root = Path(tmp)
        subprocess.run(["avr-gcc", "-mmcu=atmega328p", "-Os", "-DF_CPU=16000000UL",
                        ROOT / "documents/checks/firmware.c", "-o", root / "fixture up.elf"], check=True)
        subprocess.run(["avr-gcc", "-mmcu=atmega328p", "-Os", "-x", "c", "-", "-o", root / "crash.elf"],
                       input=b'int main(void) { __asm__ volatile ("jmp 0x9000"); }', check=True)
        tools = check(["node", BUILD / "index.js"], root / "tsc", SIM, None, args.images)
        bundle = ["node", BUILD / "protosim-mcp.mjs"]
        with client(bundle, root, root / "missing-protosim") as rpc:
            error = call(rpc, "run_simulation", True, elf_path="fixture up.elf", max_steps=10)
            assert "missing-protosim" in error and "ENOENT" in error, error
        if not args.packages:
            check(bundle, root / "bundle", SIM, tools, args.images)
        if args.wine:
            # The server runs on Linux. Only the simulator and its absolute ELF path need Wine.
            launcher = root / "win-sim"
            launcher.write_text('#!/bin/sh\nelf=$1\nshift\nexec wine ' + shlex.quote(str(args.wine.resolve()))
                                + ' "Z:$elf" "$@"\n')
            launcher.chmod(0o755)
            with client(bundle, root, launcher) as rpc:
                parity(rpc, root, launcher, args.images)
            print("PASS Windows CLI and MCP parity under Wine")
        for package in args.packages:
            directory = unpack(package, root / package.name)
            check([directory / "protosim-mcp"], root / (package.name + ".test"),
                  directory / "protosim", tools, args.images)


if __name__ == "__main__":
    main()
