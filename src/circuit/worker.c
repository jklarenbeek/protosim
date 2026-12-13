#include "worker.h"
#include "bus.h"
#include "sdcard.h"
#include "uart_replay.h"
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
static bool interactive, dirty, with_flow, latch, sample_tick;
#ifdef CS_SD
void cs_card_trace(const char *id, bool write, uint32_t sector, const uint8_t *bytes) {
  if (!with_flow) return;
  static const char digits[] = "0123456789abcdef";
  char hex[2 * SD_BYTES + 1];
  for (int i = 0; i < SD_BYTES; i++) {
    hex[2 * i] = digits[bytes[i] >> 4];
    hex[2 * i + 1] = digits[bytes[i] & 15];
  }
  hex[2 * SD_BYTES] = 0;
  fprintf(record, "%s{\"$sd\":[%" PRIu64 ",\"%s\",\"%s\",%" PRIu32 ",\"%s\"]}\n", interactive ? "@" : "",
          sim->now(), id, write ? "write" : "read", sector, hex);
}
#endif
static uint8_t tx_byte;
static void serial_byte(uint8_t byte) {
#ifdef CS_BUS
  cs_bus_tx(byte);
#endif
  if (with_flow)
    fprintf(record, "%s{\"$tx\":[%" PRIu64 ",%u]}\n", interactive ? "@" : "", sim->now(), (unsigned)byte);
  if (latch) {
    tx_byte = byte;
    cs_pending = true;
  }
}
static char supply[32];
static size_t supply_size;
bool cs_pending;

static void edge(void *arg, int level) { cs_pending = true; }

static sim_cycles_t tick(sim_cycles_t when, void *arg) {
  cs_pending = sample_tick = true;
  return when + interval;
}

static void reset(void) {
  dirty = sample_tick = true;
  for (int i = 0; i < state->board.count; i++)
    state->applied[i] = -1;
  cs_pending = true;
  sim->timer(interval, tick, NULL);
}

/* A control reply advances the next batch. Keeping the clock here makes a
 * slow UI equivalent to pausing the machine at a known cycle boundary. */
static bool receive_command(void) {
  char line[256];
  if (uart_replay_interactive)
    printf("@{\"$sync\":\"0.1\",\"room\":%u}\n", uart_replay_room());
  else
    puts("@{\"$sync\":\"0.1\"}");
  fflush(stdout);
  if (!fgets(line, sizeof line, stdin)) return false;
  yyjson_doc *doc = yyjson_read(line, strlen(line), 0);
  if (!doc) return false;
  yyjson_val *cmd = yyjson_doc_get_root(doc);
  yyjson_val *id = yyjson_obj_get(cmd, "switch"), *value = yyjson_obj_get(cmd, "value");
  bool ok = yyjson_is_obj(cmd) && yyjson_obj_size(cmd) == 0;
  yyjson_val *rx = yyjson_obj_get(cmd, "rx");
  if (yyjson_obj_size(cmd) == 1 && uart_replay_interactive && yyjson_is_arr(rx)) {
    uint8_t data[48];
    size_t n = yyjson_arr_size(rx);
    ok = n && n <= sizeof data && n <= uart_replay_room();
    for (size_t j = 0; ok && j < n; j++) {
      yyjson_val *byte = yyjson_arr_get(rx, j);
      ok = yyjson_is_uint(byte) && yyjson_get_uint(byte) <= 255;
      data[j] = yyjson_get_uint(byte);
    }
    if (ok) uart_replay_queue(data, n);
  }
  if (yyjson_obj_size(cmd) == 2 && yyjson_is_bool(value)) {
    for (int i = 0; i < state->board.count; i++) {
      cs_part *c = &state->board.parts[i];
      if (c->kind == SWITCH && yyjson_equals_str(id, c->id)) {
        c->value = yyjson_get_bool(value);
        dirty = true;
        ok = true;
        break;
      }
    }
  }
  yyjson_doc_free(doc);
  return ok;
}

static bool sample(sim_cycles_t now) {
  if (!record) return true;
  char row[(CS_NETS + CS_PARTS) * 32 + 64];
  int len = snprintf(row, sizeof row, "%s[%" PRIu64, interactive ? "@" : "", now);
  for (int i = 0; i < state->board.nets; i++) {
    double v = state->voltage[i];
    /* Most samples are rails. Keep the same decimal representation as
       the slow path without converting those two values at every tick. */
    if (v == 0) {
      memcpy(row + len, ",0", 2);
      len += 2;
    } else if (v == state->board.vcc) {
      memcpy(row + len, supply, supply_size);
      len += supply_size;
    } else if (isnan(v)) {
      memcpy(row + len, ",null", 5);
      len += 5;
    } else
      len += snprintf(row + len, sizeof row - len, ",%.9g", v);
  }
  if (with_flow) {
    cs_currents(state);
    for (int i = 0; i < state->board.count; i++) {
      double amps = state->current[i];
      if (!isfinite(amps)) {
        memcpy(row + len, ",null", 5);
        len += 5;
      } else if (fabs(amps) < 1e-14) {
        memcpy(row + len, ",0", 2);
        len += 2;
      } else
        len += snprintf(row + len, sizeof row - len, ",%.9g", amps);
    }
  }
  memcpy(row + len, "]\n", 3);
  fputs(row, record);
  if (!(++rows % 128)) {
    if (interactive && !receive_command()) return false;
    fflush(record);
  }
  return !ferror(record);
}

bool cs_update(void) {
  cs_state *s = state;
  cs_board *b = &s->board;
  cs_pending = false;
#ifdef CS_BUS
  if (b->device_count && !cs_bus_step(s->error)) goto failed;
#endif
  sim_cycles_t now = sim->now();
  double dt = (now - last) / (double)sim->hz();
  last = now;
  /* Integrate with the previous drive up to this edge. The new drive
     changes algebraic voltages immediately, without advancing time. */
  if (s->analog && dt > 0 && !cs_digital(s, dt)) goto failed;
  bool changed = dirty;
  dirty = false;
  for (int i = 0; i < b->count; i++) {
    cs_part *c = &b->parts[i];
    if (c->kind == CLOCK_SOURCE || c->kind == TX_BIT) {
      int level = c->kind == TX_BIT ? ((tx_byte >> (int)c->value) & 1)
                                    : (fmod(now * (c->value / sim->hz()), 1.) < .5);
      changed |= level != s->level[i];
      s->level[i] = level;
    } else if (c->kind == OUTPUT || c->kind == DRAIN) {
      int level = sim->output(s->pin[i]);
      if (s->pin[i].port == 'B' && s->pin[i].bit == 4) level = cs_avr_oc1b(level);
      if (c->kind == DRAIN && level == 1) level = -1;
      changed |= level != s->level[i];
      s->level[i] = level;
    }
  }
  /* Still poll pin directions, serve bus peers and emit samples at the
     configured cadence even when the digital network has not changed. */
  if (!s->analog && !changed) goto emit;
  if ((changed || !dt) && !cs_digital(s, 0)) goto failed;
#ifdef CS_ANALOG
  // Sample all controls together once per tick, never during Newton trials.
  // Cascades advance one stage per tick, independent of JSON order or GPIO activity.
  if (s->triggers && sample_tick) {
    bool switched = false;
    for (int i = 0; i < b->count; i++) {
      cs_part *c = &b->parts[i];
      if (c->kind != SCHMITT) continue;
      double sense = s->voltage[c->control];
      if (c->closed ? sense <= c->value / 2 : sense >= c->value) {
        c->closed = !c->closed;
        switched = true;
      }
    }
    if (switched && !cs_digital(s, 0)) goto failed;
  }
#endif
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
emit:
#ifdef CS_BUS
  if (with_flow && b->screen) cs_oled_trace(record, interactive, now, b->devices[b->screen - 1].id);
#endif
#ifdef CS_PIXEL_DECODER
  if (b->pixels) cs_pixels(s, now, sim->hz(), with_flow ? record : NULL, interactive);
#endif
  // Compact trace mode samples the scope on ticks. All pin edges above
  // still run through the solver and protocol decoders.
  if (!b->trace_edges && !sample_tick) return true;
  sample_tick = false;
  if (sample(now)) return true;
  snprintf(s->error, CS_ERROR, "trace write or batch acknowledgement failed");
failed:
  fprintf(stderr, "Circuit: %s\n", s->error);
  return false;
}

const cs_lesson *cs_attached_lesson(void) { return &state->board.lesson; }

bool cs_attach(const char *file, const char *trace, bool flow) {
  with_flow = flow && trace;
  cs_state *s = state = calloc(1, sizeof *state);
  if (!s) return false;
  cs_board *b = &s->board;
  interactive = trace && !strcmp(trace, "-");
  if (interactive && !strcmp(file, "-")) {
    size_t max = 1024 * 1024 + 2;
    char *line = malloc(max);
    bool ok = line && fgets(line, (int)max, stdin) && strchr(line, '\n');
    if (ok)
      ok = cs_parse(b, line, strlen(line) - 1, s->error);
    else
      snprintf(s->error, CS_ERROR, "expected a compact circuit document on stdin");
    free(line);
    if (!ok) goto failed;
  } else if (!cs_load(b, file, s->error))
    goto failed;
  cs_avr_pwm_init();
  interval = ((uint64_t)b->tick_us * sim->hz() + 999999) / 1000000;
  if (!strcmp(sim->name, "bramble") && b->vcc != 3.3) {
    snprintf(s->error, CS_ERROR, "RP2 requires vcc 3.3");
    goto failed;
  }
  if (!strcmp(sim->name, "simavr")) sim->analog(SIM_ANALOG_SUPPLY, (uint32_t)lround(b->vcc * 1000));
  for (int i = 0; i < b->count; i++) {
    cs_part *c = &b->parts[i];
    s->level[i] = -1;
    if (c->kind == SCHMITT) s->triggers = true;
    if (c->kind == TX_BIT) latch = true;
    if (c->kind >= RESISTOR) s->analog = true;
    if (c->kind >= NTC) s->nonlinear = true;
    if (c->kind > DRAIN) continue;
    const char *end;
    char id[CS_NAME], pin[CS_NAME];
    strcpy(id, c->id);
    strcpy(pin, c->pin);
    if (sim->pin(c->pin, &s->pin[i], &end) < 0 || *end || !sim->has_pin(s->pin[i])) {
      snprintf(s->error, CS_ERROR, "%s: unavailable pin %s", id, pin);
      goto failed;
    }
    for (int j = 0; j < i; j++) {
      if (b->parts[j].kind <= DRAIN && s->pin[j].port == s->pin[i].port && s->pin[j].bit == s->pin[i].bit) {
        snprintf(s->error, CS_ERROR, "%s: duplicate pin binding", id);
        goto failed;
      }
    }
    if (c->kind != INPUT_PIN) sim->watch(s->pin[i], edge, NULL);
  }
#ifndef CS_PIXEL_DECODER
  if (b->pixels) {
    snprintf(s->error, CS_ERROR, "addressable LEDs require PIXELS=1");
    goto failed;
  }
#endif
#ifndef CS_ANALOG
  if (s->analog) {
    snprintf(s->error, CS_ERROR, "passive components require ANALOG=1");
    goto failed;
  }
#endif
#ifdef CS_BUS
  if (!cs_bus_attach(b, s->error)) goto failed;
#else
  if (b->device_count) {
    snprintf(s->error, CS_ERROR, "controller devices require BUS=1");
    goto failed;
  }
#endif
  if (trace) {
    supply_size = snprintf(supply, sizeof supply, ",%.9g", b->vcc);
    record = interactive ? stdout : fopen(trace, "wbx");
    if (!record) {
      snprintf(s->error, CS_ERROR, "trace must be a new writable file");
      goto failed;
    }
    fprintf(record, "%s{\"$trace\":\"%s\",\"hz\":%u,\"nets\":[", interactive ? "@" : "",
            with_flow ? "0.2" : "0.1", sim->hz());
    for (int i = 0; i < b->nets; i++)
      fprintf(record, "%s\"%s\"", i ? "," : "", b->net[i]);
    if (with_flow) {
      fputs("],\"amps\":[", record);
      for (int i = 0; i < b->count; i++)
        fprintf(record, "%s\"%s\"", i ? "," : "", b->parts[i].id);
    }
    fputs("]}\n", record);
  }
  if (with_flow || latch || b->device_count) uart_replay_observe(serial_byte);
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
  bool ok = !record || record == stdout || !fclose(record);
  record = NULL;
#ifdef CS_BUS
  cs_bus_close();
#endif
  cs_free(&state->board);
  free(state);
  state = NULL;
  return ok;
}
