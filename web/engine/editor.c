/* One isolated module instance per editing session. No SDL or host I/O. */
#include <emscripten.h>
#include "edit_core.h"
#include "terminal.h"
#include "instruments.h"
#include <stdlib.h>
#include <string.h>

static cs_board board;
static cs_history history;
static cs_change change;
static char error[CS_ERROR], *json;
static terminal tty;
#define API EMSCRIPTEN_KEEPALIVE
API const char *description(void) {
  free(json);
  return json = cs_catalog();
}
API const char *load_document(const char *text) {
  if (!cs_parse(&board, text, strlen(text), error)) return error;
  cs_history_clear(&history);
  change = (cs_change){0};
  return NULL;
}
API const char *apply_command(const char *text) {
  return cs_apply(&board, &history, text, &change, error) ? NULL : error;
}
API const char *document_json(void) {
  free(json);
  return json = yyjson_write(board.doc, 0, NULL);
}
API const char *changed_id(void) { return change.id; }
API int effect(void) { return change.effect; }
API unsigned undo_size(void) { return history.undone; }
API unsigned redo_size(void) { return history.redone; }

static double values[CS_SAMPLES], times[CS_SAMPLES];
API double *clocks(void) { return times; }
static cs_stats stats;
API double *samples(void) { return values; }
API int capacity(void) { return CS_SAMPLES; }
static double cycle(void *data, int i) { return times[i]; }
API int seek_cycle(int count, double t) {
  return count > 0 && count <= CS_SAMPLES ? cs_seek(NULL, count, t, cycle) : -1;
}
API double advance_time(double seconds, double speed) { return cs_progress(seconds, speed); }
API int measure(int count, double vcc) {
  stats = cs_range();
  for (int i = 0; i < count && i < CS_SAMPLES; i++) cs_sample(&stats, values[i], vcc);
  return stats.rises;
}
API double low(void) { return stats.low; }
API double high(void) { return stats.high; }

#define SCROLLBACK 200
#define LINE (TERM_COLS * 8 + 1)
static char lines[SCROLLBACK][LINE], text[(SCROLLBACK + TERM_ROWS) * (LINE + 1)];
static unsigned start, used;
static char *utf8(char *p, uint32_t c) {
  if (c < 128)
    *p++ = c;
  else {
    if (c >= 65536) {
      *p++ = 240 | (c >> 18);
      *p++ = 128 | ((c >> 12) & 63);
    } else if (c >= 2048)
      *p++ = 224 | (c >> 12);
    if (c >= 2048)
      *p++ = 128 | ((c >> 6) & 63);
    else
      *p++ = 192 | (c >> 6);
    *p++ = 128 | (c & 63);
  }
  return p;
}
static char *row(char *p, const term_cell *cells) {
  int n = TERM_COLS;
  while (n && cells[n - 1].cp == ' ' && !cells[n - 1].mark) --n;
  for (int i = 0; i < n; ++i) {
    if (cells[i].cp) p = utf8(p, cells[i].cp);
    if (cells[i].mark) p = utf8(p, cells[i].mark);
  }
  *p = 0;
  return p;
}
static void scroll(const term_cell *line) {
  row(lines[(start + used) % SCROLLBACK], line);
  if (used < SCROLLBACK)
    used++;
  else
    start = (start + 1) % SCROLLBACK;
}
API void reset_terminal(void) {
  term_init(&tty);
  tty.scroll = scroll;
  start = used = 0;
}
API void receive_bytes(const uint8_t *bytes, unsigned n) {
  for (unsigned i = 0; i < n; i++) term_feed(&tty, bytes[i]);
}
API const char *screen_text(void) {
  char *p = text;
  for (unsigned i = 0; i < used; i++) {
    const char *s = lines[(start + i) % SCROLLBACK];
    size_t n = strlen(s);
    memcpy(p, s, n);
    p += n;
    *p++ = '\n';
  }
  for (int i = 0; i < TERM_ROWS; i++) {
    if (i) *p++ = '\n';
    p = row(p, tty.grid[i]);
  }
  while (p > text && p[-1] == '\n') --p;
  *p = 0;
  return text;
}
