#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <inttypes.h>
#include "profiling.h"
#include "sim_core.h"
#include "protosim_core.h"

/* ═══════════════════════════════════════════════════════════════
   Profiling structures (internal to this module)
   ═══════════════════════════════════════════════════════════════ */

typedef struct {
  char name[64];
  uint32_t start;        /* flash byte address, inclusive       */
  uint32_t end;          /* flash byte address, exclusive       */
  uint64_t total_cycles; /* total cycles inside this function   */
  uint64_t call_count;
  uint64_t self_cycles;  /* cycles at PCs in this symbol range  */
} func_profile_t;

typedef struct {
  int caller_func;
  int callee_func;
  uint64_t call_count;
  uint64_t total_cycles;
} cg_edge_t;

typedef struct {
  int func_idx, caller_func;
  uint64_t entry_cycle;
} call_frame_t;

/* Each interrupt level owns its elapsed time and a slice of the call
   stack. Use the same nesting limit as the linked simavr implementation. */
typedef struct {
  uint64_t cycles;
  uint32_t excess;
  uint16_t base;
  uint8_t vector;
} execution_t;

typedef struct {
  uint64_t entries, cycles;
} irq_total_t;

/* ═══════════════════════════════════════════════════════════════
   Globals (Profiling)
   ═══════════════════════════════════════════════════════════════ */

int opt_coverage = 0;
int opt_profile = 0;
int opt_callgraph = 0;
const char *opt_profile_out = NULL;

static uint8_t *coverage_map = NULL;
static uint32_t flash_words;
static func_profile_t func_table[MAX_FUNCTIONS];
int n_funcs = 0;
static cg_edge_t *cg_edges;
static int n_cg_edges = 0;
static call_frame_t call_stack[MAX_CALL_DEPTH];
static int call_depth = 0;
static execution_t contexts[1 + sizeof(avr->interrupts.running) / sizeof(avr->interrupts.running[0])];
static unsigned irq_depth;
static irq_total_t *irq_totals;
static int symbols_truncated, edges_truncated, frames_truncated;
static uint64_t unresolved_calls;

/* ═══════════════════════════════════════════════════════════════
   Internal Helpers
   ═══════════════════════════════════════════════════════════════ */

static int pc_to_func(uint32_t pc) {
  /* Most steps stay in the same function. On a miss, binary search
     the sorted table for the last start at or below pc. */
  static int last = -1;
  if (last >= 0 && pc >= func_table[last].start && pc < func_table[last].end)
    return last;
  int lo = 0, hi = n_funcs;
  while (lo < hi) {
    int mid = lo + (hi - lo) / 2;
    if (func_table[mid].start <= pc) lo = mid + 1;
    else hi = mid;
  }
  if (!lo || pc >= func_table[lo - 1].end) return -1;
  last = lo - 1;
  return last;
}

static int cmp_sym_addr(const void *a, const void *b) {
  const avr_symbol_t *sa = *(const avr_symbol_t **)a;
  const avr_symbol_t *sb = *(const avr_symbol_t **)b;
  if (sa->addr != sb->addr) return sa->addr > sb->addr ? 1 : -1;
  /* Retain the interrupt table name and prefer sized symbols over
     linker labels when the same byte has several names. */
  int va = !strcmp(sa->symbol, "__vectors"), vb = !strcmp(sb->symbol, "__vectors");
  if (va != vb) return vb - va;
  if (sa->size != sb->size) return sa->size > sb->size ? -1 : 1;
  return strcmp(sa->symbol, sb->symbol);
}

static int cmp_func_self_desc(const void *a, const void *b) {
  const func_profile_t *fa = *(const func_profile_t *const *)a;
  const func_profile_t *fb = *(const func_profile_t *const *)b;
  /* qsort need not preserve equal keys. Order ties by flash address
     so the GNU and UCRT reports and hot paths agree. */
  if (fa->self_cycles == fb->self_cycles)
    return (fa->start > fb->start) - (fa->start < fb->start);
  return (fa->self_cycles < fb->self_cycles) -
         (fa->self_cycles > fb->self_cycles);
}

static int cmp_edge_cycles_desc(const void *a, const void *b) {
  const cg_edge_t *ea = (const cg_edge_t *)a;
  const cg_edge_t *eb = (const cg_edge_t *)b;
  if (ea->total_cycles == eb->total_cycles) {
    if (ea->caller_func != eb->caller_func) return ea->caller_func - eb->caller_func;
    return ea->callee_func - eb->callee_func;
  }
  return (ea->total_cycles < eb->total_cycles) -
         (ea->total_cycles > eb->total_cycles);
}

/* ═══════════════════════════════════════════════════════════════
   Public API
   ═══════════════════════════════════════════════════════════════ */

void build_func_table(elf_firmware_t *f, uint32_t flashend) {
  if (!f || f->symbolcount == 0)
    return;

  avr_symbol_t **sorted = malloc(f->symbolcount * sizeof(avr_symbol_t *));
  if (!sorted) {
    fprintf(stderr, "ERROR: symbol table allocation failed\n");
    exit(1);
  }
  for (int i = 0; i < (int)f->symbolcount; i++)
    sorted[i] = f->symbol[i];
  qsort(sorted, f->symbolcount, sizeof(avr_symbol_t *), cmp_sym_addr);

  n_funcs = 0;
  for (int i = 0; i < (int)f->symbolcount; i++) {
    uint32_t addr = sorted[i]->addr;
    const char *name = sorted[i]->symbol;

    if (!*name || *name == '.' || *name == '$' || addr >= flashend || (addr & 1u))
      continue;
    if (n_funcs && func_table[n_funcs - 1].start == addr) continue;

    /* Only count words actually present in a flash segment. A sparse
       ELF can leave a large gap between the kernel and a high section. */
    uint32_t end = 0;
    for (const fw_chunk_t *c = f->chunks; c; c = c->next) {
      if ((c->type == FLASH || c->type == UNKNOWN) && addr >= c->addr && addr - c->addr < c->size) {
        end = c->size > flashend - c->addr ? flashend + 1 : c->addr + c->size;
        break;
      }
    }
    if (!end) continue;
    if (n_funcs && func_table[n_funcs - 1].end > addr)
      func_table[n_funcs - 1].end = addr;
    /* Clip the last retained range before reporting the first omitted
       symbol. Otherwise its cycles leak into the last visible row. */
    if (n_funcs == MAX_FUNCTIONS) {
      symbols_truncated = 1;
      break;
    }
    func_profile_t *fp = &func_table[n_funcs++];
    strncpy(fp->name, name, sizeof(fp->name) - 1);
    fp->start = addr;
    fp->end = end;
    fp->total_cycles = 0;
    fp->call_count = 0;
    fp->self_cycles = 0;
  }
  free(sorted);
}

void profiling_alloc(uint32_t flashend) {
  flash_words = (flashend >> 1) + 1;
  if (opt_profile || opt_callgraph) {
    cg_edges = calloc(MAX_CG_EDGES, sizeof(*cg_edges));
    irq_totals = calloc(UINT8_MAX + 1, sizeof(*irq_totals));
    if (!cg_edges || !irq_totals) {
      fprintf(stderr, "ERROR: call graph allocation failed\n");
      exit(1);
    }
  }
  if (opt_coverage) {
    coverage_map = calloc((flash_words + 7) / 8, 1);
    if (!coverage_map) {
      fprintf(stderr, "ERROR: coverage allocation failed\n");
      exit(1);
    }
  }
}

/* simavr may dispatch an interrupt after executing a CALL but before
   avr_run returns. In that case the saved return PC is the CALL target.
   Peek at the word address in simavr's _avr_pop_addr order without
   popping it or triggering SRAM read callbacks. */
static int call_target(void) {
  if (avr->interrupts.running_ptr <= irq_depth) return pc_to_func(avr->pc);

  uint32_t sp = _avr_sp_get(avr);
  unsigned width = avr->address_size;
  if ((width != 2 && width != 3) || sp + width > avr->ramend) return -1;
  uint32_t word = 0;
  for (unsigned i = 1; i <= width; i++) word = (word << 8) | avr->data[sp + i];
  return pc_to_func(word << 1);
}

/* Counts include calls still open at reset or stop. Only charge the
   interval actually observed in this context, including its callees. */
static void finish_frame(uint64_t now) {
  const call_frame_t *fr = &call_stack[--call_depth];
  uint64_t cycles = now - fr->entry_cycle;
  if (fr->func_idx < 0) return;
  func_table[fr->func_idx].total_cycles += cycles;
  if (fr->caller_func < 0 || !opt_callgraph) return;

  int e = 0;
  while (e < n_cg_edges && (cg_edges[e].caller_func != fr->caller_func ||
                            cg_edges[e].callee_func != fr->func_idx)) e++;
  if (e == MAX_CG_EDGES) {
    edges_truncated = 1;
    return;
  }
  if (e == n_cg_edges) {
    cg_edges[e].caller_func = fr->caller_func;
    cg_edges[e].callee_func = fr->func_idx;
    n_cg_edges++;
  }
  cg_edges[e].call_count++;
  cg_edges[e].total_cycles += cycles;
}

static void finish_context(void) {
  execution_t *ctx = &contexts[irq_depth];
  while (call_depth > ctx->base) finish_frame(ctx->cycles);
  if (irq_depth) {
    irq_totals[ctx->vector].cycles += ctx->cycles;
    irq_depth--;
  }
}

void profiling_step(uint32_t pre_pc, uint64_t elapsed, int was_awake) {
  int executed = was_awake && elapsed && pre_pc < avr->flashend;
  if (executed && coverage_map) {
    uint32_t word = pre_pc >> 1;
    coverage_map[word >> 3] |= (uint8_t)(1u << (word & 7));
  }
  if (!opt_callgraph && !opt_profile) return;

  execution_t *ctx = &contexts[irq_depth];
  ctx->cycles += elapsed;
  if (executed) {
    int current = pc_to_func(pre_pc);
    if (current >= 0) func_table[current].self_cycles += elapsed;
    uint16_t op = flash_read16(avr, pre_pc);
    if (is_any_call(op)) {
      int target = call_target();
      if (target >= 0) func_table[target].call_count++;
      if (target < 0 || current < 0) unresolved_calls++;
      if (call_depth == MAX_CALL_DEPTH) {
        /* Match excess returns without consuming any retained frames. */
        ctx->excess++;
        frames_truncated = 1;
      } else {
        call_stack[call_depth++] = (call_frame_t){target, current, ctx->cycles};
      }
    } else if (is_RET(op)) {
      if (ctx->excess) ctx->excess--;
      else if (call_depth > ctx->base) finish_frame(ctx->cycles);
    } else if (is_RETI(op) && irq_depth) {
      finish_context();
    }
  }

  /* Dispatch follows the instruction, even when it was a CALL or RET.
     A vector jump or ordinary symbol change alone never starts a frame.
     The interrupted clock stays frozen while its handler is running. */
  if (avr->interrupts.running_ptr > irq_depth) {
    uint8_t vector = avr->interrupts.running[irq_depth]->vector;
    contexts[++irq_depth] = (execution_t){.base = call_depth, .vector = vector};
    irq_totals[vector].entries++;
  }
}

void finalize_call_stack(void) {
  while (irq_depth) finish_context();
  finish_context();
  contexts[0] = (execution_t){0};
}

static void report_symbol_limit(FILE *out, const char *tag) {
  if (symbols_truncated)
    fprintf(out, "[%s]  WARNING: symbol table truncated at %d entries. Results are partial.\n",
            tag, MAX_FUNCTIONS);
}

void report_coverage(FILE *out, uint64_t total_cycles, uint32_t freq) {
  fprintf(out,
          "\n[COV] ════════════════════════════════════════════════════════\n"
          "[COV]  Code Coverage Report\n"
          "[COV] ════════════════════════════════════════════════════════\n");

  if (!coverage_map || n_funcs == 0) {
    fprintf(out, "[COV]  (no data — requires --coverage with an ELF input)\n");
    return;
  }

  report_symbol_limit(out, "COV");
  uint32_t total_words = 0, hit_words = 0;
  uint32_t instructions = 0, reached = 0;
  int hit_symbols = 0;

  fprintf(out, "[COV]  %-32s  %6s  %6s  %8s\n", "ELF symbol range", "Words", "Hit",
          "Coverage");
  fprintf(out, "[COV]  %-32s  %6s  %6s  %8s\n",
          "--------------------------------", "------", "------", "--------");

  for (int fi = 0; fi < n_funcs; fi++) {
    func_profile_t *fp = &func_table[fi];
    uint32_t fwords = 0, fhit = 0;
    int operand = 0;
    for (uint32_t pc = fp->start; pc < fp->end; pc += 2) {
      uint32_t wi = pc >> 1;
      if (wi >= flash_words)
        break;
      fwords++;
      int hit = (coverage_map[wi >> 3] >> (wi & 7)) & 1;
      fhit += hit;
      /* Linear estimate only. Like simavr's skip decoder, count the
         operand of JMP, CALL, LDS or STS as part of the preceding op. */
      if (operand) {
        operand = 0;
      } else if (pc + 1 < fp->end) {
        uint16_t op = flash_read16(avr, pc);
        operand = (op & 0xfe0c) == 0x940c || (op & 0xfc0f) == 0x9000;
        instructions++;
        reached += hit;
      }
    }
    if (fwords == 0)
      continue;
    hit_symbols += fhit != 0;
    total_words += fwords;
    hit_words += fhit;
    double pct = 100.0 * fhit / fwords;
    const char *tag = (fhit == 0)    ? "  ← NEVER REACHED"
                      : (pct < 50.0) ? "  ← PARTIAL"
                                     : "";
    fprintf(out, "[COV]  %-32s  %6u  %6u  %7.1f%%%s\n", fp->name, fwords, fhit,
            pct, tag);
  }

  fprintf(out, "[COV]  %-32s  %6s  %6s  %8s\n",
          "--------------------------------", "------", "------", "--------");
  double tot_pct = total_words ? 100.0 * hit_words / total_words : 0.0;
  fprintf(out, "[COV]  %-32s  %6u  %6u  %7.1f%%\n", "TOTAL", total_words,
          hit_words, tot_pct);
  fprintf(out, "[COV]  Symbols reached: %d / %d (%.1f%%)\n", hit_symbols, n_funcs,
          100.0 * hit_symbols / n_funcs);
  fprintf(out, "[COV]  Instruction starts (linear estimate): %u / %u (%.1f%%)\n",
          reached, instructions, instructions ? 100.0 * reached / instructions : 0.0);

  if (freq > 0) {
    double ms = (double)total_cycles * 1000.0 / freq;
    fprintf(out,
            "[COV]\n[COV]  Simulated time : %.3f ms @ %u Hz  (%" PRIu64
            " cycles)\n",
            ms, freq, total_cycles);
  }
  fprintf(out,
          "[COV] ════════════════════════════════════════════════════════\n");
}

void report_profile(FILE *out, uint64_t total_cycles, uint32_t freq) {
  fprintf(
      out,
      "\n[PROF] "
      "═══════════════════════════════════════════════════════════════════\n"
      "[PROF]  Flat Performance Profile  (simulated cycles by ELF symbol)\n"
      "[PROF] "
      "═══════════════════════════════════════════════════════════════════\n");

  report_symbol_limit(out, "PROF");
  int shown = 0;
  for (int i = 1; irq_totals && i <= UINT8_MAX; i++) {
    if (!irq_totals[i].entries) continue;
    if (!shown) {
      fprintf(out, "[IRQ]  Vector  Entries  Cycles including callees, excluding nested IRQs\n");
      shown = 1;
    }
    fprintf(out, "[IRQ]  %6d  %7" PRIu64 "  %" PRIu64 "\n",
            i, irq_totals[i].entries, irq_totals[i].cycles);
  }
  if (!opt_profile || n_funcs == 0) {
    fprintf(out, "[PROF]  (no symbol data — requires --profile with an ELF input)\n");
    return;
  }

  const func_profile_t *sorted[MAX_FUNCTIONS];
  int n = n_funcs;
  for (int i = 0; i < n; i++) sorted[i] = &func_table[i];
  qsort(sorted, n, sizeof(*sorted), cmp_func_self_desc);

  fprintf(out, "[PROF]  %4s  %-28s  %14s  %7s  %10s  %12s\n", "Rank",
          "Function", "Self Cycles", "Self %", "Calls", "Cyc/Call");
  fprintf(out, "[PROF]  %4s  %-28s  %14s  %7s  %10s  %12s\n", "----",
          "----------------------------", "--------------", "-------",
          "----------", "------------");

  uint64_t accounted = 0;
  for (int i = 0; i < n; i++) {
    const func_profile_t *fp = sorted[i];
    accounted += fp->self_cycles;
    if (fp->self_cycles == 0 && fp->call_count == 0)
      continue;
    double pct = total_cycles ? 100.0 * fp->self_cycles / total_cycles : 0.0;
    uint64_t cpc = fp->call_count ? fp->self_cycles / fp->call_count : 0;
    const char *hot = (pct >= 20.0)  ? "  ◄ HOT"
                      : (pct >= 5.0) ? "  ◄ warm"
                                     : "";
    fprintf(out,
            "[PROF]  %4d  %-28s  %14" PRIu64 "  %6.2f%%  %10" PRIu64
            "  %12" PRIu64 "%s\n",
            i + 1, fp->name, fp->self_cycles, pct, fp->call_count, cpc, hot);
  }

  if (accounted < total_cycles)
    fprintf(out, "[PROF]  Unattributed cycles (idle steps or outside symbols): %" PRIu64 "\n",
            total_cycles - accounted);
  fprintf(out, "[PROF]\n");
  if (freq > 0) {
    double ms = (double)total_cycles * 1000.0 / freq;
    fprintf(out,
            "[PROF]  Total cycles   : %" PRIu64 "\n"
            "[PROF]  Simulated time : %.3f ms @ %u Hz\n",
            total_cycles, ms, freq);
  } else {
    fprintf(out, "[PROF]  Total cycles   : %" PRIu64 "\n", total_cycles);
  }
  fprintf(
      out,
      "[PROF] "
      "═══════════════════════════════════════════════════════════════════\n");
}

static void print_cg_subtree(FILE *out, int fi, int depth,
                             uint64_t total_cycles, uint8_t *visited,
                             int max_depth) {
  if (depth > max_depth || fi < 0 || fi >= n_funcs)
    return;
  if (visited[fi])
    return;
  visited[fi] = 1;

  /* The edge summary already sorted these. Avoid a 96 KiB automatic
     array at every level of the display tree. */
  for (int c = 0; c < n_cg_edges; c++) {
    const cg_edge_t *edge = &cg_edges[c];
    if (edge->caller_func != fi) continue;
    int callee = edge->callee_func;
    if (callee < 0 || callee >= n_funcs)
      continue;
    double pct = total_cycles ? 100.0 * edge->total_cycles / total_cycles : 0.0;
    uint64_t avg = edge->total_cycles / edge->call_count;

    fprintf(out, "[CG]   ");
    for (int d = 0; d < depth; d++)
      fprintf(out, "  ");
    fprintf(out,
            "→ %-26s  %7" PRIu64 " calls  %14" PRIu64
            " cyc  %6.2f%%  avg %10" PRIu64 "\n",
            func_table[callee].name, edge->call_count,
            edge->total_cycles, pct, avg);

    print_cg_subtree(out, callee, depth + 1, total_cycles, visited, max_depth);
  }
}

void report_callgraph(FILE *out, uint64_t total_cycles, uint32_t freq) {
  fprintf(
      out,
      "\n[CG] "
      "═══════════════════════════════════════════════════════════════════\n"
      "[CG]  Call Graph  (cycle costs per call edge)\n"
      "[CG] "
      "═══════════════════════════════════════════════════════════════════\n");

  report_symbol_limit(out, "CG");
  if (frames_truncated)
    fprintf(out, "[CG]  WARNING: call stack truncated at %d frames. Deeper calls omitted.\n", MAX_CALL_DEPTH);
  if (edges_truncated)
    fprintf(out, "[CG]  WARNING: edge table truncated at %d edges. New edges omitted.\n", MAX_CG_EDGES);
  if (unresolved_calls)
    fprintf(out, "[CG]  Calls with unresolved caller or callee omitted: %" PRIu64 "\n", unresolved_calls);
  if (n_cg_edges == 0) {
    fprintf(
        out,
        "[CG]  (no call graph data — no resolved calls in this run)\n");
    return;
  }

  qsort(cg_edges, n_cg_edges, sizeof(*cg_edges), cmp_edge_cycles_desc);
  fprintf(out, "[CG]  Includes open calls through reset or stop. Interrupt time excluded.\n"
               "[CG]  Jumps and fall-through stay in the entered call frame.\n");

  fprintf(out, "[CG]\n[CG]  Edge Summary (sorted by total cycles consumed):\n");
  fprintf(out, "[CG]  %-24s  %-24s  %8s  %14s  %7s  %12s\n", "Caller", "Callee",
          "Calls", "Total Cycles", "% Time", "Avg Cycles");
  fprintf(out, "[CG]  %-24s  %-24s  %8s  %14s  %7s  %12s\n",
          "------------------------", "------------------------", "--------",
          "--------------", "-------", "------------");

  for (int e = 0; e < n_cg_edges; e++) {
    const cg_edge_t *edge = &cg_edges[e];
    if (edge->callee_func >= n_funcs ||
        edge->caller_func >= n_funcs)
      continue;
    double pct = total_cycles ? 100.0 * edge->total_cycles / total_cycles : 0.0;
    uint64_t avg = edge->total_cycles / edge->call_count;
    const char *hot = (pct >= 20.0) ? " ◄ HOT" : (pct >= 5.0) ? " ◄ warm" : "";
    fprintf(out,
            "[CG]  %-24s  %-24s  %8" PRIu64 "  %14" PRIu64
            "  %6.2f%%  %12" PRIu64 "%s\n",
            func_table[edge->caller_func].name,
            func_table[edge->callee_func].name, edge->call_count,
            edge->total_cycles, pct, avg, hot);
  }

  fprintf(out, "[CG]\n[CG]  Call Tree:\n");
  fprintf(out, "[CG]   %-28s  %7s  %14s  %7s  %10s\n", "Function", "Calls",
          "Total Cycles", "% Time", "Avg Cyc");
  fprintf(out, "[CG]   %-28s  %7s  %14s  %7s  %10s\n",
          "----------------------------", "-------", "--------------",
          "-------", "----------");

  uint8_t is_callee[MAX_FUNCTIONS] = {0};
  for (int e = 0; e < n_cg_edges; e++)
    if (cg_edges[e].callee_func < MAX_FUNCTIONS)
      is_callee[cg_edges[e].callee_func] = 1;

  uint8_t visited[MAX_FUNCTIONS] = {0};
  for (int fi = 0; fi < n_funcs; fi++) {
    if (is_callee[fi])
      continue;

    uint8_t has_outgoing = 0;
    for (int e = 0; e < n_cg_edges; e++) {
      if (cg_edges[e].caller_func == fi) {
        has_outgoing = 1;
        break;
      }
    }

    if (!func_table[fi].call_count) {
      if (has_outgoing) {
        fprintf(out, "[CG]   %s\n", func_table[fi].name);
        print_cg_subtree(out, fi, 1, total_cycles, visited, 8);
      }
      continue;
    }

    double pct =
        total_cycles ? 100.0 * func_table[fi].total_cycles / total_cycles : 0.0;
    uint64_t avg = func_table[fi].call_count
                       ? func_table[fi].total_cycles / func_table[fi].call_count
                       : 0;
    fprintf(out,
            "[CG]   %-28s  %7" PRIu64 "  %14" PRIu64 "  %6.2f%%  %10" PRIu64
            "\n",
            func_table[fi].name, func_table[fi].call_count,
            func_table[fi].total_cycles, pct, avg);
    print_cg_subtree(out, fi, 1, total_cycles, visited, 8);
  }

  fprintf(out, "[CG]\n[CG]  Hot Path (highest-cost execution chain):\n[CG]  ");
  if (n_cg_edges > 0) {
    int root = cg_edges[0].caller_func;
    for (int guard = 0; guard < n_funcs; guard++) {
      int parent = -1;
      for (int e = 0; e < n_cg_edges; e++)
        if (cg_edges[e].callee_func == root) {
          parent = cg_edges[e].caller_func;
          break;
        }
      if (parent < 0)
        break;
      root = parent;
    }

    int cur = root;
    int path_len = 0;
    uint8_t path_seen[MAX_FUNCTIONS] = {0};
    while (cur >= 0 && cur < n_funcs && !path_seen[cur]) {
      path_seen[cur] = 1;
      if (path_len > 0)
        fprintf(out, " → ");
      fprintf(out, "%s", func_table[cur].name);
      path_len++;
      int next = -1;
      uint64_t best = 0;
      for (int e = 0; e < n_cg_edges; e++)
        if (cg_edges[e].caller_func == cur &&
            cg_edges[e].total_cycles > best) {
          best = cg_edges[e].total_cycles;
          next = cg_edges[e].callee_func;
        }
      cur = next;
    }
    double path_pct =
        total_cycles ? 100.0 * cg_edges[0].total_cycles / total_cycles : 0.0;
    fprintf(out, "\n[CG]  (hottest single edge: %.1f%% of total runtime)\n",
            path_pct);
  }

  if (freq > 0) {
    double ms = (double)total_cycles * 1000.0 / freq;
    fprintf(out, "[CG]\n[CG]  Total cycles : %" PRIu64 "  (%.3f ms @ %u Hz)\n",
            total_cycles, ms, freq);
  }
  fprintf(
      out,
      "[CG] "
      "═══════════════════════════════════════════════════════════════════\n");
}
