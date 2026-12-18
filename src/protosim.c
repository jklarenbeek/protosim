/*
    protosim.c
    Runs firmware for Protoduino on an emulator, with a PTY or files for
    its UART: simavr for AVR parts, Bramble for the RP2040 and RP2350.
    This file is the driver: the options all targets share, the loop and
    the shared reports. What a target needs is in sim.h.
 */

#ifdef _WIN32
#define PROTOSIM_BUILD 1
#endif

#include <errno.h>
#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sim.h"
#include "stimulus.h"
#include "uart_replay.h"
#include "version.h"
/* Circuit hooks. Protosim no longer builds them: protocircuit compiles this
 * file with PROTOSIM_CIRCUIT and its own circuit.h. They stay until a plugin
 * interface replaces them. */
#ifdef PROTOSIM_CIRCUIT
#include "circuit.h"
#include "worker.h"
static const char *opt_circuit, *opt_trace;
static bool opt_flow, opt_console, opt_replay;
#endif

/* ═══════════════════════════════════════════════════════════════
   Shared options
   ═══════════════════════════════════════════════════════════════ */

const sim_backend_t *sim = NULL;

int verbose = 0;
long opt_max_steps = 0;
char *opt_uart0_in = NULL;
static const char *opt_uart0_file;
static uint32_t opt_uart0_baud;
char *opt_uart0_out = NULL;
char *opt_exit_on_uart = NULL;
int opt_wait_tcp = 0;
int opt_warp = 0;      /* a sleeping part costs no real time */
double opt_run_ms = 0; /* stop after this much simulated time; 0: run on */

int sim_uart_headless(void) {
#ifdef PROTOSIM_CIRCUIT
  if (opt_circuit) return 1;
#endif
  return opt_uart0_in || opt_uart0_file || opt_uart0_out || opt_exit_on_uart;
}

/* SIGTERM ends the run like the end of --run-ms: reports are still written */
static volatile sig_atomic_t stop_requested = 0;
static void on_stop_signal(int sig) { stop_requested = sig; }

/* ═══════════════════════════════════════════════════════════════
   Choosing the target
   ═══════════════════════════════════════════════════════════════ */

static const sim_backend_t *const backends[] = {
    &sim_backend_avr,
#ifdef PROTOSIM_BRAMBLE
    &sim_backend_bramble,
#endif
};
#define N_BACKENDS (sizeof(backends) / sizeof(backends[0]))

/* --target names a backend, or a chip family it runs */
static const sim_backend_t *backend_named(const char *name) {
  if (!strcmp(name, "avr") || !strcmp(name, "simavr")) return &sim_backend_avr;
#ifdef PROTOSIM_BRAMBLE
  if (!strcmp(name, "bramble") || !strcmp(name, "rp2040") || !strcmp(name, "rp2350")) return &sim_backend_bramble;
#endif
  return NULL;
}

static void version(void) {
  printf("protosim %s (revision %s)\nsimavr %s\n", PROTOSIM_VERSION, PROTOSIM_REVISION, SIMAVR_REVISION);
#ifdef PROTOSIM_BRAMBLE
  printf("bramble %s\n", BRAMBLE_REVISION);
#else
  printf("bramble disabled\n");
#endif
}

static void usage(FILE *out, const char *self) {
#ifdef PROTOSIM_CIRCUIT
  fprintf(out, "  --circuit-replay      Send the UTF-8 lesson input on UART0 at the lesson baud rate\n");
  fprintf(out, "  --circuit-console     Accept paced UART0 input from the local circuit editor\n");
  fprintf(out, "  --circuit-flow        Include signed branch amperes and UART0 events in the trace\n");
  fprintf(out, "Circuit: %s --circuit-check FILE [--save FILE]\n", self);
  fprintf(out, "  --circuit FILE [--circuit-trace NEW_FILE]   Attach a schematic and record net voltages\n");
#endif
  fprintf(out,
          "Usage: %s <firmware.elf|hex|ihex|uf2> [options]\n"
          "       %s --help | --version\n"
          "\nTargets (chosen by the file; --target to choose yourself):\n",
          self, self);
  for (unsigned i = 0; i < N_BACKENDS; i++) fprintf(out, "  %-22s %s\n", backends[i]->name, backends[i]->chips);
#ifndef PROTOSIM_BRAMBLE
  fprintf(out, "  %-22s RP2040 and RP2350: not in this build (make BRAMBLE=1)\n", "bramble");
#endif
  fprintf(
      out,
      "  --target <name>        avr | rp2040 | rp2350 (or the backend: simavr | bramble)\n"
      "\nCore options:\n"
      "  -m <mcu>               MCU type (default: atmega328p; on Bramble: rp2040 or rp2350, by the file)\n"
      "  -f <freq>              CPU frequency Hz (default: 16000000; on Bramble: 125 MHz, 150 MHz on the RP2350)\n"
      "  -d                     Enable AVR GDB on 127.0.0.1:1234\n"
      "  --gdb-port <port>      Enable AVR GDB on another loopback port (0 selects a free port)\n"
      "  -v                     Verbose simavr output\n"
      "  --core-skew <n>:<m>    RP2040/RP2350: core 0 takes n steps, then core 1 m (default 1:1)\n"
      "  --bootloader <file>    Overlay .hex, .ihex or .elf flash ranges\n"
      "                         and start at the lowest bootloader address.\n"
      "\nReset:\n"
      "  --reset-cause <cause>  Cause the first start reports in MCUSR (default: power)\n"
      "  --reset-at <ms>[:cause] Reset at that simulated time; repeatable (default cause: pin)\n"
      "                         cause: power | pin | brownout | watchdog\n"
      "  --reset-vector <addr>  Even byte address in flash, e.g. 0x7800 for a boot section\n"
      "                         (default: 0, or the entry of --bootloader)\n"
      "  SIGUSR1 / SIGUSR2      Pull the reset pin / cycle the power of a running simulation\n"
      "\nPins and analog inputs (times are simulated ms; a pin is a port and a bit, B3, or GP25):\n"
      "  --soft-uart <rx>,<tx>[,<baud>[,<gap>]]\n"
      "                         A serial line on two pins, on the PTY in place of UART0, for parts\n"
      "                         without a USART: B0,B1,9600. <rx> is where the part receives.\n"
      "                         <gap>: idle bit times between two bytes to the part (default 20)\n"
      "  --pin-set <pin>:<0|1>[@<ms>]   Level of an input pin, from the start or from a time\n"
      "  --pin-wave <pin>:<period>[:<from>[:<to>]]\n"
      "                         Square wave into a pin, e.g. a heartbeat: B2:100:0:5000\n"
      "  --pin-pull <pin>:<0|1> External pull on a pin: what an open-drain output reads when released\n"
      "  --pin-log <pin>        Print every change of a pin\n"
      "  --pin-duty <pin>[:<window>]    Print the share of time a pin is high, per window (default 100 ms)\n"
      "  --adc <ch|temp>:<mV>[@<ms>]    Voltage at an ADC input, from the start or from a time\n"
      "  --vcc <mV>[@<ms>]      Supply voltage, as the ADC sees it\n"
      "  --warp                 A sleeping part, or one that polls its UART, costs no real time\n"
      "  --run-ms <ms>          Stop after this much simulated time\n"
      "  --dump-eeprom <addr:len>       Print that part of EEPROM when the run ends\n"
      "\nLLM Debug tools:\n"
      "  -b <addr|symbol>       Breakpoint at hex addr or ELF symbol\n"
      "  -w <addr:sz:name>      Watch 1 to 4 data bytes at breakpoints\n"
      "  --dump-regs            Dump all 32 CPU registers at each breakpoint\n"
      "  --dump-sram <addr:len> Hex+ASCII SRAM dump at each breakpoint\n"
      "  --max-steps <n>        Exit after N steps (prevents hangs)\n"
      "  -t <n>                 Trace: print PC + watches every N cycles\n"
      "  -s                     Single-step: print PC for every instruction\n"
      "\nTesting & CI tools:\n"
      "  --uart0-in <string>    Inject literal string to UART0 RX\n"
      "  --uart0-in-file <file> Replay raw bytes, including NUL, instead of a string\n"
      "  --uart0-baud <baud>    Pace replay as 8N1 (default: one byte per ms)\n"
      "  --uart0-out <file>     Capture UART0 TX to file (bypasses TCP)\n"
      "  --exit-on-uart <str>   Exit successfully when exact string is printed\n"
      "  --wait-tcp             Wait for TCP client before starting simulation\n"
      "\nLLM Profiling tools (ELF only):\n"
      "  --coverage             AVR symbol, word and estimated instruction coverage\n"
      "  --profile              AVR self cycles and interrupt totals\n"
      "  --callgraph            AVR call edges excluding interrupt time\n"
      "  --profile-out <file>   Write profiling reports to file\n"
      "\nOn the RP2040 and RP2350 the reset, bootloader, EEPROM, soft line, supply, profiling\n"
      "and breakpoint options are not served; protosim says so and stops.\n");
}

/* Values such as a literal UART token may themselves spell --target. */
static int takes_value(const char *option) {
  static const char *const names[] = {
#ifdef PROTOSIM_CIRCUIT
    "--circuit", "--circuit-trace",
#endif
    "-m", "-f", "-b", "-w", "-t", "--gdb-port", "--core-skew", "--bootloader",
    "--reset-cause", "--reset-at", "--reset-vector", "--soft-uart", "--pin-set",
    "--pin-wave", "--pin-pull", "--pin-log", "--pin-duty", "--adc", "--vcc",
    "--run-ms", "--dump-eeprom", "--dump-sram", "--max-steps", "--uart0-in",
    "--uart0-in-file", "--uart0-baud", "--uart0-out", "--exit-on-uart", "--profile-out"
  };
  for (size_t i = 0; i < sizeof(names) / sizeof(*names); ++i)
    if (!strcmp(option, names[i])) return 1;
  return 0;
}

static const sim_backend_t *choose_backend(int argc, char *argv[]) {
  const sim_backend_t *selected = NULL;
  for (int i = 2; i < argc; i++) {
    if (!strcmp(argv[i], "--target")) {
      if (selected || i + 1 >= argc) {
        fprintf(stderr, "ERROR: --target requires one target name\n");
        exit(1);
      }
      selected = backend_named(argv[++i]);
      if (!selected) {
        fprintf(stderr, "ERROR: --target %s: no such target in this build\n", argv[i]);
        exit(1);
      }
    } else if (takes_value(argv[i])) ++i;
  }
  if (selected) return selected;
  for (unsigned i = 0; i < N_BACKENDS; i++)
    if (backends[i]->probe(argv[1])) return backends[i];
  /* what it was before targets: an AVR */
  return &sim_backend_avr;
}

/* a shared option the target does not serve ends the run before it starts */
static void need_support(const char *option) {
  if (!sim->supports(option)) {
    fprintf(stderr, "ERROR: %s is not served on %s\n", option, sim->name);
    exit(1);
  }
}

static char *option_arg(int *index, int argc, char *argv[]) {
  if (*index + 1 >= argc) {
    fprintf(stderr, "ERROR: %s requires a value\n", argv[*index]);
    exit(1);
  }
  return argv[++*index];
}

static void parse_options(int argc, char *argv[]) {
  for (int i = 2; i < argc; i++) {
    if (!strcmp(argv[i], "--target")) {
      i++;
#ifdef PROTOSIM_CIRCUIT
    } else if (!strcmp(argv[i], "--circuit")) {
      opt_circuit = option_arg(&i, argc, argv);
    } else if (!strcmp(argv[i], "--circuit-replay")) {
      opt_replay = true;
    } else if (!strcmp(argv[i], "--circuit-console")) {
      opt_console = true;
    } else if (!strcmp(argv[i], "--circuit-flow")) {
      opt_flow = true;
    } else if (!strcmp(argv[i], "--circuit-trace")) {
      opt_trace = option_arg(&i, argc, argv);
#endif
    } else if (!strcmp(argv[i], "-v")) {
      verbose++;
    } else if (!strcmp(argv[i], "--max-steps")) {
      const char *arg = option_arg(&i, argc, argv);
      char *end;
      errno = 0;
      opt_max_steps = strtol(arg, &end, 10);
      if (errno || *arg < '0' || *arg > '9' || *end || opt_max_steps < 1) {
        fprintf(stderr, "ERROR: --max-steps requires a positive integer\n");
        exit(1);
      }
    } else if (!strcmp(argv[i], "--uart0-in")) {
      opt_uart0_in = option_arg(&i, argc, argv);
    } else if (!strcmp(argv[i], "--uart0-in-file")) {
      opt_uart0_file = option_arg(&i, argc, argv);
    } else if (!strcmp(argv[i], "--uart0-baud")) {
      const char *arg = option_arg(&i, argc, argv);
      char *end;
      errno = 0;
      unsigned long baud = strtoul(arg, &end, 10);
      if (errno || *arg < '0' || *arg > '9' || *end || !baud || baud > UINT32_MAX) {
        fprintf(stderr, "ERROR: --uart0-baud requires a positive integer\n");
        exit(1);
      }
      opt_uart0_baud = (uint32_t)baud;
    } else if (!strcmp(argv[i], "--uart0-out")) {
      opt_uart0_out = option_arg(&i, argc, argv);
    } else if (!strcmp(argv[i], "--exit-on-uart")) {
      opt_exit_on_uart = option_arg(&i, argc, argv);
    } else if (!strcmp(argv[i], "--wait-tcp")) {
      need_support(argv[i]);
      opt_wait_tcp = 1;
    } else if (!strcmp(argv[i], "--warp")) {
      opt_warp = 1;
    } else if (!strcmp(argv[i], "--run-ms")) {
      const char *arg = option_arg(&i, argc, argv);
      char *end;
      errno = 0;
      opt_run_ms = strtod(arg, &end);
      if (errno || *end || !isfinite(opt_run_ms) || opt_run_ms <= 0) {
        fprintf(stderr, "ERROR: --run-ms requires a positive duration\n");
        exit(1);
      }
    } else if (!strcmp(argv[i], "--soft-uart") || !strncmp(argv[i], "--pin-", 6) || !strcmp(argv[i], "--adc") ||
               !strcmp(argv[i], "--vcc")) {
      const char *name = argv[i];
      const char *value = i + 1 < argc ? argv[++i] : "";
      need_support(name);
      int r = !strcmp(name, "--soft-uart")  ? stimulus_soft_uart_arg(value)
              : !strcmp(name, "--pin-set")  ? stimulus_pin_set_arg(value)
              : !strcmp(name, "--pin-wave") ? stimulus_pin_wave_arg(value)
              : !strcmp(name, "--pin-pull") ? stimulus_pin_pull_arg(value)
              : !strcmp(name, "--pin-log")  ? stimulus_pin_log_arg(value)
              : !strcmp(name, "--pin-duty") ? stimulus_pin_duty_arg(value)
              : !strcmp(name, "--adc")      ? stimulus_adc_arg(value)
              : !strcmp(name, "--vcc")      ? stimulus_vcc_arg(value)
                                            : -1;
      if (r < 0) {
        fprintf(stderr, "ERROR: %s '%s' is not understood\n", name, value);
        exit(1);
      }
    } else {
      int r = sim->arg(&i, argc, argv);
      if (r < 0) exit(1);
      /* an option of another target */
      if (r == 0) {
        fprintf(stderr, "ERROR: %s is not served on %s\n", argv[i], sim->name);
        exit(1);
      }
    }
  }
}

/* ═══════════════════════════════════════════════════════════════
   main
   ═══════════════════════════════════════════════════════════════ */

/* Backend startup helpers can exit directly. Register one final record
   before selecting the backend, but never for help or version queries.
   The stop, the UART assertion and delivery of reports are independent. */
static const char *reason = "startup_error";
static const char *assertion = "not_run";
static uint64_t completed_steps, completed_cycles;
static int report_error, exit_code = 1;

static void print_result(void) {
  printf("[RESULT] {\"backend\":\"%s\",\"reason\":\"%s\",\"steps\":%" PRIu64
         ",\"cycles\":%" PRIu64 ",\"assertion\":\"%s\",\"uart_error\":%s,"
         "\"report_error\":%s,\"exit_code\":%d}\n",
         sim ? sim->name : "none", reason, completed_steps, completed_cycles, assertion,
         uart_replay_failed ? "true" : "false", report_error ? "true" : "false", exit_code);
}

#ifdef PROTOSIM_WEB
/* Each worker owns a fresh instance. Yield between complete backend steps,
   preserving the MCU clock and all peripheral and UART state. */
static uint64_t web_run_cycles;
double protosim_ms(void) { return sim_now_ms(); }
#endif

int main(int argc, char *argv[]) {
  setbuf(stdout, NULL);
  setbuf(stderr, NULL);

  if (argc >= 2 && (!strcmp(argv[1], "--help") || !strcmp(argv[1], "-h"))) {
    usage(stdout, argv[0]);
    return 0;
  }
  if (argc >= 2 && !strcmp(argv[1], "--version")) {
    version();
    return 0;
  }
#ifdef PROTOSIM_CIRCUIT
  if (argc >= 2 && !strcmp(argv[1], "--circuit-check")) return cs_check(argc, argv);
#endif
  if (atexit(print_result)) return 1;
  if (argc < 2 || argv[1][0] == '-') {
    usage(stderr, argv[0]);
    return 1;
  }

  sim = choose_backend(argc, argv);
  parse_options(argc, argv);
#ifdef PROTOSIM_CIRCUIT
  if (opt_replay && (!opt_circuit || opt_console || opt_uart0_in || opt_uart0_file || opt_uart0_baud)) {
    fprintf(stderr, "ERROR: --circuit-replay needs --circuit and exclusive use of UART0 input\n");
    return 1;
  }
  if (opt_console) {
    if (!opt_trace || strcmp(opt_trace, "-") || opt_uart0_in || opt_uart0_file) {
      fprintf(stderr, "ERROR: --circuit-console requires interactive trace and no input replay\n");
      return 1;
    }
    opt_uart0_in = "";
    uart_replay_interactive = 1;
  }
  if (opt_flow && !opt_trace) {
    fprintf(stderr, "ERROR: --circuit-flow requires --circuit-trace\n");
    return 1;
  }
  if (opt_trace && !opt_circuit) {
    fprintf(stderr, "ERROR: --circuit-trace requires --circuit\n");
    return 1;
  }
#endif
  if ((opt_uart0_in && opt_uart0_file) || (opt_uart0_baud && !opt_uart0_in && !opt_uart0_file)) {
    fprintf(stderr, "ERROR: choose one of --uart0-in or --uart0-in-file for UART replay\n");
    return 1;
  }

  sim->start(argv[1]);
  double duration = opt_run_ms * sim->hz() / 1000.0;
  if (duration >= (double)UINT64_MAX) {
    fprintf(stderr, "ERROR: --run-ms exceeds the cycle counter\n");
    return 1;
  }
  uint64_t run_cycles = (uint64_t)duration;
  if (opt_run_ms && !run_cycles) run_cycles = 1;
  signal(SIGTERM, on_stop_signal);
  signal(SIGINT, on_stop_signal);
  stimulus_setup();
  const char *replay = opt_uart0_in;
#ifdef PROTOSIM_CIRCUIT
  if (opt_circuit && !cs_attach(opt_circuit, opt_trace, opt_flow)) return 1;
  if (opt_replay) {
    /* Keep UTF-8, control bytes and line endings out of the system argv encoding. */
    const cs_lesson *lesson = cs_attached_lesson();
    if (!lesson->send || !*lesson->send) {
      fprintf(stderr, "ERROR: --circuit-replay needs nonempty lesson.send\n");
      return 1;
    }
    replay = lesson->send;
    opt_uart0_baud = lesson->baud;
    uart_replay_delay_ms = lesson->delay_ms;
  }
#endif
  sim->prepare();

  /* ── UART: files, or the PTY ─────────────────────────────── */
  int headless_uart = sim_uart_headless();
  if (headless_uart) {
    printf("[UART] Headless mode enabled. Bypassing TCP/PTY.\n");
    if (uart_replay_start(replay, opt_uart0_file, opt_uart0_baud, opt_uart0_out, opt_exit_on_uart)) {
      uart_replay_finish();
      sim->stop(headless_uart);
      return 1;
    }
  } else {
    sim->bridge();
  }
  sim->launch();

  /* ══════════════════════════════════════════════════════════
     Main simulation loop
     ══════════════════════════════════════════════════════════ */
  reason = "runtime_error";
#ifdef PROTOSIM_WEB
  web_run_cycles = run_cycles;
  return 0;
}

int protosim_advance(void) {
  const uint64_t run_cycles = web_run_cycles;
  const int headless_uart = 1;
  static uint64_t steps, asleep_cycles;
  unsigned budget = 32768;
#else
  uint64_t steps = 0, asleep_cycles = 0;
#endif
  int failed = 0;

  while (1) {
    sim_cycles_t asleep = 0;
    int state = sim->step(steps++, &asleep);
    asleep_cycles += asleep;
#ifdef PROTOSIM_CIRCUIT
    if (cs_pending && !cs_update()) {
      reason = "circuit_error";
      failed = 1;
      break;
    }
#endif

    if (state == SIM_CRASHED) {
      reason = "cpu_crashed";
      fprintf(stderr, "[ERR] cpu_crashed\n");
      failed = 1;
      break;
    }
    if (state == SIM_SEMIHOST_EXIT || state == SIM_SEMIHOST_ERROR) {
      failed = state == SIM_SEMIHOST_ERROR;
      reason = failed ? "semihost_error" : "semihost_exit";
      break;
    }
    if (state == SIM_DONE) {
      reason = "cpu_done";
      break;
    }
    if (uart_replay_failed) {
      reason = "uart_error";
      break;
    }

    if (uart_replay_matched) {
      reason = "uart_match";
      printf("[DBG] SUCCESS: Match '--exit-on-uart %s' found. Exiting correctly.\n", opt_exit_on_uart);
      break;
    }

    if (stop_requested || (run_cycles && sim->now() >= run_cycles)) {
      reason = stop_requested == SIGINT ? "sigint" : stop_requested ? "sigterm" : "run_ms";
      failed = stop_requested == SIGINT;
      printf("[DBG] stopped at %.3f ms\n", sim_now_ms());
      break;
    }

    if (opt_max_steps && steps >= (uint64_t)opt_max_steps) {
      reason = "max_steps";
      printf("[DBG] MAX-STEPS (%ld) reached — stopping.\n", opt_max_steps);
      sim->at_max_steps();
      break;
    }

    sim->inspect();
#ifdef PROTOSIM_WEB
    if (!--budget) return -1;
#endif
  }

  completed_steps = steps;
  completed_cycles = sim->now();
  assertion = !opt_exit_on_uart ? "not_requested" : uart_replay_matched ? "passed" : "failed";
  report_error = 1;
  report_error = sim->report();
#ifdef PROTOSIM_CIRCUIT
  if (opt_circuit && !cs_finish()) report_error = 1;
#endif

  if (asleep_cycles) {
    uint64_t total = sim->now();
    printf("[SLEEP] asleep %.2f%% of %.3f ms, awake %.3f ms\n", 100.0 * (double)asleep_cycles / (double)total,
           (double)total * 1000.0 / sim->hz(), (double)(total - asleep_cycles) * 1000.0 / sim->hz());
  }

  if (headless_uart && uart_replay_finish()) failed = 1;
  if (opt_exit_on_uart && !uart_replay_matched) {
    fprintf(stderr, "[ERR] --exit-on-uart condition not met.\n");
    failed = 1;
  }
  sim->stop(headless_uart);

  exit_code = failed || report_error;
  return exit_code;
}
