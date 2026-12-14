#ifndef PROTOSIM_EDIT_CORE_H
#define PROTOSIM_EDIT_CORE_H
#include "circuit.h"

#ifndef CS_HISTORY
#define CS_HISTORY 32
#endif
#if CS_HISTORY < 1
#error CS_HISTORY must be positive
#endif

typedef enum { EDIT_LAYOUT, EDIT_TOGGLE, EDIT_CIRCUIT } cs_effect;
typedef struct {
  char *json;
  cs_effect effect;
} cs_snapshot;

typedef struct {
  cs_snapshot undo[CS_HISTORY], redo[CS_HISTORY];
  unsigned undone, redone;
} cs_history;

typedef struct {
  char id[CS_NAME];
  bool device;
  cs_effect effect;
} cs_change;

extern const char *const cs_devices[];
void cs_history_clear(cs_history *history);
char *cs_catalog(void);
bool cs_apply(cs_board *board, cs_history *history, const char *command, cs_change *result, char *error);
#endif
