/* Desktop selection and session effects around the portable transaction. */
#include "desktop.h"

static yyjson_mut_doc *operation(const char *op) {
  yyjson_mut_doc *d = yyjson_mut_doc_new(NULL);
  if (!d) return NULL;
  yyjson_mut_val *root = yyjson_mut_obj(d);
  yyjson_mut_doc_set_root(d, root);
  yyjson_mut_obj_add_str(d, root, "op", op);
  return d;
}
static bool submit(desktop *a, yyjson_mut_doc *d) {
  if (!d) return false;
  char *cmd = yyjson_mut_write(d, 0, NULL);
  yyjson_mut_doc_free(d);
  cs_change result;
  bool ok = cmd && session_edit(a, cmd, &result);
  free(cmd);
  if (!ok) return false;
  a->dirty = true;
  a->confirm = false;
  a->needs_frame = true;
  bool reset = result.effect == EDIT_CIRCUIT || (result.effect == EDIT_TOGGLE && !a->run.process);
  bool rerun = reset && (a->run.count || a->run.process);
  if (reset) {
    session_stop(a);
    a->wire = -1;
    a->cursor = -1;
    for (int i = 0; i < 2; i++)
      if (a->probes[i] >= a->board.nets) a->probes[i] = i;
  }
  strcpy(a->status, "Edited");
  if (rerun) session_start(a);
  return true;
}
static void target_object(desktop *a, yyjson_mut_doc *d, bool supply) {
  yyjson_mut_val *obj = yyjson_mut_doc_get_root(d);
  if (supply)
    yyjson_mut_obj_add_str(d, obj, "scope", "board");
  else if (a->device) {
    yyjson_mut_obj_add_str(d, obj, "scope", "device");
    yyjson_mut_obj_add_str(d, obj, "id", a->board.devices[a->device - 1].id);
  } else
    yyjson_mut_obj_add_str(d, obj, "id", a->board.parts[a->selected].id);
}
bool edit_set(desktop *a, field target, const char *text) {
  bool supply = target == FIELD_VCC || target == FIELD_TICK || target == FIELD_EDGES;
  if (!supply && a->selected < 0 && !a->device) return false;
  cs_part *c = supply || a->selected < 0 ? NULL : &a->board.parts[a->selected];
  yyjson_mut_doc *d = operation("set");
  if (!d) return false;
  target_object(a, d, supply);
  yyjson_mut_val *obj = yyjson_mut_doc_get_root(d);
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

  yyjson_mut_obj_add_str(d, obj, "key", key);
  yyjson_mut_obj_add_val(d, obj, "value", value);
  return submit(a, d);
}
static bool place(desktop *a, int kind, int x, int y) {
  yyjson_mut_doc *d = operation(kind < 0 ? "move" : "add");
  if (!d) return false;
  yyjson_mut_val *obj = yyjson_mut_doc_get_root(d);
  if (kind < 0)
    target_object(a, d, false);
  else
    yyjson_mut_obj_add_str(d, obj, "kind", cs_kinds[kind]);
  yyjson_mut_obj_add_int(d, obj, "x", x);
  yyjson_mut_obj_add_int(d, obj, "y", y);
  return submit(a, d);
}
bool edit_move(desktop *a, int x, int y) { return a->selected >= 0 && place(a, -1, x, y); }
bool edit_new(desktop *a, cs_kind kind, int x, int y) {
  if (!place(a, kind, x, y)) return false;
  a->device = 0;
  a->selected = a->board.count - 1;
  if (a->selected < 2) a->probes[a->selected] = a->board.parts[a->selected].a;
  return true;
}
bool edit_device(desktop *a, cs_bus_kind kind) {
  yyjson_mut_doc *d = operation("addDevice");
  if (!d) return false;
  yyjson_mut_obj_add_str(d, yyjson_mut_doc_get_root(d), "kind", cs_devices[kind]);
  if (!submit(a, d)) return false;
  a->selected = -1;
  a->device = a->board.device_count;
  return true;
}
static bool deselect(desktop *a, yyjson_mut_doc *d) {
  if (!submit(a, d)) return false;
  a->selected = -1;
  a->device = 0;
  return true;
}
bool edit_remove(desktop *a) {
  if (a->selected < 0 && !a->device) return false;
  yyjson_mut_doc *d = operation("remove");
  if (!d) return false;
  target_object(a, d, false);
  return deselect(a, d);
}
bool edit_undo(desktop *a) { return deselect(a, operation("undo")); }
bool edit_redo(desktop *a) { return deselect(a, operation("redo")); }
