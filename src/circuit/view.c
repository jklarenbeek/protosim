/* Clay owns the panes. The canvas and scope use their own coordinate spaces. */
#define CLAY_IMPLEMENTATION
#include "clay.h"
#include "desktop.h"
#include "models.h"
#include <cairo.h>
#include <assert.h>

typedef Clay_BoundingBox Box;
typedef unsigned Color;
static Box bar, palette, board, panel, scope;
static void *arena;
static int W, H;
static cairo_t *cr;
#ifdef __EMSCRIPTEN__
void workbench_font(cairo_t *cr, int index);
#endif
static const Color ink = 0x172b3b, grey = 0x536777, line = 0xd6e0e6, paper = 0xf9fcfd, teal = 0x007e73,
                   bright = 0x41dfbb, blue = 0x3364c4, trace = 0x82adff, white = 0xffffff;
static const char *names[] = {
    "Output",   "Input",     "Open drain", "ADC",      "LED",         "Switch",   "Pull up",   "Pull down",
    "Voltage",  "TX bit",    "Clock",      "WS2812B",  "SK6812 W",    "Resistor", "Capacitor", "Inductor",
    "Lamp",     "NTC probe", "Diode",      "Schottky", "Zener",       "NPN",      "PNP",       "N-MOSFET",
    "P-MOSFET", "Schmitt",   "RGB LED",    "RGBW LED", "OLED 128×64", "TMP102",   "SD card"};
enum { ADD_OLED = CS_KINDS, ADD_TEMP, ADD_SD };
static const int pages[][16] = {{OUTPUT, INPUT_PIN, DRAIN, ADC_PIN, LED, SWITCH, PULLUP, PULLDOWN, SOURCE,
                                 TX_BIT, CLOCK_SOURCE, RESISTOR, CAPACITOR, INDUCTOR, LAMP, -1},
                                {DIODE, SCHOTTKY, ZENER, NPN, PNP, NMOS, PMOS, RGB_LED, RGBW_LED, WS2812B,
                                 SK6812, NTC, ADD_TEMP, ADD_OLED, ADD_SD, SCHMITT}};
static Box page_button(void) { return (Box){10, palette.y + 6, 128, 32}; }
static void clay_fail(Clay_ErrorData err) {
  fprintf(stderr, "%.*s\n", err.errorText.length, err.errorText.chars);
  exit(1);
}
static Box get(Clay_ElementId id) {
  Clay_ElementData elem = Clay_GetElementData(id);
  assert(elem.found && elem.boundingBox.width > 0 && elem.boundingBox.height > 0);
  return elem.boundingBox;
}
static void color(Color c) {
  cairo_set_source_rgb(cr, ((c >> 16) & 255) / 255., ((c >> 8) & 255) / 255., (c & 255) / 255.);
}
static void rect(double x, double y, double w, double h, Color c) {
  color(c);
  cairo_rectangle(cr, x, y, w, h);
  cairo_fill(cr);
}
static void dot(double x, double y, double r, Color c) {
  color(c);
  cairo_arc(cr, x, y, r, 0, 2 * M_PI);
  cairo_fill(cr);
}
static void wire(double x, double y, double x2, double y2, double w, Color c) {
  color(c);
  cairo_set_line_width(cr, w);
  cairo_move_to(cr, x, y);
  cairo_line_to(cr, x2, y2);
  cairo_stroke(cr);
}
static void roundbox(double x, double y, double w, double h, double r, Color c) {
  color(c);
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + w - r, y + r, r, -M_PI_2, 0);
  cairo_arc(cr, x + w - r, y + h - r, r, 0, M_PI_2);
  cairo_arc(cr, x + r, y + h - r, r, M_PI_2, M_PI);
  cairo_arc(cr, x + r, y + r, r, M_PI, 1.5 * M_PI);
  cairo_fill(cr);
}
static void title(double x, double y, const char *s, double sz, Color c, int bold, int align) {
#ifdef __EMSCRIPTEN__
  workbench_font(cr, bold ? 1 : 0);
#else
  cairo_select_font_face(cr, "sans", CAIRO_FONT_SLANT_NORMAL,
                         bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
#endif
  cairo_set_font_size(cr, sz);
  cairo_text_extents_t ext;
  cairo_text_extents(cr, s, &ext);
  color(c);
  cairo_move_to(cr, x - ext.x_advance * align / 2, y);
  cairo_show_text(cr, s);
}
static void label(double x, double y, const char *s, int size, Color c) { title(x, y, s, size, c, 0, 0); }

void view_select(desktop *a) {
  a->selected = a->board.count ? 0 : -1;
  for (int j = 0; j < a->board.count; j++) {
    cs_kind k = a->board.parts[j].kind;
    if (k >= NTC || cs_pixel(k)) {
      a->palette_page = 1;
      a->selected = j;
      break;
    }
  }
  if (a->board.screen) a->palette_page = 1;
  for (int j = 0; j < a->board.device_count; j++)
    if (a->board.devices[j].kind == CS_SD_SPI) {
      a->palette_page = 1;
      if (a->selected < 0 || !a->board.parts[a->selected].lights) {
        a->selected = -1;
        a->device = j + 1;
      }
      break;
    }
  a->probes[0] = a->board.nets > 2 ? 2 : 1;
  a->probes[1] = a->board.nets > 3 ? 3 : 0;
  a->needs_frame = true;
  strcpy(a->status, "Edit mode");
}

void view_init(void) {
  Clay_SetMaxElementCount(128);
  Clay_SetMaxMeasureTextCacheWordCount(256);
  int bytes = Clay_MinMemorySize();
  arena = malloc(bytes);
  if (!arena) exit(1);
  Clay_Initialize(Clay_CreateArenaWithCapacityAndMemory(bytes, arena), (Clay_Dimensions){1250, 820},
                  (Clay_ErrorHandler){clay_fail});
}
void view_end(void) { free(arena); }

static void layout(void) {
  Clay_SetLayoutDimensions((Clay_Dimensions){W, H});
  Clay_BeginLayout();
  CLAY({.id = CLAY_ID("app"),
        .layout = {.sizing = {CLAY_SIZING_GROW(), CLAY_SIZING_GROW()},
                   .layoutDirection = CLAY_TOP_TO_BOTTOM}}) {
    CLAY({.id = CLAY_ID("bar"), .layout = {.sizing = {CLAY_SIZING_GROW(), CLAY_SIZING_FIXED(60)}}}) {}
    CLAY({.id = CLAY_ID("workspace"), .layout = {.sizing = {CLAY_SIZING_GROW(), CLAY_SIZING_GROW()}}}) {
      CLAY({.id = CLAY_ID("palette"), .layout = {.sizing = {CLAY_SIZING_FIXED(148), CLAY_SIZING_GROW()}}}) {}
      CLAY({.id = CLAY_ID("board"), .layout = {.sizing = {CLAY_SIZING_GROW(), CLAY_SIZING_GROW()}}}) {}
      CLAY({.id = CLAY_ID("panel"), .layout = {.sizing = {CLAY_SIZING_FIXED(249), CLAY_SIZING_GROW()}}}) {}
    }
    CLAY({.id = CLAY_ID("scope"),
          .layout = {.sizing = {CLAY_SIZING_GROW(), CLAY_SIZING_FIXED(H < 810 ? 233 : 278)}}}) {}
  }
  Clay_EndLayout();
  bar = get(CLAY_ID("bar"));
  board = get(CLAY_ID("board"));
  panel = get(CLAY_ID("panel"));
  scope = get(CLAY_ID("scope"));
  palette = get(CLAY_ID("palette"));
}

static void clip(Box b) {
  cairo_save(cr);
  cairo_rectangle(cr, b.x, b.y, b.width, b.height);
  cairo_clip(cr);
}
static bool hit(Box b, double x, double y) {
  return x >= b.x && x < b.x + b.width && y >= b.y && y < b.y + b.height;
}
static void button(Box b, const char *label, Color bg, Color fg) {
  roundbox(b.x, b.y, b.width, b.height, 6, bg);
  title(b.x + b.width / 2, b.y + b.height / 2 + 5, label, 14, fg, 1, 1);
}
static Box tool(int i) { return (Box){W - 350 + 84 * i, 13, 76, 34}; }
static Box item(int i) {
  double step = fmin(27, (palette.height - 44) / 16);
  return (Box){palette.x + 10, palette.y + 44 + step * i, 128, step - 2};
}
static Box prop(cs_part *c, field f) {
  bool rgb = c && cs_rgb(c->kind), three = c && (cs_three(c->kind) || cs_pixel(c->kind));
  int row = f >= FIELD_A && f <= FIELD_E         ? f - FIELD_A
            : f >= FIELD_PORT && f <= FIELD_TEMP ? f - FIELD_PORT
            : f >= FIELD_CS && f <= FIELD_TEXT   ? f - FIELD_CS + 1
            : f == FIELD_COUNT                   ? 2
            : f == FIELD_EDGES                   ? 4
            : f == FIELD_TIMING                  ? 5
            : f == FIELD_ANODE                   ? 5
            : f == FIELD_ORDER                   ? 1
            : f == FIELD_VCC                     ? 3 + three
            : f == FIELD_TICK                    ? 4 + three
            : rgb                                ? 6
                                                 : 2 + three;
  double h = rgb ? 34 : three ? 39 : 47;
  return (Box){panel.x + 15, panel.y + 87 + row * h, 219, rgb ? 30 : three ? 34 : 38};
}
static bool visible(desktop *a, cs_part *c, field f) {
  if (a->device && a->board.devices[a->device - 1].kind == CS_SD_SPI)
    return f == FIELD_PORT || (f >= FIELD_CS && f <= FIELD_TEXT);
  if (c && c->kind == SK6812 && (f == FIELD_TIMING || f == FIELD_TICK)) return f == FIELD_TIMING;
  if (c && cs_pixel(c->kind) && (f == FIELD_COUNT || f == FIELD_EDGES || f == FIELD_VCC))
    return f != FIELD_VCC;
  if (f == FIELD_VCC || f == FIELD_TICK) return !(c && cs_rgb(c->kind));
  if (a->device)
    return f == FIELD_ADDRESS || f == FIELD_PORT ||
           (f == FIELD_TEMP && a->board.devices[a->device - 1].kind == CS_TMP102);
  if (!c) return false;
  return (f >= FIELD_A && f <= FIELD_E && (int)f - FIELD_A < cs_pins(c->kind)) ||
         (f == FIELD_PIN && c->kind <= ADC_PIN) || (f == FIELD_VALUE && valued(c->kind)) ||
         (f == FIELD_ANODE && cs_rgb(c->kind)) || (f == FIELD_ORDER && c->kind == SK6812);
}
static const char *key_name(cs_part *c, field f) {
  if (f == FIELD_VCC) return "Supply (V)";
  if (f == FIELD_TICK) return "Tick (µs)";
  if (f == FIELD_PORT) return "I²C bus";
  if (f == FIELD_COUNT) return "LEDs";
  if (f == FIELD_EDGES) return "Scope";
  if (f == FIELD_TIMING) return "Timing";
  if (f == FIELD_CS) return "CS pin";
  if (f == FIELD_INSERTED) return "Card";
  if (f == FIELD_LOCK) return "Writes";
  if (f == FIELD_TEXT) return "DEMO.TXT";
  if (f == FIELD_ADDRESS) return "Address";
  if (f == FIELD_TEMP) return "Temp (°C)";
  if (f == FIELD_PIN) return c->kind == ADC_PIN ? "Channel" : "Pin";
  if (f == FIELD_ANODE) return "Polarity";
  if (f == FIELD_ORDER) return "Order";
  cs_kind k = c->kind;
  if (f >= FIELD_A && f <= FIELD_E) {
    int j = f - FIELD_A;
    if (cs_rgb(k)) return ((const char *[]){"Common", "Red", "Green", "Blue", "White"})[j];
    if (k == NPN || k == PNP) return ((const char *[]){"Collector", "Emitter", "Base"})[j];
    if (k == SCHMITT) return ((const char *[]){"Contact A", "Contact B", "Sense"})[j];
    if (k == NMOS || k == PMOS) return ((const char *[]){"Drain", "Source", "Gate"})[j];
    if (k >= DIODE && k <= ZENER) return j ? "Cathode" : "Anode";
    if (cs_pixel(k)) return "Data";
    return j ? "Net B" : "Net A";
  }
  switch (k) {
  case CLOCK_SOURCE:
    return "Hz";
  case TX_BIT:
    return "Bit 0–7";
  case LAMP:
  case RESISTOR:
    return "R (Ω)";
  case CAPACITOR:
    return "C (F)";
  case INDUCTOR:
    return "L (H)";
  case SWITCH:
    return "Switch";
  case DIODE:
  case SCHOTTKY:
    return "Knee (V)";
  case ZENER:
    return "Vz (V)";
  case NPN:
  case PNP:
    return "Gain";
  case SCHMITT:
    return "Trip (V)";
  case NMOS:
  case PMOS:
    return "|Vth| (V)";
  case NTC:
    return "Temp (°C)";
  case RGB_LED:
  case RGBW_LED:
    return "Each (Ω)";
  case WS2812B:
  case SK6812:
    return c->lights > 1 ? "First" : "Index";
  default:
    return "Volts";
  }
}
static void field_value(desktop *a, field f, char *s) {
  cs_part *c = a->selected < 0 ? NULL : &a->board.parts[a->selected];
  if (f == FIELD_VCC)
    snprintf(s, 64, "%.9g", a->board.vcc);
  else if (f == FIELD_TICK)
    snprintf(s, 64, "%u", a->board.tick_us);
  else if (a->device) {
    cs_device *d = &a->board.devices[a->device - 1];
    if (f == FIELD_CS)
      strcpy(s, d->cs);
    else if (f == FIELD_INSERTED)
      strcpy(s, d->inserted ? "Inserted" : "Removed");
    else if (f == FIELD_LOCK)
      strcpy(s, d->read_only ? "Protected" : "Allowed");
    else if (f == FIELD_TEXT)
      snprintf(s, 64, "%u bytes", (unsigned)strlen(d->text));
    else if (f == FIELD_TEMP)
      snprintf(s, 64, "%.6g", d->temperature);
    else if (f == FIELD_ADDRESS)
      snprintf(s, 64, "%u  (0x%02X)", d->address, d->address);
    else
      snprintf(s, 64, "%d", d->port);
  } else if (f == FIELD_COUNT)
    snprintf(s, 64, "%d", c->lights);
  else if (f == FIELD_TIMING)
    strcpy(s, c->neopixel ? "NeoPixel" : "Strict");
  else if (f == FIELD_EDGES)
    strcpy(s, a->board.trace_edges ? "Edges + ticks" : "Ticks only");
  else if (f == FIELD_VALUE)
    snprintf(s, 64, "%.9g", c->value);
  else if (f == FIELD_ORDER)
    strcpy(s, c->grbw ? "GRBW" : "RGBW");
  else if (f == FIELD_ANODE)
    strcpy(s, c->anode ? "Anode" : "Cathode");
  else if (f == FIELD_PIN && c->kind == ADC_PIN)
    snprintf(s, 64, "%d", c->channel);
  else if (f == FIELD_PIN)
    strcpy(s, c->pin);
  else
    strcpy(s, a->board.net[cs_net(c, f - FIELD_A)]);
}
/* Colour measures signed potential. Amber markers carry conventional
   current. Integrate their phase rather than multiplying speed by uptime,
   so an RC discharge reverses direction without a position jump. */
static Color potential(desktop *a, point *cur, int net) {
  if (!cur) return net == a->probes[0] ? teal : net == a->probes[1] ? blue : grey;
  double v = cur->v[net];
  if (!isfinite(v)) return 0xb5c2cd;
  double ratio = fmin(1, fabs(v) / a->board.vcc);
  int r = round(66 + ratio * (v < 0 ? 159 : -64));
  int g = round(82 + ratio * (v < 0 ? -30 : 94));
  int b = round(105 + ratio * (v < 0 ? -42 : 6));
  return (r << 16) | (g << 8) | b;
}
static void markers(desktop *a, int i, int track, double x, double y, double x2, double y2, double amps) {
  if (a->hide_flow || !isfinite(amps) || fabs(amps) < 1e-9) return;
  double distance = hypot(x2 - x, y2 - y);
  if (distance < 10) return;
  double ux = (x2 - x) / distance, uy = (y2 - y) / distance;
  double dir = (amps < 0 ? -1 : 1) * (a->electrons ? -1 : 1),
         speed = dir * (32 + fmin(126., 38 * log10(1 + fabs(amps) * 1e5)));
  double *phase = &a->phase[i][track];
  double delta = speed * a->elapsed;
  if (!a->snapshot) delta = fmin(8, fmax(-8, delta)); // less than half the marker spacing per frame
  *phase = fmod(*phase + delta, 26.);
  cairo_save(cr);
  cairo_translate(cr, x, y);
  cairo_rotate(cr, atan2(uy, ux));
  for (double at = fmod(*phase + 26., 26.); at < distance; at += 26.) {
    if (at < 4 || at > distance - 4) continue;
    cairo_move_to(cr, at + dir * 5, 0);
    cairo_line_to(cr, at - dir * 3, -3.6);
    cairo_line_to(cr, at - dir * 3, 3.6);
    cairo_close_path(cr);
    color(0xffbf32);
    cairo_fill_preserve(cr);
    color(0x875207);
    cairo_set_line_width(cr, .8);
    cairo_stroke(cr);
  }
  cairo_restore(cr);
}
static void amperes(char *s, size_t size, double amps) {
  if (!isfinite(amps))
    snprintf(s, size, "I unknown");
  else if (fabs(amps) >= 1)
    snprintf(s, size, "%+.3g A", amps);
  else if (fabs(amps) >= .001)
    snprintf(s, size, "%+.3g mA", amps * 1000);
  else if (fabs(amps) >= 1e-9)
    snprintf(s, size, "%+.3g µA", amps * 1e6);
  else
    snprintf(s, size, "0 A");
}
void view_animate(desktop *a, uint64_t now) {
  double dt = a->frame_time ? fmin(.1, (now - a->frame_time) * .001) : 0;
  a->frame_time = now;
  a->elapsed = 0;
  if (a->console || a->freeze || a->run.paused) return;
  double speed = a->speed > 0 ? a->speed : 1;
  if (a->replay && a->run.count > 1) {
    a->cursor = fmod(fmax(0, a->cursor) + cs_progress(dt, speed), 1.);
    a->needs_frame = true;
  }
  if (a->replay || a->run.process) a->elapsed = dt * speed;
}

static Box terminal_button(void) { return (Box){W - 474, 13, 114, 34}; }
static Box connect_button(void) { return (Box){W - 168, 76, 144, 36}; }
static const Color ansi[16] = {0x102331, 0xee737c, 0x52d4a0, 0xffc867, 0x83a6f4, 0xcd8dd3,
                               0x50cde3, 0xdae6ec, 0x71879a, 0xff9090, 0x8bf19d, 0xffdd85,
                               0xa1c6ff, 0xf4a4fd, 0x96edff, 0xffffff};

static void render_terminal(desktop *a) {
  terminal *t = &a->run.tty;
  rect(0, 60, W, H - 60, 0x0b1c28);
  char info[110];
  snprintf(info, sizeof info, "%s    ·    %u baud    ·    %llu bytes    ·    %s",
           a->board.lesson.soft ? "Software UART" : "UART0",
           a->board.lesson.baud ? a->board.lesson.baud : 9600, (unsigned long long)t->bytes,
           a->live && a->run.process ? "Live" : "Recording");
  title(26, 99, info, 16, white, 1, 0);
  button(connect_button(), a->live && a->run.process ? "Disconnect" : "Connect", bright, ink);
  double pitch = floor(fmin((W - 60.) / TERM_COLS, (H - 202.) / TERM_ROWS / 1.82));
  pitch = fmax(7, pitch);
  double height = pitch * 1.82, left = floor((W - TERM_COLS * pitch) / 2), top = 136.;
  roundbox(left - 15, top - 10, TERM_COLS * pitch + 30, TERM_ROWS * height + 20, 10, ansi[0]);
#ifdef __EMSCRIPTEN__
  workbench_font(cr, 2);
#else
  cairo_select_font_face(cr, "monospace", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
#endif
  cairo_set_font_size(cr, pitch * 1.54);
  for (int y = 0; y < TERM_ROWS; y++) {
    double yy = top + y * height;
    for (int x = 0; x < TERM_COLS; x++) {
      term_cell cell = t->grid[y][x];
      if (cell.bg) rect(left + x * pitch, yy, pitch + .3, height + .3, ansi[cell.bg]);
    }
    for (int x = 0; x < TERM_COLS; x++) {
      term_cell cell = t->grid[y][x];
      if (!cell.cp || cell.cp == ' ') continue;
      char bytes[12];
      char *end = SDL_UCS4ToUTF8(cell.cp, bytes);
      if (cell.mark) end = SDL_UCS4ToUTF8(cell.mark, end);
      *end = 0;
      color(ansi[cell.fg]);
      cairo_move_to(cr, left + x * pitch, yy + height * .78);
      cairo_show_text(cr, bytes);
    }
  }
  if (!t->hide && a->live && a->run.process)
    rect(left + t->x * pitch, top + (t->y + 1) * height - 3, pitch, 3, bright);
  const char *hint =
      a->live && a->run.process
          ? "Enter CR   ·   Shift+Enter LF   ·   Ctrl+Shift+V pastes   ·   F2 returns to the circuit   ·   "
            "F3 disconnects"
          : "Connect restarts the firmware with keyboard input   ·   F2 returns to the circuit";
  label(25, H - 26, hint, 15, 0xc0d5e0);
  title(W - 24, H - 26, a->status, 14, bright, 0, 2);
}
static void show_console(desktop *a) {
  a->console = !a->console;
  a->editing = FIELD_NONE;
  if (a->console && a->live)
    SDL_StartTextInput(a->window);
  else
    SDL_StopTextInput(a->window);
}
static void connect_console(desktop *a) {
  if (a->live && a->run.process) {
    session_disconnect(a);
    SDL_StopTextInput(a->window);
    strcpy(a->status, "Disconnected");
  } else {
    a->live = true;
    session_start(a);
    SDL_StartTextInput(a->window);
  }
}
static void terminal_key(desktop *a, const SDL_KeyboardEvent *key) {
  SDL_Keycode code = key->key;
  if (code == SDLK_F3) {
    connect_console(a);
    return;
  }
  if (code == SDLK_V && (key->mod & SDL_KMOD_CTRL) && (key->mod & SDL_KMOD_SHIFT)) {
    char *text = SDL_GetClipboardText();
    if (text) {
      session_keys(a, text, strlen(text));
      SDL_free(text);
    }
    return;
  }
  if ((key->mod & SDL_KMOD_CTRL) && code >= SDLK_A && code <= SDLK_Z) {
    char c = code - SDLK_A + 1;
    session_keys(a, &c, 1);
    return;
  }
  const char *seq = NULL;
  switch (code) {
  case SDLK_RETURN:
  case SDLK_KP_ENTER:
    seq = (key->mod & SDL_KMOD_SHIFT) ? "\n" : "\r";
    break;
  case SDLK_BACKSPACE:
    seq = "\x7f";
    break;
  case SDLK_ESCAPE:
    seq = "\033";
    break;
  case SDLK_TAB:
    seq = "\t";
    break;
  case SDLK_UP:
    seq = "\033[A";
    break;
  case SDLK_DOWN:
    seq = "\033[B";
    break;
  case SDLK_RIGHT:
    seq = "\033[C";
    break;
  case SDLK_LEFT:
    seq = "\033[D";
    break;
  case SDLK_HOME:
    seq = "\033[H";
    break;
  case SDLK_END:
    seq = "\033[F";
    break;
  case SDLK_DELETE:
    seq = "\033[3~";
    break;
  case SDLK_PAGEUP:
    seq = "\033[5~";
    break;
  case SDLK_PAGEDOWN:
    seq = "\033[6~";
    break;
  }
  if (seq) session_keys(a, seq, strlen(seq));
}

static void chrome(desktop *a, point *cur) {
  rect(0, 0, W, bar.height, ink);
  wire(21, 34, 30, 34, 2.7, bright);
  wire(30, 34, 30, 21, 2.7, bright);
  wire(30, 21, 43, 21, 2.7, bright);
  wire(43, 21, 43, 38, 2.7, bright);
  wire(43, 38, 54, 38, 2.7, bright);
  title(65, 37, "Protosim", 20, white, 1, 0);
  yyjson_val *t = yyjson_obj_get(yyjson_doc_get_root(a->board.doc), "title");
  clip((Box){182, 0, W - 666, 60});
  label(185, 36, a->dirty ? "*" : "", 17, bright);
  label(202, 36, t ? yyjson_get_str(t) : a->path, 16, white);
  cairo_restore(cr);
  button(terminal_button(), a->console ? "Circuit   F2" : "Terminal   F2", 0x324958, white);
  button(tool(0), a->run.process ? "Restart" : "Run", bright, ink);
  button(tool(1), a->run.paused || a->freeze ? "Resume" : "Pause", 0x324958,
         a->run.process || a->replay ? white : 0xbac7d3);
  button(tool(2), "Undo", 0x324958, a->history.undone ? white : 0xbac7d3);
  button(tool(3), "Save", teal, white);
  if (a->console) return;
  rect(palette.x, palette.y, palette.width, palette.height, white);
  button(page_button(), a->palette_page ? "‹   Devices  2/2" : "Parts  1/2   ›", 0xe3f2f2, teal);
  for (int j = 0; j < 16; j++) {
    int k = pages[a->palette_page][j];
    if (k < 0) break;
    Box b = item(j);
    bool sel = a->add_kind == k;
    roundbox(b.x, b.y, b.width, b.height, 5, sel ? teal : paper);
    label(b.x + 9, b.y + 17, "+", 16, sel ? white : teal);
    label(b.x + 29, b.y + 17, names[k], 14, sel ? white : ink);
  }
  rect(panel.x, panel.y, panel.width, panel.height, white);
  cs_part *c = a->selected < 0 ? NULL : &a->board.parts[a->selected];
  bool card = a->device && a->board.devices[a->device - 1].kind == CS_SD_SPI;
  title(panel.x + 16, panel.y + 31, "Inspector", 18, ink, 1, 0);
  clip(panel);
  if (c) {
    char id[80];
    snprintf(id, sizeof id, "%s  /  %s", c->id, names[c->kind]);
    label(panel.x + 16, panel.y + 63, id, 15, teal);
  } else if (a->device) {
    cs_device *d = &a->board.devices[a->device - 1];
    char id[80];
    snprintf(id, sizeof id, "%s  /  %s", d->id, card ? "SDHC" : d->kind == CS_TMP102 ? "TMP102" : "SSD1306");
    label(panel.x + 16, panel.y + 63, id, 15, teal);
  } else
    label(panel.x + 16, panel.y + 63, "Select a component", 14, grey);
  for (field f = FIELD_VALUE; f <= FIELD_TICK; f++)
    if (visible(a, c, f)) {
      Box b = prop(c, f);
      const char *key = card && f == FIELD_PORT ? "SPI bus" : key_name(c, f);
      bool active = f == a->editing;
      roundbox(b.x, b.y, b.width, b.height, 5, active ? 0xd4f4ed : 0xeff4f7);
      label(b.x + 10, b.y + b.height / 2 + 5, key, 14, grey);
      char val[sizeof a->edit + 2];
      field_value(a, f, val);
      if (active)
        snprintf(val, sizeof val, "%s|", a->edit);
      else if (f == FIELD_VALUE && c->kind == SWITCH)
        strcpy(val, c->value ? "Closed" : "Open");
      clip((Box){b.x + 90, b.y, b.width - 94, b.height});
      title(b.x + b.width - 10, b.y + b.height / 2 + 5, val, 14, ink, 1, 2);
      cairo_restore(cr);
    }
  rect(panel.x + 15, panel.y + 328, 219, 1, line);
  if (card) {
    cs_device *d = &a->board.devices[a->device - 1];
    bool editing = a->editing == FIELD_TEXT;
    title(panel.x + 16, panel.y + 351, editing ? "New file contents" : "Initial file contents", 14, teal, 1,
          0);
    const char *p = editing ? a->edit : d->text;
    clip((Box){panel.x + 15, panel.y + 355, 220, 84});
    for (int row = 0; row < 5 && *p; row++) {
      char buf[514];
      int len = 0;
      while (*p && *p != '\n') {
        const char *start = p++;
        while ((*p & 0xc0) == 0x80)
          p++;
        if (*start == '\r') continue;
        memcpy(buf + len, start, p - start);
        buf[len + (p - start)] = 0;
        cairo_text_extents_t ext;
        cairo_text_extents(cr, buf, &ext);
        if (len && ext.x_advance > 214) {
          p = start;
          break;
        }
        len += (int)(p - start);
      }
      buf[len] = 0;
      if (*p == '\n') p++;
      label(panel.x + 16, panel.y + 370 + row * 16, buf, 13, ink);
    }
    cairo_restore(cr);
  } else if (cur) {
    char value[64] = "Click a part";
    if (c) amperes(value, sizeof value, cur->amps[a->selected]);
    if (a->device) strcpy(value, "Controller");
    if (c && c->lights > 1) {
      int pos = a->light < c->lights ? a->light : 0;
      uint32_t v = palette_at(&a->run, cur)[c->first + pos];
      snprintf(value, sizeof value, "%06X + %02X", v >> 8, v & 255);
    }
    label(panel.x + 16, panel.y + 356,
          a->device                 ? "I²C"
          : c && c->lights > 1      ? "RGB + W"
          : c && cs_rgb(c->kind)    ? "I   common"
          : c && c->kind == SCHMITT ? "I   contact"
          : c && cs_three(c->kind)  ? (c->kind <= PNP ? "I   collector" : "I   drain")
          : c && pair(c->kind)      ? "I   A to B"
                                    : "I   into A",
          14, grey);
    title(panel.x + 231, panel.y + 356, value, 15, teal, 1, 2);
    for (int k = 0; k < 41; k++) {
      double v = (k - 20) / 20.;
      Color col = ((int)round(66 + fabs(v) * (v < 0 ? 159 : -64)) << 16) |
                  ((int)round(82 + fabs(v) * (v < 0 ? -30 : 94)) << 8) |
                  (int)round(105 + fabs(v) * (v < 0 ? -42 : 6));
      rect(panel.x + 17 + 5.2 * k, panel.y + 374, 5.3, 7, col);
    }
    snprintf(value, sizeof value, "−%.2g V", a->board.vcc);
    label(panel.x + 17, panel.y + 398, value, 12, grey);
    title(panel.x + 122, panel.y + 398, "0 V", 12, grey, 0, 1);
    snprintf(value, sizeof value, "+%.2g V", a->board.vcc);
    title(panel.x + 231, panel.y + 398, value, 12, grey, 0, 2);
    button((Box){panel.x + 15, panel.y + 411, 219, 32},
           a->hide_flow   ? "Show flow   V"
           : a->electrons ? "Electron flow   E"
                          : "Current flow    E",
           0xffedc3, ink);
  } else {
    label(panel.x + 16, panel.y + 356, "Click two terminals to wire", 14, grey);
    label(panel.x + 16, panel.y + 382, "Drag a part to move it", 14, grey);
    label(panel.x + 16, panel.y + 408, "Wheel to zoom · Right-drag", 14, grey);
    label(panel.x + 16, panel.y + 434, "Delete to remove · Esc to exit", 14, grey);
  }
  cairo_restore(cr);
}
#define GRID 84
static double ox(desktop *a) { return board.x + 42 + a->pan_x; }
static double oy(desktop *a) { return board.y + 28 + a->pan_y; }
static double px(desktop *a, int i) {
  return a->dragging && i == a->selected ? a->drag_x : a->board.parts[i].x * GRID;
}
static double py(desktop *a, int i) {
  return a->dragging && i == a->selected ? a->drag_y : a->board.parts[i].y * GRID;
}
static int offset(cs_part *c, int j) {
  if (c->kind == SCHMITT) return j == 1 ? 65 : -65;
  if (cs_three(c->kind)) return j == 2 ? -65 : 65;
  if (cs_rgb(c->kind)) return j ? -65 : 65;
  return (pair(c->kind) && !j) || cs_pixel(c->kind) ? -65 : 65;
}
static int pin_y(cs_part *c, int j) {
  if (cs_three(c->kind)) return j == 0 ? -19 : j == 1 ? 19 : 0;
  if (cs_rgb(c->kind) && j) return c->kind == RGB_LED ? (j - 2) * 24 : (2 * j - 5) * 9;
  return 0;
}
static double injection(cs_part *c, point *cur, int i, int j) {
  if (c->kind == SCHMITT) return j == 2 ? 0 : j ? cur->amps[i] : -cur->amps[i];
  if (cs_rgb(c->kind) || cs_three(c->kind)) {
    double leads[5] = {0};
    cs_leads(c, cur->v, leads);
    return -leads[j];
  }
  return j ? cur->amps[i] : -cur->amps[i];
}

static void lamp_mix(desktop *a, point *cur, cs_part *c) {
  int channels = c->kind == RGBW_LED || c->kind == SK6812 ? 4 : 3;
  unsigned v[4] = {0};
  if (cur && cs_rgb(c->kind)) {
    double leads[5] = {0};
    cs_leads(c, cur->v, leads);
    for (int j = 0; j < channels; j++)
      v[j] = round(255 * sqrt(fmin(1, fabs(leads[j + 1]) / .02)));
  } else if (cur) {
    uint32_t rgba = palette_at(&a->run, cur)[c->first];
    for (int j = 0; j < 4; j++)
      v[j] = (rgba >> (24 - 8 * j)) & 255;
  }
  Color mix = 0;
  for (int j = 0; j < 3; j++)
    mix = (mix << 8) | (int)fmin(255, v[j] + v[3]);
  dot(0, 0, 17, 0x293f53);
  dot(0, 0, 14, mix ? mix : 0x405266);
  if (cs_rgb(c->kind)) {
    Color leds[] = {0xe4485a, 0x0d9c67, 0x3c77e3, 0x909eac};
    for (int j = 1; j <= channels; j++) {
      int y = pin_y(c, j);
      wire(-57, y, -41, y, 2, potential(a, cur, c->die[j - 1]));
      char text[2] = {"RGBW"[j - 1], 0};
      title(-33, y + 4, text, 11, leds[j - 1], 1, 1);
    }
    wire(35, 0, 57, 0, 2, potential(a, cur, c->a));
    title(28, 5, c->anode ? "+" : "−", 15, grey, 1, 1);
  } else {
    wire(-57, 0, -29, 0, 2, potential(a, cur, c->a));
    char index[16];
    snprintf(index, sizeof index, "#%d", (int)c->value);
    title(36, 4, index, 12, teal, 1, 1);
  }
  char levels[24];
  if (channels == 4)
    snprintf(levels, sizeof levels, "%02X%02X%02X + %02X", v[0], v[1], v[2], v[3]);
  else
    snprintf(levels, sizeof levels, "#%02X%02X%02X", v[0], v[1], v[2]);
  title(channels == 4 ? 9 : 0, 30, levels, channels == 4 ? 10 : 11, grey, 1, 1);
}

static void transistor(desktop *a, cs_part *c, point *cur, Color fg) {
  bool bipolar = c->kind <= PNP, positive = c->kind == PNP || c->kind == PMOS;
  wire(-57, 0, -13, 0, 2.4, potential(a, cur, c->control));
  wire(-13, -12, -13, 12, 3, fg);
  title(-35, -6, bipolar ? "B" : "G", 11, grey, 1, 1);
  for (int j = 0; j < 2; j++) {
    int y = pin_y(c, j);
    wire(16, y, 57, y, 2.4, potential(a, cur, cs_net(c, j)));
    title(43, y + (j ? -5 : 13), bipolar ? (j ? "E" : "C") : (j ? "S" : "D"), 11, grey, 1, 1);
    wire(bipolar ? -13 : -7, bipolar ? y * .23 : y * .49, 16, bipolar ? y : y * .49, 2.2, fg);
    if (!bipolar) wire(16, y * .49, 16, y, 2.2, fg);
  }
  if (!bipolar) {
    wire(-7, -12, -7, 12, 2.4, fg);
    wire(-7, 0, 16, 0, 1.8, fg);
    wire(16, 0, 16, 12, 1.8, fg);
  }
  cairo_save(cr);
  cairo_translate(cr, 4, bipolar ? 13 : 0);
  cairo_rotate(cr, (bipolar ? .47 : M_PI) + (positive ? M_PI : 0));
  cairo_move_to(cr, 6, 0);
  cairo_line_to(cr, -4, -4);
  cairo_line_to(cr, -4, 4);
  color(fg);
  cairo_fill(cr);
  cairo_restore(cr);
  title(-12, 30, names[c->kind], 11, teal, 1, 1);
}
static double sample_time(void *data,int i){return at((session *)data,i)->cycle;}
static point *cursor_point(desktop *a){
  session *s=&a->run;
  if(!s->count)return NULL;
  return at(s,a->cursor<0?s->count-1:cs_seek(s,s->count,a->cursor,sample_time));
}
/* Fold a continuous strip into numbered, alternating rows. Use the same
 * geometry to pick an individual die during replay. */
enum { PITCH = 12, ROW_PITCH = 24 };
static int strip_cols(const cs_part *c) {
  int n = board.width < 730 ? 24 : 36;
  return c->lights < n ? c->lights : n;
}
static Box strip_box(const cs_part *c) {
  int cols = strip_cols(c), rows = (c->lights + cols - 1) / cols;
  int w = cols * PITCH + 52, h = rows * ROW_PITCH + 62;
  return (Box){-57, -h * .5, w < 274 ? 274 : w, h};
}
static int strip_index(const cs_part *c, double dx, double dy) {
  Box b = strip_box(c);
  int cols = strip_cols(c);
  int col = (int)floor((dx - b.x - 26) / PITCH), row = (int)floor((dy - b.y - 31) / ROW_PITCH);
  if (row < 0 || col < 0 || col >= cols) return -1;
  int i = row * cols + (row % 2 ? cols - col - 1 : col);
  return i < c->lights ? i : -1;
}

static void strip(desktop *a, cs_part *c, point *cur, bool selected) {
  Box b = strip_box(c);
  int cols = strip_cols(c);
  int focus = selected && a->light < c->lights ? a->light : 0;
  if (selected) roundbox(b.x - 3, b.y - 3, b.width + 6, b.height + 6, 13, teal);
  roundbox(b.x, b.y, b.width, b.height, 10, ink);
  const uint32_t *frame = cur ? palette_at(&a->run, cur) + c->first : NULL;
  char text[84];
  snprintf(text, sizeof text, "%.14s   /   %s", c->id, c->kind == SK6812 ? "SK6812" : "WS2812B");
  title(b.x + 14, b.y + 21, text, 12, white, 1, 0);
  snprintf(text, sizeof text, "%d %s", c->lights, c->kind == SK6812 ? "RGBW" : "RGB");
  title(b.x + b.width - 14, b.y + 21, text, 12, bright, 1, 2);
  double prev_x = 0, prev_y = 0;
  for (int j = 0; j < c->lights; j++) {
    int row = j / cols, col = row % 2 ? cols - 1 - j % cols : j % cols;
    double x = b.x + 32 + col * PITCH, y = b.y + 43 + row * ROW_PITCH;
    if (j == 0) {
      wire(-57, 0, b.x + 9, 0, 2, bright);
      wire(b.x + 9, 0, b.x + 9, y, 2, bright);
      wire(b.x + 9, y, x - 5, y, 2, bright);
      title(b.x + 19, y + 4, "›", 16, white, 1, 1);
    } else if (j % cols == 0) {
      double corner = x + (row % 2 ? 15 : -15);
      wire(prev_x + (row % 2 ? 5 : -5), prev_y, corner, prev_y, 2, 0x7094a6);
      wire(corner, prev_y, corner, y, 2, 0x7094a6);
      wire(corner, y, x, y, 2, 0x7094a6);
    }
    prev_x = x;
    prev_y = y;
    uint32_t word = frame ? frame[j] : 0;
    Color rgb = 0;
    for (int k = 0; k < 3; k++) {
      unsigned v = ((word >> (24 - 8 * k)) & 255) + (word & 255);
      rgb = (rgb << 8) | (v > 255 ? 255 : v);
    }
    roundbox(x - 5.8, y - 7, 11.6, 14, 2, 0x091b29);
    if (selected && j == focus) {
      roundbox(x - 6, y - 8, 12, 16, 3, bright);
      dot(x, y, 5.6, ink);
    }
    dot(x, y, 4.6, rgb ? rgb : 0x344c61);
    if (word & 255) rect(x - 3, y + 6, 6, 1.8, white);
  }
  uint32_t word = frame ? frame[focus] : 0;
  snprintf(text, sizeof text, "Pixel %d    #%06X", (int)c->value + focus, word >> 8);
  title(b.x + 14, b.y + b.height - 12, text, 12, white, 1, 0);
  if (c->kind == SK6812) {
    snprintf(text, sizeof text, "White   %u", word & 255);
    title(b.x + b.width - 14, b.y + b.height - 12, text, 12, bright, 1, 2);
  }
}
static void component(desktop *a, int i, point *cur) {
  cs_part *c = &a->board.parts[i];
  double x = px(a, i), y = py(a, i);
  bool sel = a->selected == i;
  char val[64] = {0};
  cairo_save(cr);
  cairo_translate(cr, x, y);
  if (c->lights > 1)
    strip(a, c, cur, sel);
  else {
    if (sel) roundbox(-59, -39, 118, 78, 9, teal);
    roundbox(-57, -37, 114, 74, 7, sel ? 0xe9f9f4 : white);
    Color fg = sel ? teal : ink;
    clip((Box){-56, -37, 112, 74});
    bool multi = cs_rgb(c->kind) || cs_three(c->kind) || cs_pixel(c->kind);
    title(0, multi ? -22 : -16, c->id, multi ? 12 : 14, fg, 1, 1);
    if (cs_rgb(c->kind) || cs_pixel(c->kind))
      lamp_mix(a, cur, c);
    else if (c->kind == SCHMITT) {
      wire(-57, 0, -19, 0, 2, potential(a, cur, c->control));
      for (int j = 0; j < 2; j++) {
        int y = pin_y(c, j), sign = j ? 1 : -1;
        wire(27 * sign, y, 57 * sign, y, 2, potential(a, cur, cs_net(c, j)));
        if (cur) markers(a, i, 10 + j, 27 * sign, y, 56 * sign, y, sign * cur->amps[i]);
        wire(-19 * sign, 8 * sign, 19 * sign, 8 * sign, 2, fg);
        wire(8 * sign, -8, 8 * sign, 8, 2, fg);
      }
      title(0, 29, "Schmitt", 11, teal, 1, 1);
    } else if (cs_three(c->kind))
      transistor(a, c, cur, fg);
    else if (pair(c->kind)) {
      wire(-65, 0, -28, 0, 2.7, potential(a, cur, c->a));
      wire(28, 0, 65, 0, 2.7, potential(a, cur, c->b));
      if (cur) {
        markers(a, i, 10, -56, 0, -28, 0, cur->amps[i]);
        markers(a, i, 11, 28, 0, 56, 0, cur->amps[i]);
      }
      if (c->kind >= DIODE && c->kind <= ZENER) {
        wire(-28, 0, 28, 0, 2.4, fg);
        cairo_move_to(cr, -9, -10);
        cairo_line_to(cr, 9, 0);
        cairo_line_to(cr, -9, 10);
        color(fg);
        cairo_fill(cr);
        wire(9, -10, 9, 10, 2.5, fg);
        if (c->kind != DIODE) {
          wire(9, -10, 4, -10, 2, fg);
          wire(9, 10, 14, 10, 2, fg);
          if (c->kind == SCHOTTKY) {
            wire(4, -10, 4, -6, 2, fg);
            wire(14, 10, 14, 6, 2, fg);
          }
        }
        snprintf(val, sizeof val, "%s %.3g V", c->kind == ZENER ? "Vz" : "Vf", c->value);
      } else if (c->kind == LAMP) {
        double light = cur ? fmin(1, fabs(cur->v[c->a] - cur->v[c->b]) / a->board.vcc) : 0;
        if (light > 0) {
          color(0xffc225);
          cairo_set_source_rgba(cr, 1, .75, .03, .35 * light);
          cairo_arc(cr, 0, 1, 17, 0, 2 * M_PI);
          cairo_fill(cr);
        }
        wire(-28, 0, -11, 0, 2.4, fg);
        wire(11, 0, 28, 0, 2.4, fg);
        dot(0, 0, 12, ink);
        dot(0, 0, 10, light > .01 ? 0xffbe24 : 0xd9e4ec);
        wire(-6, -6, 6, 6, 1.8, ink);
        wire(-6, 6, 6, -6, 1.8, ink);
        if (cur)
          amperes(val, sizeof val, cur->amps[i]);
        else
          snprintf(val, sizeof val, "%.4g Ω", c->value);
      } else if (c->kind == RESISTOR || c->kind == NTC) {
        double prev = -28, h = 0;
        for (int n = 0; n < 6; n++) {
          double next = -22.5 + 9 * n, q = n % 2 ? 7 : -7;
          wire(prev, h, next, q, 2.4, ink);
          prev = next;
          h = q;
        }
        wire(prev, h, 28, 0, 2.4, ink);
        snprintf(val, sizeof val, c->value >= 1e3 ? "%.4g kΩ" : "%.4g Ω",
                 c->value >= 1e3 ? c->value / 1e3 : c->value);
        if (c->kind == NTC) {
          wire(-14, 10, 14, -10, 2, teal);
          wire(-23, 10, -14, 10, 2, teal);
          snprintf(val, sizeof val, "%.4g °C", c->value);
        }
      } else if (c->kind == CAPACITOR) {
        for (int j = -1; j < 2; j += 2) {
          wire(28 * j, 0, 4 * j, 0, 2.4, ink);
          wire(4 * j, -10, 4 * j, 10, 3, ink);
        }
        snprintf(val, sizeof val, c->value >= 1e-6 ? "%.4g µF" : "%.4g nF",
                 c->value >= 1e-6 ? c->value * 1e6 : c->value * 1e9);
      } else if (c->kind == INDUCTOR) {
        color(ink);
        cairo_set_line_width(cr, 2.3);
        for (int k = 0; k < 4; k++)
          cairo_arc(cr, -21 + 14 * k, 0, 7, M_PI, 2 * M_PI);
        cairo_stroke(cr);
        snprintf(val, sizeof val, "%.4g H", c->value);
      } else {
        dot(-28, 0, 4, ink);
        dot(28, 0, 4, ink);
        wire(-28, 0, 28, c->value ? 0 : -11, 2.6, ink);
        strcpy(val, c->value ? "Closed" : "Open");
      }
    } else {
      if (c->kind == LED) {
        dot(0, 2, 9, cur && cur->v[c->a] >= a->board.vcc / 2 ? 0x08bb7a : 0xb2c5ce);
      } else {
        char detail[50];
        if (c->kind <= DRAIN)
          snprintf(detail, sizeof detail, "%s", c->pin);
        else if (c->kind == ADC_PIN)
          snprintf(detail, sizeof detail, "Channel %d", c->channel);
        else if (c->kind == TX_BIT)
          snprintf(detail, sizeof detail, "TX bit %d", (int)c->value);
        else if (c->kind == CLOCK_SOURCE)
          snprintf(detail, sizeof detail, "%.4g Hz", c->value);
        else if (c->kind == SOURCE)
          snprintf(detail, sizeof detail, "%.4g V", c->value);
        else
          snprintf(detail, sizeof detail, "%s", names[c->kind]);
        title(0, 5, detail, 14, fg, 1, 1);
      }
      if (cur && !isnan(cur->v[c->a]))
        snprintf(val, sizeof val, "%.3f V", cur->v[c->a]);
      else
        snprintf(val, sizeof val, "%s", cur ? "Floating" : names[c->kind]);
    }
    title(0, 26, val, 13, grey, 0, 1);
    cairo_restore(cr);
  }
  for (int j = 0; j < cs_pins(c->kind); j++) {
    cairo_save(cr);
    cairo_translate(cr, 0, pin_y(c, j));
    int t = offset(c, j), net = cs_net(c, j);
    Color col = potential(a, cur, net);
    wire(t, 0, t * 0.88, 0, 2.6, col);
    if (a->wire == i && a->side == j) dot(t, 0, 10, 0xface65);
    dot(t, 0, 5.6, col);
    dot(t, 0, 2, white);
    if (net < 2 && pin_y(c, j)) {
      title(t + (t > 0 ? 6 : -6), 4, net ? "V+" : "0", 11, col, 1, t > 0 ? 0 : 2);
    } else if (net < 2) {
      wire(t, 0, t, 32, 2, col);
      if (net == CS_GND)
        for (int k = 0; k < 3; k++)
          wire(t - 9 + k * 3, 32 + k * 4, t + 9 - k * 3, 32 + k * 4, 2, col);
      else
        title(t, 49, "VCC", 12, col, 1, 1);
    }
    cairo_restore(cr);
  }
  cairo_restore(cr);
}

static Box device_box(desktop *a, int i) {
  int y = board.y + 61;
  if (a->board.devices[i].kind == CS_SSD1306) return (Box){board.x + board.width - 307, y, 287, 186};
  if (a->board.screen) y += 197;
  int row = 0;
  for (int j = 0; j < i; j++)
    if (a->board.devices[j].kind == CS_TMP102 || a->board.devices[j].kind == CS_SD_SPI) row++;
  int step = a->board.device_count > 5 ? 22 : 36;
  return (Box){board.x + board.width - 307, y + step * row, 287, step - 3};
}
static void devices(desktop *a, point *cur) {
  for (int j = 0; j < a->board.device_count; j++) {
    cs_device *d = &a->board.devices[j];
    if (d->kind != CS_SSD1306 && d->kind != CS_TMP102 && d->kind != CS_SD_SPI) continue;
    Box b = device_box(a, j);
    bool screen = d->kind == CS_SSD1306;
    if (a->device == j + 1) roundbox(b.x - 3, b.y - 3, b.width + 6, b.height + 6, 10, bright);
    roundbox(b.x, b.y, b.width, b.height, 8, screen ? ink : 0xe1f2f1);
    char id[64], value[32];
    snprintf(id, sizeof id, "%s     I²C %d   0x%02X", screen ? "SSD1306" : "TMP102", d->port, d->address);
    if (d->kind == CS_SD_SPI) snprintf(id, sizeof id, "SDHC   SPI %d    %.9s", d->port, d->cs);
    int baseline = screen ? 25 : b.height / 2 + 5;
    title(b.x + 14, b.y + baseline, id, 13, screen ? white : ink, 1, 0);
    if (d->kind == CS_SD_SPI) {
      int lba = cur ? cur->sd[d->port] : 0;
      if (!d->inserted)
        strcpy(value, "No card");
      else if (lba)
        snprintf(value, sizeof value, "%s %d", lba < 0 ? "Write" : "Read", abs(lba) - 1);
      else
        strcpy(value, d->read_only ? "Read only" : "4 GiB");
    } else if (!screen)
      snprintf(value, sizeof value, "%.4g °C", d->temperature);
    else
      strcpy(value, "128 × 64");
    title(b.x + b.width - 14, b.y + baseline, value, 13, screen ? bright : teal, 1, 2);
    if (!screen) continue;
    int x = b.x + 15, y = b.y + 40;
    roundbox(x - 3, y - 3, 262, 134, 5, 0x07121d);
    if (cur && a->run.screens) {
      const uint8_t *frame = a->run.screens[cur->frame];
      for (int k = 0; k < CS_OLED_BYTES; k++) {
        if (!frame[k]) continue;
        for (int bit = 0; bit < 8; bit++)
          if (frame[k] & (1 << bit))
            cairo_rectangle(cr, x + 2 * (k % 128), y + 16 * (k / 128) + 2 * bit, 2, 2);
      }
      color(0xa6f1ff);
      cairo_fill(cr);
    }
  }
}

static void schematic(desktop *a, point *cur) {
  rect(board.x, board.y, board.width, board.height, paper);
  clip(board);
  cairo_translate(cr, ox(a), oy(a));
  cairo_scale(cr, a->zoom, a->zoom);
  double left = (board.x - ox(a)) / a->zoom, top = (board.y - oy(a)) / a->zoom;
  for (double x = floor(left / 21) * 21; x < left + board.width / a->zoom; x += 21)
    for (double y = floor(top / 21) * 21; y < top + board.height / a->zoom; y += 21)
      dot(x, y, 1, 0xd3dfe5);
  /* Use one spine per net. Keep junctions on the terminal's exposed
     side wherever possible, independent of JSON declaration order. */
  double west[CS_NETS], east[CS_NETS], low[CS_NETS], high[CS_NETS];
  int ends[CS_NETS] = {0};
  for (int n = 0; n < a->board.nets; n++) {
    west[n] = high[n] = -INFINITY;
    east[n] = low[n] = INFINITY;
  }
  for (int i = 0; i < a->board.count; i++) {
    cs_part *c = &a->board.parts[i];
    for (int j = 0; j < cs_pins(c->kind); j++) {
      int n = cs_net(c, j);
      double x = px(a, i) + offset(c, j), y = py(a, i) + pin_y(c, j);
      if (offset(c, j) > 0)
        west[n] = fmax(west[n], x);
      else
        east[n] = fmin(east[n], x);
      low[n] = fmin(low[n], y);
      high[n] = fmax(high[n], y);
      ends[n]++;
    }
  }
  double spine[CS_NETS];
  bool horizontal[CS_NETS] = {false};
  for (int n = 2; n < a->board.nets; n++)
    if (ends[n] > 1) {
      spine[n] = !isfinite(west[n])   ? east[n] - 30
                 : !isfinite(east[n]) ? west[n] + 30
                                      : (west[n] + east[n]) / 2;
      // Neighbouring colour leads can arrive from the same column.
      // Keep unrelated vertical wires apart wherever there is room.
      if (west[n] + 52 < east[n] && isfinite(west[n]) && isfinite(east[n])) {
        for (int pass = 0; pass < 8; pass++) {
          double trial = spine[n] + (pass % 2 ? -1 : 1) * ((pass + 1) / 2) * 18;
          if (trial <= west[n] + 9 || trial >= east[n] - 9) continue;
          bool clear = true;
          for (int q = 2; q < n; q++) {
            if (ends[q] < 2 || horizontal[q] || high[q] < low[n] || low[q] > high[n]) continue;
            if (fabs(spine[q] - trial) < 12) clear = false;
          }
          if (clear) {
            spine[n] = trial;
            break;
          }
        }
      }
      // Same-facing terminals on a single row would otherwise route the
      // wire through the components. Put their junctions between grid rows.
      horizontal[n] = low[n] == high[n] && (!isfinite(east[n]) || !isfinite(west[n]) || west[n] > east[n]);
      if (horizontal[n]) {
        spine[n] = low[n] - GRID / 2;
        low[n] = INFINITY;
        high[n] = -INFINITY;
        for (int k = 0; k < a->board.count; k++) {
          cs_part *c = &a->board.parts[k];
          for (int j = 0; j < cs_pins(c->kind); j++)
            if (cs_net(c, j) == n) {
              double x = px(a, k) + offset(c, j);
              low[n] = fmin(low[n], x);
              high[n] = fmax(high[n], x);
            }
        }
        wire(low[n], spine[n], high[n], spine[n], 3, potential(a, cur, n));
      } else
        wire(spine[n], low[n], spine[n], high[n], 3, potential(a, cur, n));
      // Flow along each trunk equals net injection up to that junction.
      if (cur && high[n] > low[n]) {
        double y = low[n], sum = 0;
        while (y < high[n]) {
          int owner = -1, side = 0;
          double next = high[n];
          for (int k = 0; k < a->board.count; k++) {
            cs_part *c = &a->board.parts[k];
            for (int j = 0; j < cs_pins(c->kind); j++)
              if (cs_net(c, j) == n) {
                double other = horizontal[n] ? px(a, k) + offset(c, j) : py(a, k) + pin_y(c, j);
                if (other == y) {
                  sum += injection(c, cur, k, j);
                  owner = k;
                  side = j;
                }
                if (other > y && other < next) next = other;
              }
          }
          if (owner >= 0) {
            if (horizontal[n])
              markers(a, owner, 5 + side, y, spine[n], next, spine[n], sum);
            else
              markers(a, owner, 5 + side, spine[n], y, spine[n], next, sum);
          }
          y = next;
        }
      }
    }
  for (int i = 0; i < a->board.count; i++) {
    cs_part *c = &a->board.parts[i];
    for (int j = 0; j < cs_pins(c->kind); j++) {
      int index = cs_net(c, j);
      if (index < 2 || ends[index] < 2) continue;
      double x = px(a, i) + offset(c, j), y = py(a, i) + pin_y(c, j);
      Color col = potential(a, cur, index);
      double tx = horizontal[index] ? x : spine[index], ty = horizontal[index] ? spine[index] : y;
      wire(x, y, tx, ty, 3, col);
      if (cur) markers(a, i, j, x, y, tx, ty, injection(c, cur, i, j));
      if (ends[index] > 2 && low[index] != high[index]) dot(tx, ty, 4, col);
    }
  }
  for (int i = 0; i < a->board.count; i++)
    component(a, i, cur);
  cairo_restore(cr);
  clip((Box){board.x, board.y, board.width, board.height});
  label(board.x + 16, board.y + 26,
        a->add_kind >= 0 ? "Click to place a component"
        : a->wire >= 0   ? "Select the destination terminal"
                         : a->status,
        14, ink);
  if (cur && cur->tx >= 0) {
    char binary[9] = {0}, serial[72];
    for (int bit = 0; bit < 8; bit++)
      binary[bit] = '0' + ((cur->tx >> (7 - bit)) & 1);
    snprintf(serial, sizeof serial, "UART0 TX    0x%02X    %.4s %s", cur->tx, binary, binary + 4);
    roundbox(board.x + board.width - 238, board.y + 8, 224, 28, 5, 0xe5eef6);
    title(board.x + board.width - 126, board.y + 27, serial, 13, ink, 1, 1);
  }
  devices(a, cur);
  if (a->board.lesson.question) {
    double y = board.y + board.height - 56;
    roundbox(board.x + 10, y, board.width - 20, 49, 7, 0xe3f2f2);
    clip((Box){board.x + 14, y, board.width - 29, 49});
    title(board.x + 22, y + 20, a->board.lesson.question, 14, ink, 1, 0);
    label(board.x + 22, y + 39, a->board.lesson.observe, 13, grey);
    cairo_restore(cr);
  }
  cairo_restore(cr);
}

static Box probe(int i) { return (Box){165 + i * 215, scope.y + 10, 205, 32}; }
static void graph(desktop *a, point *cur) {
  session *s = &a->run;
  double x = 62, y = scope.y + 67, w = W - 94, h = scope.height - 105;
  rect(0, scope.y, W, scope.height, 0x102331);
  button((Box){14, scope.y + 10, 140, 32}, a->logic ? "Logic analyser" : "Oscilloscope", 0x324958, white);
  for (int k = 0; k < 2; k++) {
    Box b = probe(k);
    int net = a->probes[k];
    clip(b);
    roundbox(b.x, b.y, b.width, b.height, 5, 0x203846);
    wire(b.x + 12, b.y + 16, b.x + 32, b.y + 16, 3, k ? trace : bright);
    char info[96];
    if (cur && !isnan(cur->v[net]))
      snprintf(info, sizeof info, "%s   %.3f V", a->board.net[net], cur->v[net]);
    else
      snprintf(info, sizeof info, "%s   %s", a->board.net[net], cur ? "Z" : "");
    label(b.x + 42, b.y + 21, info, 14, white);
    cairo_restore(cr);
  }
  char info[100];
  if (cur) {
    snprintf(info, sizeof info, "%s    %.4g ms   /   %d samples",
             (s->paused || a->freeze) ? "Paused"
             : a->replay              ? "Replay"
             : s->process             ? "Running"
                                      : "Cursor",
             cur->cycle * 1e3 / s->hz, s->count);
    title(W - 24, scope.y + 31, info, 14, white, 0, 2);
  }
  // Show flyback and undershoot instead of clipping the plot at the rails.
  double bottom = 0, top = a->board.vcc;
  if(cur&&!a->logic){
    for(int k=0;k<2;k++){
      cs_stats bounds=cs_range();
      for(int j=0;j<s->count;j++)cs_sample(&bounds,at(s,j)->v[a->probes[k]],a->board.vcc);
      if(bounds.low<bottom)bottom=floor(bounds.low*2)*.5;
      if(bounds.high>top)top=ceil(bounds.high*2)*.5;
    }
  }
  for (int k = 0; k <= 4; k++) {
    double yy = y + h * (1 - k / 4.);
    wire(x, yy, x + w, yy, 1, 0x304350);
    if (a->logic)
      snprintf(info, sizeof info, "%s",
               k == 4   ? "A  1"
               : k == 3 ? "A  0"
               : k == 1 ? "B  1"
               : k == 0 ? "B  0"
                        : "");
    else
      snprintf(info, sizeof info, "%.3g V", bottom + k * (top - bottom) / 4);
    title(x - 9, yy + 5, info, 12, 0xc7d7e4, 0, 2);
  }
  double start = cur ? at(s, 0)->cycle : 0, span = cur ? fmax(1, at(s, s->count - 1)->cycle - start) : 1;
  for (int k = 0; k <= 8; k++) {
    double xx = x + k * w / 8.;
    wire(xx, y, xx, y + h, 1, 0x304350);
    if (cur) {
      snprintf(info, sizeof info, "%.4g ms", (start + k * span / 8) * 1e3 / s->hz);
      title(xx, y + h + 24, info, 12, 0xc7d7e4, 0, 1);
    }
  }
  if (!cur) {
    title(W / 2, y + h / 2,
          a->firmware ? "Run to record voltages" : "Supply a firmware image to run this circuit", 16, white,
          0, 1);
    return;
  }
  clip((Box){x - 2, y - 3, w + 4, h + 6});
  for (int k = 0; k < 2; k++) {
    int net = a->probes[k];
    bool logic = false;
    for (int j = 0; j < a->board.count; j++) {
      cs_part *c = a->board.parts + j;
      if (c->a == net && (c->kind == OUTPUT || c->kind == DRAIN)) logic = true;
    }
    bool open = false;
    double last = 0;
    color(k ? trace : bright);
    cairo_set_line_width(cr, 2);
    for (int j = 0; j < s->count; j++) {
      point *p = at(s, j);
      if (isnan(p->v[net])) {
        open = false;
        continue;
      }
      double xx = x + (p->cycle - start) * w / span;
      double yy = y + h * (1 - (p->v[net] - bottom) / (top - bottom));
      if (a->logic) yy = y + h * (3 * k + (p->v[net] >= a->board.vcc / 2 ? 0 : 1)) / 4;
      if (!open)
        cairo_move_to(cr, xx, yy);
      else {
        if (logic || a->logic) cairo_line_to(cr, xx, last);
        cairo_line_to(cr, xx, yy);
      }
      last = yy;
      open = true;
    }
    cairo_stroke(cr);
  }
  double xx = x + (cur->cycle - start) * w / span;
  double dash[] = {4, 4};
  cairo_set_dash(cr, dash, 2, 0);
  wire(xx, y - 3, xx, y + h + 3, 1.3, white);
  cairo_restore(cr);
}

#ifdef CAIRO_HAS_PNG_FUNCTIONS
static cairo_status_t png_chunk(void *file, const unsigned char *data, unsigned len) {
  return fwrite(data, 1, len, file) == len ? CAIRO_STATUS_SUCCESS : CAIRO_STATUS_WRITE_ERROR;
}

#endif
bool view_frame(desktop *a, const char *png) {
  SDL_Surface *surface = a->surface ? a->surface : SDL_GetWindowSurface(a->window);
  if (!surface) return false;
  W = surface->w;
  H = surface->h;
  if (W < 600 || H < 400) return true;
  layout();
  cairo_surface_t *buf = cairo_image_surface_create(CAIRO_FORMAT_RGB24, W, H);
  cr = cairo_create(buf);
  cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
  cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
  point *cur = cursor_point(a);
  chrome(a, cur);
  if (a->console)
    render_terminal(a);
  else {
    schematic(a, cur);
    graph(a, cur);
  }
  cairo_surface_flush(buf);
  bool ok = cairo_status(cr) == CAIRO_STATUS_SUCCESS &&
            SDL_ConvertPixels(W, H, SDL_PIXELFORMAT_XRGB8888, cairo_image_surface_get_data(buf),
                              cairo_image_surface_get_stride(buf), surface->format, surface->pixels,
                              surface->pitch) &&
            (a->surface || SDL_UpdateWindowSurface(a->window));
#ifdef CAIRO_HAS_PNG_FUNCTIONS
  if (png && ok) {
    FILE *f = fopen(png, "wbx");
    ok = f && cairo_surface_write_to_png_stream(buf, png_chunk, f) == CAIRO_STATUS_SUCCESS;
    if (f && fclose(f)) ok = false;
    if (!ok) strcpy(a->status, "Choose a new writable PNG path");
  }
#else
  if (png) ok = false;
#endif
  cairo_destroy(cr);
  cairo_surface_destroy(buf);
  return ok;
}

static void cancel(desktop *a) {
  a->add_kind = a->wire = -1;
  a->panning = a->dragging = false;
  a->editing = FIELD_NONE;
  SDL_StopTextInput(a->window);
}
static void close_request(desktop *a) {
  if (a->dirty && !a->confirm) {
    a->confirm = true;
    strcpy(a->status, "Unsaved edits. Save or close again to discard.");
  } else
    a->quit = true;
}
static void press(desktop *a, double x, double y) {
  if (a->editing) cancel(a);
  a->confirm = false;
  if (hit(terminal_button(), x, y)) {
    show_console(a);
    return;
  }
  if (a->console && hit(connect_button(), x, y)) {
    connect_console(a);
    return;
  }
  if (hit(bar, x, y)) {
    cancel(a);
    if (hit(tool(0), x, y)) session_start(a);
    if (hit(tool(1), x, y)) {
      if (a->run.process)
        a->run.paused = !a->run.paused;
      else if (a->replay)
        a->freeze = !a->freeze;
    }
    if (hit(tool(2), x, y)) edit_undo(a);
    if (hit(tool(3), x, y)) edit_save(a);
    if (a->console && a->live) SDL_StartTextInput(a->window);
    return;
  }
  if (a->console) return;
  if (hit((Box){panel.x + 15, panel.y + 411, 219, 32}, x, y) && a->run.count) {
    if (a->hide_flow)
      a->hide_flow = false;
    else
      a->electrons = !a->electrons;
    return;
  }
  for (int k = 0; k < 2; k++)
    if (hit(probe(k), x, y)) {
      a->probes[k] = (a->probes[k] + 1) % a->board.nets;
      return;
    }
  if (hit(scope, x, y)) {
    if (x < 155 && y < scope.y + 48)
      a->logic = !a->logic;
    else if (y >= scope.y + 50) {
      a->cursor = fmin(1, fmax(0, (x - 62) / (W - 94.)));
      a->freeze = a->replay;
    }
    return;
  }
  if (hit(palette, x, y)) {
    cancel(a);
    if (hit(page_button(), x, y))
      a->palette_page ^= 1;
    else
      for (int j = 0; j < 16; j++)
        if (hit(item(j), x, y)) {
          int k = pages[a->palette_page][j];
          if (k < 0) break;
          if (k >= ADD_OLED)
            edit_device(a, k == ADD_SD ? CS_SD_SPI : k == ADD_OLED ? CS_SSD1306 : CS_TMP102);
          else
            a->add_kind = k;
        }
    return;
  }
  if (hit(panel, x, y)) {
    cancel(a);
    cs_part *c = a->selected < 0 ? NULL : &a->board.parts[a->selected];
    for (field f = FIELD_VALUE; f <= FIELD_TICK; f++)
      if (visible(a, c, f) && hit(prop(c, f), x, y)) {
        if (f == FIELD_ANODE || f == FIELD_INSERTED || f == FIELD_LOCK || f == FIELD_EDGES)
          edit_set(a, f, "");
        else if (f == FIELD_TIMING)
          edit_set(a, f, c->neopixel ? "strict" : "neopixel");
        else if (f == FIELD_ORDER)
          edit_set(a, f, c->grbw ? "rgbw" : "grbw");
        else if (f == FIELD_VALUE && c->kind == SWITCH)
          edit_set(a, f, c->value ? "0" : "1");
        else {
          a->editing = f;
          *a->edit = 0;
          SDL_StartTextInput(a->window);
          strcpy(a->status, "Enter a new value and press Return. Esc cancels.");
        }
        return;
      }
    return;
  }
  if (!hit(board, x, y)) return;
  for (int j = 0; j < a->board.device_count; j++) {
    cs_bus_kind kind = a->board.devices[j].kind;
    if ((kind == CS_SSD1306 || kind == CS_TMP102 || kind == CS_SD_SPI) && hit(device_box(a, j), x, y)) {
      cancel(a);
      a->device = j + 1;
      a->selected = -1;
      return;
    }
  }
  a->device = 0;
  x = (x - ox(a)) / a->zoom;
  y = (y - oy(a)) / a->zoom;
  if (a->add_kind >= 0) {
    edit_new(a, a->add_kind, lround(x / GRID), lround(y / GRID));
    cancel(a);
    return;
  }
  for (int i = a->board.count - 1; i >= 0; i--) {
    cs_part *c = &a->board.parts[i];
    double dx = x - px(a, i), dy = y - py(a, i);
    for (int j = 0; j < cs_pins(c->kind); j++)
      if (hypot(dx - offset(c, j), dy - pin_y(c, j)) < 11) {
        if (a->wire < 0) {
          a->wire = i;
          a->side = j;
        } else {
          int n = cs_net(&a->board.parts[a->wire], a->side);
          a->selected = i;
          edit_set(a, (field)(FIELD_A + j), a->board.net[n]);
          a->wire = -1;
        }
        return;
      }
    if (c->lights > 1 ? hit(strip_box(c), dx, dy) : (fabs(dx) < 57 && fabs(dy) < 38)) {
      if (c->lights > 1) {
        int index = strip_index(c, dx, dy);
        if (index >= 0) {
          a->light = index;
          a->selected = i;
          a->wire = -1;
          return;
        }
      }
      a->selected = i;
      a->wire = -1;
      a->drag_x = c->x * GRID;
      a->drag_y = c->y * GRID;
      a->dragging = true;
      return;
    }
  }
  a->selected = a->wire = -1;
}

void view_event(desktop *a, const SDL_Event *e) {
  a->needs_frame = true;
  if (e->type == SDL_EVENT_KEY_DOWN && e->key.key == SDLK_F2) {
    show_console(a);
    return;
  }
  if (a->console) {
    if (e->type == SDL_EVENT_TEXT_INPUT)
      session_keys(a, e->text.text, strlen(e->text.text));
    else if (e->type == SDL_EVENT_KEY_DOWN)
      terminal_key(a, &e->key);
    else if (e->type == SDL_EVENT_MOUSE_BUTTON_DOWN)
      press(a, e->button.x, e->button.y);
    else if (e->type == SDL_EVENT_QUIT)
      close_request(a);
    return;
  }
  switch (e->type) {
  case SDL_EVENT_QUIT:
    close_request(a);
    break;
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
    if (e->button.button == SDL_BUTTON_LEFT)
      press(a, e->button.x, e->button.y);
    else if (hit(board, e->button.x, e->button.y))
      a->panning = true;
    break;
  case SDL_EVENT_MOUSE_BUTTON_UP:
    if (a->dragging && a->selected >= 0) {
      cs_part *part = &a->board.parts[a->selected];
      int nx = lround(a->drag_x / GRID), ny = lround(a->drag_y / GRID);
      if (nx != part->x || ny != part->y) edit_move(a, nx, ny);
    }
    a->panning = a->dragging = false;
    break;
  case SDL_EVENT_MOUSE_MOTION:
    if (a->dragging) {
      a->drag_x += e->motion.xrel / a->zoom;
      a->drag_y += e->motion.yrel / a->zoom;
    } else if (a->panning) {
      a->pan_x += e->motion.xrel;
      a->pan_y += e->motion.yrel;
    } else if ((!a->replay || a->freeze) && e->motion.y > scope.y + 50)
      a->cursor = fmin(1, fmax(0, (e->motion.x - 62) / (W - 94.)));
    break;
  case SDL_EVENT_MOUSE_WHEEL:
    if (hit(palette, e->wheel.mouse_x, e->wheel.mouse_y))
      a->palette_page = e->wheel.y < 0;
    else if (hit(board, e->wheel.mouse_x, e->wheel.mouse_y)) {
      double z = fmin(2.5, fmax(.5, a->zoom * pow(1.12, e->wheel.y)));
      a->pan_x += (e->wheel.mouse_x - ox(a)) * (1 - z / a->zoom);
      a->pan_y += (e->wheel.mouse_y - oy(a)) * (1 - z / a->zoom);
      a->zoom = z;
    }
    break;
  case SDL_EVENT_TEXT_INPUT:
    if (a->editing && strlen(a->edit) + strlen(e->text.text) < sizeof a->edit) strcat(a->edit, e->text.text);
    break;
  case SDL_EVENT_KEY_DOWN:
    if (a->editing) {
      if (a->editing == FIELD_TEXT && e->key.key == SDLK_V && (e->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
        char *paste = SDL_GetClipboardText();
        if (paste && strlen(a->edit) + strlen(paste) < sizeof a->edit) strcat(a->edit, paste);
        SDL_free(paste);
      } else if (e->key.key == SDLK_RETURN || e->key.key == SDLK_KP_ENTER) {
        field target = a->editing;
        cancel(a);
        edit_set(a, target, a->edit);
      } else if (e->key.key == SDLK_ESCAPE)
        cancel(a);
      else if (e->key.key == SDLK_BACKSPACE && *a->edit) {
        size_t i = strlen(a->edit) - 1;
        while (i && (a->edit[i] & 0xc0) == 0x80)
          i--;
        a->edit[i] = 0;
      }
    } else if (e->key.key == SDLK_ESCAPE) {
      if (a->wire >= 0 || a->add_kind >= 0 || a->dragging)
        cancel(a);
      else
        close_request(a);
    } else if (e->key.key == SDLK_S && (e->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)))
      edit_save(a);
    else if (e->key.key == SDLK_Z && (e->key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI)))
      (e->key.mod & SDL_KMOD_SHIFT) ? edit_redo(a) : edit_undo(a);
    else if (e->key.key == SDLK_DELETE || e->key.key == SDLK_BACKSPACE)
      edit_remove(a);
    else if (e->key.key == SDLK_E)
      a->electrons = !a->electrons;
    else if (e->key.key == SDLK_V)
      a->hide_flow = !a->hide_flow;
    else if (e->key.key == SDLK_MINUS)
      a->speed = fmax(.125, a->speed * .5);
    else if (e->key.key == SDLK_PLUS || e->key.key == SDLK_EQUALS)
      a->speed = fmin(8, a->speed * 2);
    else if (e->key.key == SDLK_SPACE) {
      if (a->run.process)
        a->run.paused = !a->run.paused;
      else if (a->replay)
        a->freeze = !a->freeze;
      else
        session_start(a);
    } else if (e->key.key == SDLK_HOME) {
      a->pan_x = a->pan_y = 0;
      a->zoom = 1;
    }
    break;
  }
}
