/* Decode actual pin edges, including those between periodic samples.
 * Each probe taps one word of a daisy-chain. A partial frame leaves the
 * last displayed colour alone. */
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

void cs_pixels(cs_state *s, uint64_t now, unsigned hz, FILE *record, bool interactive) {
  for (int i = 0; i < s->board.count; i++) {
    cs_part *c = &s->board.parts[i];
    if (!cs_pixel(c->kind)) continue;
    decoder *p = &decoders[c->pixel];
    bool rgb = c->kind == WS2812B, high = s->voltage[c->a] >= .5 * s->board.vcc;
    unsigned width = rgb ? 24 : 32;
    unsigned offset = width * (unsigned)c->value;
    if (!p->high && (p->bits || p->invalid) && (now - p->fall) * 1000000. >= hz * (rgb ? 50. : 80.)) {
      if (!p->invalid && p->bits >= offset + width) {
        uint32_t v = p->shift;
        // WS2812B uses GRB. SK6812RGBW Rev.01 specifies RGBW.
        if (rgb) v <<= 8;
        if (rgb || c->grbw) v = ((v & 0xff000000) >> 8) | ((v & 0xff0000) << 8) | (v & 0xffff);
        if (record)
          fprintf(record, "%s{\"$pixel\":[%" PRIu64 ",\"%s\",%u,%u,%u,%u]}\n", interactive ? "@" : "", now,
                  c->id, v >> 24, (v >> 16) & 255, (v >> 8) & 255, v & 255);
      }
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
      if (fabs(ns - (rgb ? (one ? 800 : 400) : (one ? 600 : 300))) > 150) p->invalid = true;
      if (p->bits >= offset && p->bits < offset + width) p->shift = (p->shift << 1) | one;
      if (p->bits < offset + width) p->bits++;
    }
  }
}
