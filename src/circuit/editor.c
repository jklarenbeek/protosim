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
  bool supply = target == FIELD_VCC || target == FIELD_TICK;
  if (!supply && a->selected < 0) return false;
  cs_part *c = supply ? NULL : &a->board.parts[a->selected];
  yyjson_mut_doc *d = yyjson_doc_mut_copy(a->board.doc, NULL);
  if (!d) return false;
  yyjson_mut_val *obj = supply ? yyjson_mut_doc_get_root(d) : selected(a, d);
  bool channel = target == FIELD_PIN && c->kind == ADC_PIN;
  const char *key = target == FIELD_A      ? "a"
                    : target == FIELD_B    ? "b"
                    : target == FIELD_VCC  ? "vcc"
                    : target == FIELD_TICK ? "tickUs"
                    : channel              ? "channel"
                    : target == FIELD_PIN  ? "pin"
                                           : "value";
  yyjson_mut_val *value;
  if (supply || target == FIELD_VALUE || channel) {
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
  if (pair(kind)) yyjson_mut_obj_add_str(d, obj, "b", "GND");
  if (valued(kind)) {
    double v = kind == LAMP           ? 470
               : kind == CLOCK_SOURCE ? 5
               : kind == RESISTOR     ? 1000
               : kind == CAPACITOR    ? 1e-7
               : kind == INDUCTOR     ? 1e-3
               : kind == SOURCE       ? a->board.vcc
                                      : 0;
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
  a->selected = a->board.count - 1;
  if (a->selected < 2 && a->selected >= 0) a->probes[a->selected] = a->board.parts[a->selected].a;
  return true;
}

bool edit_remove(desktop *a) {
  if (a->selected < 0) return false;
  yyjson_mut_doc *d = yyjson_doc_mut_copy(a->board.doc, NULL);
  if (!d) return false;
  yyjson_mut_obj_remove_key(parts(d), a->board.parts[a->selected].id);
  if (!commit(a, d, CIRCUIT)) return false;
  a->selected = -1;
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
