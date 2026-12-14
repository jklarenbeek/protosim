/* A bounded, in-memory serial display. No host terminal, file, title or
   clipboard escape is ever forwarded to the operating system. */
#include "terminal.h"
#include <string.h>

enum { TEXT, ESCAPE, CSI, STRING, STRING_ESC, CHARSET };

static int clamp(int x, int lo, int hi) { return x < lo ? lo : x > hi ? hi : x; }
static void clear(terminal *t, int row, int start, int end) {
  for (int x = start; x < end; x++)
    t->grid[row][x] = (term_cell){' ', 0, t->fg, t->bg};
}

void term_init(terminal *t) {
  memset(t, 0, sizeof *t);
  t->fg = 7;
  t->bottom = TERM_ROWS - 1;
  for (int i = 0; i < TERM_ROWS; i++)
    clear(t, i, 0, TERM_COLS);
}

static void down(terminal *t) {
  t->wrap = false;
  if (t->y == t->bottom) {
    if(t->scroll&&t->top==0&&t->bottom==TERM_ROWS-1)t->scroll(t->grid[0]);
    memmove(t->grid[t->top], t->grid[t->top + 1], (t->bottom - t->top) * sizeof t->grid[0]);
    clear(t, t->bottom, 0, TERM_COLS);
  } else if (t->y < TERM_ROWS - 1)
    t->y++;
}
static void save(terminal *t) {
  t->saved_x = t->x;
  t->saved_y = t->y;
}
static void restore(terminal *t) {
  t->x = t->saved_x;
  t->y = t->saved_y;
  t->wrap = false;
}

static void sgr(terminal *t) {
  for (int i = 0; i <= t->last; i++) {
    int a = t->args[i];
    if (!a) {
      t->fg = 7;
      t->bg = 0;
      t->reverse = t->bold = false;
    } else if (a == 1 || a == 22)
      t->bold = a == 1;
    else if (a == 7 || a == 27)
      t->reverse = a == 7;
    else if (a == 39)
      t->fg = 7;
    else if (a == 49)
      t->bg = 0;
    else if (a >= 30 && a <= 37)
      t->fg = a - 30;
    else if (a >= 40 && a <= 47)
      t->bg = a - 40;
    else if (a >= 90 && a <= 97)
      t->fg = a - 90 + 8;
    else if (a >= 100 && a <= 107)
      t->bg = a - 100 + 8;
    else if (a == 38 || a == 48)
      i += i < t->last && t->args[i + 1] == 5 ? 2 : 4;
  }
}
static void command(terminal *t, uint8_t op) {
  int a = t->args[0], b = t->args[1], n = a ? a : 1;
  if (t->invalid) return;
  if (t->private_mode) {
    if (a == 25 && (op == 'h' || op == 'l')) t->hide = op == 'l';
    return;
  }
  if (op != 'm') t->wrap = false;
  switch (op) {
  case 'A':
    t->y -= n;
    break;
  case 'B':
    t->y += n;
    break;
  case 'C':
    t->x += n;
    break;
  case 'D':
    t->x -= n;
    break;
  case 'E':
    t->y += n;
    t->x = 0;
    break;
  case 'F':
    t->y -= n;
    t->x = 0;
    break;
  case 'G':
    t->x = n - 1;
    break;
  case 'd':
    t->y = n - 1;
    break;
  case 'H':
  case 'f':
    t->x = b - 1;
    t->y = n - 1;
    break;
  case 'J':
    if (a == 0 || a == 1) {
      clear(t, t->y, a ? 0 : t->x, a ? t->x + 1 : TERM_COLS);
      for (int i = 0; i < TERM_ROWS; i++)
        if (a ? i < t->y : i > t->y) clear(t, i, 0, TERM_COLS);
    } else if (a == 2 || a == 3)
      for (int i = 0; i < TERM_ROWS; i++)
        clear(t, i, 0, TERM_COLS);
    break;
  case 'K':
    clear(t, t->y, a ? 0 : t->x, a == 1 ? t->x + 1 : TERM_COLS);
    break;
  case 'X':
    clear(t, t->y, t->x, clamp(t->x + n, 0, TERM_COLS));
    break;
  case 'r':
    if (!b) b = TERM_ROWS;
    if (n < b && b <= TERM_ROWS) {
      t->top = n - 1;
      t->bottom = b - 1;
      t->x = t->y = 0;
    }
    break;
  case 'm':
    sgr(t);
    break;
  case 's':
    save(t);
    break;
  case 'u':
    restore(t);
    break;
  }
  t->x = clamp(t->x, 0, TERM_COLS - 1);
  t->y = clamp(t->y, 0, TERM_ROWS - 1);
}

static void glyph(terminal *t, uint32_t cp) {
  if ((cp >= 0x300 && cp <= 0x36f) || (cp >= 0xfe00 && cp <= 0xfe0f)) {
    if (t->x || t->wrap) t->grid[t->y][t->x - !t->wrap].mark = cp;
    return;
  }
  bool wide = (cp >= 0x2e80 && cp <= 0xa4cf) || (cp >= 0xac00 && cp <= 0xd7a3) ||
              (cp >= 0xf900 && cp <= 0xfaff) || (cp >= 0xff01 && cp <= 0xff60) ||
              (cp >= 0x1f300 && cp <= 0x1faff) || (cp >= 0x20000 && cp <= 0x3fffd);
  if (t->wrap || (wide && t->x == TERM_COLS - 1)) {
    t->x = 0;
    down(t);
  }
  uint8_t fg = t->bold ? t->fg | 8 : t->fg, bg = t->bg;
  term_cell cell = {cp, 0, t->reverse ? bg : fg, t->reverse ? fg : bg};
  t->grid[t->y][t->x++] = cell;
  if (wide) {
    cell.cp = 0;
    t->grid[t->y][t->x++] = cell;
  }
  if (t->x == TERM_COLS) {
    t->x--;
    t->wrap = true;
  }
}

void term_feed(terminal *t, uint8_t c) {
  t->bytes++;
  if (t->mode == STRING || t->mode == STRING_ESC) {
    if (c == 7 || (t->mode == STRING_ESC && c == '\\'))
      t->mode = TEXT;
    else
      t->mode = c == 27 ? STRING_ESC : STRING;
    return;
  }
  if (t->utf) {
    if ((c & 0xc0) == 0x80) {
      t->value = (t->value << 6) | (c & 63);
      if (!--t->utf) {
        uint32_t cp = t->value;
        glyph(t, cp < t->min || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff) ? 0xfffd : cp);
      }
      return;
    }
    t->utf = 0;
    glyph(t, 0xfffd);
  }
  if (c == 27) {
    t->mode = ESCAPE;
    return;
  }
  if (t->mode == ESCAPE) {
    t->mode = TEXT;
    if (c == '[') {
      t->mode = CSI;
      memset(t->args, 0, sizeof t->args);
      t->last = 0;
      t->private_mode = t->invalid = false;
    } else if (c == ']' || c == 'P' || c == '^' || c == '_')
      t->mode = STRING;
    else if (c == '(' || c == ')')
      t->mode = CHARSET;
    else if (c == '7')
      save(t);
    else if (c == '8')
      restore(t);
    else if (c == 'c'){
      void (*scroll)(const term_cell *)=t->scroll;
      term_init(t);
      t->scroll=scroll;
    }
    return;
  }
  if (t->mode == CHARSET) {
    t->mode = TEXT;
    return;
  }
  if (t->mode == CSI) {
    int *p = t->args + t->last;
    if (c >= '0' && c <= '9')
      *p = clamp(*p * 10 + c - '0', 0, 9999);
    else if (c == ';' && t->last < 15)
      t->last++;
    else if (c == '?')
      t->private_mode = true;
    else if (c >= 0x40 && c <= 0x7e) {
      command(t, c);
      t->mode = TEXT;
    } else
      t->invalid = true;
    return;
  }
  if (c == '\r') {
    t->x = 0;
    t->wrap = false;
  } else if (c == '\n') {
    t->x = 0;
    down(t);
  } else if (c == '\b') {
    if (t->x) t->x--;
    t->wrap = false;
  } else if (c == '\t')
    t->x = clamp((t->x + 8) & ~7, 0, TERM_COLS - 1);
  else if (c < 32 || c == 127)
    return;
  else if (c < 128)
    glyph(t, c);
  else if (c < 0xc2 || c > 0xf4)
    glyph(t, 0xfffd);
  else {
    t->utf = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
    t->min = t->utf == 1 ? 128 : t->utf == 2 ? 2048 : 65536;
    t->value = c & (0x3f >> t->utf);
  }
}
