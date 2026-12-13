#ifndef DEBUG_H
#define DEBUG_H

#include <stdint.h>
#include "sim_avr.h"
#include "sim_elf.h"
#include "protosim_core.h"

typedef struct {
  uint32_t addr;
  char label[64];
  uint64_t hit_count;
} breakpoint_t;

extern breakpoint_t breakpoints[MAX_BREAKPOINTS];
extern int n_breakpoints;

void add_breakpoint_arg(const char *arg);
const char *parse_avr_number(const char *arg, uint32_t *value);
int add_debug_range(const char *option, const char *arg);
int debug_ranges_valid(const avr_t *a);

void dump_registers(avr_t *a);
void dump_watches(avr_t *a);
void dump_eeprom(avr_t *a);
void on_breakpoint_hit(avr_t *a, const char *label);

uint32_t resolve_symbol(elf_firmware_t *f, const char *sym);

#endif /* DEBUG_H */
