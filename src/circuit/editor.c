/* Edits are transactions against the same JSON compiler as the worker.
 * Retain the original for undo only after the replacement has validated. */
#include "desktop.h"

enum change { LAYOUT, TOGGLE, CIRCUIT };

static void reset_view(desktop *a) {
  session_stop(a);
  a->wire = -1;
  a->cursor = -1;
  for (int i = 0; i < 2; i++)
    if (a->probes[i] >= a->board.nets) a->probes[i] = i;
}

static bool commit(desktop *a, yyjson_mut_doc *doc, enum change type) {
  size_t len;
  char *data = yyjson_mut_write(doc, 0, &len);
  yyjson_mut_doc_free(doc);
  char *before = yyjson_write(a->board.doc, 0, NULL);
  bool ok = data && before && cs_parse(&a->board, data, len, a->status);
  free(data);
  if (!ok) {
    free(before);
    return false;
  }
  if (a->undo_count == CS_UNDO) {
    free(a->undo[0]);
    memmove(a->undo, a->undo + 1, (--a->undo_count) * sizeof(char *));
  }
  a->undo[a->undo_count++] = before;
  a->dirty = true;
  a->confirm = false;
  bool rerun = (type == CIRCUIT || (type == TOGGLE && !a->run.process)) && a->run.count;
  if (type == CIRCUIT || (type == TOGGLE && !a->run.process)) reset_view(a);
  strcpy(a->status, "Edited");
  if (rerun) session_start(a);
  return true;
}

static yyjson_mut_val *parts(yyjson_mut_doc *d) {
  return yyjson_mut_obj_get(yyjson_mut_doc_get_root(d), "components");
}

static yyjson_mut_val *selected(desktop *a, yyjson_mut_doc *d) {
  return yyjson_mut_obj_get(parts(d), a->board.parts[a->selected].id);
}

static bool put(yyjson_mut_doc *d, yyjson_mut_val *obj, const char *key, yyjson_mut_val *v) {
  return v && yyjson_mut_obj_put(obj, yyjson_mut_str(d, key), v);
}

bool edit_set(desktop *a, field target, const char *text) {
  bool supply = target == FIELD_VCC || target == FIELD_TICK || target == FIELD_EDGES;
  if (!supply && a->selected < 0 && !a->device) return false;
  cs_part *c = supply || a->selected < 0 ? NULL : &a->board.parts[a->selected];
  yyjson_mut_doc *d = yyjson_doc_mut_copy(a->board.doc, NULL);
  if (!d) return false;
  yyjson_mut_val *root = yyjson_mut_doc_get_root(d);
  yyjson_mut_val *obj = supply      ? root
                        : a->device ? yyjson_mut_obj_get(yyjson_mut_obj_get(root, "devices"),
                                                         a->board.devices[a->device - 1].id)
                                    : selected(a, d);
  bool channel = target == FIELD_PIN && c && c->kind == ADC_PIN;
  const char *key = target >= FIELD_A && target <= FIELD_E ? cs_key(c->kind, target - FIELD_A)
                    : target == FIELD_EDGES                ? "traceEdges"
                    : target == FIELD_TIMING               ? "timing"
                    : target == FIELD_COUNT                ? "count"
                    : target == FIELD_CS                   ? "cs"
                    : target == FIELD_INSERTED             ? "inserted"
                    : target == FIELD_LOCK                 ? "readOnly"
                    : target == FIELD_TEXT                 ? "text"
                    : target == FIELD_ANODE                ? "anode"
                    : target == FIELD_ORDER                ? "order"
                    : target == FIELD_PORT                 ? "port"
                    : target == FIELD_ADDRESS              ? "address"
                    : target == FIELD_TEMP                 ? "temperature"
                    : target == FIELD_VCC                  ? "vcc"
                    : target == FIELD_TICK                 ? "tickUs"
                    : channel                              ? "channel"
                    : target == FIELD_PIN                  ? "pin"
                                                           : "value";
  yyjson_mut_val *value;
  if (target == FIELD_ANODE)
    value = yyjson_mut_bool(d, !c->anode);
  else if (target == FIELD_EDGES)
    value = yyjson_mut_bool(d, !a->board.trace_edges);
  else if (target == FIELD_INSERTED || target == FIELD_LOCK) {
    cs_device *dev = &a->board.devices[a->device - 1];
    value = yyjson_mut_bool(d, !(target == FIELD_INSERTED ? dev->inserted : dev->read_only));
  } else if (supply || target == FIELD_COUNT || target == FIELD_VALUE || channel ||
             (target >= FIELD_PORT && target <= FIELD_TEMP)) {
    char *end;
    double v = strtod(text, &end);
    if (end == text || *end || !isfinite(v)) {
      yyjson_mut_doc_free(d);
      strcpy(a->status, "Expected a number in SI units");
      return false;
    }
    value = yyjson_mut_real(d, v);
  } else
    value = yyjson_mut_strcpy(d, text);
  if (!put(d, obj, key, value)) {
    yyjson_mut_doc_free(d);
    return false;
  }
  return commit(a, d, target == FIELD_VALUE && c->kind == SWITCH ? TOGGLE : CIRCUIT);
}

bool edit_move(desktop *a, int x, int y) {
  if (a->selected < 0) return false;
  yyjson_mut_doc *d = yyjson_doc_mut_copy(a->board.doc, NULL);
  if (!d) return false;
  yyjson_mut_val *obj = selected(a, d);
  if (!put(d, obj, "x", yyjson_mut_int(d, x)) || !put(d, obj, "y", yyjson_mut_int(d, y))) {
    yyjson_mut_doc_free(d);
    return false;
  }
  return commit(a, d, LAYOUT);
}

bool edit_new(desktop *a, cs_kind kind, int x, int y) {
  yyjson_mut_doc *d = yyjson_doc_mut_copy(a->board.doc, NULL);
  if (!d) return false;
  yyjson_mut_val *all = parts(d);
  char id[CS_NAME], pin[CS_NAME];
  int serial = 0;
  do {
    snprintf(id, sizeof id, "%s%d", cs_kinds[kind], ++serial);
  } while (yyjson_mut_obj_get(all, id));
  yyjson_mut_val *obj = yyjson_mut_obj_add_obj(d, all, id);
  yyjson_mut_obj_add_str(d, obj, "kind", cs_kinds[kind]);
  yyjson_mut_obj_add_int(d, obj, "x", x);
  yyjson_mut_obj_add_int(d, obj, "y", y);
  yyjson_mut_obj_add_str(d, obj, "a", id);
  if (cs_rgb(kind) || cs_three(kind)) {
    for (int j = 1; j < cs_pins(kind); j++) {
      char net[CS_NAME];
      snprintf(net, sizeof net, "%.20s_%d", id, j);
      yyjson_mut_obj_add_strcpy(d, obj, cs_key(kind, j),
                                cs_three(kind) && j == 1 ? (kind == PNP || kind == PMOS ? "VCC" : "GND")
                                                         : net);
    }
    if (cs_rgb(kind)) put(d, obj, "a", yyjson_mut_str(d, "GND"));
  } else if (pair(kind))
    yyjson_mut_obj_add_str(d, obj, "b", "GND");
  if (valued(kind)) {
    double v = kind == LAMP           ? 470
               : kind == CLOCK_SOURCE ? 5
               : kind == RESISTOR     ? 1000
               : kind == CAPACITOR    ? 1e-7
               : kind == INDUCTOR     ? 1e-3
               : kind == SOURCE       ? a->board.vcc
                                      : cs_default(kind);
    yyjson_mut_obj_add_real(d, obj, "value", v);
  }
  if (kind <= ADC_PIN) {
    bool rp = a->board.vcc == 3.3;
    int k = 0;
    for (; k < CS_PARTS; k++) {
      if (rp)
        snprintf(pin, sizeof pin, "GP%d", k);
      else
        snprintf(pin, sizeof pin, "%c%d", 'B' + k / 8, k % 8);
      int i = 0;
      for (; i < a->board.count; i++) {
        cs_part *other = a->board.parts + i;
        if (kind == ADC_PIN ? (other->kind == ADC_PIN && other->channel == k) : !strcmp(other->pin, pin))
          break;
      }
      if (i == a->board.count) break;
    }
    if (kind == ADC_PIN)
      yyjson_mut_obj_add_int(d, obj, "channel", k);
    else
      yyjson_mut_obj_add_str(d, obj, "pin", pin);
  }
  if (!commit(a, d, CIRCUIT)) return false;
  a->device = 0;
  a->selected = a->board.count - 1;
  if (a->selected < 2 && a->selected >= 0) a->probes[a->selected] = a->board.parts[a->selected].a;
  return true;
}

bool edit_device(desktop *a, cs_bus_kind kind) {
  yyjson_mut_doc *d = yyjson_doc_mut_copy(a->board.doc, NULL);
  if (!d) return false;
  yyjson_mut_val *root = yyjson_mut_doc_get_root(d);
  yyjson_mut_val *devices = yyjson_mut_obj_get(root, "devices");
  if (!devices) devices = yyjson_mut_obj_add_obj(d, root, "devices");
  bool sensor = kind == CS_TMP102, card = kind == CS_SD_SPI;
  char id[CS_NAME];
  int suffix = 0;
  do {
    snprintf(id, sizeof id, "%s%d", card ? "Card" : sensor ? "Temp" : "OLED", ++suffix);
  } while (yyjson_mut_obj_get(devices, id));
  yyjson_mut_val *obj = yyjson_mut_obj_add_obj(d, devices, id);
  if (card) {
    unsigned port = 0;
    for (int j = 0; j < a->board.device_count; j++)
      if (cs_spi(a->board.devices[j].kind) && !a->board.devices[j].port) port = 1;
    yyjson_mut_obj_add_str(d, obj, "kind", "sd-spi");
    yyjson_mut_obj_add_int(d, obj, "port", port);
    yyjson_mut_obj_add_str(d, obj, "cs", a->board.vcc == 3.3 ? "GP28" : "D4");
  } else {
    int addr = sensor ? 72 : 60;
    for (; addr < (sensor ? 75 : 61); ++addr) {
      bool used = false;
      for (int i = 0; i < a->board.device_count; i++) {
        cs_device *dev = &a->board.devices[i];
        if (!dev->port && dev->address == addr) used = true;
      }
      if (!used) break;
    }
    yyjson_mut_obj_add_str(d, obj, "kind", sensor ? "tmp102" : "ssd1306");
    yyjson_mut_obj_add_int(d, obj, "port", 0);
    yyjson_mut_obj_add_int(d, obj, "address", addr);
    if (sensor) yyjson_mut_obj_add_int(d, obj, "temperature", 25);
  }
  if (!commit(a, d, CIRCUIT)) return false;
  a->selected = -1;
  a->device = a->board.device_count;
  return true;
}
bool edit_remove(desktop *a) {
  if (a->selected < 0 && !a->device) return false;
  yyjson_mut_doc *d = yyjson_doc_mut_copy(a->board.doc, NULL);
  if (!d) return false;
  if (a->device)
    yyjson_mut_obj_remove_key(yyjson_mut_obj_get(yyjson_mut_doc_get_root(d), "devices"),
                              a->board.devices[a->device - 1].id);
  else
    yyjson_mut_obj_remove_key(parts(d), a->board.parts[a->selected].id);
  if (!commit(a, d, CIRCUIT)) return false;
  a->selected = -1;
  a->device = 0;
  return true;
}

bool edit_undo(desktop *a) {
  if (!a->undo_count) return false;
  char *before = a->undo[a->undo_count - 1];
  if (!cs_parse(&a->board, before, strlen(before), a->status)) return false;
  free(before);
  a->undo_count--;
  reset_view(a);
  a->selected = -1;
  a->device = 0;
  a->dirty = true;
  strcpy(a->status, "Undone");
  return true;
}

void edit_save(desktop *a) {
  if (cs_save(&a->board, a->path, a->status)) {
    a->dirty = a->confirm = false;
    strcpy(a->status, "Saved");
  }
}
