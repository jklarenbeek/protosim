#ifndef PROTOSIM_DESKTOP_H
#define PROTOSIM_DESKTOP_H
#include "circuit.h"
#include "terminal.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Fixed history keeps the GUI independent of run length. */
#define CS_SAMPLES 16384
#define CS_UNDO 16
typedef struct {
  uint64_t cycle;
  int tx, frame, palette;
  int32_t sd[2]; // signed (LBA+1) by SPI port, negative on write
  double v[CS_NETS];
  float amps[CS_PARTS];
} point;
typedef struct {
  SDL_Process *process;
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

typedef enum {
  FIELD_NONE,
  FIELD_VALUE,
  FIELD_PIN,
  FIELD_A,
  FIELD_B,
  FIELD_C,
  FIELD_D,
  FIELD_E,
  FIELD_ANODE,
  FIELD_ORDER,
  FIELD_TIMING,
  FIELD_COUNT,
  FIELD_EDGES,
  FIELD_CS,
  FIELD_INSERTED,
  FIELD_LOCK,
  FIELD_TEXT,
  FIELD_PORT,
  FIELD_ADDRESS,
  FIELD_TEMP,
  FIELD_VCC,
  FIELD_TICK
} field;
typedef struct {
  cs_board board;
  session run;
  const char *path, *firmware, *worker, *ms, *chip, *clock, *snapshot, *capture;
  SDL_Window *window;
  char status[CS_ERROR], edit[514];
  field editing;
  char *undo[CS_UNDO];
  int undo_count, selected, add_kind, wire, side, probes[2];
  int device, palette_page, light;
  bool dirty, confirm, dragging, panning, needs_frame, quit, logic;
  bool console, live, replay, freeze, hide_flow, electrons;
  uint64_t frame_time;
  double phase[CS_PARTS][12], elapsed, speed, frame;
  double pan_x, pan_y, zoom, drag_x, drag_y, cursor;
} desktop;

static inline bool pair(cs_kind kind) { return kind == SWITCH || kind >= RESISTOR; }
static inline bool valued(cs_kind kind) {
  return cs_pixel(kind) || pair(kind) || kind == SOURCE || kind == CLOCK_SOURCE || kind == TX_BIT;
}
static inline point *at(session *s, int i) { return &s->points[(s->start + i) % CS_SAMPLES]; }
static inline uint32_t *palette_at(session *s, point *p) { return s->colors[p->palette]; }
void session_start(desktop *app);
bool session_keys(desktop *app, const char *text, size_t count);
void view_animate(desktop *app, uint64_t now);
void session_stop(desktop *app);
void session_disconnect(desktop *app);
void session_poll(desktop *app);
bool edit_set(desktop *app, field target, const char *text);
bool edit_move(desktop *app, int x, int y);
bool edit_new(desktop *app, cs_kind kind, int x, int y);
bool edit_remove(desktop *app);
bool edit_device(desktop *app, cs_bus_kind kind);
bool edit_undo(desktop *app);
void edit_save(desktop *app);
void view_init(void);
bool view_frame(desktop *app, const char *png);
void view_event(desktop *app, const SDL_Event *event);
void view_end(void);
#endif
