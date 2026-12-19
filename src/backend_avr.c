/*
    backend_avr.c
    The simavr backend: AVR parts, from ELF or HEX.
 */

#ifdef _WIN32
#define PROTOSIM_BUILD 1
#endif

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <inttypes.h>

#include "sim_avr.h"
#include "sim_core_decl.h"
#include "sim_elf.h"
#include "sim_gdb.h"
#include "avr_uart.h"
#include "avr_ioport.h"
#include "avr_adc.h"
#include "sim_time.h"

#ifdef _WIN32
#include "uart_com.h"
#else
#include "uart_pty.h"
#endif

#include "sim.h"
#include "stk500_uploader.h"
#include "protosim_core.h"
#include "debug.h"
#include "profiling.h"
#include "ihex_loader.h"
#include "reset.h"
#include "stimulus.h"
#include "protosim_plugin.h"
#include "version.h"

/* the shared options and services, from the driver or the plugin loader */
static const protosim_host_t *host;

/* ═══════════════════════════════════════════════════════════════
   Options of this backend
   ═══════════════════════════════════════════════════════════════ */

avr_t *avr = NULL;
int opt_dump_regs = 0;
int opt_single_step = 0;
long opt_trace_every = 0;

static char *mmcu = "atmega328p";
static uint32_t freq = 16000000;
static int debug_gdb = 0;
static int gdb_port = 1234;
static const char *opt_bootloader = NULL;
static int opt_reset_cause = RESET_POWER_ON; /* what the first start reports */
static const char *opt_reset_vector = NULL;

static elf_firmware_t f = {0};
static stk500_args_t stk_args;
static uint64_t last_trace_cyc = 0;

#ifdef _WIN32
uart_com_t uart_com;
#else
uart_pty_t uart_pty;
#endif

static int is_hex_file(const char *path) {
  const char *ext = strrchr(path, '.');
  return ext && (!strcasecmp(ext, ".hex") || !strcasecmp(ext, ".ihex"));
}

static int avr_probe(const char *path) {
  if (is_hex_file(path)) return 1;
  FILE *fp = fopen(path, "rb");
  if (!fp) return 0;
  unsigned char h[20] = {0};
  size_t n = fread(h, 1, sizeof(h), fp);
  fclose(fp);
  /* an ELF file for the AVR: e_machine 83 */
  return n == sizeof(h) && !memcmp(h, "\177ELF\1\1", 6) && h[18] == 83 && h[19] == 0;
}

static int avr_arg(int *ip, int argc, char **argv) {
  int i = *ip;
  const char *a = argv[i];
  int has = i + 1 < argc;
  if (!has && (!strcmp(a, "-m") || !strcmp(a, "-f") || !strcmp(a, "-b") ||
               !strcmp(a, "-t") || !strcmp(a, "--profile-out") || !strcmp(a, "--gdb-port") ||
               !strcmp(a, "--reset-cause") || !strcmp(a, "--reset-at"))) {
    fprintf(stderr, "ERROR: %s requires a value\n", a);
    return -1;
  }
  if (!strcmp(a, "-m")) {
    if (has) mmcu = argv[++i];
  } else if (!strcmp(a, "-f")) {
    char *end;
    const char *arg = argv[++i];
    unsigned long long value = strtoull(arg, &end, 10);
    if (*arg < '0' || *arg > '9' || *end || !value || value > UINT32_MAX) {
      fprintf(stderr, "ERROR: -f requires a positive frequency in Hz\n");
      return -1;
    }
    freq = (uint32_t)value;
  } else if (!strcmp(a, "-d")) {
    debug_gdb = 1;
  } else if (!strcmp(a, "--gdb-port")) {
    char *end;
    const char *arg = argv[++i];
    unsigned long port = strtoul(arg, &end, 10);
    if (*arg < '0' || *arg > '9' || *end || port > 65535) {
      fprintf(stderr, "ERROR: --gdb-port requires a port from 0 to 65535\n");
      return -1;
    }
    debug_gdb = 1;
    gdb_port = (int)port;
  } else if (!strcmp(a, "-b")) {
    if (has) add_breakpoint_arg(argv[++i]);
  } else if (!strcmp(a, "-w") || !strcmp(a, "--dump-sram") || !strcmp(a, "--dump-eeprom")) {
    if (add_debug_range(a, has ? argv[++i] : NULL) < 0) return -1;
  } else if (!strcmp(a, "--dump-regs")) {
    opt_dump_regs = 1;
  } else if (!strcmp(a, "-t")) {
    if (has) opt_trace_every = atol(argv[++i]);
  } else if (!strcmp(a, "-s")) {
    opt_single_step = 1;
  } else if (!strcmp(a, "--coverage")) {
    opt_coverage = 1;
  } else if (!strcmp(a, "--profile")) {
    opt_profile = 1;
    opt_callgraph = 1;
  } else if (!strcmp(a, "--callgraph")) {
    opt_callgraph = 1;
    opt_profile = 1;
  } else if (!strcmp(a, "--profile-out")) {
    if (has) opt_profile_out = argv[++i];
  } else if (!strcmp(a, "--bootloader") || !strcmp(a, "--reset-vector")) {
    if (!has) {
      fprintf(stderr, "ERROR: %s requires a value\n", a);
      return -1;
    }
    if (!strcmp(a, "--bootloader")) opt_bootloader = argv[++i];
    else opt_reset_vector = argv[++i];
  } else if (!strcmp(a, "--reset-cause")) {
    if (has && (opt_reset_cause = reset_cause_from_name(argv[++i])) < 0) {
      fprintf(stderr, "ERROR: --reset-cause %s: use power, pin, brownout or watchdog\n", argv[i]);
      exit(1);
    }
  } else if (!strcmp(a, "--reset-at")) {
    if (has && add_reset_arg(argv[++i]) < 0) {
      fprintf(stderr, "ERROR: --reset-at %s: use <ms> or <ms>:<cause>\n", argv[i]);
      exit(1);
    }
  } else {
    return 0;
  }
  *ip = i;
  return 1;
}

static int avr_supports(const char *option) { return 1; }

/* ═══════════════════════════════════════════════════════════════
   Loading
   ═══════════════════════════════════════════════════════════════ */

static void read_elf(const char *path, elf_firmware_t *fw) {
  if (!avr_probe(path) || elf_read_firmware(path, fw) < 0) {
    fprintf(stderr, "ERROR: Cannot load AVR ELF %s\n", path);
    exit(1);
  }
}

/* simavr returns physical PT_LOAD addresses. Initialized C variables
   usually have a flash load address, even though their run address is
   in SRAM. Validate the entire chunk, including any zero-filled tail. */
static flash_span_t validate_elf(const char *path, const elf_firmware_t *fw) {
  flash_span_t span = {.first = UINT32_MAX};
  for (const fw_chunk_t *c = fw->chunks; c; c = c->next) {
    uint32_t addr = c->addr, capacity;
    const char *space;
    if (addr < AVR_SEGMENT_OFFSET_DATA) {
      capacity = avr->flashend + 1;
      space = "flash";
    } else if (addr < AVR_SEGMENT_OFFSET_EEPROM) {
      addr -= AVR_SEGMENT_OFFSET_DATA;
      capacity = avr->ramend + 1;
      space = "data memory";
    } else if (addr < AVR_SEGMENT_OFFSET_FUSES) {
      addr -= AVR_SEGMENT_OFFSET_EEPROM;
      capacity = avr->e2end + 1;
      space = "EEPROM";
    } else if (addr < AVR_SEGMENT_OFFSET_LOCK) {
      addr -= AVR_SEGMENT_OFFSET_FUSES;
      capacity = sizeof(avr->fuse);
      space = "fuses";
    } else {
      addr -= AVR_SEGMENT_OFFSET_LOCK;
      capacity = sizeof(avr->lockbits);
      space = "lock bits";
    }
    if (c->size > c->fill_size || addr >= capacity || c->fill_size > capacity - addr) {
      fprintf(stderr, "ERROR: ELF %s: invalid %s range at 0x%x (%u file bytes, %u memory bytes, capacity %u)\n",
              path, space, addr, c->size, c->fill_size, capacity);
      exit(1);
    }
    if (c->addr < AVR_SEGMENT_OFFSET_DATA) {
      if (addr < span.first) span.first = addr;
      if (addr + c->fill_size > span.end) span.end = addr + c->fill_size;
      span.bytes += c->size;
    }
  }
  if (!span.bytes) {
    fprintf(stderr, "ERROR: ELF %s has no flash data\n", path);
    exit(1);
  }
  return span;
}

static flash_span_t load_elf(const char *path, elf_firmware_t *fw, int overlay) {
  flash_span_t span = validate_elf(path, fw);
  if (!overlay && (opt_coverage || opt_profile || opt_callgraph)) build_func_table(fw, avr->flashend);

  /* simavr treats the inclusive flashend as a byte count and offsets
     explicit data addresses by ioend. Handle those two spaces here.
     Keep the application's peripheral configuration and symbols. */
  fw_chunk_t **link = &fw->chunks;
  while (*link) {
    fw_chunk_t *c = *link;
    uint8_t *dest = NULL;
    if (c->addr < AVR_SEGMENT_OFFSET_DATA) {
      dest = avr->flash + c->addr;
    } else if (!overlay) {
      if (c->addr >= AVR_SEGMENT_OFFSET_EEPROM) {
        link = &c->next; /* avr_load_firmware consumes EEPROM, fuses and lock bits */
        continue;
      }
      dest = avr->data + (c->addr - AVR_SEGMENT_OFFSET_DATA);
    }
    if (dest) {
      memcpy(dest, c->data, c->size);
      memset(dest + c->size, 0, c->fill_size - c->size);
    }
    *link = c->next;
    free(c);
  }

  if (overlay) {
    for (uint32_t i = 0; i < fw->symbolcount; ++i) free(fw->symbol[i]);
    free(fw->symbol);
    free(fw->dwarf_file);
  } else {
    avr_load_firmware(avr, fw);
    fw->chunks = NULL;
  }
  return span;
}

static flash_span_t load_hex(const char *path, int overlay) {
  flash_span_t span;
  if (protosim_read_ihex(path, avr->flash, avr->flashend + 1, &span) < 0) exit(1);
  printf("%sHEX: %" PRIu64 " bytes at 0x%04x\n", overlay ? "[BL] Loaded bootloader " : "Loaded ",
         span.bytes, span.first);
  return span;
}

/* On a chip the flag of an external or pin change interrupt is cleared by
   writing a one to it. simavr keeps these flag registers as plain memory,
   so that the same write sets the flag for good: firmware that polls
   INTF0 without an interrupt handler sees an edge on every look. Where
   the register is shared with the pin change flag, as GIFR is on the
   ATtiny, the write is dropped and the flag cannot be cleared at all. This
   gives the flag bits of those registers their behaviour. */
static void interrupt_flag_write(struct avr_t *a, avr_io_addr_t addr, uint8_t v, void *param) {
  uint8_t flags = (uint8_t)(uintptr_t)param;
  for (int i = 0; i < a->interrupts.vector_count; i++) {
    avr_int_vector_t *vector = a->interrupts.vector[i];
    if (vector->raised.reg == addr && (v & (vector->raised.mask << vector->raised.bit))) avr_clear_interrupt(a, vector);
  }
  a->data[addr] = (uint8_t)((a->data[addr] & flags) | (v & ~flags));
}

static void fix_interrupt_flags(avr_t *a) {
  static const avr_io_addr_t registers[] = {0x3B, 0x3C, 0x5A}; /* PCIFR, EIFR; GIFR */
  for (unsigned r = 0; r < sizeof(registers) / sizeof(registers[0]); r++) {
    uint8_t flags = 0;
    for (int i = 0; i < a->interrupts.vector_count; i++) {
      avr_int_vector_t *vector = a->interrupts.vector[i];
      if (vector->raised.reg == registers[r]) flags |= (uint8_t)(vector->raised.mask << vector->raised.bit);
    }
    /* simavr's own handlers there, where it has any, clear the pin change
       flags and nothing else. This one does that too, so it takes their
       place: a register has room for four, and a part with three ports of
       pin change interrupts has none left. */
    if (flags) {
      a->io[AVR_DATA_TO_IO(registers[r])].w.c = interrupt_flag_write;
      a->io[AVR_DATA_TO_IO(registers[r])].w.param = (void *)(uintptr_t)flags;
    }
  }
}

static void profile_reset(avr_t *a) {
  (void)a;
  finalize_call_stack();
}

/* The pinned simavr lookup assumes a trailing NULL, but the ATmega324
   uses all four alias slots. Never search into the next core's names. */
static avr_t *make_avr(const char *name) {
  for (size_t i = 0; avr_kind[i]; ++i) {
    const avr_kind_t *kind = avr_kind[i];
    for (size_t j = 0; j < ARRAY_SIZE(kind->names) && kind->names[j]; ++j) {
      if (!strcmp(kind->names[j], name)) return kind->make();
    }
  }
  return NULL;
}

static void avr_start(const char *filename) {
  /* ── Load firmware ───────────────────────────────────────── */
  int is_hex = is_hex_file(filename);
  if (!is_hex) {
    read_elf(filename, &f);
    if (f.mmcu[0]) mmcu = f.mmcu;
    if (f.frequency) freq = f.frequency;
  }

  /* ── Resolve symbol breakpoints ──────────────────────────── */
  for (int i = 0; i < n_breakpoints; i++) {
    if (breakpoints[i].addr != UINT32_MAX) continue;
    if (is_hex) {
      fprintf(stderr, "WARN: symbol breakpoints need ELF, skipping '%s'\n", breakpoints[i].label);
      breakpoints[i] = breakpoints[--n_breakpoints];
      i--;
    } else {
      uint32_t a = resolve_symbol(&f, breakpoints[i].label);
      if (a == UINT32_MAX) {
        fprintf(stderr, "WARN: symbol '%s' not found — skipping\n", breakpoints[i].label);
        breakpoints[i] = breakpoints[--n_breakpoints];
        i--;
      } else {
        breakpoints[i].addr = a;
        printf("[DBG] Breakpoint '%s' → PC=0x%04x\n", breakpoints[i].label, a);
      }
    }
  }

  /* ── Create and initialise AVR ───────────────────────────── */
  avr = make_avr(mmcu);
  if (!avr) {
    fprintf(stderr, "Cannot create AVR core for %s\n", mmcu);
    exit(1);
  }
  if (avr_init(avr) != 0) {
    fprintf(stderr, "ERROR: Cannot initialize AVR core for %s\n", mmcu);
    exit(1);
  }
  avr->frequency = freq;
  fix_interrupt_flags(avr);

  if (!debug_ranges_valid(avr)) exit(1);
  flash_span_t app = is_hex ? load_hex(filename, 0) : load_elf(filename, &f, 0);
  avr->codeend = app.end;
  if (is_hex) avr->pc = app.first;

  if (opt_bootloader) {
    /* Only the serial bridge has an endpoint for STK500. Snapshot the
       actual application extent once, before writing the overlay. */
    if (!host->uart_headless()) {
      stk500_args_init(&stk_args, avr->flash, app.end, 0);
      printf("[STK] Captured app binary: %zu bytes from flash\n", stk_args.size);
    }
    flash_span_t boot;
    if (is_hex_file(opt_bootloader)) {
      boot = load_hex(opt_bootloader, 1);
    } else {
      elf_firmware_t bl_fw = {0};
      read_elf(opt_bootloader, &bl_fw);
      boot = load_elf(opt_bootloader, &bl_fw, 1);
      printf("[BL] Loaded bootloader ELF: %s  entry=0x%04x\n", opt_bootloader, boot.first);
    }
    avr->pc = avr->reset_pc = boot.first;
    if (boot.end > avr->codeend) avr->codeend = boot.end;
    printf("[BL] Initial PC set to bootloader entry 0x%04x\n", boot.first);
  }

  if (opt_reset_vector) {
    uint32_t vector;
    const char *end = parse_avr_number(opt_reset_vector, &vector);
    if (!end || *end || vector >= avr->flashend || (vector & 1)) {
      fprintf(stderr, "ERROR: --reset-vector %s must be an aligned instruction address in flash\n", opt_reset_vector);
      exit(1);
    }
    avr->pc = avr->reset_pc = vector;
    printf("[RST] Reset vector 0x%04x\n", avr->reset_pc);
  }
  reset_setup(avr, opt_reset_cause);
  reset_install_signals();
  avr->log = 1 + *host->verbose;
}

/* ═══════════════════════════════════════════════════════════════
   Before the run
   ═══════════════════════════════════════════════════════════════ */

static void sleep_at_once(avr_t *a, avr_cycle_count_t how_long) {}

static void avr_prepare(void) {
  if (debug_gdb) {
    avr->gdb_port = gdb_port;
    if (avr_gdb_init(avr) != 0) {
      fprintf(stderr, "ERROR: Cannot start GDB server on 127.0.0.1:%d\n", gdb_port);
      exit(1);
    }
    avr->state = cpu_Stopped;
    printf("GDB server listening on port %d (127.0.0.1:%d)\n", avr->gdb_port, avr->gdb_port);
  } else if (*host->warp) {
    /* a sleeping part moves straight to its next event */
    avr->sleep = sleep_at_once;
    /* simavr sleeps a little each time firmware reads a UART status
       register while nothing is pending, so that a polling loop does not
       hog the host: firmware that sends with polled writes then runs about
       80 times slower than real time. Under --warp nobody waits for real
       time. */
    for (char u = '0'; u <= '3'; u++) {
      uint32_t flags = 0;
      if (avr_ioctl(avr, AVR_IOCTL_UART_GET_FLAGS(u), &flags) < 0) continue;
      flags &= ~AVR_UART_FLAG_POLL_SLEEP;
      avr_ioctl(avr, AVR_IOCTL_UART_SET_FLAGS(u), &flags);
    }
  }

  /* ── Build profiling tables ───────────────────────────────── */
  if (opt_coverage || opt_profile || opt_callgraph) {
    profiling_alloc(avr->flashend);
    if (opt_profile || opt_callgraph) reset_add_hook(profile_reset);
  }
}

#ifndef _WIN32
/* the soft line of stimulus.c, on the IRQs the PTY bridge connects to */
enum { SU_FROM_PART = 0, SU_TO_PART, SU_XON, SU_XOFF, SU_COUNT };
static const char *su_names[SU_COUNT] = {"8<soft.from", "8>soft.to", ">soft.xon", ">soft.xoff"};
static avr_irq_t *su_irq;

static void su_from_part(uint8_t byte) { avr_raise_irq(su_irq + SU_FROM_PART, byte); }
static void su_xon(void) { avr_raise_irq(su_irq + SU_XON, 1); }
static void su_xoff(void) { avr_raise_irq(su_irq + SU_XOFF, 1); }
static void su_to_part(struct avr_irq_t *irq, uint32_t value, void *param) { host->soft_uart_put((uint8_t)value); }
#endif

static void avr_bridge(void) {
#ifdef _WIN32
  if (uart_com_init(avr, &uart_com)) exit(1);
  uart_com_connect(&uart_com, '0');
  if (*host->wait_tcp) {
    printf("[TCP] Waiting for client to connect to port %d...\n", uart_com.port.port);
    while (!uart_com_is_connected(&uart_com)) {
      Sleep(100);
    }
    printf("[TCP] Client connected. Starting simulation.\n");
  }
#else
  if (uart_pty_init(avr, &uart_pty)) exit(1);
  if (host->has_soft_uart()) {
    /* the same bridge, on the line of two pins */
    static const stimulus_bridge_t bridge = {su_from_part, su_xon, su_xoff};
    su_irq = avr_alloc_irq(&avr->irq_pool, 0, SU_COUNT, su_names);
    avr_irq_register_notify(su_irq + SU_TO_PART, su_to_part, NULL);
    host->soft_uart_bridge(&bridge);
    uart_pty_connect_irqs(&uart_pty, su_irq + SU_FROM_PART, su_irq + SU_TO_PART, su_irq + SU_XON, su_irq + SU_XOFF, '0');
    avr_raise_irq(su_irq + SU_XON, 1);
  } else {
    uart_pty_connect(&uart_pty, '0');
  }
  if (*host->wait_tcp) {
    printf("[TCP] Waiting for client to connect on PTY %s...\n", uart_pty.port[0].slavename);
    while (!uart_pty_is_connected(&uart_pty)) {
      usleep(100000);
    }
    printf("[TCP] Client connected. Starting simulation.\n");
  }
#endif
}

static void avr_launch(void) {
  /* ── STK500 auto-upload ────────── */
  if (stk_args.binary) {
#ifdef _WIN32
    stk_args.tcp_port = uart_com.port.port;
#endif
    stk500_start_upload_thread(&stk_args);
    printf("[STK] Auto-upload thread started (port %d)\n", stk_args.tcp_port);
  }
}

/* ═══════════════════════════════════════════════════════════════
   The run
   ═══════════════════════════════════════════════════════════════ */

static int avr_step(uint64_t steps, sim_cycles_t *asleep) {
  uint32_t pre_pc = avr->pc;
  uint64_t pre_cycle = avr->cycle;
  int was_sleeping = avr->state == cpu_Sleeping;

  int state = avr_run(avr);

  /* a sleeping part moves straight to its next event */
  *asleep = (state == cpu_Sleeping && avr->cycle > pre_cycle) ? avr->cycle - pre_cycle : 0;

  if ((opt_coverage || opt_profile || opt_callgraph) && avr->cycle >= pre_cycle) {
    /* A sleeping step can enter an interrupt without executing pre_pc.
       A stopped debugger can return without advancing the clock at all. */
    profiling_step(pre_pc, avr->cycle - pre_cycle, !was_sleeping);
  }

  if (state == cpu_Done || state == cpu_Crashed) {
    printf("[DBG] CPU %s at PC=0x%04x after %" PRIu64 " steps\n", state == cpu_Done ? "DONE" : "CRASHED", avr->pc, steps + 1);
    return state == cpu_Done ? SIM_DONE : SIM_CRASHED;
  }

  reset_after_step(avr);
  return state == cpu_Sleeping ? SIM_SLEEPING : SIM_RUNNING;
}

static void avr_inspect(void) {
  if (opt_single_step) {
    printf("[DBG] STEP  PC=0x%04x  cycle=%" PRIu64 "\n", avr->pc, avr->cycle);
    dump_watches(avr);
  }

  if (opt_trace_every && (avr->cycle - last_trace_cyc) >= (uint64_t)opt_trace_every) {
    last_trace_cyc = avr->cycle;
    printf("[DBG] TRACE PC=0x%04x  cycle=%" PRIu64 "\n", avr->pc, avr->cycle);
    if (opt_dump_regs) dump_registers(avr);
    dump_watches(avr);
  }

  for (int i = 0; i < n_breakpoints; i++) {
    if (avr->pc == breakpoints[i].addr) {
      breakpoints[i].hit_count++;
      on_breakpoint_hit(avr, breakpoints[i].label);
    }
  }
}

static void avr_at_max_steps(void) {
  if (opt_dump_regs) dump_registers(avr);
  dump_watches(avr);
}

static int avr_report(void) {
  int failed = 0;
  /* ── Profiling reports ───────────────────────────────────── */
  if (opt_coverage || opt_profile || opt_callgraph) {
    uint64_t total = reset_total_cycles(avr);
    finalize_call_stack();
    FILE *pout = stdout;
    if (opt_profile_out && !(pout = fopen(opt_profile_out, "w"))) {
      perror(opt_profile_out);
      failed = 1;
    }

    if (pout) {
      if (opt_coverage) report_coverage(pout, total, freq);
      if (opt_profile) report_profile(pout, total, freq);
      if (opt_callgraph) report_callgraph(pout, total, freq);
      if (pout != stdout) {
        int error = ferror(pout);
        if (fclose(pout) || error) {
          fprintf(stderr, "ERROR: Cannot write profile %s\n", opt_profile_out);
          failed = 1;
        }
      }
    }
  }

  dump_eeprom(avr);
  return failed;
}

static void avr_stop(int headless) {
  if (debug_gdb) avr_deinit_gdb(avr);
  /* Clean up sockets/PTY if used */
  if (!headless) {
#ifdef _WIN32
    uart_com_stop(&uart_com);
#else
    uart_pty_stop(&uart_pty);
#endif
  }
}

/* ═══════════════════════════════════════════════════════════════
   Primitives
   ═══════════════════════════════════════════════════════════════ */

static uint32_t avr_hz(void) { return avr->frequency; }

/* since the start of the run; avr->cycle starts again at each reset */
static sim_cycles_t avr_now(void) { return reset_total_cycles(avr); }

/* simavr knows a timer by its function and parameter: registering the same
   pair again moves it. One adapter per pair keeps that. */
typedef struct {
  sim_timer_fn fn;
  void *param;
} timer_adapter_t;

#define MAX_TIMER_ADAPTERS 128
static timer_adapter_t timer_adapters[MAX_TIMER_ADAPTERS];
static int n_timer_adapters;

static avr_cycle_count_t timer_call(struct avr_t *a, avr_cycle_count_t when, void *param) {
  timer_adapter_t *t = param;
  sim_cycles_t base = reset_total_cycles(a) - a->cycle;
  sim_cycles_t next = t->fn(base + when, t->param);
  return next ? (avr_cycle_count_t)(next - base) : 0;
}

static void avr_timer(sim_cycles_t in, sim_timer_fn fn, void *param) {
  timer_adapter_t *t = NULL;
  for (int i = 0; i < n_timer_adapters && !t; i++)
    if (timer_adapters[i].fn == fn && timer_adapters[i].param == param) t = &timer_adapters[i];
  if (!t) {
    if (n_timer_adapters == MAX_TIMER_ADAPTERS) {
      fprintf(stderr, "ERROR: too many timers\n");
      exit(1);
    }
    t = &timer_adapters[n_timer_adapters++];
    t->fn = fn;
    t->param = param;
  }
  avr_cycle_timer_register(avr, (avr_cycle_count_t)in, timer_call, t);
}

#define MAX_SIM_RESET_HOOKS 8
static void (*sim_reset_hooks[MAX_SIM_RESET_HOOKS])(void);
static int n_sim_reset_hooks;
static uint8_t uart_ready[4];

static void reset_call(avr_t *a) {
  memset(uart_ready, 0, sizeof(uart_ready));
  for (int i = 0; i < n_sim_reset_hooks; i++) sim_reset_hooks[i]();
}

static void avr_on_reset(void (*hook)(void)) {
  if (n_sim_reset_hooks == 0) reset_add_hook(reset_call);
  if (n_sim_reset_hooks < MAX_SIM_RESET_HOOKS) sim_reset_hooks[n_sim_reset_hooks++] = hook;
}

static int avr_pin(const char *s, sim_pin_t *pin, const char **end) {
  char port = s[0] & ~0x20; /* upper case */
  if (port < 'A' || port > 'L' || s[1] < '0' || s[1] > '7') return -1;
  pin->port = port;
  pin->bit = s[1] - '0';
  if (end) *end = s + 2;
  return 0;
}

static avr_irq_t *pin_irq(sim_pin_t pin) { return avr_io_getirq(avr, AVR_IOCTL_IOPORT_GETIRQ(pin.port), pin.bit); }

static int avr_has_pin(sim_pin_t pin) { return pin_irq(pin) != NULL; }

static const char *avr_pin_name(sim_pin_t pin) {
  static char name[8];
  snprintf(name, sizeof(name), "%c%d", pin.port, pin.bit);
  return name;
}

static void avr_drive(sim_pin_t pin, int level) { avr_raise_irq(pin_irq(pin), level); }

static int avr_output(sim_pin_t pin) {
  avr_ioport_state_t state = {0};
  if (avr_ioctl(avr, AVR_IOCTL_IOPORT_GETSTATE(pin.port), &state) ||
      !(state.ddr & (1u << pin.bit))) return -1;
  return (state.port >> pin.bit) & 1;
}

static void avr_pull(sim_pin_t pin, int level) {
  avr_ioport_external_t pull = {.name = (char)pin.port, .mask = (uint8_t)(1 << pin.bit), .value = (uint8_t)(level << pin.bit)};
  avr_ioctl(avr, AVR_IOCTL_IOPORT_SET_EXTERNAL(pin.port), &pull);
}

typedef struct {
  void (*fn)(void *param, int level);
  void *param;
} watch_adapter_t;

static void watch_call(struct avr_irq_t *irq, uint32_t value, void *param) {
  watch_adapter_t *w = param;
  w->fn(w->param, value != 0);
}

static void avr_watch(sim_pin_t pin, void (*fn)(void *param, int level), void *param) {
  watch_adapter_t *w = malloc(sizeof(*w));
  w->fn = fn;
  w->param = param;
  avr_irq_register_notify(pin_irq(pin), watch_call, w);
}

static int avr_analog(int channel, uint32_t mv) {
  if (channel == SIM_ANALOG_SUPPLY) {
    avr->vcc = avr->avcc = mv;
    return 0;
  }
  avr_irq_t *irq = avr_io_getirq(avr, AVR_IOCTL_ADC_GETIRQ, channel == SIM_ANALOG_TEMP ? ADC_IRQ_TEMP : channel);
  if (!irq) return -1;
  avr_raise_irq(irq, mv);
  return 0;
}

static int avr_uart_send(int uart, uint8_t byte) {
  if ((unsigned)uart >= sizeof(uart_ready) || !uart_ready[uart]) return 0;
  avr_irq_t *rx_irq = avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0' + uart), UART_IRQ_INPUT);
  if (!rx_irq) return 0;
  avr_raise_irq(rx_irq, byte);
  return 1;
}

/* simavr signals XON when RX is enabled or the input FIFO drains, and
   XOFF on disable or a full FIFO. Raising INPUT while off loses the byte. */
static void uart_xon(struct avr_irq_t *irq, uint32_t value, void *param) {
  if (value) uart_ready[(uintptr_t)param] = 1;
}

static void uart_xoff(struct avr_irq_t *irq, uint32_t value, void *param) {
  if (value) uart_ready[(uintptr_t)param] = 0;
}

static void (*listeners[4])(uint8_t byte);

static void uart_out_call(struct avr_irq_t *irq, uint32_t value, void *param) {
  listeners[(uintptr_t)param]((uint8_t)value);
}

static void avr_uart_listen(int uart, void (*fn)(uint8_t byte)) {
  if ((unsigned)uart >= sizeof(uart_ready)) return;
  uint32_t flags = 0;
  avr_ioctl(avr, AVR_IOCTL_UART_GET_FLAGS('0' + uart), &flags);
  flags &= ~AVR_UART_FLAG_STDIO;
  avr_ioctl(avr, AVR_IOCTL_UART_SET_FLAGS('0' + uart), &flags);

  avr_irq_t *tx = avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0' + uart), UART_IRQ_OUTPUT);
  if (tx) {
    listeners[uart] = fn;
    avr_irq_register_notify(tx, uart_out_call, (void *)(uintptr_t)uart);
    avr_irq_t *xon = avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0' + uart), UART_IRQ_OUT_XON);
    avr_irq_t *xoff = avr_io_getirq(avr, AVR_IOCTL_UART_GETIRQ('0' + uart), UART_IRQ_OUT_XOFF);
    if (xon) avr_irq_register_notify(xon, uart_xon, (void *)(uintptr_t)uart);
    if (xoff) avr_irq_register_notify(xoff, uart_xoff, (void *)(uintptr_t)uart);
  }
}

const sim_backend_t sim_backend_avr = {
    .abi = SIM_BACKEND_ABI,
    .size = sizeof(sim_backend_t),
    .name = "simavr",
    .chips = "AVR parts: atmega328p (default), atmega2560, attiny85 and the rest simavr knows",
    .probe = avr_probe,
    .arg = avr_arg,
    .supports = avr_supports,
    .start = avr_start,
    .prepare = avr_prepare,
    .bridge = avr_bridge,
    .launch = avr_launch,
    .step = avr_step,
    .inspect = avr_inspect,
    .at_max_steps = avr_at_max_steps,
    .report = avr_report,
    .stop = avr_stop,
    .hz = avr_hz,
    .now = avr_now,
    .timer = avr_timer,
    .on_reset = avr_on_reset,
    .pin = avr_pin,
    .has_pin = avr_has_pin,
    .pin_name = avr_pin_name,
    .drive = avr_drive,
    .output = avr_output,
    .pull = avr_pull,
    .watch = avr_watch,
    .analog = avr_analog,
    .uart_send = avr_uart_send,
    .uart_listen = avr_uart_listen,
};

static const sim_backend_t *avr_backend(const protosim_host_t *h) {
  host = h;
  return &sim_backend_avr;
}

static const char *const avr_targets[] = {"avr", "simavr", NULL};

const protosim_plugin_t protosim_plugin_simavr = {
    .magic = PROTOSIM_PLUGIN_MAGIC,
    .abi = PROTOSIM_PLUGIN_ABI,
    .size = sizeof(protosim_plugin_t),
    .name = "simavr",
    .revision = SIMAVR_REVISION,
    .licence = "GPL-3.0-or-later",
    .targets = avr_targets,
    .backend = avr_backend,
};
