/* Platform-independent edit transactions. Work on a private copy and
   publish it only after the simulator's document compiler accepts it. */
#include "edit_core.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const cs_devices[] = {"uart-echo", "spi-loopback", "i2c-memory", "ssd1306", "tmp102", "sd-spi"};
#define LENGTH(a) (sizeof(a) / sizeof((a)[0]))
#define REJECT(...)                                                                                          \
  do {                                                                                                       \
    snprintf(error, CS_ERROR, __VA_ARGS__);                                                                  \
    return false;                                                                                            \
  } while (0)
static bool same(const char *a, const char *b) { return a && b && !strcmp(a, b); }
static bool has(const char *list, const char *name) {
  if (!name || !*name || strlen(name) > 40 || strchr(name, ' ')) return false;
  char token[44];
  snprintf(token, sizeof token, " %s ", name);
  return strstr(list, token) != NULL;
}
static int lookup(const char *const *names, int n, const char *name) {
  for (int i = 0; i < n; ++i)
    if (same(names[i], name)) return i;
  return -1;
}
static double initial(cs_kind k, double vcc) {
  switch (k) {
  case LAMP:
    return 470;
  case CLOCK_SOURCE:
    return 5;
  case RESISTOR:
    return 1000;
  case CAPACITOR:
    return 1e-7;
  case INDUCTOR:
    return 1e-3;
  case SOURCE:
    return vcc;
  default:
    return cs_default(k);
  }
}
static bool valued(cs_kind k) {
  return k == SOURCE || k == CLOCK_SOURCE || k == TX_BIT || k == SWITCH || k >= RESISTOR;
}
char *cs_catalog(void) {
  yyjson_mut_doc *d = yyjson_mut_doc_new(NULL);
  if (!d) return NULL;
  yyjson_mut_val *root = yyjson_mut_obj(d);
  yyjson_mut_doc_set_root(d, root);
  yyjson_mut_val *parts = yyjson_mut_obj_add_obj(d, root, "components");
  for (int i = 0; i < CS_KINDS; i++) {
    yyjson_mut_val *part = yyjson_mut_obj_add_obj(d, parts, cs_kinds[i]);
    yyjson_mut_val *pins = yyjson_mut_obj_add_arr(d, part, "terminals");
    for (int j = 0; j < cs_pins(i); j++) yyjson_mut_arr_add_str(d, pins, cs_key(i, j));
    if (i == SOURCE)
      yyjson_mut_obj_add_str(d, part, "value", "vcc");
    else if (valued(i))
      yyjson_mut_obj_add_real(d, part, "value", initial(i, 0));
  }
  yyjson_mut_val *dev = yyjson_mut_obj_add_arr(d, root, "devices");
  for (size_t i = 0; i < LENGTH(cs_devices); i++) yyjson_mut_arr_add_str(d, dev, cs_devices[i]);
  yyjson_mut_obj_add_str(d, root, "$edit", "0.1");
  yyjson_mut_obj_add_str(d, root, "cardText", CS_CARD_TEXT);
  yyjson_mut_obj_add_uint(d, root, "history", CS_HISTORY);
  char *out = yyjson_mut_write(d, 0, NULL);
  yyjson_mut_doc_free(d);
  return out;
}
static void clear(cs_snapshot *stack, unsigned *n) {
  while (*n) free(stack[--*n].json);
}
void cs_history_clear(cs_history *h) {
  clear(h->undo, &h->undone);
  clear(h->redo, &h->redone);
}
static void push(cs_snapshot *stack, unsigned *n, cs_snapshot frame) {
  if (*n == CS_HISTORY) {
    free(stack[0].json);
    memmove(stack, stack + 1, (--*n) * sizeof(*stack));
  }
  stack[(*n)++] = frame;
}

static const char *str(yyjson_val *cmd, const char *key) { return yyjson_get_str(yyjson_obj_get(cmd, key)); }
static bool fields(yyjson_val *cmd, const char *allowed) {
  size_t i, n;
  yyjson_val *k, *v;
  yyjson_obj_foreach(cmd, i, n, k, v) {
    const char *name = yyjson_get_str(k);
    if (same(name, "$edit") && !yyjson_equals_str(v, "0.1")) return false;
    if ((!same(name, "$edit") && !has(allowed, name)) || strlen(name) != yyjson_get_len(k) ||
        yyjson_obj_get(cmd, name) != v)
      return false;
    if (yyjson_is_str(v) && strlen(yyjson_get_str(v)) != yyjson_get_len(v)) return false;
    if (!same(name, "value") && !same(name, "x") && !same(name, "y") && !yyjson_is_str(v)) return false;
  }
  return true;
}
static bool coords(yyjson_val *cmd, int *x, int *y) {
  yyjson_val *a = yyjson_obj_get(cmd, "x"), *b = yyjson_obj_get(cmd, "y");
  if (!yyjson_is_int(a) || !yyjson_is_int(b) || fabs(yyjson_get_num(a)) > 10000 ||
      fabs(yyjson_get_num(b)) > 10000)
    return false;
  *x = (int)yyjson_get_num(a);
  *y = (int)yyjson_get_num(b);
  return true;
}
static int find_part(const cs_board *b, const char *id) {
  for (int i = 0; i < b->count; i++)
    if (same(b->parts[i].id, id)) return i;
  return -1;
}
static int terminal_index(const cs_part *c, const char *key) {
  for (int j = 0; j < cs_pins(c->kind); j++)
    if (same(cs_key(c->kind, j), key)) return j;
  return -1;
}
static void position(yyjson_mut_doc *d, yyjson_mut_val *part, int x, int y) {
  yyjson_mut_obj_put(part, yyjson_mut_str(d, "x"), yyjson_mut_int(d, x));
  yyjson_mut_obj_put(part, yyjson_mut_str(d, "y"), yyjson_mut_int(d, y));
}
static bool rp(const cs_board *b) {
  return b->lesson.target ? !strncmp(b->lesson.target, "rp", 2) : b->vcc == 3.3;
}
static void next_net(const cs_board *b, char *s, unsigned *seq) {
  for (;;) {
    snprintf(s, CS_NAME, "net%u", ++*seq);
    int i = 0;
    while (i < b->nets && !same(b->net[i], s)) i++;
    if (i == b->nets) return;
  }
}
static bool new_part(const cs_board *b, yyjson_mut_doc *d, yyjson_mut_val *obj, cs_kind k, int x, int y,
                     char *error) {
  position(d, obj, x, y);
  yyjson_mut_obj_add_str(d, obj, "kind", cs_kinds[k]);
  unsigned seq = 0;
  for (int j = 0; j < cs_pins(k); j++) {
    char net[CS_NAME];
    if (cs_rgb(k) && !j)
      strcpy(net, "GND");
    else if (!cs_rgb(k) && j == 1)
      strcpy(net, k == PNP || k == PMOS ? "VCC" : "GND");
    else
      next_net(b, net, &seq);
    yyjson_mut_obj_add_strcpy(d, obj, cs_key(k, j), net);
  }
  if (valued(k)) yyjson_mut_obj_add_real(d, obj, "value", initial(k, b->vcc));
  if (cs_pixel(k)) yyjson_mut_obj_add_int(d, obj, "count", 1);
  if (k == SK6812) yyjson_mut_obj_add_str(d, obj, "order", "grbw");
  if (k > ADC_PIN) return true;
  const char *ports = same(b->lesson.target, "attiny85")     ? "B"
                      : same(b->lesson.target, "atmega2560") ? "BCDEFGHJKLA"
                                                             : "BCD";
  int limit = k == ADC_PIN ? 16
              : rp(b)      ? (same(b->lesson.target, "rp2350") ? 48 : 30)
                           : (int)strlen(ports) * 8;
  for (int n = 0; n < limit; n++) {
    char pin[CS_NAME];
    if (k == ADC_PIN)
      pin[0] = 0;
    else if (rp(b))
      snprintf(pin, sizeof pin, "GP%d", n);
    else
      snprintf(pin, sizeof pin, "%c%d", ports[n / 8], n % 8);
    bool used = false;
    for (int i = 0; i < b->count; i++) {
      const cs_part *c = &b->parts[i];
      if (k == ADC_PIN ? (c->kind == ADC_PIN && c->channel == n) : same(c->pin, pin)) {
        used = true;
        break;
      }
    }
    if (!used) {
      if (k == ADC_PIN)
        yyjson_mut_obj_add_int(d, obj, "channel", n);
      else
        yyjson_mut_obj_add_strcpy(d, obj, "pin", pin);
      return true;
    }
  }
  REJECT("No free pin or channel");
}
static void new_device(const cs_board *b, yyjson_mut_doc *d, yyjson_mut_val *obj, cs_bus_kind kind) {
  int port = 0, addr = kind == CS_TMP102 ? 72 : kind == CS_I2C_MEMORY ? 80 : kind == CS_SSD1306 ? 60 : 0;
  if (cs_spi(kind)) {
    for (int j = 0; j < b->device_count; j++)
      if (cs_spi(b->devices[j].kind) && !b->devices[j].port) port = 1;
  }
  yyjson_mut_obj_add_str(d, obj, "kind", cs_devices[kind]);
  yyjson_mut_obj_add_int(d, obj, "port", port);
  if (kind == CS_SD_SPI) yyjson_mut_obj_add_str(d, obj, "cs", rp(b) ? "GP28" : "D4");
  if (kind == CS_TMP102) yyjson_mut_obj_add_int(d, obj, "temperature", 25);
  if (addr) {
    for (;; addr++) {
      bool used = false;
      for (int j = 0; j < b->device_count; j++)
        if (!b->devices[j].port && b->devices[j].address == addr) used = true;
      if (!used) break;
    }
    yyjson_mut_obj_add_int(d, obj, "address", addr);
  }
}

static bool apply_to_copy(const cs_board *b, yyjson_mut_doc *d, yyjson_val *cmd, cs_change *change,
                          char *error) {
  const char *op = str(cmd, "op"), *id = str(cmd, "id"), *scope = str(cmd, "scope"), *key = str(cmd, "key");
  yyjson_mut_val *root = yyjson_mut_doc_get_root(d);
  yyjson_mut_val *parts = yyjson_mut_obj_get(root, "components"),
                 *devices = yyjson_mut_obj_get(root, "devices");
  int x = 0, y = 0;
  if (id && (!*id || strlen(id) >= CS_NAME)) REJECT("Invalid target id");
  if (id) strcpy(change->id, id);
  if (same(op, "add") || same(op, "addDevice")) {
    bool device = change->device = same(op, "addDevice");
    if (!fields(cmd, device ? " op kind id " : " op kind id x y ")) REJECT("Invalid add command");
    const char *kind = str(cmd, "kind");
    int type = device ? lookup(cs_devices, LENGTH(cs_devices), kind) : lookup(cs_kinds, CS_KINDS, kind);
    if (type < 0) REJECT("Unknown part or peripheral");
    if (!id) {
      unsigned n = 0;
      do {
        snprintf(change->id, CS_NAME, "%s%u", kind, ++n);
      } while (yyjson_mut_obj_get(parts, change->id) || yyjson_mut_obj_get(devices, change->id));
    } else if (yyjson_mut_obj_get(parts, id) || yyjson_mut_obj_get(devices, id))
      REJECT("Id is already in use");
    if (device && !devices) devices = yyjson_mut_obj_add_obj(d, root, "devices");
    yyjson_mut_val *obj = yyjson_mut_obj_add_obj(d, device ? devices : parts, change->id);
    if (!obj) REJECT("Could not allocate part");
    if (device) {
      new_device(b, d, obj, type);
      return true;
    }
    if (!coords(cmd, &x, &y)) REJECT("Expected integer coordinates between -10000 and 10000");
    return new_part(b, d, obj, type, x, y, error);
  }
  if (same(op, "move")) {
    if (!fields(cmd, " op id x y ") || !coords(cmd, &x, &y)) REJECT("Invalid move");
    int i = find_part(b, id);
    if (i < 0) REJECT("Unknown component");
    for (int j = 0; j < b->count; j++) {
      if (j == i || b->parts[j].x != x || b->parts[j].y != y) continue;
      position(d, yyjson_mut_obj_get(parts, b->parts[j].id), b->parts[i].x, b->parts[i].y);
      break;
    }
    position(d, yyjson_mut_obj_get(parts, id), x, y);
    change->effect = EDIT_LAYOUT;
    return true;
  }
  if (same(op, "wire")) {
    if (!fields(cmd, " op id port from terminal ")) REJECT("Invalid connection");
    int src = find_part(b, str(cmd, "from")), dest = find_part(b, id);
    if (src < 0 || dest < 0) REJECT("Unknown component");
    int j = terminal_index(&b->parts[src], str(cmd, "terminal"));
    key = str(cmd, "port");
    if (j < 0 || terminal_index(&b->parts[dest], key) < 0) REJECT("Unknown terminal");
    return yyjson_mut_obj_put(yyjson_mut_obj_get(parts, id), yyjson_mut_str(d, key),
                              yyjson_mut_str(d, b->net[cs_net(&b->parts[src], j)]));
  }
  if (!scope) scope = "component";
  bool device = change->device = same(scope, "device");
  bool component = same(scope, "component");
  yyjson_mut_val *collection = device ? devices : parts;
  yyjson_mut_val *obj = NULL;
  if (component || device) {
    if (!id || !(obj = yyjson_mut_obj_get(collection, id))) REJECT("Unknown component or peripheral");
  } else if (id)
    REJECT("Only components and peripherals have ids");
  else if (same(scope, "board"))
    obj = root;
  else if (same(scope, "lesson"))
    obj = yyjson_mut_obj_get(root, "lesson");
  if (!obj) REJECT("Unknown setting scope");
  if (same(op, "remove")) {
    if (!fields(cmd, " op scope id ") || !id) REJECT("Invalid removal");
    yyjson_mut_obj_remove_key(collection, id);
    if (device && !yyjson_mut_obj_size(devices)) yyjson_mut_obj_remove_key(root, "devices");
    change->id[0] = 0;
    return true;
  }
  if (!same(op, "set") || !fields(cmd, " op scope id key value ")) REJECT("Invalid command");
  yyjson_val *v = yyjson_obj_get(cmd, "value");
  if (!v || !(yyjson_is_bool(v) || yyjson_is_num(v) || yyjson_is_str(v))) REJECT("Expected a scalar value");
  const char *allowed = device ? " port xor address temperature cs inserted readOnly text "
                        : component
                            ? " a b control red green blue white value pin channel count timing order anode "
                        : obj == root ? " vcc tickUs traceEdges "
                                      : " ms baud send sendAfterMs ";
  if (!has(allowed, key)) REJECT("Unsupported setting");
  if (component && same(key, "value") && b->parts[find_part(b, id)].kind == SWITCH)
    change->effect = EDIT_TOGGLE;
  if (same(key, "send") && yyjson_equals_str(v, "")) {
    yyjson_mut_obj_remove_key(obj, key);
    yyjson_mut_obj_remove_key(obj, "sendAfterMs");
    return true;
  }
  return yyjson_mut_obj_put(obj, yyjson_mut_str(d, key), yyjson_val_mut_copy(d, v));
}
static bool transaction(cs_board *b, cs_history *h, yyjson_val *cmd, cs_change *change, char *error) {
  const char *op = str(cmd, "op");
  bool redo = same(op, "redo"), restore = redo || same(op, "undo");
  cs_snapshot *src = redo ? h->redo : h->undo;
  unsigned *count = redo ? &h->redone : &h->undone;
  char *after = NULL;
  if (restore) {
    if (!fields(cmd, " op ") || !*count) REJECT("No edit to restore");
    after = src[*count - 1].json;
    change->effect = src[*count - 1].effect;
    if (change->effect == EDIT_TOGGLE) change->effect = EDIT_CIRCUIT;
  } else {
    yyjson_mut_doc *doc = yyjson_doc_mut_copy(b->doc, NULL);
    if (!doc) REJECT("Out of memory");
    if (apply_to_copy(b, doc, cmd, change, error)) after = yyjson_mut_write(doc, 0, NULL);
    yyjson_mut_doc_free(doc);
  }
  if (!after) return false;
  char *before = yyjson_write(b->doc, 0, NULL);
  if (!before || !cs_parse(b, after, strlen(after), error)) {
    if (!restore) free(after);
    free(before);
    return false;
  }
  if (restore)
    (*count)--;
  else
    clear(h->redo, &h->redone);
  free(after);
  cs_snapshot snap = {before, change->effect};
  if (restore && !redo)
    push(h->redo, &h->redone, snap);
  else
    push(h->undo, &h->undone, snap);
  return true;
}
bool cs_apply(cs_board *b, cs_history *h, const char *command, cs_change *result, char *error) {
  *result = (cs_change){.effect = EDIT_CIRCUIT};
  strcpy(error, "Invalid editor command");
  size_t len = command ? strlen(command) : 0;
  if (!len || len > 8192 || !b->doc) return false;
  yyjson_doc *doc = yyjson_read(command, len, 0);
  if (!doc) return false;
  yyjson_val *root = yyjson_doc_get_root(doc);
  bool ok = yyjson_is_obj(root) && transaction(b, h, root, result, error);
  yyjson_doc_free(doc);
  if (ok) *error = 0;
  return ok;
}
