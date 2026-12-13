/* One 128 x 64 SSD1306. A bus START delimits control streams, not command
 * parameters. External display RAM survives MCU resets. */
#include "bus.h"
#include <inttypes.h>
#include <string.h>

static struct {
  bool control, more, data, on, inverse, entire, flip_x, flip_y, dirty;
  uint8_t mode, col, page, x0, x1, p0, p1, start, offset;
  uint8_t command, args[6], need, used;
  uint8_t ram[CS_OLED_BYTES], visible[CS_OLED_BYTES];
} o = {.mode = 2, .x1 = 127, .p1 = 7};

void cs_oled_start(void) { o.control = true; }

static void display_command(uint8_t v) {
  if (o.need) {
    o.args[o.used++] = v;
    if (--o.need) return;
    switch (o.command) {
    case 0x20:
      if (v < 3) o.mode = v;
      break;
    case 0x21:
      if (o.args[0] <= v && v < 128) {
        o.col = o.x0 = o.args[0];
        o.x1 = v;
      }
      break;
    case 0x22:
      if (o.args[0] <= v && v < 8) {
        o.page = o.p0 = o.args[0];
        o.p1 = v;
      }
      break;
    case 0xd3:
      o.offset = v & 63;
      o.dirty = true;
      break;
    }
    return;
  }
  o.command = v;
  o.used = 0;
  if (v < 0x10)
    o.col = (o.col & 0x70) | v;
  else if (v < 0x20)
    o.col = (o.col & 15) | ((v & 7) << 4);
  else if (v >= 0xb0 && v <= 0xb7)
    o.page = v & 7;
  else if (v >= 0x40 && v <= 0x7f) {
    o.start = v & 63;
    o.dirty = true;
  } else
    switch (v) {
    case 0x20:
    case 0x81:
    case 0x8d:
    case 0xa8:
    case 0xd3:
    case 0xd5:
    case 0xd6:
    case 0xd9:
    case 0xda:
    case 0xdb:
      o.need = 1;
      break;
    case 0x21:
    case 0x22:
    case 0xa3:
      o.need = 2;
      break;
    case 0x26:
    case 0x27:
      o.need = 6;
      break;
    case 0x29:
    case 0x2a:
      o.need = 5;
      break;
    case 0xa0:
    case 0xa1:
      o.flip_x = v & 1;
      o.dirty = true;
      break;
    case 0xa4:
    case 0xa5:
      o.entire = v & 1;
      o.dirty = true;
      break;
    case 0xa6:
    case 0xa7:
      o.inverse = v & 1;
      o.dirty = true;
      break;
    case 0xae:
    case 0xaf:
      o.on = v & 1;
      o.dirty = true;
      break;
    case 0xc0:
    case 0xc8:
      o.flip_y = v & 8;
      o.dirty = true;
      break;
    }
}
void cs_oled_write(uint8_t b) {
  if (o.control) {
    o.more = b & 0x80;
    o.data = b & 0x40;
    o.control = false;
    return;
  }
  o.control = o.more;
  if (!o.data) {
    display_command(b);
    return;
  }
  int k = o.page * 128 + o.col;
  if (o.ram[k] != b) {
    o.ram[k] = b;
    o.dirty = true;
  }
  if (o.mode == 2)
    o.col = (o.col + 1) & 127;
  else if (o.mode == 1) {
    if (++o.page > o.p1) {
      o.page = o.p0;
      if (++o.col > o.x1) o.col = o.x0;
    }
  } else if (++o.col > o.x1) {
    o.col = o.x0;
    if (++o.page > o.p1) o.page = o.p0;
  }
}

// Emit only the changed span, in the same eight-pixel page order as RAM.
// This preserves replay through remapping, inversion and display blanking.
void cs_oled_trace(FILE *file, bool interactive, uint64_t now, const char *id) {
  if (!o.dirty) return;
  o.dirty = false;
  uint8_t frame[CS_OLED_BYTES] = {0};
  if (o.on) {
    if (o.entire)
      memset(frame, 0xff, sizeof frame);
    else if (!o.flip_x && !o.flip_y && !o.start && !o.offset && !o.inverse)
      memcpy(frame, o.ram, sizeof frame);
    else
      for (int y = 0; y < 64; y++) {
        int row = ((o.flip_y ? 63 - y : y) + o.start + 64 - o.offset) & 63;
        for (int x = 0; x < 128; x++) {
          uint8_t data = o.ram[row / 8 * 128 + (o.flip_x ? 127 - x : x)];
          if (((data >> (row & 7)) & 1) != o.inverse) frame[y / 8 * 128 + x] |= 1 << (y & 7);
        }
      }
  }
  int first = 0, last = CS_OLED_BYTES - 1;
  while (first <= last && frame[first] == o.visible[first])
    first++;
  if (first > last) return;
  while (frame[last] == o.visible[last])
    last--;
  static const char hex[] = "0123456789abcdef";
  char data[2 * CS_OLED_BYTES + 1];
  int n = 0;
  for (int i = first; i <= last; i++) {
    o.visible[i] = frame[i];
    data[n++] = hex[frame[i] >> 4];
    data[n++] = hex[frame[i] & 15];
  }
  data[n] = 0;
  fprintf(file, "%s{\"$oled\":[%" PRIu64 ",\"%s\",%d,\"%s\"]}\n", interactive ? "@" : "", now, id, first,
          data);
}
