#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include "debug.h"
#include "protosim_core.h"
#include "sim_core.h"
#include "avr_ioport.h"
#include "avr_eeprom.h"

typedef struct {
  uint32_t addr, length;
} memory_range_t;

typedef struct {
  memory_range_t range;
  const char *name;
} watch_t;

breakpoint_t breakpoints[MAX_BREAKPOINTS];
int n_breakpoints = 0;

static watch_t watches[MAX_WATCHES];
static int n_watches;
static memory_range_t sram_dumps[MAX_SRAM_DUMPS], eeprom_dump;
static int n_sram_dumps;

static const char sreg_bits[] = "CZNVSHTI";

static void print_sreg(uint8_t sreg) {
  printf("  SREG: ");
  for (int i = 7; i >= 0; i--)
    printf("%c:%d ", sreg_bits[i], (sreg >> i) & 1);
  printf("\n");
}

void dump_registers(avr_t *a) {
  printf("[DBG] === Register Dump @ PC=0x%04x (cycle=%" PRIu64 ") ===\n", a->pc,
         a->cycle);
  for (int r = 0; r < 32; r++) {
    uint8_t v = a->data[r];
    printf("  r%-2d = 0x%02x  %3d  %c\n", r, v, v, isprint(v) ? v : '.');
  }
  uint16_t X = a->data[26] | ((uint16_t)a->data[27] << 8);
  uint16_t Y = a->data[28] | ((uint16_t)a->data[29] << 8);
  uint16_t Z = a->data[30] | ((uint16_t)a->data[31] << 8);
  printf("  X=0x%04x  Y=0x%04x  Z=0x%04x\n", X, Y, Z);
  uint16_t sp = a->data[R_SPL] | ((uint16_t)a->data[R_SPH] << 8);
  printf("  SP=0x%04x\n", sp);
  uint8_t sreg;
  READ_SREG_INTO(a, sreg);
  print_sreg(sreg);
  printf("[DBG] =========================================\n");
}

void dump_watches(avr_t *a) {
  if (n_watches == 0)
    return;
  printf("[DBG] --- Watched Variables ---\n");
  for (int i = 0; i < n_watches; i++) {
    watch_t *w = &watches[i];
    uint32_t val = 0;
    for (int b = (int)w->range.length - 1; b >= 0; b--)
      val = (val << 8) | a->data[w->range.addr + b];
    printf("  %-20s @ SRAM[0x%04x] size=%u = 0x%0*x (%u)\n", w->name,
           w->range.addr, w->range.length, (int)w->range.length * 2, val, val);
  }
}

static void dump_sram_range(avr_t *a, uint32_t base, uint32_t len) {
  printf("[DBG] --- SRAM 0x%04x .. 0x%04x ---\n", base, base + len - 1);
  for (uint32_t off = 0; off < len; off++) {
    if (off % 16 == 0)
      printf("  %04x: ", base + off);
    printf("%02x ", a->data[base + off]);
    if (off % 16 == 15 || off == len - 1) {
      uint32_t row_start = (off / 16) * 16;
      uint32_t row_end = (off < len - 1) ? off : len - 1;
      for (uint32_t pad = row_end % 16; pad < 15; pad++)
        printf("   ");
      printf(" |");
      for (uint32_t k = row_start; k <= row_end; k++) {
        uint8_t c = a->data[base + k];
        printf("%c", isprint(c) ? c : '.');
      }
      printf("|\n");
    }
  }
}

void on_breakpoint_hit(avr_t *a, const char *label) {
  printf("[DBG] BREAKPOINT HIT: %s  PC=0x%04x  cycle=%" PRIu64 "\n", label,
         a->pc, a->cycle);
  if (opt_dump_regs)
    dump_registers(a);
  dump_watches(a);
  for (int i = 0; i < n_sram_dumps; i++)
    dump_sram_range(a, sram_dumps[i].addr, sram_dumps[i].length);
  fflush(stdout);
}

void add_breakpoint_arg(const char *arg) {
  if (n_breakpoints >= MAX_BREAKPOINTS) {
    fprintf(stderr, "WARN: too many breakpoints (max %d)\n", MAX_BREAKPOINTS);
    return;
  }
  breakpoint_t *bp = &breakpoints[n_breakpoints++];
  bp->hit_count = 0;
  strncpy(bp->label, arg, sizeof(bp->label) - 1);
  char *end;
  long addr = strtol(arg, &end, 0);
  bp->addr = (*end == '\0' && end != arg) ? (uint32_t)addr : UINT32_MAX;
}

/* Do not let strtoul accept a sign, skip whitespace or narrow a host
   unsigned long to a different address on the simulated chip. */
const char *parse_avr_number(const char *arg, uint32_t *value) {
  if (!arg || *arg < '0' || *arg > '9') return NULL;
  errno = 0;
  char *end;
  unsigned long n = strtoul(arg, &end, 0);
  if (errno || n > UINT32_MAX) return NULL;
  *value = (uint32_t)n;
  return end;
}

int add_debug_range(const char *option, const char *arg) {
  memory_range_t range;
  int watch = !strcmp(option, "-w");
  const char *p = parse_avr_number(arg, &range.addr);
  if (!p || *p != ':') goto invalid;
  p = parse_avr_number(p + 1, &range.length);
  if (!p || !range.length) goto invalid;
  if (watch) {
    if (*p != ':' || !p[1] || strchr(p + 1, ':') || range.length > 4) goto invalid;
    if (n_watches == MAX_WATCHES) goto full;
    watches[n_watches++] = (watch_t){range, p + 1};
  } else {
    if (*p) goto invalid;
    if (!strcmp(option, "--dump-sram")) {
      if (n_sram_dumps == MAX_SRAM_DUMPS) goto full;
      sram_dumps[n_sram_dumps++] = range;
    } else {
      eeprom_dump = range;
    }
  }
  return 0;
invalid:
  fprintf(stderr, "ERROR: %s requires %s\n", option, watch ? "<addr>:<1-4>:<name>" : "<addr>:<positive length>");
  return -1;
full:
  fprintf(stderr, "ERROR: too many %s requests\n", option);
  return -1;
}

static int range_fits(const char *option, memory_range_t r, uint32_t last) {
  if (r.addr <= last && r.length - 1 <= last - r.addr) return 1;
  fprintf(stderr, "ERROR: %s 0x%x:%u exceeds last address 0x%x\n", option, r.addr, r.length, last);
  return 0;
}

/* Model-specific bounds are known only after processing all options
   and reading the MCU name from the ELF. Check even unused breakpoints. */
int debug_ranges_valid(const avr_t *a) {
  for (int i = 0; i < n_watches; ++i)
    if (!range_fits("-w", watches[i].range, a->ramend)) return 0;
  for (int i = 0; i < n_sram_dumps; ++i)
    if (!range_fits("--dump-sram", sram_dumps[i], a->ramend)) return 0;
  return !eeprom_dump.length || range_fits("--dump-eeprom", eeprom_dump, a->e2end);
}

void dump_eeprom(avr_t *a) {
  if (!eeprom_dump.length) return;
  avr_eeprom_desc_t d = {.offset = (uint16_t)eeprom_dump.addr, .size = eeprom_dump.length};
  if (avr_ioctl(a, AVR_IOCTL_EEPROM_GET, &d) < 0 || !d.ee) {
    fprintf(stderr, "ERROR: --dump-eeprom cannot read %u bytes at 0x%04x\n", eeprom_dump.length, eeprom_dump.addr);
    exit(1);
  }
  printf("[EEPROM] 0x%04x:", eeprom_dump.addr);
  for (uint32_t i = 0; i < eeprom_dump.length; ++i) printf(" %02x", d.ee[i]);
  printf("\n");
}

uint32_t resolve_symbol(elf_firmware_t *f, const char *sym) {
  if (!f) return UINT32_MAX;
  
  int is_wildcard = (strchr(sym, '*') != NULL);
  char stripped_sym[128] = {0};
  
  if (is_wildcard) {
    int j = 0;
    for (int i = 0; sym[i] && j < sizeof(stripped_sym) - 1; i++) {
      if (sym[i] != '*') stripped_sym[j++] = sym[i];
    }
  }

  for (int i = 0; i < (int)f->symbolcount; i++) {
    if (is_wildcard) {
      if (strstr(f->symbol[i]->symbol, stripped_sym) != NULL) {
        return f->symbol[i]->addr;
      }
    } else {
      if (strcmp(f->symbol[i]->symbol, sym) == 0) {
        return f->symbol[i]->addr;
      }
    }
  }
  return UINT32_MAX;
}
