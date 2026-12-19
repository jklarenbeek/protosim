#ifndef PROTOSIM_PLUGIN_H
#define PROTOSIM_PLUGIN_H

/* ═══════════════════════════════════════════════════════════════
   Plugins

   A plugin is a shared library in the plugins folder beside the
   executable (bin/plugins/simavr.so). protosim loads every one it finds at
   startup, calls its one export, protosim_plugin_v1, and uses it only
   when the descriptor checks out: the magic, the ABI, a size at least as
   large as this header's struct, a name no other plugin or built-in
   backend has, and tables that pass the same checks. A plugin that fails
   is unloaded with one line on stderr; it never stops the run.

   A plugin offers a backend (an emulator), a toolchain (a compiler that
   turns source files into firmware), or both. Backends linked into the
   executable use the same descriptor, so the driver treats them alike.

   A plugin imports nothing from the executable: the shared options and
   services it needs come in protosim_host_t. Plugins are linked with
   -z defs, so the linker proves that.
   ═══════════════════════════════════════════════════════════════ */

#include <stdint.h>
#include "sim.h"
#include "stimulus.h"

#define PROTOSIM_PLUGIN_MAGIC 0x504d5350u /* "PSMP" */
#define PROTOSIM_PLUGIN_ABI 1
#define PROTOSIM_HOST_ABI 1
#define PROTOSIM_TOOLCHAIN_ABI 1
#define PROTOSIM_PLUGIN_SYMBOL "protosim_plugin_v1"

/* What the executable lends a plugin. Pointers to options stay valid for
   the run and are read when needed: the command line is parsed after the
   plugins are loaded. */
typedef struct protosim_host {
  uint16_t abi;  /* PROTOSIM_HOST_ABI */
  uint16_t size; /* sizeof(protosim_host_t) */
  const int *verbose;
  const int *warp;     /* --warp */
  const int *wait_tcp; /* --wait-tcp */
  const double *run_ms; /* --run-ms, 0 for none */
  int (*uart_headless)(void);
  /* the --soft-uart line, which stimulus.c drives */
  int (*has_soft_uart)(void);
  void (*soft_uart_bridge)(const stimulus_bridge_t *bridge);
  void (*soft_uart_put)(uint8_t byte);
} protosim_host_t;

/* A compiler. It runs an installed tool as a separate program, so the
   plugin links none of it. */
typedef struct protosim_toolchain {
  uint16_t abi;  /* PROTOSIM_TOOLCHAIN_ABI */
  uint16_t size; /* sizeof(protosim_toolchain_t) */
  const char *const *extensions; /* ".c", ".ino", ...; NULL-terminated */
  const char *const *targets;    /* the -m names it builds for; the first is the default */
  /* the tool it runs and its version, or why it is unavailable: for --version */
  const char *(*describe)(void);
  /* sources for target at hz into the ELF file out. The tool's messages go
     to stderr. 0 when it built. */
  int (*build)(const char *const *sources, int count, const char *target, uint32_t hz, const char *out);
} protosim_toolchain_t;

typedef struct protosim_plugin {
  uint32_t magic; /* PROTOSIM_PLUGIN_MAGIC */
  uint16_t abi;   /* PROTOSIM_PLUGIN_ABI */
  uint16_t size;  /* sizeof(protosim_plugin_t) */
  const char *name;     /* "simavr", "bramble", "avr-gcc" */
  const char *revision; /* upstream commit or version, for --version */
  const char *licence;  /* SPDX: "GPL-3.0-or-later", "MIT" */
  const char *const *targets; /* --target names for its backend; NULL-terminated, or NULL */
  /* Both are called once, at startup, for every plugin, and only return a
     table: no allocation and no other work until start() or build(). */
  const sim_backend_t *(*backend)(const protosim_host_t *host);
  const protosim_toolchain_t *(*toolchain)(const protosim_host_t *host);
} protosim_plugin_t;

typedef const protosim_plugin_t *(*protosim_plugin_entry)(void);

#if defined(_WIN32)
#define PROTOSIM_PLUGIN_EXPORT __declspec(dllexport)
#else
#define PROTOSIM_PLUGIN_EXPORT __attribute__((visibility("default")))
#endif

/* The built-in descriptors. Each backend file defines its own; a plugin
   library returns it from protosim_plugin_v1 (src/plugin_*.c). */
extern const protosim_plugin_t protosim_plugin_simavr;
extern const protosim_plugin_t protosim_plugin_bramble;

#endif /* PROTOSIM_PLUGIN_H */
