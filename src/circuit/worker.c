#include "worker.h"
#include <inttypes.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* One worker process owns one MCU. Coalesce all events within a backend
 * step and settle only once the register write that raised the IRQ is done. */
static cs_state *state;
static FILE *record;
static sim_cycles_t last, interval;
static unsigned rows;
bool cs_pending;

static void edge(void *arg, int level) { cs_pending = true; }

static sim_cycles_t tick(sim_cycles_t when, void *arg) {
  cs_pending = true;
  return when + interval;
}

static void reset(void) {
  for (int i = 0; i < state->board.count; i++)
    state->applied[i] = -1;
  cs_pending = true;
  sim->timer(interval, tick, NULL);
}

static bool sample(sim_cycles_t now) {
  if (!record) return true;
  fprintf(record, "[%" PRIu64, now);
  for (int i = 0; i < state->board.nets; i++) {
    double v = state->voltage[i];
    if (isnan(v))
      fputs(",null", record);
    else
      fprintf(record, ",%.9g", v);
  }
  fputs("]\n", record);
  if (!(++rows % 128)) fflush(record);
  return !ferror(record);
}

bool cs_update(void) {
  cs_state *s = state;
  cs_board *b = &s->board;
  cs_pending = false;
  sim_cycles_t now = sim->now();
  double dt = (now - last) / (double)sim->hz();
  last = now;
  /* Integrate with the previous drive up to this edge. The new drive
     changes algebraic voltages immediately, without advancing time. */
  if (s->analog && dt > 0 && !cs_digital(s, dt)) goto failed;
  bool changed = false;
  for (int i = 0; i < b->count; i++) {
    cs_part *c = &b->parts[i];
    if (c->kind == OUTPUT || c->kind == DRAIN) {
      int level = sim->output(s->pin[i]);
      if (c->kind == DRAIN && level == 1) level = -1;
      changed |= level != s->level[i];
      s->level[i] = level;
    }
  }
  if ((!s->analog || changed || !dt) && !cs_digital(s, 0)) goto failed;
  for (int i = 0; i < b->count; i++) {
    cs_part *c = &b->parts[i];
    double v = s->voltage[c->a];
    if (isnan(v)) v = 0;
    if (c->kind == ADC_PIN) {
      int mv = (int)lround(fmin(b->vcc, fmax(0, v)) * 1000);
      if (s->applied[i] != mv && sim->analog(c->channel, mv) < 0) {
        snprintf(s->error, CS_ERROR, "%s: unavailable ADC channel", c->id);
        goto failed;
      }
      s->applied[i] = mv;
    } else if (c->kind == INPUT_PIN || c->kind == DRAIN) {
      int level = v >= b->vcc * .5;
      if (s->applied[i] != level) sim->drive(s->pin[i], level);
      s->applied[i] = level;
    }
  }
  if (sample(now)) return true;
  snprintf(s->error, CS_ERROR, "trace write failed");
failed:
  fprintf(stderr, "Circuit: %s\n", s->error);
  return false;
}

bool cs_attach(const char *file, const char *trace) {
  cs_state *s = state = calloc(1, sizeof *state);
  if (!s) return false;
  cs_board *b = &s->board;
  if (!cs_load(b, file, s->error)) goto failed;
  interval = ((uint64_t)b->tick_us * sim->hz() + 999999) / 1000000;
  if (!strcmp(sim->name, "bramble") && b->vcc != 3.3) {
    snprintf(s->error, CS_ERROR, "RP2 requires vcc 3.3");
    goto failed;
  }
  if (!strcmp(sim->name, "simavr")) sim->analog(SIM_ANALOG_SUPPLY, (uint32_t)lround(b->vcc * 1000));
  for (int i = 0; i < b->count; i++) {
    cs_part *c = &b->parts[i];
    s->level[i] = -1;
    if (c->kind >= RESISTOR) s->analog = true;
    if (c->kind > DRAIN) continue;
    const char *end;
    if (sim->pin(c->pin, &s->pin[i], &end) < 0 || *end || !sim->has_pin(s->pin[i])) {
      snprintf(s->error, CS_ERROR, "%s: unavailable pin %s", c->id, c->pin);
      goto failed;
    }
    for (int j = 0; j < i; j++) {
      if (b->parts[j].kind <= DRAIN && s->pin[j].port == s->pin[i].port && s->pin[j].bit == s->pin[i].bit) {
        snprintf(s->error, CS_ERROR, "%s: duplicate pin binding", c->id);
        goto failed;
      }
    }
    if (c->kind != INPUT_PIN) sim->watch(s->pin[i], edge, NULL);
  }
#ifndef CS_ANALOG
  if (s->analog) {
    snprintf(s->error, CS_ERROR, "passive components require ANALOG=1");
    goto failed;
  }
#endif
  if (trace) {
    record = fopen(trace, "wbx");
    if (!record) {
      snprintf(s->error, CS_ERROR, "trace must be a new writable file");
      goto failed;
    }
    fprintf(record, "{\"$trace\":\"0.1\",\"hz\":%u,\"nets\":[", sim->hz());
    for (int i = 0; i < b->nets; i++)
      fprintf(record, "%s\"%s\"", i ? "," : "", b->net[i]);
    fputs("]}\n", record);
  }
  sim->on_reset(reset);
  reset();
  if (cs_update()) return true;
  cs_finish();
  return false;
failed:
  fprintf(stderr, "Circuit: %s\n", s->error);
  cs_finish();
  return false;
}

bool cs_finish(void) {
  bool ok = !record || !fclose(record);
  record = NULL;
  cs_free(&state->board);
  free(state);
  state = NULL;
  return ok;
}
