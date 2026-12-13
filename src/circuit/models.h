/* Compact teaching models. Keep switch state fixed during each solve. Each branch is the tangent
 * I(a->b) = g*(Va-Vb) + gm*(Vcontrol-Vb) + offset.
 * Reuse the same characteristics for the solver, KCL and lead markers. */
#ifndef PROTOSIM_MODELS_H
#define PROTOSIM_MODELS_H
#include "circuit.h"
#include <math.h>

typedef struct {
  int a, b, control;
  double g, gm, offset;
} cs_branch;

static inline cs_branch junction(int a, int b, double v, double knee, double resistance, int sign) {
  double g = sign * v > knee ? 1 / resistance : 0;
  return (cs_branch){a, b, 0, g, 0, -g * sign * knee};
}

static inline int cs_model(const cs_part *c, const double *volts, cs_branch out[4]) {
  int a = c->a, b = c->b, k = c->control;
  double v = volts[a] - volts[b], drive = volts[k] - volts[b];
  int sign = (c->kind == PMOS || c->kind == PNP) ? -1 : 1;
  switch (c->kind) {
  case SCHMITT:
    out[0] = (cs_branch){a, b, 0, c->closed ? .2 : 0, 0, 0};
    return 1;
  case NTC:
    out[0] = (cs_branch){a, b, 0, 1e-5 * exp(4275 * (1 / 298.15 - 1 / (273.15 + c->value))), 0, 0};
    return 1;
  case DIODE:
  case SCHOTTKY:
    out[0] = junction(a, b, v, c->value, c->kind == DIODE ? 8 : .35, 1);
    return 1;
  case ZENER:
    // Reference voltage specified at 5 mA. Limit the intercept for low Vz.
    out[0] = v > 0 ? junction(a, b, v, .65, 8, 1) : junction(a, b, v, fmax(.001, c->value - .075), 15, -1);
    return 1;
  case NPN:
  case PNP: {
    // Finite base current, forward-active gain and a 10 ohm saturation slope.
    cs_branch base = junction(k, b, drive, .65, 100, sign);
    double gm = base.g * c->value;
    out[0] = (cs_branch){a, b, 0, 0, 0, 0};
    if (gm) { /* Keep the saturation slope across zero during Newton trials. */
      if (sign * v * .1 <= gm * (sign * drive - .65))
        out[0].g = .1;
      else
        out[0] = (cs_branch){a, b, k, 0, gm, -sign * .65 * gm};
    }
    out[1] = base;
    return 2;
  }
  case NMOS:
  case PMOS: {
    // The gate draws no DC current. Fit the channel at a specified gate
    // drive and keep the intrinsic diode even when the channel is off.
    bool n = sign > 0;
    double span = fmax(.2, (n ? 5. : 4.5) - c->value);
    double gmax = 1 / (n ? .035 : .041);
    double over = sign * drive - c->value;
    double g = gmax * fmin(1, fmax(0, over / span));
    double gm = over > 0 && over < span ? sign * v * gmax / span : 0;
    out[0] = (cs_branch){a, b, k, g, gm, -gm * drive};
    out[1] = junction(a, b, v, .68, .08, -sign);
    return 2;
  }
  case RGB_LED:
  case RGBW_LED: {
    int count = c->kind == RGB_LED ? 3 : 4;
    for (int j = 0; j < count; j++) {
      int pin = c->die[j];
      out[j] = junction(a, pin, volts[a] - volts[pin], j == 0 ? 1.8 : 3., 10 + c->value, c->anode ? 1 : -1);
    }
    return count;
  }
  default:
    return 0;
  }
}

// Current entering each terminal. Terminal zero is the trace column.
static inline void cs_leads(const cs_part *c, const double *v, double amps[5]) {
  cs_branch branches[4];
  int count = cs_model(c, v, branches);
  for (int j = 0; j < count; j++) {
    cs_branch b = branches[j];
    double i = b.g * (v[b.a] - v[b.b]) + b.gm * (v[b.control] - v[b.b]) + b.offset;
    if (cs_rgb(c->kind)) {
      amps[0] += i;
      amps[j + 1] = -i;
    } else {
      amps[j && (c->kind == NPN || c->kind == PNP) ? 2 : 0] += i;
      amps[1] -= i;
    }
  }
}
#endif
