import { Server } from "@modelcontextprotocol/sdk/server/index.js";
import { StdioServerTransport } from "@modelcontextprotocol/sdk/server/stdio.js";
import {
  CallToolRequestSchema,
  ListToolsRequestSchema,
  Tool,
} from "@modelcontextprotocol/sdk/types.js";
import { spawn } from "child_process";
import * as fs from "fs";
import * as path from "path";

import { fileURLToPath, pathToFileURL } from "url";
import editSchema from "../../schemas/protosim-edit.schema.json" with { type: "json" };
import release from "../../package.json" with { type: "json" };
const __filename = fileURLToPath(import.meta.url);
const __dirname = path.dirname(__filename);

function timeout(value: unknown, fallback: number) {
  if (value === undefined) return fallback;
  if (typeof value !== "number" || !Number.isInteger(value) || value < 1 || value > 600000)
    throw new Error("timeout_ms must be an integer from 1 to 600000");
  return value;
}

function project(args: { project_path?: unknown; env_name?: unknown }) {
  if (typeof args.project_path !== "string" || !args.project_path.trim())
    throw new Error("project_path must be a nonempty directory name");
  const name = args.env_name === undefined ? "uno" : args.env_name;
  if (typeof name !== "string" || !/^[a-zA-Z0-9_][a-zA-Z0-9_.-]*$/.test(name))
    throw new Error("Invalid PlatformIO env_name");
  return { fullPath: path.resolve(args.project_path), envName: name };
}

function writeTemplate(file: string, text: string, overwrite: boolean) {
  try {
    fs.writeFileSync(file, text, { flag: overwrite ? "w" : "wx" });
    return "wrote";
  } catch (error) {
    if (!overwrite && (error as NodeJS.ErrnoException).code === "EEXIST" && fs.statSync(file).isFile())
      return "preserved";
    throw error;
  }
}

// Skip option values, which may themselves be strings such as "-d".
const takesValue = new Set([
  "-m", "-f", "-b", "-w", "-t", "--target", "--core-skew", "--bootloader", "--profile-out",
  "--reset-cause", "--reset-at", "--reset-vector", "--soft-uart", "--pin-set", "--pin-wave",
  "--pin-pull", "--pin-log", "--pin-duty", "--adc", "--vcc", "--run-ms", "--dump-eeprom",
  "--dump-sram", "--uart0-in", "--uart0-in-file", "--uart0-baud", "--uart0-out", "--exit-on-uart"
]);

function checkBatchFlags(flags: string[]) {
  for (let i = 0; i < flags.length; ++i) {
    const option = flags[i]!;
    if (option === "--max-steps") throw new Error("Specify the step limit only in max_steps");
    if (option === "-d" || option === "--gdb-port" || option === "--wait-tcp")
      throw new Error(`${option} needs an interactive session. Use the Protosim CLI`);
    if (takesValue.has(option)) ++i;
  }
}

// Keep the end of verbose traces, including reports and the terminal result.
// Collect in chunks so a busy trace doesn't copy the entire tail on every read.
function outputTail(limit: number) {
  let chunks: string[] = [];
  let size = 0;
  return {
    append(text: string) {
      chunks.push(text);
      size += text.length;
      if (size > limit * 2) {
        chunks = [chunks.join("").slice(-limit - 1)];
        size = limit + 1;
      }
    },
    text: () => chunks.join("").slice(-limit),
    truncated: () => size > limit
  };
}

function runChild(executable: string, argv: string[], cwd: string, limit: number, signal: AbortSignal) {
  const child = spawn(executable, argv, { cwd, stdio: ["ignore", "pipe", "pipe"] });
  const output = outputTail(1024 * 1024);
  const errors = outputTail(64 * 1024);
  const breakpointsHit: Record<string, number> = Object.create(null);
  let partial = "";
  child.stdout.setEncoding("utf8").on("data", (chunk: string) => {
    output.append(chunk);
    const text = partial + chunk;
    const end = text.lastIndexOf("\n") + 1;
    for (const hit of text.slice(0, end).matchAll(/^\[DBG\] BREAKPOINT HIT: (.*?)\s+PC=/gm)) {
      const label = hit[1]!;
      breakpointsHit[label] = (breakpointsHit[label] ?? 0) + 1;
    }
    // Breakpoint labels have a fixed-size buffer in the simulator.
    partial = text.slice(end, end + 512);
  });
  child.stderr.setEncoding("utf8").on("data", errors.append);
  return new Promise<{ exitCode: number | null; signal: string | null; stdout: string; stderr: string;
                       timedOut: boolean; truncated: boolean; breakpointsHit: Record<string, number> }>((resolve, reject) => {
    let timedOut = false;
    const stop = () => {
      child.kill("SIGKILL");
      // Compiler helpers can inherit these streams and keep close pending.
      child.stdout.destroy();
      child.stderr.destroy();
    };
    const timer = setTimeout(() => { timedOut = true; stop(); }, limit);
    if (signal.aborted) stop();
    else signal.addEventListener("abort", stop, { once: true });
    const cleanup = () => {
      clearTimeout(timer);
      signal.removeEventListener("abort", stop);
    };
    child.once("error", error => { cleanup(); reject(error); });
    child.once("close", (exitCode, exitSignal) => {
      cleanup();
      resolve({
        exitCode, signal: exitSignal, timedOut, stdout: output.text(), stderr: errors.text(),
        truncated: output.truncated() || errors.truncated(), breakpointsHit
      });
    });
  });
}

// Create the MCP server instance
const server = new Server(
  {
    name: "protosim-mcp",
    version: release.version,
  },
  {
    capabilities: {
      tools: {},
    },
  }
);

// Define tools
const initArduinoProjectTool: Tool = {
  name: "init_arduino_project",
  description: "Create missing PlatformIO files for an AVR Arduino project. Existing files are preserved by default.",
  inputSchema: {
    type: "object",
    properties: {
      project_path: {
        type: "string",
        description: "Path to the directory to initialize the project in",
      },
      env_name: {
        type: "string",
        description: "PlatformIO environment label, independent of the board",
        default: "uno",
      },
      board: {
        type: "string", enum: ["uno", "megaatmega2560"], default: "uno",
        description: "PlatformIO board ID for a new platformio.ini",
      },
      overwrite: {
        type: "boolean", default: false,
        description: "Replace both platformio.ini and src/main.cpp even if they already exist",
      },
    },
    required: ["project_path"],
  },
};

const compileFirmwareTool: Tool = {
  name: "compile_firmware",
  description: "Compiles the firmware using PlatformIO and returns the path to the .elf file",
  inputSchema: {
    type: "object",
    properties: {
      project_path: {
        type: "string",
        description: "Path to the PlatformIO project directory",
      },
      env_name: {
        type: "string",
        description: "Name of the PlatformIO environment to compile",
        default: "uno",
      },
      timeout_ms: { type: "integer", minimum: 1, maximum: 600000, default: 120000 },
    },
    required: ["project_path"],
  },
};

const runSimulationTool: Tool = {
  name: "run_simulation",
  description: "Run a bounded simulation and return the stop reason, UART assertion, exit code and output. Use the CLI for interactive GDB or --wait-tcp.",
  inputSchema: {
    type: "object",
    properties: {
      elf_path: {
        type: "string",
        description: "Path to the .elf file (usually in .pio/build/<env>/firmware.elf), or a .uf2 for an RP2040 or RP2350",
      },
      max_steps: {
        type: "integer",
        minimum: 1,
        maximum: 2147483647,
        description: "Maximum number of steps to simulate. Essential to prevent infinite loops (e.g., 5000000).",
      },
      timeout_ms: { type: "integer", minimum: 1, maximum: 600000, default: 30000 },
      breakpoints: {
        type: "array",
        items: { type: "string" },
        description: "Array of function names or flash addresses to break on (e.g., ['loop', 'uart_tx'])",
      },
      watches: {
        type: "array",
        items: { type: "string" },
        description: "Array of watch strings (e.g., ['0x0100:1:state'])",
      },
      flags: {
        type: "array",
        items: { type: "string" },
        description: "Additional protosim flags, one array entry per argument (e.g., ['--coverage', '--profile', '--callgraph', '--dump-regs']). Resets: ['--reset-at', '20:pin'] resets the part at 20 ms of simulated time with cause power, pin, brownout or watchdog; ['--reset-cause', 'pin'] sets the cause the first start reports in MCUSR; ['--reset-vector', '0x7800'] sets where a reset leads. Pins and analog inputs: ['--soft-uart', 'B0,B1,9600'] bridges a serial line on two pins for parts without a USART; ['--pin-wave', 'B2:200:0:6000'], ['--pin-set', 'B2:1@500'] and ['--pin-pull', 'B3:1'] drive pins; ['--pin-log', 'B3'] and ['--pin-duty', 'B4'] report them; ['--adc', '3:2500'] and ['--vcc', '4000@20000'] set voltages in mV; ['--warp'] makes sleep cost no real time, ['--run-ms', '30000'] stops after that simulated time, ['--dump-eeprom', '16:3'] prints EEPROM at the end. RP2040 and RP2350 (an Arm .elf or a .uf2 runs on Bramble; ['--target', 'rp2040'] to choose): pins are GP0 to GP29 (['--pin-log', 'GP25']), ['--core-skew', '3:1'] gives core 0 three steps for each of core 1, ['--adc', '0:1650'] is GP26 and 'temp' the sensor; the reset, bootloader, EEPROM, soft line, supply, breakpoint and profiling flags are AVR only and stop the run with an error there.",
      },
    },
    required: ["elf_path", "max_steps"],
  },
};

// Only the host chooses a trusted local editor build. Tool arguments are
// JSON data. Edits never run firmware or touch the caller's files.
const circuitModule = process.env.PROTOSIM_CIRCUIT_API;
const circuitTool: Tool = {
  name: "edit_circuit",
  description: "Apply an atomic batch of up to 128 edits to a Protosim circuit. Returns the new circuit and change list.",
  inputSchema: editSchema as Tool["inputSchema"],
};
type EditTask = { run(props: { input: unknown }, signal: AbortSignal): unknown };
let editTask: EditTask | undefined;

server.setRequestHandler(ListToolsRequestSchema, async () => {
  return {
    tools: [initArduinoProjectTool, compileFirmwareTool, runSimulationTool, ...(editTask ? [circuitTool] : [])],
  };
});

server.setRequestHandler(CallToolRequestSchema, async (request, { signal }) => {
  try {
    if (editTask && request.params.name === circuitTool.name) {
      const result = await editTask.run({ input: request.params.arguments }, signal);
      return { content: [{ type: "text", text: JSON.stringify(result) }] };
    }
    if (request.params.name === "init_arduino_project") {
      const args = request.params.arguments ?? {};
      const { fullPath, envName } = project(args);
      const { board = "uno", overwrite = false } = args;
      if (board !== "uno" && board !== "megaatmega2560")
        throw new Error("Unsupported AVR board. Choose uno or megaatmega2560");
      if (typeof overwrite !== "boolean") throw new Error("overwrite must be a boolean");

      const pioIni = `[env:${envName}]
platform = atmelavr
board = ${board}
framework = arduino
`;
      const srcPath = path.join(fullPath, "src");
      fs.mkdirSync(srcPath, { recursive: true });

      const mainCpp = `#include <Arduino.h>

void setup() {
  Serial.begin(9600);
  Serial.println("Ready");
}

void loop() {
  delay(1000);
}
`;
      const config = writeTemplate(path.join(fullPath, "platformio.ini"), pioIni, overwrite);
      const sketch = writeTemplate(path.join(srcPath, "main.cpp"), mainCpp, overwrite);

      return {
        content: [
          {
            type: "text",
            text: `PlatformIO project at ${fullPath}\n${config} platformio.ini\n${sketch} src/main.cpp`,
          },
        ],
      };
    }

    if (request.params.name === "compile_firmware") {
      const args = request.params.arguments ?? {};
      const { fullPath, envName } = project(args);
      const run = await runChild("pio", ["run", "-e", envName], fullPath, timeout(args.timeout_ms, 120000), signal);
      const elfPath = path.join(fullPath, ".pio", "build", envName, "firmware.elf");
      const error = run.timedOut ? "PlatformIO timed out"
        : run.exitCode !== 0 ? `PlatformIO failed (${run.signal ?? run.exitCode})`
        : !fs.statSync(elfPath, { throwIfNoEntry: false })?.isFile() ? `Missing output ${elfPath}` : null;
      const summary = error ?? `Compilation successful. ELF file at ${elfPath}`;
      const output = [summary, run.truncated ? "Output truncated" : "", run.stdout, run.stderr]
        .filter(Boolean).join("\n");
      return { isError: error !== null, content: [{ type: "text", text: output }] };
    }

    if (request.params.name === "run_simulation") {
      const args = (request.params.arguments ?? {}) as {
        elf_path: string;
        max_steps: number;
        timeout_ms?: number;
        breakpoints?: string[];
        watches?: string[];
        flags?: string[];
      };

      if (typeof args.elf_path !== "string" || !args.elf_path.trim())
        throw new Error("elf_path must name a firmware file");
      const fullElfPath = path.resolve(args.elf_path);
      if (!fs.statSync(fullElfPath, { throwIfNoEntry: false })?.isFile())
        throw new Error(`Firmware file not found at ${fullElfPath}`);

      if (!Number.isInteger(args.max_steps) || args.max_steps < 1 || args.max_steps > 2147483647)
        throw new Error("max_steps must be an integer from 1 to 2147483647");
      for (const list of [args.breakpoints, args.watches, args.flags]) {
        if (list !== undefined && (!Array.isArray(list) || list.some(item => typeof item !== "string")))
          throw new Error("breakpoints, watches and flags must be arrays of strings");
      }
      checkBatchFlags(args.flags ?? []);

      const binary = process.platform === "win32" ? "protosim.exe" : "protosim";
      const local = path.resolve(__dirname, "..", "..", "bin", binary);
      const executable = process.env.PROTOSIM || (fs.existsSync(local) ? local : binary);
      const argv = [fullElfPath, "--max-steps", String(args.max_steps)];
      for (const bp of args.breakpoints ?? []) argv.push("-b", bp);
      for (const watch of args.watches ?? []) argv.push("-w", watch);
      argv.push(...(args.flags ?? []));

      // Pass each argument intact. A failed assertion still has useful reports.
      const { stdout, stderr, exitCode, signal: exitSignal, timedOut, truncated, breakpointsHit } =
        await runChild(executable, argv, process.cwd(), timeout(args.timeout_ms, 30000), signal);

      // Only the final driver record describes the outcome of this invocation.
      const trimmed = stdout.trimEnd();
      const lastLine = trimmed.slice(trimmed.lastIndexOf("\n") + 1);
      const result = lastLine.startsWith("[RESULT] ") ? JSON.parse(lastLine.slice(9)) : null;
      const isError = timedOut || exitCode !== 0 || result?.exit_code !== exitCode;
      const parsedOutput = {
        command_executed: [executable, ...argv].map(s => /\s/.test(s) ? JSON.stringify(s) : s).join(" "),
        exit_code: exitCode,
        signal: exitSignal,
        timed_out: timedOut,
        result,
        output_truncated: truncated,
        breakpoints_hit: breakpointsHit,
        coverage_total: stdout.match(/^\[COV\]\s+TOTAL\s+\d+\s+\d+\s+([0-9.]+%)/m)?.[1] ?? null,
        hot_path: stdout.match(/^\[CG\] +Hot Path.*:\r?\n\[CG\] +(.+)/m)?.[1]?.trim() ?? null,
        full_output: stdout,
        stderr
      };
      return { isError, content: [{ type: "text", text: JSON.stringify(parsedOutput, null, 2) }] };
    }

    throw new Error(`Unknown tool: ${request.params.name}`);
  } catch (error: any) {
    return {
      isError: true,
      content: [
        {
          type: "text",
          text: `Error executing ${request.params.name}. ${error.message}`,
        },
      ],
    };
  }
});

// Run the server
async function run() {
  if (circuitModule) {
    if (!path.isAbsolute(circuitModule)) throw new Error("PROTOSIM_CIRCUIT_API must be an absolute file path");
    const api = await import(pathToFileURL(circuitModule).href);
    const task = await api.createEditTask();
    if (task.version !== editSchema.properties.$edit.const) throw new Error("Circuit API version mismatch");
    editTask = task;
  }
  const transport = new StdioServerTransport();
  await server.connect(transport);
  console.error("Protosim MCP Server is running on stdio");
}

run().catch((error) => {
  console.error("Failed to start server:", error);
  process.exit(1);
});
