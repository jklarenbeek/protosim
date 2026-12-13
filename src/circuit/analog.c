/* Nodal solver. Backward Euler companion models retain only one
 * state per reactive component. Strong voltage sources are fixed nodes. */
#include "worker.h"
#include "models.h"

static inline void stamp(double *row, const int *index, const double *volts, int n, int pin, double g) {
  if (index[pin] < 0)
    row[n] -= g * volts[pin];
  else
    row[index[pin]] += g;
}

bool cs_analog(cs_state *s, double dt) {
  cs_board *b = &s->board;
  double m[CS_NETS][CS_NETS + 1];
  int row[CS_NETS], node[CS_NETS], n = 0;
  bool active[CS_NETS] = {0};
  for (int i = 0; i < b->count; i++) {
    cs_part *c = b->parts + i;
    if (c->kind >= NTC) {
      for (int j = 0; j < cs_pins(c->kind); j++)
        active[s->root[cs_net(c, j)]] = true;
    } else if (c->kind >= RESISTOR || c->kind == PULLUP || c->kind == PULLDOWN)
      active[s->root[c->a]] = active[s->root[c->b]] = true;
  }
  for (int i = 0; i < b->nets; i++) {
    row[i] = -1;
    if (active[i] && isnan(s->voltage[i])) {
      row[i] = n;
      node[n++] = i;
    }
  }
  // Start at the last accepted solution. Never commit reactive history
  // during a trial, including the zero-time solve at a GPIO transition.
  double guess[CS_NETS];
  if (s->nonlinear)
    for (int i = 0; i < n; i++)
      s->voltage[node[i]] = s->estimate[node[i]];
  for (int iteration = 0;; iteration++) {
    if (s->nonlinear)
      for (int i = 0; i < b->nets; i++)
        guess[i] = s->voltage[s->root[i]];
    for (int i = 0; i < n; i++) {
      for (int j = 0; j <= n; j++)
        m[i][j] = 0;
      /* 1 Tohm leakage gives floating passive islands a DC reference. */
      m[i][i] = 1e-12;
    }
    for (int i = 0; i < b->count; i++) {
      cs_part *c = b->parts + i;
      int a = s->root[c->a], z = s->root[c->b];
      if (c->kind >= NTC) {
        cs_branch branches[4];
        int count = cs_model(c, guess, branches);
        for (int j = 0; j < count; j++) {
          cs_branch q = branches[j];
          int u = s->root[q.a], v = s->root[q.b], w = s->root[q.control];
          if (u == v) continue;
          for (int side = 0; side < 2; side++) {
            int r = row[side ? v : u], sign = side ? -1 : 1;
            if (r < 0) continue;
            stamp(m[r], row, s->voltage, n, u, sign * q.g);
            stamp(m[r], row, s->voltage, n, w, sign * q.gm);
            stamp(m[r], row, s->voltage, n, v, -sign * (q.g + q.gm));
            m[r][n] -= sign * q.offset;
          }
        }
        continue;
      }
      double g, current = 0;
      switch (c->kind) {
      case PULLUP:
        z = s->root[CS_VCC];
        g = 1.0 / 50000;
        break;
      case PULLDOWN:
        g = 1.0 / 50000;
        break;
      case LAMP:
      case RESISTOR:
        g = 1 / c->value;
        break;
      case CAPACITOR:
        g = dt ? c->value / dt : 1e6;
        current = -g * s->history[i];
        break;
      case INDUCTOR:
        g = dt / c->value;
        current = s->history[i];
        break;
      default:
        continue;
      }
      if (a == z) continue;
      for (int side = 0; side < 2; side++) {
        int x = side ? z : a, y = side ? a : z;
        int r = row[x];
        if (r < 0) continue;
        m[r][r] += g;
        if (row[y] < 0)
          m[r][n] += g * s->voltage[y];
        else
          m[r][row[y]] -= g;
        m[r][n] += side ? current : -current;
      }
    }
    /* Controlled sources may destroy the passive matrix symmetry. */
    for (int k = 0; k < n; k++) {
      if (s->nonlinear) {
        int pivot = k;
        for (int i = k + 1; i < n; i++)
          if (fabs(m[i][k]) > fabs(m[pivot][k])) pivot = i;
        if (pivot != k)
          for (int j = k; j <= n; j++) {
            double t = m[pivot][j];
            m[pivot][j] = m[k][j];
            m[k][j] = t;
          }
      }
      if (!isfinite(m[k][k]) || m[k][k] == 0) goto invalid;
      for (int i = k + 1; i < n; i++) {
        if (!m[i][k]) continue;
        double scale = m[i][k] / m[k][k];
        for (int j = k + 1; j <= n; j++)
          m[i][j] -= scale * m[k][j];
      }
    }
    for (int i = n - 1; i >= 0; i--) {
      double sum = m[i][n];
      for (int j = i + 1; j < n; j++)
        sum -= m[i][j] * s->voltage[node[j]];
      double v = sum / m[i][i];
      if (!isfinite(v)) goto invalid;
      s->voltage[node[i]] = v;
    }
    if (!s->nonlinear) break;
    double delta = 0;
    for (int i = 0; i < n; i++)
      delta = fmax(delta, fabs(s->voltage[node[i]] - guess[node[i]]));
    if (delta < 1e-10) {
      for (int i = 0; i < n; i++)
        s->estimate[node[i]] = s->voltage[node[i]];
      break;
    }
    if (iteration >= 63) {
      snprintf(s->error, CS_ERROR, "nonlinear network did not converge after 64 iterations");
      return false;
    }
    if (iteration >= 6)
      for (int i = 0; i < n; i++)
        s->voltage[node[i]] = .5 * (s->voltage[node[i]] + guess[node[i]]);
  }
  for (int i = 0; i < b->count; i++) {
    cs_part *c = b->parts + i;
    if (c->kind != CAPACITOR && c->kind != INDUCTOR) continue;
    double v = s->voltage[s->root[c->a]] - s->voltage[s->root[c->b]];
    if (c->kind == CAPACITOR) {
      // Use exactly the conductance stamped above, before advancing history.
      s->current[i] = (dt ? c->value / dt : 1e6) * (v - s->history[i]);
      if (dt) s->history[i] = v;
    } else {
      s->history[i] += dt * v / c->value;
      s->current[i] = s->history[i];
    }
  }
  return true;
invalid:
  snprintf(s->error, CS_ERROR, "ill-conditioned circuit network");
  return false;
}
