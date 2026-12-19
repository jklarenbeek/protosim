/*
    plugins.c
    The built-in backends and the plugins in the folder beside the
    executable, checked and kept in one list (protosim_plugin.h).
 */

#ifndef _WIN32
#define _GNU_SOURCE
#endif

#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plugins.h"

#ifndef _WIN32
#include <dirent.h>
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

/* the folder of plugins, relative to the executable's folder */
#ifndef PROTOSIM_PLUGIN_DIR
#define PROTOSIM_PLUGIN_DIR "plugins"
#endif
#define MAX_PLUGINS 32

extern int verbose;
extern int opt_warp;
extern int opt_wait_tcp;
extern double opt_run_ms;
int sim_uart_headless(void);

static const protosim_host_t host = {
    .abi = PROTOSIM_HOST_ABI,
    .size = sizeof(protosim_host_t),
    .verbose = &verbose,
    .warp = &opt_warp,
    .wait_tcp = &opt_wait_tcp,
    .run_ms = &opt_run_ms,
    .uart_headless = sim_uart_headless,
    .has_soft_uart = stimulus_has_soft_uart,
    .soft_uart_bridge = stimulus_soft_uart_bridge,
    .soft_uart_put = stimulus_soft_uart_put,
};

typedef struct {
  const protosim_plugin_t *plugin;
  const char *path; /* NULL when built in */
  const sim_backend_t *backend;
  const protosim_toolchain_t *toolchain;
} entry_t;

static entry_t entries[MAX_PLUGINS];
static int count;
static char folder[PATH_MAX];

/* Built in when linked: a plugin build leaves the emulators out. */
static const protosim_plugin_t *const builtins[] = {
#ifdef PROTOSIM_SIMAVR
    &protosim_plugin_simavr,
#endif
#ifdef PROTOSIM_BRAMBLE
    &protosim_plugin_bramble,
#endif
    NULL,
};

static void skip(const char *path, const char *why, ...) {
  va_list ap;
  va_start(ap, why);
  fprintf(stderr, "protosim: plugin %s skipped: ", path);
  vfprintf(stderr, why, ap);
  fputc('\n', stderr);
  va_end(ap);
}

static int listed(const char *const *list) {
  if (!list) return 0;
  for (int i = 0; i < 64; i++)
    if (!list[i]) return 1;
  return 0; /* not terminated within reason */
}

/* 1 when added. path is NULL for a built-in, whose failure is a bug. */
static int add(const protosim_plugin_t *p, const char *path) {
  const char *where = path ? path : "(built in)";
  if (!p) return skip(where, "no descriptor"), 0;
  if (p->magic != PROTOSIM_PLUGIN_MAGIC) return skip(where, "not a protosim plugin"), 0;
  if (p->abi != PROTOSIM_PLUGIN_ABI) return skip(where, "plugin ABI %u, this protosim has %u", p->abi, PROTOSIM_PLUGIN_ABI), 0;
  if (p->size < sizeof(protosim_plugin_t)) return skip(where, "descriptor too small"), 0;
  if (!p->name || !*p->name || !p->revision || !p->licence) return skip(where, "incomplete descriptor"), 0;
  if (!p->backend && !p->toolchain) return skip(where, "offers neither a backend nor a toolchain"), 0;
  if (p->targets && !listed(p->targets)) return skip(where, "unterminated target list"), 0;
  for (int i = 0; i < count; i++)
    if (!strcmp(entries[i].plugin->name, p->name))
      return skip(where, "%s is already %s", p->name, entries[i].path ? entries[i].path : "built in"), 0;
  if (count == MAX_PLUGINS) return skip(where, "more than %d plugins", MAX_PLUGINS), 0;

  entry_t e = {p, path, NULL, NULL};
  if (p->backend) {
    e.backend = p->backend(&host);
    const sim_backend_t *b = e.backend;
    if (!b || b->abi != SIM_BACKEND_ABI || b->size < sizeof(sim_backend_t))
      return skip(where, "backend table missing or from another ABI"), 0;
    if (!b->name || !b->chips || !b->probe || !b->arg || !b->supports || !b->start)
      return skip(where, "backend table incomplete"), 0;
  }
  if (p->toolchain) {
    e.toolchain = p->toolchain(&host);
    const protosim_toolchain_t *t = e.toolchain;
    if (!t || t->abi != PROTOSIM_TOOLCHAIN_ABI || t->size < sizeof(protosim_toolchain_t))
      return skip(where, "toolchain table missing or from another ABI"), 0;
    if (!listed(t->extensions) || !listed(t->targets) || !t->targets[0] || !t->describe || !t->build)
      return skip(where, "toolchain table incomplete"), 0;
  }
  entries[count++] = e;
  return 1;
}

#ifndef _WIN32
/* The executable's own folder, never the current directory or PATH. */
static int executable_folder(char *out, size_t size) {
  char path[PATH_MAX];
#ifdef __APPLE__
  uint32_t n = sizeof(path);
  if (_NSGetExecutablePath(path, &n)) return 0;
  char real[PATH_MAX];
  if (!realpath(path, real)) return 0;
  snprintf(path, sizeof(path), "%s", real);
#else
  ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
  if (n <= 0) return 0;
  path[n] = 0;
#endif
  char *slash = strrchr(path, '/');
  if (!slash) return 0;
  *slash = 0;
  return snprintf(out, size, "%s", path) < (int)size;
}

static int is_library(const char *name) {
  size_t n = strlen(name);
#ifdef __APPLE__
  return n > 6 && !strcmp(name + n - 6, ".dylib");
#else
  return n > 3 && !strcmp(name + n - 3, ".so");
#endif
}

static int by_name(const struct dirent **a, const struct dirent **b) { return strcmp((*a)->d_name, (*b)->d_name); }
static int library_entry(const struct dirent *d) { return d->d_name[0] != '.' && is_library(d->d_name); }

static void load_folder(void) {
  const char *env = getenv("PROTOSIM_PLUGIN_DIR");
  char base[PATH_MAX];
  if (env && *env) {
    if (env[0] != '/') {
      fprintf(stderr, "protosim: PROTOSIM_PLUGIN_DIR must be an absolute path; plugins not loaded\n");
      return;
    }
    snprintf(folder, sizeof(folder), "%s", env);
  } else if (executable_folder(base, sizeof(base))) {
    if (snprintf(folder, sizeof(folder), "%s/%s", base, PROTOSIM_PLUGIN_DIR) >= (int)sizeof(folder)) {
      *folder = 0;
      return;
    }
    /* Installed as <prefix>/bin/protosim: <prefix>/lib/protosim/plugins. */
    size_t n = strlen(base);
    struct stat st;
    if (stat(folder, &st) && n >= 4 && !strcmp(base + n - 4, "/bin")) {
      char installed[PATH_MAX];
      base[n - 4] = 0;
      if (snprintf(installed, sizeof(installed), "%s/lib/protosim/%s", base, PROTOSIM_PLUGIN_DIR) < (int)sizeof(installed) &&
          !stat(installed, &st))
        snprintf(folder, sizeof(folder), "%s", installed);
    }
  } else
    return;

  struct dirent **list;
  int n = scandir(folder, &list, library_entry, by_name);
  if (n < 0) return; /* no plugins folder: built-ins only */
  for (int i = 0; i < n; i++) {
    char path[PATH_MAX];
    if (snprintf(path, sizeof(path), "%s/%s", folder, list[i]->d_name) >= (int)sizeof(path)) {
      free(list[i]);
      continue;
    }
    free(list[i]);
    void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) {
      skip(path, "%s", dlerror());
      continue;
    }
    protosim_plugin_entry entry;
    *(void **)&entry = dlsym(lib, PROTOSIM_PLUGIN_SYMBOL);
    if (!entry) {
      skip(path, "no %s", PROTOSIM_PLUGIN_SYMBOL);
      dlclose(lib);
      continue;
    }
    if (!add(entry(), strdup(path))) dlclose(lib);
  }
  free(list);
}
#endif

void plugins_load(void) {
  static int loaded;
  if (loaded++) return;
  for (int i = 0; builtins[i]; i++)
    if (!add(builtins[i], NULL)) exit(70);
#ifndef _WIN32
  load_folder();
#endif
}

const char *plugins_folder(void) { return folder; }

const sim_backend_t *plugins_backend_named(const char *name) {
  for (int i = 0; i < count; i++) {
    if (!entries[i].backend) continue;
    if (!strcmp(entries[i].plugin->name, name)) return entries[i].backend;
    for (const char *const *t = entries[i].plugin->targets; t && *t; t++)
      if (!strcmp(*t, name)) return entries[i].backend;
  }
  return NULL;
}

const sim_backend_t *plugins_probe(const char *path) {
  for (int i = 0; i < count; i++)
    if (entries[i].backend && entries[i].backend->probe(path)) return entries[i].backend;
  return NULL;
}

const sim_backend_t *plugins_fallback(void) { return plugins_backend_named("simavr"); }

int plugins_has_backend(const char *name) { return plugins_backend_named(name) != NULL; }

int plugins_has_toolchain(void) {
  for (int i = 0; i < count; i++)
    if (entries[i].toolchain) return 1;
  return 0;
}

static const char *extension(const char *path) {
  const char *slash = strrchr(path, '/');
#ifdef _WIN32
  const char *back = strrchr(path, '\\');
  if (back && (!slash || back > slash)) slash = back;
#endif
  const char *dot = strrchr(slash ? slash + 1 : path, '.');
  return dot ? dot : "";
}

const protosim_toolchain_t *plugins_toolchain_for(const char *path, const char **name) {
  const char *ext = extension(path);
  for (int i = 0; i < count; i++) {
    if (!entries[i].toolchain) continue;
    for (const char *const *e = entries[i].toolchain->extensions; *e; e++)
      if (!strcmp(*e, ext)) {
        if (name) *name = entries[i].plugin->name;
        return entries[i].toolchain;
      }
  }
  return NULL;
}

void plugins_usage(FILE *out) {
  for (int i = 0; i < count; i++)
    if (entries[i].backend) fprintf(out, "  %-22s %s\n", entries[i].backend->name, entries[i].backend->chips);
}

void plugins_versions(FILE *out) {
  for (int i = 0; i < count; i++) {
    const entry_t *e = &entries[i];
    if (e->backend) {
      fprintf(out, "%s %s", e->plugin->name, e->plugin->revision);
      if (e->path) fprintf(out, " (plugin %s, %s)", e->path, e->plugin->licence);
      fputc('\n', out);
    }
  }
  for (int i = 0; i < count; i++) {
    const entry_t *e = &entries[i];
    if (e->toolchain) {
      fprintf(out, "toolchain %s %s: %s", e->plugin->name, e->plugin->revision, e->toolchain->describe());
      if (e->path) fprintf(out, " (plugin %s, %s)", e->path, e->plugin->licence);
      fputc('\n', out);
    }
  }
}
