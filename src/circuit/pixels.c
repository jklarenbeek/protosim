/* Decode actual pin edges, including those between periodic samples.
 * A probe taps a window of a daisy-chain. Latch only complete words at
 * reset and leave any unaddressed trailing lights at their previous colour. */
#include "worker.h"
#include <inttypes.h>
#include <math.h>

typedef struct {
  uint64_t rise, fall;
  uint32_t shift;
  unsigned bits;
  bool high, invalid;
} decoder;
static decoder decoders[CS_PIXELS];
static uint32_t words[CS_LIGHTS];

static void latch(FILE *record, bool interactive, uint64_t now, const cs_part *c, unsigned count) {
  const uint32_t *frame = words + c->first;
  if (c->lights == 1) {
    uint32_t v = frame[0];
    fprintf(record, "%s{\"$pixel\":[%" PRIu64 ",\"%s\",%u,%u,%u,%u]}\n", interactive ? "@" : "", now, c->id,
            v >> 24, (v >> 16) & 255, (v >> 8) & 255, v & 255);
    return;
  }
  // One bounded, atomic update per strip instead of one JSON object per LED.
  char hex[CS_LIGHTS * 8 + 1];
  for (unsigned i = 0; i < count; i++)
    for (int k = 0; k < 8; k++)
      hex[i * 8 + k] = "0123456789abcdef"[(frame[i] >> (28 - 4 * k)) & 15];
  hex[count * 8] = 0;
  fprintf(record, "%s{\"$strip\":[%" PRIu64 ",\"%s\",\"%s\"]}\n", interactive ? "@" : "", now, c->id, hex);
}

void cs_pixels(cs_state *s, uint64_t now, unsigned hz, FILE *record, bool interactive) {
  for (int i = 0; i < s->board.count; i++) {
    cs_part *c = &s->board.parts[i];
    if (!cs_pixel(c->kind)) continue;
    decoder *p = &decoders[c->pixel];
    bool rgb = c->kind == WS2812B, high = s->voltage[c->a] >= .5 * s->board.vcc;
    unsigned width = rgb ? 24 : 32;
    unsigned offset = width * (unsigned)c->value, end = offset + width * c->lights;
    if (!p->high && (p->bits || p->invalid) && (now - p->fall) * 1000000. >= hz * (rgb ? 50. : 80.)) {
      if (record && !p->invalid && p->bits >= offset + width)
        latch(record, interactive, now, c, (p->bits - offset) / width);
      p->bits = 0;
      p->shift = 0;
      p->invalid = false;
    }
    if (high == p->high) continue;
    p->high = high;
    if (high) {
      double period = (now - p->rise) * 1e9 / hz;
      if (p->bits && (period < 650 || period > 1850)) p->invalid = true;
      p->rise = now;
    } else {
      p->fall = now;
      double ns = (now - p->rise) * 1e9 / hz;
      bool one = ns >= (rgb ? 600 : 450);
      // Some 800 kHz NeoPixel drivers send a long one for 13 AVR cycles
      // at 16 MHz (812.5 ns). Opt in without relaxing the zero or reset.
      double nominal = rgb ? (one ? 800 : 400) : (one ? 600 : 300);
      if (fabs(ns - nominal) > 150 && !(c->neopixel && one && fabs(ns - 800) <= 150)) p->invalid = true;
      if (p->bits >= offset && p->bits < end) {
        p->shift = (p->shift << 1) | one;
        unsigned n = p->bits - offset + 1;
        if (!(n % width)) {
          uint32_t v = rgb ? p->shift << 8 : p->shift;
          if (rgb || c->grbw) v = ((v & 0xff000000) >> 8) | ((v & 0xff0000) << 8) | (v & 0xffff);
          words[c->first + n / width - 1] = v;
          p->shift = 0;
        }
      }
      if (p->bits < end) p->bits++;
    }
  }
}
