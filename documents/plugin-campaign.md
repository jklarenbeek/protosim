# Simulator plugin campaign

**Status, 19 December 2026: PL01, PL02, PL03, PL07 and PL09 are built on
branch `plugins`. PL04 to PL06 and PL08 are open.** The sections below
describe the design as built; "What exists today" records where it started.

Protosim links its two simulators into one executable today: simavr for AVR and
Bramble for RP2040 and RP2350. This campaign turns each simulator into a
plugin, a separate shared library that `protosim` loads at startup when its
descriptor checks out. A later simulator, such as an AVR core of our own
written with Protoduino, would ship as one more plugin. protocircuit, which
builds its circuit worker on this core, would load the same plugins.

## What exists today (18 December 2026, before the campaign)

**An ops table already exists.**
- `sim_backend_t` in [include/sim.h](../include/sim.h) has a field for every
  backend operation:
  - probing a file, parsing the backend's own options, and the step loop with
    its hooks, from `start` to `stop`;
  - the primitives for pins, timers, analog inputs and UARTs.
- `backend_avr.c` and `backend_bramble.c` each fill one in.
- The per-step hot path already goes through the global `sim` pointer.

**What is still static:**
- `protosim.c` lists the backends in a fixed array, guarded by `#ifdef
  PROTOSIM_BRAMBLE`. It picks one with `--target`, through a hardcoded alias
  table, or by asking each `probe()` in turn.
- `--version` prints `SIMAVR_REVISION` and `BRAMBLE_REVISION`, and the usage
  text names Bramble.
- Several AVR-only modules use simavr directly: `debug.c`, `profiling.c`,
  `reset.c`, `uart_pty.c`, `uart_com.c` and the simavr GDB stub. Only
  `backend_avr.c` calls them, and the options they read (`--profile`,
  `--bootloader`, `--trace-every` and the like) are already parsed by the
  backend's `arg`. They belong inside the simavr plugin.
- The Bramble build patches Bramble at build time:
  - `scripts/prepare-bramble.py`;
  - `-D` renames that route its UART, PWM and clock registers into
    `bramble_peripherals.c` and `bramble_pwm.c`;
  - `bramble_thumb32.c`.
  These adapters belong inside the Bramble plugin.
- The backends read a few host globals directly: `verbose`, `opt_warp`,
  `opt_wait_tcp`, `opt_run_ms` and `sim_uart_headless()`. Bramble also calls
  `pty_line_open`, `pty_line_read`, `pty_line_write` and `pty_line_close`.

**The circuit code reaches inside the backends.** It now lives in protocircuit;
protosim only keeps the `PROTOSIM_CIRCUIT` hooks.
- `avr_pwm.c` reads simavr timer state.
- `bus_avr.c` attaches devices through simavr IRQs.
- `bus_rp.c` calls Bramble's `spi_attach_device` and `i2c_attach_device`.
- `bus.c` and `worker.c` compare `sim` with `&sim_backend_avr`, or `sim->name`
  with `"simavr"`.
A plugin boundary has to replace each of these with an operation.

## How to load: the platform loader, not Protoduino's ELF loader

Protoduino's ELF loader (`src/sys/elf.c`, `src/sys/elf/load.c`) cannot load
host plugins. It is a streaming flash programmer for AVR:
- It accepts only ELF32 `ET_EXEC` files for `EM_AVR`.
- It copies their `PT_LOAD` bytes into flash pages over XMODEM.
- It never relocates, resolves symbols or maps executable memory.
- It compiles only for AVR.

Loading an x86-64 simavr build ourselves would mean rewriting most of
`ld.so`:
- ELF64 dynamic relocations, `.init_array`, and TLS, for glibc's `errno`;
- symbol versioning, and imports from libc, pthreads and libelf;
- on Windows, also the Microsoft x64 calling convention.

**Use `dlopen`/`dlsym` on Linux and macOS, and `LoadLibraryW`/`GetProcAddress`
on Windows.**

**What carries over from Protoduino** is the idea behind its module descriptor
(`module_t`):
- a magic number;
- an ABI version;
- an identity check.
That is the "correct signature" a plugin must have before protosim uses it.

## Plugin ABI, version 1

Each plugin exports one function
([include/protosim_plugin.h](../include/protosim_plugin.h)):

```c
#define PROTOSIM_PLUGIN_MAGIC 0x504d5350u /* "PSMP" */
#define PROTOSIM_PLUGIN_ABI   1

typedef struct protosim_plugin {
  uint32_t magic;               /* PROTOSIM_PLUGIN_MAGIC */
  uint16_t abi;                 /* PROTOSIM_PLUGIN_ABI */
  uint16_t size;                /* sizeof(protosim_plugin_t) */
  const char *name;             /* "simavr", "bramble", "avr-gcc" */
  const char *revision;         /* upstream commit, for --version */
  const char *licence;          /* SPDX, e.g. "GPL-3.0-or-later" */
  const char *const *targets;   /* --target names, NULL-terminated */
  /* Either or both; each is called once, after the checks. */
  const sim_backend_t *(*backend)(const protosim_host_t *host);
  const protosim_toolchain_t *(*toolchain)(const protosim_host_t *host);
} protosim_plugin_t;

PROTOSIM_PLUGIN_EXPORT const protosim_plugin_t *protosim_plugin_v1(void);
```

There is no `elf_machines` list: each backend's `probe()` already decides
which files it runs, and keeps doing so.

**`protosim_host_t` replaces the globals.** It is a table that the executable
passes in, with its own `abi` and `size`. It holds:
- pointers to the shared options: verbosity, `--warp`, `--wait-tcp` and
  `--run-ms`;
- `uart_headless()`;
- the software-UART bridge of the stimulus module (`has_soft_uart`,
  `soft_uart_bridge`, `soft_uart_put`), which the AVR backend uses.

The PTY line services (`pty_line_*`) are not in it: `pty_line.c` compiles
into the Bramble plugin. There is no logger; plugins write to stderr.

Plugins import nothing from the executable. That matters on Windows, where a
DLL cannot easily link back into a static `protosim.exe`.

**`sim_backend_t` has an `abi`/`size` header** (`SIM_BACKEND_ABI` 1). The
circuit operations below are still to come (PL04); they are the operations
the circuit code needs instead of reaching into a backend:
- `spi_attach(port, xfer, ctx)`;
- `i2c_attach(port, address, start, write, read, ctx)`;
- a UART device attach;
- `pwm_state(pin, *duty, *period)` for the AVR timer outputs, which also
  covers the ATtiny OC1B case;
- `supply_mv()`, the backend's default supply voltage.
A plugin without an operation leaves it `NULL`. The host then refuses only
the feature that needs it.

**Build rules, as built:**
- Each plugin links with a version script
  ([scripts/plugin.map](../scripts/plugin.map)) that exports only
  `protosim_plugin_v1`. This also hides the symbols of `libsimavr.a`, whose
  objects are not compiled with `-fvisibility=hidden`. simavr and Bramble
  both define generic names, such as ELF and UART helpers.
- Each plugin links with `-z defs`, so a plugin that needs a symbol of the
  executable fails to link instead of failing to load.
- simavr's libelf and pthread stay inside the simavr plugin.
- `make PLUGINS=1` compiles every object with
  `-fPIC -fno-semantic-interposition`, and `build/pic.flags` rebuilds them
  when the mode changes. The default build does not: `-fPIC` alone cost it
  about 7% of AVR speed.

## Toolchain plugins: building from source

A plugin can also offer a toolchain:

```c
typedef struct protosim_toolchain {
  uint16_t abi, size;                /* PROTOSIM_TOOLCHAIN_ABI 1 */
  const char *const *extensions;     /* ".c", ".ino", ... NULL-terminated */
  const char *const *targets;        /* parts; the first is the default */
  const char *(*describe)(void);     /* for --version */
  int (*build)(const char *const *sources, int count, const char *target,
               uint32_t hz, const char *out);   /* 0 when out is an ELF */
} protosim_toolchain_t;
```

When the firmware argument has an extension a toolchain lists, protosim
builds it first:
- `-m` names the part (default: the toolchain's first target) and `-f` the
  clock (default 16 MHz);
- the ELF goes to `--build-out`, or to a temporary file that is removed
  after the run;
- `--build-only` stops after the build;
- then the run continues with the ELF, exactly as if it had been given.

A source file that no toolchain builds is refused with the plugins folder in
the message, instead of reaching a backend.

`avr-gcc.so` ([src/toolchain_avrgcc.c](../src/toolchain_avrgcc.c), MIT) runs
the installed `avr-gcc` for `.c`, `.cpp`, `.cc` and `.S`, and `arduino-cli`
with the `arduino:avr` core for `.ino` (Uno, Mega and Leonardo at 16 MHz).
It starts them with `posix_spawnp` as separate processes, so no GPL
compiler code enters protosim. `AVR_GCC` and `ARDUINO_CLI` choose other
programs. It is always built as a plugin, also in the default build.

## Loading at startup

1. **Built-in backends come first.** A build may still link simavr or Bramble
   statically. The WebAssembly lab has no `dlopen`, and single-file builds
   stay useful. A built-in backend wins over a plugin of the same name.
2. **Then the plugins.** Scan one folder, found from the executable's own
   path (`/proc/self/exe`, `GetModuleFileNameW`), never from the current
   directory or `PATH`. Load `*.so`, `*.dylib` or `*.dll` there.
   - By default the folder is `plugins/` beside the executable: `bin/plugins/`
     in a build tree, the install folder on Windows.
   - When that folder does not exist and the executable is in a `bin/`
     folder, protosim uses `../lib/protosim/plugins/`, so `/usr/bin/protosim`
     looks in `/usr/lib/protosim/plugins/`. This needs no build-time setting.
   - `PROTOSIM_PLUGIN_DIR` may point elsewhere, as an absolute path, for
     development and tests. It replaces the default folder.
   - Plugins load in name order.
3. **Checks, in order.** A plugin that fails any of them is unloaded and
   skipped, with one line on stderr; it never stops the run.
   - The library loads.
   - `protosim_plugin_v1` exists.
   - The magic matches, the ABI is equal, and the size is at least the known
     size.
   - The name, revision and licence are set, and the plugin offers a backend
     or a toolchain.
   - `name` is unique.
   - `backend()` and `toolchain()` return tables whose own `abi`/`size` check
     out and whose required functions are set.
4. **What changes for the user.** `--target` and `probe()` work as today,
   over built-in and loaded backends together. `--version` lists every
   plugin with its revision, licence and file path, and every toolchain with
   the compiler it found.
5. **Regression gate.** Every protosim test, and every protocircuit lesson
   trace, must stay byte-identical between the static build and the plugin
   build.

## Evidence, 19 December 2026

- Both builds pass `tests/test_plugins.sh` (51 checks in the default build,
  56 with `PLUGINS=1`), `test_bramble.sh`, `test_avr_images.py` (94 runs),
  `test_avr_aliases.py`, `test_diagnostics.py`, `test_uart_replay.sh`,
  `test_reset_cause.sh`, `test_profile.sh`, `test_avr_profile.py`,
  `test_mcp.py`, and the `test-rp2-sram`, `test-pwm-clock` and
  `test-spi-loopback` targets.
- The UART and console output of `examples/demo/demo.elf`, `demo.hex`, a
  `--profile` run, and the RP2040 and RP2350 `multicore.elf` examples are
  byte-identical to the build before the campaign, apart from PTY numbers.
- `make BRAMBLE=0`, with and without `PLUGINS=1`, builds and passes
  `tests/test_plugins.sh`. macOS and Windows are not built yet: Windows got
  a MinGW syntax check of the changed files only.
- With `PLUGINS=1`, `bin/protosim` is about 50 KB, has no simavr or Bramble
  symbols and links only libc and libm. `simavr.so` is 1.9 MB, `bramble.so`
  345 KB and `avr-gcc.so` 22 KB, each exporting only `protosim_plugin_v1`.
- CPU time, best of 15 runs interleaved on a loaded machine:

  | Build | AVR, demo 4 s | RP2040, multicore 400 ms |
  | --- | --- | --- |
  | before the campaign | 0.876 s | 2.971 s |
  | default (built in) | 0.852 s | 2.972 s |
  | `PLUGINS=1` | 1.096 s | 2.721 s |

  The AVR plugin's extra cost (15 to 25% over several runs) is not explained
  by the binary: its calls into simavr are direct, it has no thread-local
  access, and `-Bsymbolic` changes nothing. Code placement is the likely
  cause; RP2 shows the opposite effect. This is why the default build keeps
  the emulators linked in (Q2).

## "Correct signature": two possible meanings

**A. ABI signature (proposed for protosim).** The descriptor checks above. It
rejects stale or foreign libraries. It does not prove who built the plugin.
For an MIT project that loads a GPL plugin, this is the right default: users
may rebuild simavr and are entitled to run their own build.

**B. Cryptographic signature (possible for protocircuit).** An Ed25519
signature over the plugin file, in `<plugin>.sig`, checked against keys built
into the executable. protocircuit already vendors Monocypher for its licence
check. Two consequences:
- Refusing unsigned plugins would refuse a user's own simavr build. A middle
  way is to accept them with a visible "unsigned plugin" warning.
- A signature check adds nothing against tampering on a machine whose
  executable can itself be replaced.

## The circuit hooks become an extension plugin

The `PROTOSIM_CIRCUIT` hooks in `protosim.c` and `uart_replay.c` cover:
- the options;
- attaching a circuit;
- a call after every step;
- the end-of-run report;
- paced UART input.

The same loader can serve them as a second plugin kind, an extension:

```c
typedef struct protosim_extension {
  uint32_t magic; uint16_t abi, size;
  const char *name;
  int  (*arg)(int *i, int argc, char **argv);   /* its options */
  int  (*attach)(const sim_backend_t *sim);     /* after start */
  int  (*after_step)(void);                     /* the cs_update() hook */
  void (*finish)(void);
  /* UART0 pacing for interactive input, now in uart_replay.c */
} protosim_extension_t;
```

With that interface:
- protocircuit ships its circuit worker as an extension and runs a stock
  `protosim`;
- protosim deletes the `PROTOSIM_CIRCUIT` code;
- protocircuit stops compiling protosim's `protosim.c`.

**Licence.** Loading a GPL plugin into the same process still makes one
combined program while it runs. Separating simavr into a plugin does not by
itself change the licence of a program that ships with it. A clean
separation needs the simavr plugin distributed on its own (it is GPLv3, like
simavr), or an AVR core of our own.

The toolchain plugin is different: `avr-gcc` and `arduino-cli` run as
separate programs that exchange only files with protosim, so building from
source adds no GPL code to protosim or to a program built on it.

## Orders

| Order | Depends on | Acceptance gate | Status |
| --- | --- | --- | --- |
| PL01 | — | `protosim_plugin_t`, `protosim_host_t` and the `abi`/`size` header on `sim_backend_t`. Both backends register through descriptors while still linked statically. The alias table, `--version` and the usage text come from the descriptors. All tests are byte-identical. | Done, 19 Dec (no ELF machine ids: `probe()` stays) |
| PL02 | PL01 | The backends read nothing from the executable except through `protosim_host_t`. The AVR-only modules (`debug`, `profiling`, `reset`, `uart_pty`/`uart_com`, the GDB stub) and the Bramble adapters (`bramble_*`, `pty_line`) compile as part of their backend. | Done, 19 Dec |
| PL03 | PL02 | The loader: `plugins/` beside the executable, the checks above, `PROTOSIM_PLUGIN_DIR`, and `--version` listing. `make PLUGINS=1` builds `plugins/simavr.so` and `plugins/bramble.so` exporting one symbol, and `bin/protosim` with no simulator linked. The protosim tests pass with both builds. | Done, 19 Dec |
| PL04 | PL01 | Circuit operations on `sim_backend_t`: SPI, I2C and UART attach, `pwm_state` and `supply_mv`. protocircuit's `avr_pwm.c`, `bus_avr.c` and `bus_rp.c` move into the plugins or onto these operations, and `bus.c` and `worker.c` stop comparing backend identity. All protocircuit lesson traces are byte-identical. | Open |
| PL05 | PL03, PL04 | `protosim_extension_t`. protocircuit's worker loads as an extension into a stock `protosim`. protosim drops `PROTOSIM_CIRCUIT` from `protosim.c`, `uart_replay.c` and `uart_replay.h`. | Open |
| PL06 | PL03 | Windows x64 and Arm64: `LoadLibraryW`, `.dll` plugins, the same tests in the Native Windows workflow. | Open |
| PL07 | PL03 | Linux packages ship the plugins in `/usr/lib/protosim/plugins/`, which the loader finds from `/usr/bin/protosim`. The release checks the plugin lines of `--version`. | Done, 19 Dec, for `avr-gcc.so`; the packages keep the emulators built in |
| PL08 | PL03 | An AVR core of our own, based on Protoduino, as a third plugin, compared with simavr on the AVR tests. | Open, own campaign |
| PL09 | PL03 | `protosim_toolchain_t`, building from source with `-m`, `-f`, `--build-out` and `--build-only`, and `avr-gcc.so` running `avr-gcc` and `arduino-cli` as separate processes. `tests/test_plugins.sh` covers it with a fake `arduino-cli` and a fake toolchain plugin. | Done, 19 Dec |

## Open questions

- **Q1:** Does "correct signature" mean the ABI descriptor check (A), or also
  a cryptographic signature (B)? If B, for protosim, protocircuit or both, and
  are unsigned plugins refused or only flagged?
- **Q2:** Should a default protosim build keep simavr and Bramble linked in,
  with plugins optional, or ship plugins only? *Built: linked in by default,
  because of the AVR plugin's CPU cost; `make PLUGINS=1` for plugins only.*
- **Q3:** Should the simavr plugin be published from protosim's releases, so
  protocircuit can load it without distributing it?
