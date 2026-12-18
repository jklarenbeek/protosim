# Simulator plugin campaign

**Status: proposal, 18 December 2026. Nothing here is built yet.**

Protosim links its two simulators into one executable today: simavr for AVR and
Bramble for RP2040 and RP2350. This campaign turns each simulator into a
plugin, a separate shared library that `protosim` loads at startup when its
descriptor checks out. A later simulator, such as an AVR core of our own
written with Protoduino, would ship as one more plugin. protocircuit, which
builds its circuit worker on this core, would load the same plugins.

## What exists today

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

Each plugin exports one function:

```c
#define PROTOSIM_PLUGIN_MAGIC 0x504d5350u /* "PSMP" */
#define PROTOSIM_PLUGIN_ABI   1

typedef struct protosim_plugin {
  uint32_t magic;               /* PROTOSIM_PLUGIN_MAGIC */
  uint16_t abi;                 /* PROTOSIM_PLUGIN_ABI */
  uint16_t size;                /* sizeof(protosim_plugin_t) */
  const char *name;             /* "simavr", "bramble" */
  const char *revision;         /* upstream commit, for --version */
  const char *licence;          /* SPDX, e.g. "GPL-3.0-or-later" */
  const char *const *targets;   /* --target names, NULL-terminated */
  const uint16_t *elf_machines; /* e_machine values it runs, 0-terminated */
  /* Called once. Returns the backend, or NULL with a reason in *error. */
  const sim_backend_t *(*init)(const protosim_host_t *host, const char **error);
} protosim_plugin_t;

PROTOSIM_PLUGIN_EXPORT const protosim_plugin_t *protosim_plugin_v1(void);
```

**`protosim_host_t` replaces the globals.** It is a table that the executable
passes in, with its own `abi` and `size`. It holds:
- the shared options: verbosity, `--warp`, `--wait-tcp` and `--run-ms`;
- `sim_uart_headless()`;
- the PTY line services (`pty_line_*`);
- a logger.

Plugins import nothing from the executable. That matters on Windows, where a
DLL cannot easily link back into a static `protosim.exe`.

**`sim_backend_t` gains an `abi`/`size` header.** It also gains the operations
the circuit code needs instead of reaching into a backend:
- `spi_attach(port, xfer, ctx)`;
- `i2c_attach(port, address, start, write, read, ctx)`;
- a UART device attach;
- `pwm_state(pin, *duty, *period)` for the AVR timer outputs, which also
  covers the ATtiny OC1B case;
- `supply_mv()`, the backend's default supply voltage.
A plugin without an operation leaves it `NULL`. The host then refuses only
the feature that needs it.

**Build rules:**
- Build each plugin with `-fvisibility=hidden`, so that only
  `protosim_plugin_v1` is exported. simavr and Bramble both define generic
  names, such as ELF and UART helpers.
- simavr's libelf and pthread stay inside the simavr plugin.

## Loading at startup

1. **Built-in backends come first.** A build may still link simavr or Bramble
   statically. The WebAssembly lab has no `dlopen`, and single-file builds
   stay useful. A built-in backend wins over a plugin of the same name.
2. **Then the plugins.** Scan one folder, found from the executable's own
   path (`/proc/self/exe`, `GetModuleFileNameW`), never from the current
   directory or `PATH`. Load `*.so`, `*.dylib` or `*.dll` there.
   - By default the folder is `plugins/` beside the executable: `bin/plugins/`
     in a build tree, the install folder on Windows.
   - An installed package sets the folder at build time, relative to the
     executable (`PLUGIN_DIR=../lib/protosim/plugins`), so `/usr/bin/protosim`
     looks in `/usr/lib/protosim/plugins/`.
   - `PROTOSIM_PLUGIN_DIR` may point elsewhere, as an absolute path, for
     development and tests.
3. **Checks, in order.** A plugin that fails any of them is unloaded and
   skipped, with one line on stderr; it never stops the run.
   - The library loads.
   - `protosim_plugin_v1` exists.
   - The magic matches, the ABI is equal, and the size is at least the known
     size.
   - `name` is unique.
   - `init` returns a backend whose own `abi`/`size` check out.
4. **What changes for the user.** `--target` and `probe()` work as today,
   over built-in and loaded backends together. ELF machine ids come from the
   descriptors, not from code. `--version` lists every backend with its
   revision, licence and file path.
5. **Regression gate.** Every protosim test, and every protocircuit lesson
   trace, must stay byte-identical between the static build and the plugin
   build.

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

## Orders

| Order | Depends on | Acceptance gate | Status |
| --- | --- | --- | --- |
| PL01 | — | `protosim_plugin_t`, `protosim_host_t` and the `abi`/`size` header on `sim_backend_t`. Both backends register through descriptors while still linked statically. The alias table, ELF machine ids, `--version` and the usage text come from the descriptors. All tests are byte-identical. | Open |
| PL02 | PL01 | The backends read nothing from the executable except through `protosim_host_t`. The AVR-only modules (`debug`, `profiling`, `reset`, `uart_pty`/`uart_com`, the GDB stub) and the Bramble adapters (`bramble_*`) compile as part of their backend. | Open |
| PL03 | PL02 | The loader: `plugins/` beside the executable, the checks above, `PROTOSIM_PLUGIN_DIR`, and `--version` listing. `make PLUGINS=1` builds `plugins/simavr.so` and `plugins/bramble.so` with `-fvisibility=hidden`, and `bin/protosim` with no simulator linked. The protosim tests pass with both builds. | Open |
| PL04 | PL01 | Circuit operations on `sim_backend_t`: SPI, I2C and UART attach, `pwm_state` and `supply_mv`. protocircuit's `avr_pwm.c`, `bus_avr.c` and `bus_rp.c` move into the plugins or onto these operations, and `bus.c` and `worker.c` stop comparing backend identity. All protocircuit lesson traces are byte-identical. | Open |
| PL05 | PL03, PL04 | `protosim_extension_t`. protocircuit's worker loads as an extension into a stock `protosim`. protosim drops `PROTOSIM_CIRCUIT` from `protosim.c`, `uart_replay.c` and `uart_replay.h`. | Open |
| PL06 | PL03 | Windows x64 and Arm64: `LoadLibraryW`, `.dll` plugins, the same tests in the Native Windows workflow. | Open |
| PL07 | PL03 | Linux packages build with `PLUGIN_DIR=../lib/protosim/plugins` and ship the plugins there. The release checks the plugin revisions. | Open |
| PL08 | PL03 | An AVR core of our own, based on Protoduino, as a third plugin, compared with simavr on the AVR tests. | Open, own campaign |

## Open questions

- **Q1:** Does "correct signature" mean the ABI descriptor check (A), or also
  a cryptographic signature (B)? If B, for protosim, protocircuit or both, and
  are unsigned plugins refused or only flagged?
- **Q2:** Should a default protosim build keep simavr and Bramble linked in,
  with plugins optional (proposed), or ship plugins only?
- **Q3:** Should the simavr plugin be published from protosim's releases, so
  protocircuit can load it without distributing it?
