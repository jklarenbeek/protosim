#ifndef PROTOSIM_INSTRUMENTS_H
#define PROTOSIM_INSTRUMENTS_H
#include <math.h>

#define CS_SAMPLES 16384
typedef struct {
  double low, high, last;
  unsigned rises;
} cs_stats;
static inline cs_stats cs_range(void) { return (cs_stats){INFINITY, -INFINITY, NAN, 0}; }
static inline void cs_sample(cs_stats *s, double v, double vcc) {
  if (v < s->low) s->low = v;
  if (v > s->high) s->high = v;
  if (s->last < vcc / 2 && v >= vcc / 2) s->rises++;
  s->last = v;
}
typedef double (*cs_cycle_fn)(void *, int);
static inline int cs_seek(void *data, int count, double fraction, cs_cycle_fn cycle) {
  if (!count) return -1;
  double start = cycle(data, 0), t = start + (cycle(data, count - 1) - start) * fraction;
  int i = 0, end = count;
  while (i + 1 < end) {
    int mid = i + (end - i) / 2;
    if (cycle(data, mid) <= t)
      i = mid;
    else
      end = mid;
  }
  return i;
}
static inline double cs_progress(double seconds, double speed) {
  return fmin(.1, fmax(0, seconds)) * (speed > 0 ? speed : 1) / 8;
}
#endif
