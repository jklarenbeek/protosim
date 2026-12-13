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

void session_stop(desktop *a) {
  session *s = &a->run;
  close_worker(s, true);
  free(s->points);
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
  a->needs_frame = true;
  if (!a->firmware) {
    failure(a, "No firmware. Supply an ELF, HEX or UF2 after the circuit path.");
    return;
  }
  s->points = calloc(CS_SAMPLES, sizeof(point));
  s->out = yyjson_write(a->board.doc, YYJSON_WRITE_NEWLINE_AT_END, &s->length);
  if (!s->out || !s->points) {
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
  const char *args[18] = {a->worker, a->firmware, "--circuit", "-",     "--circuit-trace",
                          "-",       "--run-ms",  a->ms,       "--warp"};
  int pos = 9;
  if (a->chip) {
    args[pos++] = "-m";
    args[pos++] = a->chip;
  }
  if (a->clock) {
    args[pos++] = "-f";
    args[pos++] = a->clock;
  }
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
  if (yyjson_equals_str(yyjson_obj_get(root, "$trace"), "0.1") && !s->hz) {
    yyjson_val *names = yyjson_obj_get(root, "nets");
    s->hz = yyjson_get_uint(yyjson_obj_get(root, "hz"));
    ok = s->hz && yyjson_arr_size(names) == a->board.nets;
    for (int i = 0; ok && i < a->board.nets; i++)
      ok = yyjson_equals_str(yyjson_arr_get(names, i), a->board.net[i]);
  } else if (s->hz && yyjson_equals_str(yyjson_obj_get(root, "$sync"), "0.1")) {
    s->waiting = true;
    ok = sync = true;
  } else if (s->hz && yyjson_arr_size(root) == a->board.nets + 1) {
    point *p = at(s, s->count);
    size_t i, n;
    yyjson_val *value;
    ok = true;
    yyjson_arr_foreach(root, i, n, value) {
      if (!i) {
        ok = yyjson_is_uint(value);
        p->cycle = yyjson_get_uint(value);
        if (s->count && p->cycle < at(s, s->count - 1)->cycle) ok = false;
      } else if (yyjson_is_null(value))
        p->v[i - 1] = NAN;
      else if (yyjson_is_num(value))
        p->v[i - 1] = yyjson_get_num(value);
      else
        ok = false;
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

static void send_control(desktop *a) {
  session *s = &a->run;
  s->waiting = false;
  s->sent = 0;
  char reply[128] = "{}\n";
  for (int i = 0; i < a->board.count; i++) {
    cs_part *c = &a->board.parts[i];
    if (c->kind == SWITCH && s->switches[i] != (c->value != 0)) {
      s->switches[i] = c->value != 0;
      snprintf(reply, sizeof reply, "{\"switch\":\"%s\",\"value\":%s}\n", c->id, c->value ? "true" : "false");
      break;
    }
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
