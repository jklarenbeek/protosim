#include "worker.h"
#include <math.h>

static bool drive(cs_state *s, int a, double value) {
  int root = s->root[a];
  if (!isnan(s->voltage[root]) && s->voltage[root] != value) {
    snprintf(s->error, CS_ERROR, "conflicting drivers on %s", s->board.net[a]);
    return false;
  }
  s->voltage[root] = value;
  return true;
}

bool cs_digital(cs_state *s, double dt) {
  cs_board *b = &s->board;
  int pulls[CS_NETS] = {0};
  for (int i = 0; i < b->nets; i++) {
    s->root[i] = i;
    s->voltage[i] = NAN;
  }
  for (int i = 0; i < b->count; i++) {
    cs_part *c = b->parts + i;
    if (c->kind != SWITCH || !c->value) continue;
    int a = s->root[c->a], other = s->root[c->b];
    for (int j = 0; j < b->nets; j++)
      if (s->root[j] == other) s->root[j] = a;
  }
  if (!drive(s, CS_GND, 0) || !drive(s, CS_VCC, b->vcc)) return false;
  for (int i = 0; i < b->count; i++) {
    cs_part *c = b->parts + i;
    switch (c->kind) {
    case TX_BIT:
    case CLOCK_SOURCE:
    case OUTPUT:
    case DRAIN:
      if (s->level[i] != -1 && !drive(s, c->a, b->vcc * s->level[i])) return false;
      break;
    case SOURCE:
      if (!drive(s, c->a, c->value)) return false;
      break;
    case PULLUP:
      pulls[s->root[c->a]]++;
      break;
    case PULLDOWN:
      pulls[s->root[c->a]]--;
      break;
    default:
      break;
    }
  }
#ifdef CS_ANALOG
  if (s->analog) {
    if (!cs_analog(s, dt)) return false;
  } else
#endif
  {
    for (int i = 0; i < b->nets; i++) {
      if (isnan(s->voltage[i]) && pulls[i]) s->voltage[i] = pulls[i] > 0 ? b->vcc : 0;
    }
  }
  for (int i = 0; i < b->nets; i++)
    s->voltage[i] = s->voltage[s->root[i]];
  return true;
}
