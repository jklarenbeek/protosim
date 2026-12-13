/* The child gets a document and short acknowledgements over stdin.
 * No shell commands, ports or shared mutable simulation state. */
#include "desktop.h"

static void close_worker(session *s, bool kill) {
  if (s->process) {
    if (kill) {
      SDL_KillProcess(s->process, true);
      SDL_WaitProcess(s->process, true, NULL);
    }
    SDL_DestroyProcess(s->process);
    s->process = NULL;
  }
  if (s->capture && fclose(s->capture)) s->failed = true;
  s->capture = NULL;
  free(s->out);
  s->out = NULL;
}

void session_disconnect(desktop *a) {
  close_worker(&a->run, true);
  a->live = false;
  a->run.paused = false;
  a->run.pending = 0;
}

void session_stop(desktop *a) {
  session *s = &a->run;
  close_worker(s, true);
  free(s->points);
  free(s->screens);
  if (s->colors)
    for (int i = 0; i < CS_SAMPLES; i++)
      free(s->colors[i]);
  free(s->colors);
  *s = (session){0};
}

static void failure(desktop *a, const char *message) {
  session *s = &a->run;
  snprintf(a->status, CS_ERROR, "%.240s", message);
  s->failed = true;
  close_worker(s, true);
  a->needs_frame = true;
}

void session_start(desktop *a) {
  session_stop(a);
  session *s = &a->run;
  a->cursor = -1;
  a->replay = a->freeze = false;
  term_init(&s->tty);
  s->last_tx = -1;
  a->needs_frame = true;
  if (!a->firmware) {
    failure(a, "No firmware. Supply an ELF, HEX or UF2 after the circuit path.");
    return;
  }
  s->points = calloc(CS_SAMPLES, sizeof(point));
  s->out = yyjson_write(a->board.doc, YYJSON_WRITE_NEWLINE_AT_END, &s->length);
  if (a->board.screen) s->screens = calloc(CS_SAMPLES, sizeof *s->screens);
  if (a->board.pixels) {
    s->colors = calloc(CS_SAMPLES, sizeof *s->colors);
    s->color_changed = true; // first point holds black until data arrives
  }
  if (!s->out || !s->points || (a->board.screen && !s->screens) || (a->board.pixels && !s->colors)) {
    failure(a, "Out of memory");
    return;
  }
  if (a->capture) {
    s->capture = fopen(a->capture, "wbx");
    if (!s->capture) {
      failure(a, "Choose a new trace filename");
      return;
    }
  }
  for (int i = 0; i < a->board.count; i++)
    s->switches[i] = a->board.parts[i].value != 0;
  const cs_lesson *lesson = &a->board.lesson;
  char ms[16], hz[16], baud[16], soft[40];
  snprintf(ms, sizeof ms, "%u", lesson->ms ? lesson->ms : 16);
  snprintf(hz, sizeof hz, "%u", lesson->hz);
  snprintf(baud, sizeof baud, "%u", lesson->baud ? lesson->baud : 9600);
  snprintf(soft, sizeof soft, "B0,B1,%s", baud);
  const char *args[28] = {a->worker,         a->firmware, "--circuit",      "-",
                          "--circuit-trace", "-",         "--circuit-flow", "--warp"};
  int pos = 8;
  if (!a->live) {
    args[pos++] = "--run-ms";
    args[pos++] = a->ms ? a->ms : ms;
  }
  bool avr = lesson->target && !strncmp(lesson->target, "at", 2);
  if (a->chip || avr) {
    args[pos++] = "-m";
    args[pos++] = a->chip ? a->chip : lesson->target;
  }
  if (a->clock || (avr && lesson->hz)) {
    args[pos++] = "-f";
    args[pos++] = a->clock ? a->clock : hz;
  }
  if (lesson->soft) {
    args[pos++] = "--soft-uart";
    args[pos++] = soft;
  }
  if (a->live) {
    args[pos++] = "--uart0-baud";
    args[pos++] = baud;
    args[pos++] = "--circuit-console";
  } else if (lesson->send && *lesson->send)
    args[pos++] = "--circuit-replay";
  SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args);
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
  SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
  s->process = SDL_CreateProcessWithProperties(props);
  SDL_DestroyProperties(props);
  if (!s->process) {
    failure(a, SDL_GetError());
    return;
  }
  strcpy(a->status, "Running");
}

static int nibble(char c) {
  return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? 10 + c - 'a' : -1;
}
static bool screen_event(desktop *a, yyjson_val *arg) {
  yyjson_val *index = yyjson_arr_get(arg, 2), *data = yyjson_arr_get(arg, 3);
  if (!a->run.screens || yyjson_arr_size(arg) != 4 || !yyjson_is_uint(yyjson_arr_get(arg, 0)) ||
      !yyjson_equals_str(yyjson_arr_get(arg, 1), a->board.devices[a->board.screen - 1].id) ||
      !yyjson_is_uint(index) || !yyjson_is_str(data))
    return false;
  size_t len = yyjson_get_len(data);
  const char *s = yyjson_get_str(data);
  if (!len || len % 2 || len / 2 > CS_OLED_BYTES || yyjson_get_uint(index) > CS_OLED_BYTES - len / 2)
    return false;
  for (size_t j = 0; j < len; j += 2) {
    int hi = nibble(s[j]), lo = nibble(s[j + 1]);
    if (hi < 0 || lo < 0) return false;
    a->run.image[yyjson_get_uint(index) + j / 2] = (hi << 4) | lo;
  }
  a->run.changed = true;
  return true;
}
static bool card_event(desktop *a, yyjson_val *arg) {
  yyjson_val *op = yyjson_arr_get(arg, 2), *block = yyjson_arr_get(arg, 3), *hex = yyjson_arr_get(arg, 4);
  bool write = yyjson_equals_str(op, "write");
  if (yyjson_arr_size(arg) != 5 || !yyjson_is_uint(yyjson_arr_get(arg, 0)) ||
      (!write && !yyjson_equals_str(op, "read")) || !yyjson_is_uint(block) ||
      yyjson_get_uint(block) >= 8388608 || !yyjson_is_str(hex) || yyjson_get_len(hex) != 1024)
    return false;
  for (int j = 0; j < 1024; j++)
    if (nibble(yyjson_get_str(hex)[j]) < 0) return false;
  for (int j = 0; j < a->board.device_count; j++) {
    cs_device *d = &a->board.devices[j];
    if (d->kind == CS_SD_SPI && yyjson_equals_str(yyjson_arr_get(arg, 1), d->id)) {
      a->run.sd[d->port] = (write ? -1 : 1) * (1 + (int)yyjson_get_uint(block));
      return true;
    }
  }
  return false;
}

static bool strip_event(desktop *a, yyjson_val *arg) {
  yyjson_val *hex = yyjson_arr_get(arg, 2);
  if (!a->run.colors || yyjson_arr_size(arg) != 3 || !yyjson_is_uint(yyjson_arr_get(arg, 0)) ||
      !yyjson_is_str(hex) || !yyjson_get_len(hex) || yyjson_get_len(hex) % 8)
    return false;
  size_t n = yyjson_get_len(hex) / 8;
  const char *data = yyjson_get_str(hex);
  for (int j = 0; j < a->board.count; j++) {
    cs_part *c = &a->board.parts[j];
    if (c->lights <= 1 || !yyjson_equals_str(yyjson_arr_get(arg, 1), c->id)) continue;
    if (n > (size_t)c->lights) return false;
    for (size_t i = 0; i < n; i++) {
      uint32_t word = 0;
      for (int k = 0; k < 8; k++) {
        int d = nibble(*data++);
        if (d < 0) return false;
        word = (word << 4) | d;
      }
      a->run.rgbw[c->first + i] = word;
    }
    a->run.color_changed = true;
    return true;
  }
  return false;
}

static bool pixel_event(desktop *a, yyjson_val *arg) {
  if (!a->run.colors || yyjson_arr_size(arg) != 6 || !yyjson_is_uint(yyjson_arr_get(arg, 0))) return false;
  uint32_t v = 0;
  for (int j = 2; j <= 5; j++) {
    yyjson_val *x = yyjson_arr_get(arg, j);
    if (!yyjson_is_uint(x) || yyjson_get_uint(x) > 255) return false;
    v = (v << 8) | yyjson_get_uint(x);
  }
  for (int j = 0; j < a->board.count; j++) {
    cs_part *c = &a->board.parts[j];
    if (c->lights == 1 && yyjson_equals_str(yyjson_arr_get(arg, 1), c->id)) {
      a->run.rgbw[c->first] = v;
      a->run.color_changed = true;
      return true;
    }
  }
  return false;
}

static bool decode(desktop *a, char *line) {
  session *s = &a->run;
  if (*line != '@') {
    if (!strncmp(line, "Circuit:", 8) || !strncmp(line, "ERROR", 5) || !strncmp(line, "[ERR]", 5))
      snprintf(s->diagnostic, sizeof s->diagnostic, "%.240s", line);
    return true;
  }
  line++;
  yyjson_doc *doc = yyjson_read(line, strlen(line), 0);
  if (!doc) return false;
  yyjson_val *root = yyjson_doc_get_root(doc);
  bool ok = false, sync = false;
  yyjson_val *tx = yyjson_obj_get(root, "$tx");
  if (s->hz && yyjson_obj_get(root, "$oled"))
    ok = screen_event(a, yyjson_obj_get(root, "$oled"));
  else if (s->hz && yyjson_obj_get(root, "$strip"))
    ok = strip_event(a, yyjson_obj_get(root, "$strip"));
  else if (s->hz && yyjson_obj_get(root, "$sd"))
    ok = card_event(a, yyjson_obj_get(root, "$sd"));
  else if (s->hz && yyjson_obj_get(root, "$pixel"))
    ok = pixel_event(a, yyjson_obj_get(root, "$pixel"));
  else if (s->hz && yyjson_arr_size(tx) == 2) {
    yyjson_val *byte = yyjson_arr_get(tx, 1);
    ok = yyjson_is_uint(yyjson_arr_get(tx, 0)) && yyjson_is_uint(byte) && yyjson_get_uint(byte) <= 255;
    if (ok) {
      s->last_tx = (int)yyjson_get_uint(byte);
      term_feed(&s->tty, (uint8_t)s->last_tx);
      a->needs_frame = true;
    }
  } else if (yyjson_equals_str(yyjson_obj_get(root, "$trace"), "0.2") && !s->hz) {
    yyjson_val *names = yyjson_obj_get(root, "nets");
    s->hz = yyjson_get_uint(yyjson_obj_get(root, "hz"));
    ok = s->hz && yyjson_arr_size(names) == a->board.nets;
    for (int i = 0; ok && i < a->board.nets; i++)
      ok = yyjson_equals_str(yyjson_arr_get(names, i), a->board.net[i]);
    yyjson_val *ids = yyjson_obj_get(root, "amps");
    ok = ok && yyjson_is_arr(ids) && yyjson_arr_size(ids) == a->board.count;
    for (int i = 0; ok && i < a->board.count; i++)
      ok = yyjson_equals_str(yyjson_arr_get(ids, i), a->board.parts[i].id);
  } else if (s->hz && yyjson_equals_str(yyjson_obj_get(root, "$sync"), "0.1")) {
    s->room = yyjson_get_uint(yyjson_obj_get(root, "room"));
    s->waiting = true;
    ok = sync = true;
  } else if (s->hz && yyjson_arr_size(root) == a->board.nets + a->board.count + 1) {
    point *p = at(s, s->count);
    p->tx = s->last_tx;
    memcpy(p->sd, s->sd, sizeof p->sd);
    if (s->color_changed) {
      // Only allocate a palette when a latch is followed by a sample.
      // One slot per possible retained change, independent of edge rate.
      s->palette = (s->palette + 1) % CS_SAMPLES;
      uint32_t **dest = &s->colors[s->palette];
      size_t len = a->board.lights * sizeof *s->rgbw;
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
        if (i <= a->board.nets)
          p->v[i - 1] = v;
        else
          p->amps[i - 1 - a->board.nets] = v;
      }
    }
    if (s->count < CS_SAMPLES)
      s->count++;
    else
      s->start = (s->start + 1) % CS_SAMPLES;
    a->needs_frame = true;
  }
  if (ok && !sync && s->capture && fprintf(s->capture, "%s\n", line) < 0) ok = false;
  yyjson_doc_free(doc);
  return ok;
}

bool session_keys(desktop *a, const char *text, size_t n) {
  session *s = &a->run;
  if (!a->live || !s->process) {
    strcpy(a->status, "Connect to type");
    return false;
  }
  if (n > sizeof s->keys - s->pending) {
    strcpy(a->status, "Input queue full");
    return false;
  }
  memcpy(s->keys + s->pending, text, n);
  s->pending += n;
  return true;
}
static void send_control(desktop *a) {
  session *s = &a->run;
  s->waiting = false;
  s->sent = 0;
  char reply[240] = "{}\n";
  for (int i = 0; i < a->board.count; i++) {
    cs_part *c = &a->board.parts[i];
    if (c->kind == SWITCH && s->switches[i] != (c->value != 0)) {
      s->switches[i] = c->value != 0;
      snprintf(reply, sizeof reply, "{\"switch\":\"%s\",\"value\":%s}\n", c->id, c->value ? "true" : "false");
      break;
    }
  }
  if (s->pending && s->room && reply[1] == '}') {
    unsigned n = s->pending > 48 ? 48 : (unsigned)s->pending;
    if (n > s->room) n = s->room;
    int len = snprintf(reply, sizeof reply, "{\"rx\":[");
    for (unsigned i = 0; i < n; ++i)
      len += snprintf(reply + len, sizeof reply - len, "%s%u", i ? "," : "", (unsigned)s->keys[i]);
    strcpy(reply + len, "]}\n");
    s->pending -= n;
    memmove(s->keys, s->keys + n, s->pending);
  }
  s->length = strlen(reply);
  free(s->out);
  s->out = malloc(s->length + 1);
  if (!s->out) {
    failure(a, "Out of memory");
    return;
  }
  strcpy(s->out, reply);
}

void session_poll(desktop *a) {
  session *s = &a->run;
  if (!s->process) return;
  if (s->waiting && !s->paused) send_control(a);
  if (!s->process) return;
  if (s->sent < s->length) {
    SDL_IOStream *in = SDL_GetProcessInput(s->process);
    size_t n = SDL_WriteIO(in, s->out + s->sent, s->length - s->sent);
    s->sent += n;
    if (!n && SDL_GetIOStatus(in) != SDL_IO_STATUS_NOT_READY) {
      failure(a, "Worker rejected input");
      return;
    }
  }
  SDL_IOStream *out = SDL_GetProcessOutput(s->process);
  char chunk[8192];
  for (int pass = 0; pass < 16; pass++) {
    size_t n = SDL_ReadIO(out, chunk, sizeof chunk);
    if (!n) {
      if (SDL_GetIOStatus(out) == SDL_IO_STATUS_NOT_READY) return;
      int code;
      if (!SDL_WaitProcess(s->process, false, &code)) return;
      close_worker(s, false);
      s->failed = code || s->failed || !s->count || s->used;
      if (!s->failed && !a->snapshot && !a->live) {
        a->replay = true;
        a->cursor = 0;
        a->frame_time = SDL_GetTicks();
      }
      snprintf(a->status, CS_ERROR, "%s",
               s->failed ? (*s->diagnostic ? s->diagnostic : "Worker failed. Check firmware and circuit.")
                         : "Complete");
      a->needs_frame = true;
      return;
    }
    for (size_t i = 0; i < n; i++) {
      if (chunk[i] == '\r') continue;
      if (chunk[i] == '\n') {
        s->line[s->used] = 0;
        if (!decode(a, s->line)) {
          failure(a, "Invalid worker trace");
          return;
        }
        s->used = 0;
      } else if (s->used < sizeof s->line - 1)
        s->line[s->used++] = chunk[i];
      else {
        failure(a, "Worker record too long");
        return;
      }
    }
  }
}
