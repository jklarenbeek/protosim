#ifndef PROTOSIM_RECORD_H
#define PROTOSIM_RECORD_H
#include "circuit.h"
#include "terminal.h"
#include <stdio.h>
typedef struct SDL_Process SDL_Process;
/* Fixed history keeps the GUI independent of run length. */
#include "instruments.h"
typedef struct {
  uint64_t cycle;
  int tx, frame, palette;
  int32_t sd[2]; // signed (LBA+1) by SPI port, negative on write
  double v[CS_NETS];
  float amps[CS_PARTS];
} point;
typedef struct {
#ifdef __EMSCRIPTEN__
  bool process;
#else
  SDL_Process *process;
#endif
  char *out;
  size_t sent, length, used;
  char line[8192], diagnostic[CS_ERROR];
  bool paused, waiting, failed;
  bool switches[CS_PARTS];
  point *points;
  uint8_t (*screens)[CS_OLED_BYTES], image[CS_OLED_BYTES];
  uint32_t **colors, rgbw[CS_LIGHTS];
  bool color_changed;
  int palette;
  int32_t sd[2];
  bool changed;
  int frame;
  int start, count;
  unsigned hz, room;
  int last_tx;
  uint8_t keys[2048];
  size_t pending;
  terminal tty;
  FILE *capture;
} session;

static inline point *at(session *s, int i) { return &s->points[(s->start + i) % CS_SAMPLES]; }
static inline uint32_t *palette_at(session *s, point *p) { return s->colors[p->palette]; }
bool record_begin(cs_board *board, session *s);
void record_end(session *s);
bool record_event(cs_board *board, session *s, const char *line, size_t length, bool *sync);
#endif
