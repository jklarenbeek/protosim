/* Native oracle for browser command parity. One in-memory editor per file.
 * Each line yields an outcome and the entire current serialized document,
 * including on rejection so a partial mutation cannot pass silently. */
#include "edit_core.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
  cs_board board = {0};
  cs_history history = {0};
  char error[CS_ERROR], command[8194];
  if (argc != 2 || !cs_load(&board, argv[1], error)) return 1;
  while (fgets(command, sizeof command, stdin)) {
    size_t end = strcspn(command, "\r\n");
    if (end > 8192) return 1;
    command[end] = 0;
    cs_change change;
    bool ok = cs_apply(&board, &history, command, &change, error);
    char *doc = yyjson_write(board.doc, 0, NULL);
    if (!doc) return 1;
    printf("%d %d %d %d %s\n", ok, !!history.undone, !!history.redone, ok ? (int)change.effect : -1, doc);
    free(doc);
  }
  cs_history_clear(&history);
  cs_free(&board);
  return ferror(stdin) ? 1 : 0;
}
