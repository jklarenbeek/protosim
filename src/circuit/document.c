/* The immutable input stays with the compiled board so that display metadata
 * and extension values survive a round trip without a second object model. */
#include "circuit.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

#define LIMIT (1024 * 1024)
#define FAIL(...)                                                                                            \
  do {                                                                                                       \
    snprintf(error, CS_ERROR, __VA_ARGS__);                                                                  \
    return false;                                                                                            \
  } while (0)
const char *const cs_kinds[] = {"output",      "input",    "drain",     "adc",      "led",   "switch",
                                "pullup",      "pulldown", "source",    "tx-bit",   "clock", "ws2812b",
                                "sk6812-rgbw", "resistor", "capacitor", "inductor", "lamp",  "ntc",
                                "diode",       "schottky", "zener",     "npn",      "pnp",   "nmos",
                                "pmos",        "schmitt",  "rgb",       "rgbw"};

static bool valid_tree(yyjson_val *item, unsigned depth) {
  if (depth > 32) return false;
  size_t i, n;
  yyjson_val *k, *v;
  if (yyjson_is_obj(item)) {
    if (yyjson_obj_size(item) > 1024) return false;
    yyjson_obj_foreach(item, i, n, k, v) {
      if (strlen(yyjson_get_str(k)) != yyjson_get_len(k) || yyjson_obj_get(item, yyjson_get_str(k)) != v ||
          !valid_tree(v, depth + 1))
        return false;
    }
  } else if (yyjson_is_arr(item)) {
    yyjson_arr_foreach(item, i, n, v) if (!valid_tree(v, depth + 1)) return false;
  } else if (yyjson_is_str(item)) {
    return strlen(yyjson_get_str(item)) == yyjson_get_len(item);
  }
  return true;
}

static bool members(yyjson_val *obj, const char *names, char *error) {
  size_t i, n;
  yyjson_val *k, *v;
  if (!yyjson_is_obj(obj)) FAIL("expected an object");
  yyjson_obj_foreach(obj, i, n, k, v) {
    const char *key = yyjson_get_str(k);
    char token[64];
    if (!*key || strlen(key) > 60 || strchr(key, ' ')) FAIL("invalid property");
    snprintf(token, sizeof token, " %s ", key);
    if (!strstr(names, token)) FAIL("unknown property %.120s", key);
  }
  if (yyjson_obj_get(obj, "extensions") && !yyjson_is_obj(yyjson_obj_get(obj, "extensions")))
    FAIL("extensions must be an object");
  return true;
}

static bool number(yyjson_val *v, double min, double max, bool integer) {
  double x = yyjson_get_num(v);
  return yyjson_is_num(v) && x >= min && x <= max && (!integer || x == floor(x));
}

static bool identifier(const char *s) {
  if (!s || !*s || strlen(s) >= CS_NAME) return false;
  for (; *s; s++)
    if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '_' ||
          *s == '-'))
      return false;
  return true;
}

static int net(cs_board *b, const char *name) {
  if (!identifier(name)) return -1;
  for (int i = 0; i < b->nets; i++)
    if (!strcmp(name, b->net[i])) return i;
  if (b->nets == CS_NETS) return -1;
  strcpy(b->net[b->nets], name);
  return b->nets++;
}

static bool devices(cs_board *b, yyjson_val *items, char *error) {
  if (!items) return true;
  if (!yyjson_is_obj(items) || yyjson_obj_size(items) > CS_DEVICES)
    FAIL("expected at most %d devices", CS_DEVICES);
  size_t i, n;
  yyjson_val *k, *v;
  yyjson_obj_foreach(items, i, n, k, v) {
    const char *id = yyjson_get_str(k);
    if (!identifier(id)) FAIL("invalid device id");
    cs_device *d = &b->devices[b->device_count++];
    strcpy(d->id, id);
    yyjson_val *kind = yyjson_obj_get(v, "kind"), *port = yyjson_obj_get(v, "port");
    if (!number(port, 0, 1, true)) FAIL("%s: invalid port", id);
    d->port = yyjson_get_num(port);
    if (yyjson_equals_str(kind, "uart-echo")) {
      if (!members(v, " kind port extensions ", error)) return false;
      if (d->port) FAIL("%s: UART echo uses port 0", id);
      d->kind = CS_UART_ECHO;
    } else if (yyjson_equals_str(kind, "spi-loopback")) {
      if (!members(v, " kind port xor extensions ", error)) return false;
      yyjson_val *mask = yyjson_obj_get(v, "xor");
      if (mask && !number(mask, 0, 255, true)) FAIL("%s: invalid SPI xor byte", id);
      d->kind = CS_SPI_LOOP;
      d->mask = mask ? yyjson_get_num(mask) : 0;
    } else if (yyjson_equals_str(kind, "sd-spi")) {
      if (!members(v, " kind port cs inserted readOnly text extensions ", error)) return false;
      d->kind = CS_SD_SPI;
      d->text = CS_CARD_TEXT;
      d->cs = yyjson_get_str(yyjson_obj_get(v, "cs"));
      yyjson_val *in = yyjson_obj_get(v, "inserted"), *ro = yyjson_obj_get(v, "readOnly"),
                 *text = yyjson_obj_get(v, "text");
      if (!identifier(d->cs) || (in && !yyjson_is_bool(in)) || (ro && !yyjson_is_bool(ro)))
        FAIL("%s: invalid card controls", id);
      if (text) {
        if (!yyjson_is_str(text)) FAIL("%s: expected DEMO.TXT text", id);
        d->text = yyjson_get_str(text);
        // Count UTF-8 code points exactly as JSON Schema does. The reader validated UTF-8.
        unsigned chars = 0;
        for (const unsigned char *p = (const unsigned char *)d->text; *p; ++p)
          if ((*p & 0xc0) != 0x80 && ++chars > 128) FAIL("%s: DEMO.TXT exceeds 128 characters", id);
      }
      d->inserted = !in || yyjson_get_bool(in);
      d->read_only = yyjson_get_bool(ro);
    } else if (yyjson_equals_str(kind, "ssd1306")) {
      if (!members(v, " kind port address extensions ", error)) return false;
      yyjson_val *address = yyjson_obj_get(v, "address");
      if (!number(address, 60, 61, true)) FAIL("%s: expected OLED address 60 or 61", id);
      if (b->screen) FAIL("%s: one OLED per circuit", id);
      b->screen = b->device_count;
      d->kind = CS_SSD1306;
      d->address = yyjson_get_num(address);
    } else if (yyjson_equals_str(kind, "tmp102")) {
      if (!members(v, " kind port address temperature extensions ", error)) return false;
      yyjson_val *address = yyjson_obj_get(v, "address"), *temp = yyjson_obj_get(v, "temperature");
      if (!number(address, 72, 75, true) || (temp && !number(temp, -40, 125, false)))
        FAIL("%s: invalid TMP102 address or temperature", id);
      d->kind = CS_TMP102;
      d->address = yyjson_get_num(address);
      d->temperature = temp ? yyjson_get_num(temp) : 25;
    } else if (yyjson_equals_str(kind, "i2c-memory")) {
      if (!members(v, " kind port address initial extensions ", error)) return false;
      yyjson_val *address = yyjson_obj_get(v, "address"), *initial = yyjson_obj_get(v, "initial");
      if (!number(address, 8, 119, true)) FAIL("%s: invalid 7-bit I2C address", id);
      d->kind = CS_I2C_MEMORY;
      d->address = yyjson_get_num(address);
      if (initial) {
        if (!yyjson_is_arr(initial) || yyjson_arr_size(initial) > 256) FAIL("%s: invalid initial memory", id);
        size_t j, m;
        yyjson_val *item;
        yyjson_arr_foreach(initial, j, m, item) {
          if (!number(item, 0, 255, true)) FAIL("%s: invalid memory byte", id);
          d->data[j] = yyjson_get_num(item);
        }
      }
    } else
      FAIL("%s: unknown device model", id);
    for (size_t j = 0; j < i; j++) {
      cs_device *other = &b->devices[j];
      if ((other->kind == d->kind || d->address || (cs_spi(other->kind) && cs_spi(d->kind))) &&
          other->port == d->port && other->address == d->address)
        FAIL("%s: device address or port in use", id);
    }
  }
  return true;
}

static bool lesson(cs_lesson *l, yyjson_val *obj, char *error) {
  if (!obj) return true;
  if (!members(obj, " target ms hz baud soft send sendAfterMs question observe ", error)) return false;
  l->target = yyjson_get_str(yyjson_obj_get(obj, "target"));
  l->question = yyjson_get_str(yyjson_obj_get(obj, "question"));
  l->observe = yyjson_get_str(yyjson_obj_get(obj, "observe"));
  l->send = yyjson_get_str(yyjson_obj_get(obj, "send"));
  yyjson_val *delay = yyjson_obj_get(obj, "sendAfterMs");
  yyjson_val *ms = yyjson_obj_get(obj, "ms"), *baud = yyjson_obj_get(obj, "baud"),
             *hz = yyjson_obj_get(obj, "hz"), *soft = yyjson_obj_get(obj, "soft");
  if (!identifier(l->target) || !l->question || !*l->question || !l->observe || !*l->observe ||
      !number(ms, 1, 60000, true) || (baud && !number(baud, 1, 4000000, true)) ||
      (hz && !number(hz, 1, 500000000, true)) || (soft && !yyjson_is_bool(soft)) ||
      (delay && (!l->send || !*l->send || !number(delay, 0, yyjson_get_num(ms) - 1, true))) ||
      (yyjson_obj_get(obj, "send") && (!l->send || strlen(l->send) > 512)))
    FAIL("invalid lesson metadata");
  l->ms = yyjson_get_num(ms);
  l->delay_ms = yyjson_get_num(delay);
  l->hz = yyjson_get_num(hz);
  l->baud = baud ? yyjson_get_num(baud) : 9600;
  l->soft = yyjson_get_bool(soft);
  return true;
}

static bool compile(cs_board *b, char *error) {
  yyjson_val *root = yyjson_doc_get_root(b->doc);
  if (!valid_tree(root, 0)) FAIL("duplicate key, embedded NUL or excessive nesting or object size");
  if (!members(root, " $circuit title vcc tickUs traceEdges components devices lesson extensions ", error))
    return false;
  if (!lesson(&b->lesson, yyjson_obj_get(root, "lesson"), error)) return false;
  if (!devices(b, yyjson_obj_get(root, "devices"), error)) return false;
  if (!yyjson_equals_str(yyjson_obj_get(root, "$circuit"), "0.1")) FAIL("expected $circuit version 0.1");
  yyjson_val *title = yyjson_obj_get(root, "title"), *vcc = yyjson_obj_get(root, "vcc"),
             *tick = yyjson_obj_get(root, "tickUs");
  if (title && !yyjson_is_str(title)) FAIL("invalid title");
  if (!number(vcc, 0.1, 5.5, false)) FAIL("expected vcc in volts (0.1 to 5.5)");
  if (tick && !number(tick, 1, 100000, true)) FAIL("invalid tickUs");
  yyjson_val *edges = yyjson_obj_get(root, "traceEdges");
  if (edges && !yyjson_is_bool(edges)) FAIL("invalid traceEdges");
  b->trace_edges = !edges || yyjson_get_bool(edges);
  b->vcc = yyjson_get_num(vcc);
  b->tick_us = tick ? (unsigned)yyjson_get_num(tick) : 10;
  net(b, "GND");
  net(b, "VCC");
  yyjson_val *parts = yyjson_obj_get(root, "components"), *k, *v;
  if (!yyjson_is_obj(parts) || yyjson_obj_size(parts) > CS_PARTS)
    FAIL("expected at most %d components", CS_PARTS);
  size_t i, n;
  yyjson_obj_foreach(parts, i, n, k, v) {
    cs_part *c = &b->parts[b->count++];
    const char *id = yyjson_get_str(k);
    if (!identifier(id)) FAIL("invalid component id");
    strcpy(c->id, id);

    yyjson_val *kind = yyjson_obj_get(v, "kind");
    while (c->kind < CS_KINDS && !yyjson_equals_str(kind, cs_kinds[c->kind]))
      c->kind++;
    if (c->kind == CS_KINDS) FAIL("%s: unknown component kind", id);
    yyjson_val *second = yyjson_obj_get(v, "b"), *pin = yyjson_obj_get(v, "pin"),
               *channel = yyjson_obj_get(v, "channel");
    yyjson_val *x = yyjson_obj_get(v, "x"), *y = yyjson_obj_get(v, "y"), *value = yyjson_obj_get(v, "value");
    cs_kind type = c->kind;
    bool rgb = cs_rgb(type);
    const char *fields = type == RGBW_LED  ? " kind a red green blue white anode value x y extensions "
                         : rgb             ? " kind a red green blue anode value x y extensions "
                         : type == SK6812  ? " kind a value order count timing x y extensions "
                         : type == WS2812B ? " kind a value count x y extensions "
                         : cs_three(type)  ? " kind a b control value x y extensions "
                                           : " kind a b pin channel value x y extensions ";
    if (!members(v, fields, error)) return false;
    bool pair = !rgb && (type == SWITCH || type >= RESISTOR);
    bool valued = (pair && type < NTC) || c->kind == SOURCE || c->kind == TX_BIT || c->kind == CLOCK_SOURCE;
    if ((second != NULL) != pair || (pin != NULL) != (c->kind <= DRAIN) ||
        (channel != NULL) != (c->kind == ADC_PIN) ||
        ((value != NULL) != valued && type < NTC && !cs_pixel(type)))
      FAIL("%s: wrong fields for %s", id, cs_kinds[c->kind]);
    c->a = net(b, yyjson_get_str(yyjson_obj_get(v, "a")));
    c->b = second ? net(b, yyjson_get_str(second)) : CS_GND;
    if (c->a < 0 || c->b < 0 || (pair && c->a == c->b))
      FAIL("%s: invalid or identical terminals or too many nets", id);
    for (int j = rgb ? 1 : 2; j < cs_pins(type); ++j) {
      const char *key = cs_key(type, j);
      int t = net(b, yyjson_get_str(yyjson_obj_get(v, key)));
      if (t < 0) FAIL("%s: invalid or missing %s terminal", id, key);
      if (rgb)
        c->die[j - 1] = t;
      else
        c->control = t;
    }
    yyjson_val *anode = yyjson_obj_get(v, "anode");
    if (anode && !yyjson_is_bool(anode)) FAIL("%s: invalid LED polarity", id);
    c->anode = yyjson_get_bool(anode);
    yyjson_val *order = yyjson_obj_get(v, "order");
    if (order && !yyjson_equals_str(order, "rgbw") && !yyjson_equals_str(order, "grbw"))
      FAIL("%s: invalid pixel order", id);
    c->grbw = yyjson_equals_str(order, "grbw");
    yyjson_val *timing = yyjson_obj_get(v, "timing");
    if (timing && !yyjson_equals_str(timing, "strict") && !yyjson_equals_str(timing, "neopixel"))
      FAIL("%s: invalid pixel timing", id);
    c->neopixel = yyjson_equals_str(timing, "neopixel");
    if (cs_pixel(type)) {
      if (b->pixels == CS_PIXELS) FAIL("%s: too many addressable pixel probes", id);
      c->pixel = b->pixels++;
      yyjson_val *length = yyjson_obj_get(v, "count");
      if (length && !number(length, 1, CS_LIGHTS, true)) FAIL("%s: invalid strip length", id);
      c->lights = length ? (int)yyjson_get_num(length) : 1;
      c->first = b->lights;
      b->lights += c->lights;
      if (b->lights > CS_LIGHTS) FAIL("%s: at most %d addressable LEDs in one circuit", id, CS_LIGHTS);
    }
    c->value = cs_default(type);
    if (pin) {
      if (!identifier(yyjson_get_str(pin))) FAIL("%s: invalid pin", id);
      strcpy(c->pin, yyjson_get_str(pin));
    }
    if (channel) {
      if (!number(channel, 0, 15, true)) FAIL("%s: invalid ADC channel", id);
      c->channel = (int)yyjson_get_num(channel);
    }
    if (value) {
      bool ok = cs_pixel(type)               ? number(value, 0, 1023, true)
                : type == NTC                ? number(value, -40, 125, false)
                : type == NPN || type == PNP ? number(value, 1, 1000, false)
                : rgb                        ? number(value, 0, 1e9, false)
                : type >= DIODE              ? number(value, 0.01, 100, false)
                : c->kind == SWITCH          ? number(value, 0, 1, true)
                : c->kind == SOURCE          ? number(value, 0, b->vcc, false)
                : c->kind == TX_BIT          ? number(value, 0, 7, true)
                : c->kind == CLOCK_SOURCE    ? number(value, 0.001, 500000, false)
                                             : number(value, 1e-12, 1e12, false);
      if (!ok || (c->kind == CLOCK_SOURCE && yyjson_get_num(value) * b->tick_us > 500000))
        FAIL("%s: invalid value or clock faster than sample rate", id);
      c->value = yyjson_get_num(value);
    }
    if ((x && !number(x, -10000, 10000, true)) || (y && !number(y, -10000, 10000, true)))
      FAIL("%s: invalid coordinates", id);
    c->x = x ? (int)yyjson_get_num(x) : 1 + 3 * (i % 4);
    c->y = y ? (int)yyjson_get_num(y) : 1 + 2 * (i / 4);
    for (size_t j = 0; j < i; j++) {
      cs_part *other = b->parts + j;
      if ((pin && !strcmp(c->pin, other->pin)) ||
          (channel && other->kind == ADC_PIN && c->channel == other->channel))
        FAIL("%s: duplicate MCU binding", id);
    }
  }
  return true;
}

void cs_free(cs_board *b) {
  yyjson_doc_free(b->doc);
  *b = (cs_board){0};
}

bool cs_parse(cs_board *b, const char *data, size_t size, char *error) {
  if (!size || size > LIMIT) FAIL("circuit must be between 1 byte and 1 MiB");
  yyjson_read_err err;
  cs_board next = {0};
  next.doc = yyjson_read_opts((char *)data, size, 0, NULL, &err);
  if (!next.doc) FAIL("invalid JSON at byte %zu: %s", err.pos, err.msg);
  if (!compile(&next, error)) {
    cs_free(&next);
    return false;
  }
  cs_free(b);
  *b = next;
  return true;
}

bool cs_load(cs_board *b, const char *path, char *error) {
  FILE *fp = fopen(path, "rb");
  if (!fp) FAIL("cannot open %.140s: %s", path, strerror(errno));
  char *data = malloc(LIMIT + 1);
  size_t n = data ? fread(data, 1, LIMIT + 1, fp) : 0;
  bool bad = ferror(fp) || !data;
  fclose(fp);
  if (bad) {
    free(data);
    FAIL("cannot read circuit");
  }
  bool ok = cs_parse(b, data, n, error);
  free(data);
  return ok;
}

bool cs_save(const cs_board *b, const char *path, char *error) {
  size_t len = 0;
  char *data = yyjson_write(b->doc, YYJSON_WRITE_PRETTY_TWO_SPACES | YYJSON_WRITE_NEWLINE_AT_END, &len);
  if (data && len > LIMIT) {
    free(data);
    data = yyjson_write(b->doc, 0, &len);
  }
  if (!data || len > LIMIT) {
    free(data);
    FAIL("cannot serialize circuit within 1 MiB");
  }
  char *temp = malloc(strlen(path) + 48);
  if (!temp) {
    free(data);
    FAIL("out of memory");
  }
#ifdef _WIN32
  unsigned long pid = GetCurrentProcessId();
#else
  unsigned long pid = (unsigned long)getpid();
#endif
  sprintf(temp, "%s.%lu.tmp", path, pid);
  FILE *fp = fopen(temp, "wbx");
  bool ok = fp && fwrite(data, 1, len, fp) == len;
  if (fp && fclose(fp)) ok = false;
#ifdef _WIN32
  if (ok) ok = MoveFileExA(temp, path, MOVEFILE_REPLACE_EXISTING) != 0;
#else
  if (ok) ok = rename(temp, path) == 0;
#endif
  if (!ok && fp) remove(temp);
  free(data);
  free(temp);
  if (!ok) FAIL("cannot save %.180s", path);
  return true;
}

int cs_check(int argc, char **argv) {
  cs_board b = {0};
  char error[CS_ERROR];
  if (argc != 3 && !(argc == 5 && !strcmp(argv[3], "--save"))) {
    fprintf(stderr, "usage: protosim --circuit-check FILE [--save FILE]\n");
    return 1;
  }
  bool ok = cs_load(&b, argv[2], error) && (argc == 3 || cs_save(&b, argv[4], error));
  if (ok)
    printf("{\"$circuit\":\"0.1\",\"components\":%d,\"nets\":%d}\n", b.count, b.nets);
  else
    fprintf(stderr, "Circuit: %s\n", error);
  cs_free(&b);
  return !ok;
}
