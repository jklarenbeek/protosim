/* Browser host for the desktop view. SDL's offscreen window leaves DOM focus,
 * IME and the page event loop to the host. No SDL process or filesystem I/O. */
#include "desktop.h"
#include <emscripten.h>
#include <cairo-ft.h>
#define API EMSCRIPTEN_KEEPALIVE
static desktop app;
static SDL_Window *window;
static SDL_Surface *surface;
static cairo_font_face_t *fonts[3];
static bool reduced;

EM_JS(void, launch, (int live), { Module.launch(!!live); });
EM_JS(void, stop_worker, (), { Module.stopWorker(); });
EM_JS(void, save_file, (), { Module.saveFile(); });
EM_JS(int, transaction, (const char *cmd), { return Module.transaction(UTF8ToString(cmd)); });
EM_JS(void, send_keys, (const char *p, int n), { Module.sendKeys(HEAPU8.slice(p, p + n)); });

void workbench_font(cairo_t *cr, int index) { cairo_set_font_face(cr, fonts[index]); }

API const char *boot(int width, int height, int reduce) {
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
  if (!SDL_Init(SDL_INIT_VIDEO)) return SDL_GetError();
  window = SDL_CreateWindow("Protosim", width, height, SDL_WINDOW_HIDDEN);
  if (!window) return SDL_GetError();
  surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
  if (!surface) return SDL_GetError();
  FT_Library ft;
  if (FT_Init_FreeType(&ft)) return "FreeType initialization failed";
  const char *paths[] = {"/DejaVuSans.ttf", "/DejaVuSans-Bold.ttf", "/DejaVuSansMono.ttf"};
  for (int i = 0; i < 3; i++) {
    FT_Face face;
    if (FT_New_Face(ft, paths[i], 0, &face)) return "Could not load Workbench fonts";
    fonts[i] = cairo_ft_font_face_create_for_ft_face(face, 0);
    if (cairo_font_face_status(fonts[i])) return "Could not create Workbench font";
  }
  reduced = reduce;
  view_init();
  return NULL;
}
void session_disconnect(desktop *a) {
  if (a->run.process) stop_worker();
  a->run.process = false;
  a->run.paused = false;
  a->live = false;
  a->needs_frame = true;
}
void session_stop(desktop *a) {
  if (a->run.process) stop_worker();
  record_end(&a->run);
}
API void unload(void) {
  session_stop(&app);
  cs_free(&app.board);
  app = (desktop){0};
}
API const char *open_board(const char *json, int undo) {
  unload();
  app = (desktop){.path = "Circuit",
                  .firmware = "lesson.elf",
                  .window = window,
                  .surface = surface,
                  .speed = 1,
                  .frame = -1,
                  .zoom = 1,
                  .wire = -1,
                  .selected = -1,
                  .add_kind = -1,
                  .cursor = -1};
  if (!cs_parse(&app.board, json, strlen(json), app.status)) return app.status;
  app.history.undone = undo;
  view_select(&app);
  session_start(&app);
  return NULL;
}
// The editor instance in the page owns both stacks, even across mode switches.
// Only a validated document is copied into the desktop renderer.
API int update_board(const char *json, int undo) {
  if (!cs_parse(&app.board, json, strlen(json), app.status)) return false;
  app.history.undone = undo;
  return true;
}
API void notice(const char *message) {
  snprintf(app.status, CS_ERROR, "%s", message);
  app.needs_frame = true;
}
bool session_edit(desktop *a, const char *command, cs_change *result) {
  int effect = transaction(command);
  if (effect < 0) return false;
  // Only live browser workers accept controls mid-run. Native workers
  // also poll switches at the acknowledgement boundary of a bounded run.
  if (effect == EDIT_TOGGLE && !a->live) effect = EDIT_CIRCUIT;
  *result = (cs_change){.effect = effect};
  return true;
}
void edit_save(desktop *a) {
  save_file();
  a->dirty = a->confirm = false;
  notice("Downloaded JSON");
}
void session_start(desktop *a) {
  session_stop(a);
  a->cursor = -1;
  a->replay = a->freeze = false;
  if (!record_begin(&a->board, &a->run)) {
    session_stop(a);
    a->live = false;
    notice("Insufficient trace memory");
    return;
  }
  a->run.process = true;
  notice(a->live ? "Connected" : "Running");
  launch(a->live);
}
bool session_keys(desktop *a, const char *text, size_t n) {
  if (!a->live || !a->run.process) {
    notice("Connect with F3 to send input");
    return false;
  }
  if (n > 2048) {
    notice("Paste up to 2048 bytes");
    return false;
  }
  send_keys(text, n);
  return true;
}
API int receive(const char *p, size_t size) {
  const char *end = p + size;
  if (!app.run.process) return false;
  while (p < end) {
    const char *nl = memchr(p, '\n', end - p);
    if (!nl) nl = end;
    size_t n = nl - p;
    bool sync;
    if (n > 0 && !record_event(&app.board, &app.run, p, n, &sync)) return false;
    if (nl == end) break;
    p = nl + 1;
  }
  if (size) app.needs_frame = true;
  return true;
}
API void finish(int failed) {
  session_disconnect(&app);
  app.run.failed = failed;
  if (failed) return;
  app.replay = app.run.count > 1;
  app.freeze = reduced;
  app.cursor = reduced ? 1 : 0;
  app.frame_time = SDL_GetTicks();
  notice("Complete");
}
API void *paint(void) {
  view_animate(&app, SDL_GetTicks());
  if (!app.needs_frame) return NULL;
  app.needs_frame = false;
  if (!view_frame(&app, NULL)) return (void *)-1;
  return surface->pixels;
}
API const char *status_text(void) { return app.status; }
API int retained(void) { return app.run.count; }
API double serial_bytes(void) { return (double)app.run.tty.bytes; }
// Mirror the visible terminal for assistive technology and parity checks.
API const char *console_text(void) {
  static char text[TERM_ROWS * (TERM_COLS * 8 + 1) + 1];
  char *out = text;
  for (int r = 0; r < TERM_ROWS; r++) {
    const term_cell *row = app.run.tty.grid[r];
    int end = TERM_COLS;
    while (end && (!row[end - 1].cp || row[end - 1].cp == ' ')) end--;
    for (int col = 0; col < end; col++) {
      out = SDL_UCS4ToUTF8(row[col].cp ? row[col].cp : ' ', out);
      if (row[col].mark) out = SDL_UCS4ToUTF8(row[col].mark, out);
    }
    *out++ = '\n';
  }
  *out = 0;
  return text;
}
API int flags(void) {
  return app.run.paused | app.console << 1 | app.live << 2 | !!app.editing << 3 | app.freeze << 4 |
         !!app.run.process << 5 | app.replay << 6;
}
API double scale(void) { return app.zoom; }
API void pointer(int type, double x, double y, double dx, double dy, int pan) {
  SDL_Event e = {0};
  if (type == 0 || type == 1) {
    e.type = type ? SDL_EVENT_MOUSE_BUTTON_UP : SDL_EVENT_MOUSE_BUTTON_DOWN;
    e.button.x = x;
    e.button.y = y;
    e.button.button = pan ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
  } else if (type == 2) {
    e.type = SDL_EVENT_MOUSE_MOTION;
    e.motion.x = x;
    e.motion.y = y;
    e.motion.xrel = dx;
    e.motion.yrel = dy;
  } else if (type == 3) {
    e.type = SDL_EVENT_MOUSE_WHEEL;
    e.wheel.mouse_x = x;
    e.wheel.mouse_y = y;
    e.wheel.y = dy;
  } else {
    app.panning = app.dragging = false;
    app.needs_frame = true;
    return;
  }
  view_event(&app, &e);
}
API void key(const char *key, int ctrl, int shift) {
  SDL_Event e = {0};
  e.type = SDL_EVENT_KEY_DOWN;
  e.key.key = SDL_GetKeyFromName(key);
  e.key.mod = (ctrl ? SDL_KMOD_CTRL : 0) | (shift ? SDL_KMOD_SHIFT : 0);
  if (e.key.key) view_event(&app, &e);
}
API void input_text(const char *text) {
  SDL_Event e = {0};
  e.type = SDL_EVENT_TEXT_INPUT;
  e.text.text = text;
  view_event(&app, &e);
}
