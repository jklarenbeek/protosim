/*
    toolchain_avrgcc.c
    The avr-gcc toolchain plugin (plugins/avr-gcc.so). It runs the
    installed avr-gcc, or arduino-cli for an Arduino sketch, as a separate
    program and links none of it: the compiler's licence stays with the
    compiler. AVR_GCC and ARDUINO_CLI name other executables.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <ftw.h>
#include <limits.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#include "protosim_plugin.h"
#include "version.h"

#ifdef __APPLE__
/* A macOS library cannot link environ directly. */
#include <crt_externs.h>
#define environ (*_NSGetEnviron())
#else
extern char **environ;
#endif

static const char *tool(const char *variable, const char *fallback) {
  const char *value = getenv(variable);
  return value && *value ? value : fallback;
}

/* argv with its output on stderr, so that protosim's stdout stays the
   run's. The exit status, or -1 when it could not run. */
static int run(char *const argv[]) {
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, STDERR_FILENO, STDOUT_FILENO);
  pid_t pid;
  int rc = posix_spawnp(&pid, argv[0], &actions, NULL, argv, environ);
  posix_spawn_file_actions_destroy(&actions);
  if (rc) {
    fprintf(stderr, "avr-gcc toolchain: cannot run %s: %s\n", argv[0], strerror(rc));
    return -1;
  }
  int status;
  while (waitpid(pid, &status, 0) < 0)
    if (errno != EINTR) return -1;
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* the first line argv prints, or "" when it does not run */
static void first_line(char *const argv[], char *out, size_t size) {
  *out = 0;
  int pipefd[2];
  if (pipe(pipefd)) return;
  posix_spawn_file_actions_t actions;
  posix_spawn_file_actions_init(&actions);
  posix_spawn_file_actions_adddup2(&actions, pipefd[1], STDOUT_FILENO);
  posix_spawn_file_actions_addopen(&actions, STDERR_FILENO, "/dev/null", 1 /* O_WRONLY */, 0);
  posix_spawn_file_actions_addclose(&actions, pipefd[0]);
  pid_t pid;
  int rc = posix_spawnp(&pid, argv[0], &actions, NULL, argv, environ);
  posix_spawn_file_actions_destroy(&actions);
  close(pipefd[1]);
  if (!rc) {
    size_t n = 0;
    ssize_t got;
    char buf[256];
    while ((got = read(pipefd[0], buf, sizeof(buf))) > 0)
      for (ssize_t i = 0; i < got && n + 1 < size; i++) out[n++] = buf[i];
    out[n] = 0;
    out[strcspn(out, "\r\n")] = 0;
    int status;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {
    }
    if (!WIFEXITED(status) || WEXITSTATUS(status)) *out = 0;
  }
  close(pipefd[0]);
}

static const char *describe(void) {
  static char text[256];
  char gcc[96], cli[96];
  first_line((char *const[]){(char *)tool("AVR_GCC", "avr-gcc"), "-dumpversion", NULL}, gcc, sizeof(gcc));
  first_line((char *const[]){(char *)tool("ARDUINO_CLI", "arduino-cli"), "version", NULL}, cli, sizeof(cli));
  if (*gcc)
    snprintf(text, sizeof(text), "%s %s", tool("AVR_GCC", "avr-gcc"), gcc);
  else
    snprintf(text, sizeof(text), "%s not found (install avr-gcc and avr-libc, or set AVR_GCC)", tool("AVR_GCC", "avr-gcc"));
  size_t n = strlen(text);
  /* "arduino-cli  Version: 1.4.1 Commit: ..." */
  char *v = strstr(cli, "Version: ");
  if (v) {
    v += strlen("Version: ");
    v[strcspn(v, " ")] = 0;
  }
  if (*cli)
    snprintf(text + n, sizeof(text) - n, "; .ino through arduino-cli %s", v ? v : cli);
  else
    snprintf(text + n, sizeof(text) - n, "; .ino needs arduino-cli with the arduino:avr core");
  return text;
}

static int ends_with(const char *s, const char *tail) {
  size_t a = strlen(s), b = strlen(tail);
  return a >= b && !strcmp(s + a - b, tail);
}

static int copy_file(const char *from, const char *to) {
  FILE *in = fopen(from, "rb");
  if (!in) return -1;
  FILE *out = fopen(to, "wb");
  if (!out) {
    fclose(in);
    return -1;
  }
  char buf[8192];
  size_t n;
  int ok = 1;
  while ((n = fread(buf, 1, sizeof(buf), in)) > 0)
    if (fwrite(buf, 1, n, out) != n) ok = 0;
  if (ferror(in)) ok = 0;
  fclose(in);
  if (fclose(out)) ok = 0;
  return ok ? 0 : -1;
}

static int remove_entry(const char *path, const struct stat *st, int flag, struct FTW *ftw) {
  (void)st, (void)flag, (void)ftw;
  return remove(path);
}

/* the boards of arduino:avr, by part */
static const char *board(const char *target) {
  if (!strcmp(target, "atmega328p")) return "arduino:avr:uno";
  if (!strcmp(target, "atmega2560")) return "arduino:avr:mega:cpu=atmega2560";
  if (!strcmp(target, "atmega32u4")) return "arduino:avr:leonardo";
  return NULL;
}

static int build_sketch(const char *source, const char *target, uint32_t hz, const char *out) {
  const char *fqbn = board(target);
  if (!fqbn) {
    fprintf(stderr, "avr-gcc toolchain: arduino:avr has no board for %s; build a .c file instead\n", target);
    return 1;
  }
  if (hz != 16000000u) {
    fprintf(stderr, "avr-gcc toolchain: the arduino:avr boards run at 16 MHz; leave out -f\n");
    return 1;
  }
  /* arduino-cli wants the sketch in a folder of its own name */
  const char *base = strrchr(source, '/');
  base = base ? base + 1 : source;
  char stem[NAME_MAX + 1];
  snprintf(stem, sizeof(stem), "%.*s", (int)(strlen(base) - 4), base);
  for (char *c = stem; *c; c++)
    if (!(*c >= 'a' && *c <= 'z') && !(*c >= 'A' && *c <= 'Z') && !(*c >= '0' && *c <= '9') && *c != '_') *c = '_';
  if (!*stem) snprintf(stem, sizeof(stem), "sketch");

  const char *tmp = getenv("TMPDIR");
  /* short paths: a temporary folder, the sketch's name and a suffix */
  char dir[PATH_MAX / 4], sketch[PATH_MAX / 2], ino[PATH_MAX], output[PATH_MAX / 2], elf[PATH_MAX];
  if (snprintf(dir, sizeof(dir), "%s/protosim-ino-XXXXXX", tmp && *tmp ? tmp : "/tmp") >= (int)sizeof(dir) || !mkdtemp(dir)) {
    fprintf(stderr, "avr-gcc toolchain: no temporary folder: %s\n", strerror(errno));
    return 1;
  }
  snprintf(sketch, sizeof(sketch), "%.*s/%.*s", (int)(sizeof(dir) - 1), dir, NAME_MAX, stem);
  snprintf(ino, sizeof(ino), "%.*s/%.*s.ino", (int)(sizeof(sketch) - 1), sketch, NAME_MAX, stem);
  snprintf(output, sizeof(output), "%.*s/out", (int)(sizeof(dir) - 1), dir);
  snprintf(elf, sizeof(elf), "%.*s/%.*s.ino.elf", (int)(sizeof(output) - 1), output, NAME_MAX, stem);
  int status = 1;
  if (mkdir(sketch, 0700) || copy_file(source, ino)) {
    fprintf(stderr, "avr-gcc toolchain: cannot copy %s: %s\n", source, strerror(errno));
  } else {
    char *argv[] = {(char *)tool("ARDUINO_CLI", "arduino-cli"), "compile", "--fqbn", (char *)fqbn,
                    "--output-dir", output, sketch, NULL};
    if (run(argv) == 0 && copy_file(elf, out) == 0) status = 0;
  }
  nftw(dir, remove_entry, 16, FTW_DEPTH | FTW_PHYS);
  return status;
}

static int build(const char *const *sources, int count, const char *target, uint32_t hz, const char *out) {
  if (count < 1 || count > 64) return 1;
  for (int i = 0; i < count; i++)
    if (ends_with(sources[i], ".ino")) {
      if (count != 1) {
        fprintf(stderr, "avr-gcc toolchain: build one .ino sketch at a time\n");
        return 1;
      }
      return build_sketch(sources[0], target, hz, out);
    }
  char mmcu[64], fcpu[64];
  snprintf(mmcu, sizeof(mmcu), "-mmcu=%s", target);
  snprintf(fcpu, sizeof(fcpu), "-DF_CPU=%luUL", (unsigned long)hz);
  char *argv[80];
  int n = 0;
  argv[n++] = (char *)tool("AVR_GCC", "avr-gcc");
  argv[n++] = mmcu;
  argv[n++] = fcpu;
  argv[n++] = "-Os";
  argv[n++] = "-g";
  argv[n++] = "-o";
  argv[n++] = (char *)out;
  for (int i = 0; i < count; i++) argv[n++] = (char *)sources[i];
  argv[n] = NULL;
  return run(argv) == 0 ? 0 : 1;
}

static const char *const extensions[] = {".c", ".cpp", ".cc", ".S", ".ino", NULL};
/* parts both avr-gcc and simavr know; the first is the default */
static const char *const targets[] = {"atmega328p", "atmega168", "atmega88", "atmega2560", "atmega1280", "atmega644p",
                                      "atmega1284p", "atmega32u4", "attiny85", "attiny84", "attiny2313", NULL};

static const protosim_toolchain_t toolchain = {
    .abi = PROTOSIM_TOOLCHAIN_ABI,
    .size = sizeof(protosim_toolchain_t),
    .extensions = extensions,
    .targets = targets,
    .describe = describe,
    .build = build,
};

static const protosim_toolchain_t *avrgcc_toolchain(const protosim_host_t *host) {
  (void)host;
  return &toolchain;
}

static const protosim_plugin_t plugin = {
    .magic = PROTOSIM_PLUGIN_MAGIC,
    .abi = PROTOSIM_PLUGIN_ABI,
    .size = sizeof(protosim_plugin_t),
    .name = "avr-gcc",
    .revision = PROTOSIM_VERSION,
    .licence = "MIT",
    .toolchain = avrgcc_toolchain,
};

PROTOSIM_PLUGIN_EXPORT const protosim_plugin_t *protosim_plugin_v1(void) { return &plugin; }
