/* Conventional current leaves net A through the part and enters net B.
 * Single-ended parts return to ground, except pull-ups which return to VCC.
 * A driver delivering power therefore has a negative signed branch current. */
#include "worker.h"
#include "models.h"

void cs_currents(cs_state *s) {
  cs_board *b = &s->board;
  int unknown[CS_NETS] = {0};
  double leaving[CS_NETS] = {0};
  for (int i = 0; i < b->count; i++) {
    cs_part *c = b->parts + i;
    int a = c->a, z = c->kind == PULLUP ? CS_VCC : c->b;
    double v = s->voltage[a] - s->voltage[z];
#ifdef CS_ANALOG
    if (c->kind >= NTC) {
      double leads[5] = {0};
      cs_leads(c, s->voltage, leads);
      s->current[i] = leads[0];
      for (int j = 0; j < cs_pins(c->kind); j++)
        leaving[cs_net(c, j)] += leads[j];
      continue;
    }
#endif
    double amps = 0;
    switch (c->kind) {
    case CAPACITOR:
    case INDUCTOR:
      amps = s->current[i];
      break; // companion models in analog.c
    case LAMP:
    case RESISTOR:
      amps = v / c->value;
      break;
    case PULLUP:
    case PULLDOWN:
      amps = v / 50000;
      break;
    case DRAIN:
    case OUTPUT:
      if (s->level[i] != -1) amps = NAN;
      break;
    case SOURCE:
    case TX_BIT:
    case CLOCK_SOURCE:
      amps = NAN;
      break;
    case SWITCH:
      if (c->value) amps = NAN;
      break;
    default:
      break; // high impedance
    }
    s->current[i] = amps;
    if (isfinite(amps)) {
      leaving[a] += amps;
      leaving[z] -= amps;
    } else {
      ++unknown[a];
      ++unknown[z];
    }
  }

  /* Kirchhoff's current law fixes the last unknown at any non-rail net.
     Peel branches until only ambiguous ideal-source and switch loops
     remain. Their currents stay null, never a made-up equal split. */
  bool progress;
  do {
    progress = false;
    for (int i = 0; i < b->count; i++) {
      if (isfinite(s->current[i])) continue;
      cs_part *c = b->parts + i;
      if (c->kind == PULLUP || c->kind == PULLDOWN) continue;
      int a = c->a, z = c->b;
      double amps;
      if (a >= 2 && unknown[a] == 1)
        amps = -leaving[a];
      else if (z >= 2 && unknown[z] == 1)
        amps = leaving[z];
      else
        continue;
      s->current[i] = amps;
      --unknown[a];
      --unknown[z];
      leaving[a] += amps;
      leaving[z] -= amps;
      progress = true;
    }
  } while (progress);
}
