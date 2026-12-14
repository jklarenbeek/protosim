#ifndef PROTOSIM_TERMINAL_H
#define PROTOSIM_TERMINAL_H
#include <stdint.h>
#include <stdbool.h>

#define TERM_COLS 80
#define TERM_ROWS 24
typedef struct {
  uint32_t cp, mark;
  uint8_t fg, bg;
} term_cell;

typedef struct {
  term_cell grid[TERM_ROWS][TERM_COLS];
  int x, y, saved_x, saved_y, top, bottom;
  int args[16], last;
  uint32_t value, min;
  unsigned utf, mode;
  uint8_t fg, bg;
  bool reverse, bold, wrap, hide, private_mode, invalid;
  uint64_t bytes;
  void (*scroll)(const term_cell *line);
} terminal;
void term_init(terminal *t);
void term_feed(terminal *t, uint8_t byte);
#endif
