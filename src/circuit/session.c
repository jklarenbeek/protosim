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
  record_end(s);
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
  a->needs_frame = true;
  if (!a->firmware) {
    failure(a, "No firmware. Supply an ELF, HEX or UF2 after the circuit path.");
    return;
  }
  s->out = yyjson_write(a->board.doc, YYJSON_WRITE_NEWLINE_AT_END, &s->length);
  if (!s->out || !record_begin(&a->board, s)) {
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

static bool decode(desktop *a, char *line) {
  session *s = &a->run;
  if (*line != '@') {
    if (!strncmp(line, "Circuit:", 8) || !strncmp(line, "ERROR", 5) || !strncmp(line, "[ERR]", 5))
      snprintf(s->diagnostic, sizeof s->diagnostic, "%.240s", line);
    return true;
  }
  line++;
  bool sync;
  if(!record_event(&a->board,s,line,strlen(line),&sync))return false;
  if(!sync)a->needs_frame=true;
  return sync || !s->capture || fprintf(s->capture,"%s\n",line)>=0;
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

bool session_edit(desktop *a,const char *command,cs_change *result) {
  return cs_apply(&a->board, &a->history, command, result, a->status);
}

void edit_save(desktop *a) {
  if (cs_save(&a->board, a->path, a->status)) {
    a->dirty = a->confirm = false;
    strcpy(a->status, "Saved");
  }
}
