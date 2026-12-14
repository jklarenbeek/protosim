/* Transport-independent circuit trace and bounded playback history. */
#include "record.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

void record_end(session *s) {
  free(s->points);
  free(s->screens);
  if (s->colors)
    for (int i = 0; i < CS_SAMPLES; i++) free(s->colors[i]);
  free(s->colors);
  *s = (session){0};
}

bool record_begin(cs_board *board, session *s) {
  term_init(&s->tty);
  s->last_tx = -1;
  s->points = calloc(CS_SAMPLES, sizeof(point));
  if (board->screen) s->screens = calloc(CS_SAMPLES, sizeof *s->screens);
  if (board->pixels) {
    s->colors = calloc(CS_SAMPLES, sizeof *s->colors);
    s->color_changed = true; // first point holds black until data arrives
  }
  for (int i = 0; i < board->count; i++) s->switches[i] = board->parts[i].value != 0;
  return s->points && (!board->screen || s->screens) && (!board->pixels || s->colors);
}

static int nibble(char c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? 10 + c - 'a' : -1;
}
static bool screen_event(cs_board *board, session *state, yyjson_val *arg) {
  yyjson_val *index = yyjson_arr_get(arg, 2), *data = yyjson_arr_get(arg, 3);
  if (!state->screens || yyjson_arr_size(arg) != 4 || !yyjson_is_uint(yyjson_arr_get(arg, 0)) ||
      !yyjson_equals_str(yyjson_arr_get(arg, 1), board->devices[board->screen - 1].id) ||
      !yyjson_is_uint(index) || !yyjson_is_str(data))
    return false;
  size_t len = yyjson_get_len(data);
  const char *s = yyjson_get_str(data);
  if (!len || len % 2 || len / 2 > CS_OLED_BYTES || yyjson_get_uint(index) > CS_OLED_BYTES - len / 2)
    return false;
  for (size_t j = 0; j < len; j += 2) {
    int hi = nibble(s[j]), lo = nibble(s[j + 1]);
    if (hi < 0 || lo < 0) return false;
    state->image[yyjson_get_uint(index) + j / 2] = (hi << 4) | lo;
  }
  state->changed = true;
  return true;
}
static bool card_event(cs_board *board, session *state, yyjson_val *arg) {
  yyjson_val *op = yyjson_arr_get(arg, 2), *block = yyjson_arr_get(arg, 3), *hex = yyjson_arr_get(arg, 4);
  bool write = yyjson_equals_str(op, "write");
  if (yyjson_arr_size(arg) != 5 || !yyjson_is_uint(yyjson_arr_get(arg, 0)) ||
      (!write && !yyjson_equals_str(op, "read")) || !yyjson_is_uint(block) ||
      yyjson_get_uint(block) >= 8388608 || !yyjson_is_str(hex) || yyjson_get_len(hex) != 1024)
    return false;
  for (int j = 0; j < 1024; j++)
    if (nibble(yyjson_get_str(hex)[j]) < 0) return false;
  for (int j = 0; j < board->device_count; j++) {
    cs_device *d = &board->devices[j];
    if (d->kind == CS_SD_SPI && yyjson_equals_str(yyjson_arr_get(arg, 1), d->id)) {
      state->sd[d->port] = (write ? -1 : 1) * (1 + (int)yyjson_get_uint(block));
      return true;
    }
  }
  return false;
}

static bool strip_event(cs_board *board, session *state, yyjson_val *arg) {
  yyjson_val *hex = yyjson_arr_get(arg, 2);
  if (!state->colors || yyjson_arr_size(arg) != 3 || !yyjson_is_uint(yyjson_arr_get(arg, 0)) ||
      !yyjson_is_str(hex) || !yyjson_get_len(hex) || yyjson_get_len(hex) % 8)
    return false;
  size_t n = yyjson_get_len(hex) / 8;
  const char *data = yyjson_get_str(hex);
  for (int j = 0; j < board->count; j++) {
    cs_part *c = &board->parts[j];
    if (c->lights <= 1 || !yyjson_equals_str(yyjson_arr_get(arg, 1), c->id)) continue;
    if (n > (size_t)c->lights) return false;
    for (size_t i = 0; i < n; i++) {
      uint32_t word = 0;
      for (int k = 0; k < 8; k++) {
        int d = nibble(*data++);
        if (d < 0) return false;
        word = (word << 4) | d;
      }
      state->rgbw[c->first + i] = word;
    }
    state->color_changed = true;
    return true;
  }
  return false;
}

static bool pixel_event(cs_board *board, session *state, yyjson_val *arg) {
  if (!state->colors || yyjson_arr_size(arg) != 6 || !yyjson_is_uint(yyjson_arr_get(arg, 0))) return false;
  uint32_t v = 0;
  for (int j = 2; j <= 5; j++) {
    yyjson_val *x = yyjson_arr_get(arg, j);
    if (!yyjson_is_uint(x) || yyjson_get_uint(x) > 255) return false;
    v = (v << 8) | yyjson_get_uint(x);
  }
  for (int j = 0; j < board->count; j++) {
    cs_part *c = &board->parts[j];
    if (c->lights == 1 && yyjson_equals_str(yyjson_arr_get(arg, 1), c->id)) {
      state->rgbw[c->first] = v;
      state->color_changed = true;
      return true;
    }
  }
  return false;
}

bool record_event(cs_board *board, session *s, const char *line, size_t length, bool *sync) {
  *sync = false;
  if (!s->points) return false;
  yyjson_doc *doc = yyjson_read(line, length, 0);
  if (!doc) return false;
  yyjson_val *root = yyjson_doc_get_root(doc);
  bool ok = false;
  yyjson_val *tx = yyjson_obj_get(root, "$tx");
  if (s->hz && yyjson_obj_get(root, "$oled"))
    ok = screen_event(board, s, yyjson_obj_get(root, "$oled"));
  else if (s->hz && yyjson_obj_get(root, "$strip"))
    ok = strip_event(board, s, yyjson_obj_get(root, "$strip"));
  else if (s->hz && yyjson_obj_get(root, "$sd"))
    ok = card_event(board, s, yyjson_obj_get(root, "$sd"));
  else if (s->hz && yyjson_obj_get(root, "$pixel"))
    ok = pixel_event(board, s, yyjson_obj_get(root, "$pixel"));
  else if (s->hz && yyjson_arr_size(tx) == 2) {
    yyjson_val *byte = yyjson_arr_get(tx, 1);
    ok = yyjson_is_uint(yyjson_arr_get(tx, 0)) && yyjson_is_uint(byte) && yyjson_get_uint(byte) <= 255;
    if (ok) {
      s->last_tx = (int)yyjson_get_uint(byte);
      term_feed(&s->tty, (uint8_t)s->last_tx);
    }
  } else if (yyjson_equals_str(yyjson_obj_get(root, "$trace"), "0.2") && !s->hz) {
    yyjson_val *names = yyjson_obj_get(root, "nets");
    s->hz = yyjson_get_uint(yyjson_obj_get(root, "hz"));
    ok = s->hz && yyjson_arr_size(names) == board->nets;
    for (int i = 0; ok && i < board->nets; i++)
      ok = yyjson_equals_str(yyjson_arr_get(names, i), board->net[i]);
    yyjson_val *ids = yyjson_obj_get(root, "amps");
    ok = ok && yyjson_is_arr(ids) && yyjson_arr_size(ids) == board->count;
    for (int i = 0; ok && i < board->count; i++)
      ok = yyjson_equals_str(yyjson_arr_get(ids, i), board->parts[i].id);
  } else if (s->hz && yyjson_equals_str(yyjson_obj_get(root, "$sync"), "0.1")) {
    s->room = yyjson_get_uint(yyjson_obj_get(root, "room"));
    s->waiting = true;
    ok = *sync = true;
  } else if (s->hz && yyjson_arr_size(root) == board->nets + board->count + 1) {
    point *p = at(s, s->count);
    p->tx = s->last_tx;
    memcpy(p->sd, s->sd, sizeof p->sd);
    if (s->color_changed) {
      // Only allocate a palette when a latch is followed by a sample.
      // One slot per possible retained change, independent of edge rate.
      s->palette = (s->palette + 1) % CS_SAMPLES;
      uint32_t **dest = &s->colors[s->palette];
      size_t len = board->lights * sizeof *s->rgbw;
      if (!*dest) *dest = malloc(len);
      if (!*dest) {
        yyjson_doc_free(doc);
        return false;
      }
      memcpy(*dest, s->rgbw, len);
      s->color_changed = false;
    }
    p->palette = s->palette;
    if (s->changed) {
      // At most one new frame per retained point. Older referenced
      // frames cannot wrap out before their last point does.
      s->frame = (s->frame + 1) % CS_SAMPLES;
      memcpy(s->screens[s->frame], s->image, sizeof s->image);
      s->changed = false;
    }
    p->frame = s->frame;
    size_t i, n;
    yyjson_val *value;
    ok = true;
    yyjson_arr_foreach(root, i, n, value) {
      if (!i) {
        ok = yyjson_is_uint(value);
        p->cycle = yyjson_get_uint(value);
        if (s->count && p->cycle < at(s, s->count - 1)->cycle) ok = false;
      } else {
        if (!yyjson_is_null(value) && !yyjson_is_num(value)) ok = false;
        double v = yyjson_is_num(value) ? yyjson_get_num(value) : NAN;
        if (i <= board->nets)
          p->v[i - 1] = v;
        else
          p->amps[i - 1 - board->nets] = v;
      }
    }
    if (s->count < CS_SAMPLES)
      s->count++;
    else
      s->start = (s->start + 1) % CS_SAMPLES;
  }
  yyjson_doc_free(doc);
  return ok;
}
