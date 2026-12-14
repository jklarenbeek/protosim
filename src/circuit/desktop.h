#ifndef PROTOSIM_DESKTOP_H
#define PROTOSIM_DESKTOP_H
#include "edit_core.h"
#include "terminal.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "record.h"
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
  SDL_Surface *surface; /* optional RGBA buffer for a host-managed canvas */
  char status[CS_ERROR], edit[514];
  field editing;
  cs_history history;
  int selected, add_kind, wire, side, probes[2];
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
bool session_edit(desktop *a, const char *command, cs_change *result);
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
bool edit_redo(desktop *app);
void edit_save(desktop *app);
void view_init(void);
void view_select(desktop *a);
bool view_frame(desktop *app, const char *png);
void view_event(desktop *app, const SDL_Event *event);
void view_end(void);
#endif
