#include "desktop.h"
#include <SDL3/SDL_main.h>

static int usage(void) {
  fprintf(stderr, "usage: protosim-circuit FILE.json [FIRMWARE] [--new] [--ms N] [-m CHIP] [-f HZ]\n"
                  "       [--worker PATH] [--terminal | --live] [--snapshot NEW.png [--trace NEW.jsonl] "
                  "[--frame FRACTION]]\n");
  return 1;
}

int main(int argc, char **argv) {
  if (argc < 2 || argv[1][0] == '-') return usage();
  desktop a = {.path = argv[1],
               .speed = 1,
               .frame = -1,
               .zoom = 1,
               .wire = -1,
               .selected = -1,
               .add_kind = -1,
               .cursor = -1};
  bool create = false;
  for (int i = 2; i < argc; i++) {
    if (!strcmp(argv[i], "--new"))
      create = true;
    else if (!strcmp(argv[i], "--terminal") || !strcmp(argv[i], "--live")) {
      a.console = true;
      a.live = !strcmp(argv[i], "--live");
    } else if (!strcmp(argv[i], "--no-flow"))
      a.hide_flow = true;
    else if (argv[i][0] != '-' && !a.firmware)
      a.firmware = argv[i];
    else if (i + 1 == argc)
      return usage();
    else if (!strcmp(argv[i], "--frame")) {
      char *end;
      a.frame = strtod(argv[++i], &end);
      if (*end || end == argv[i] || !isfinite(a.frame) || a.frame < 0 || a.frame > 1) return usage();
    } else if (!strcmp(argv[i], "--ms"))
      a.ms = argv[++i];
    else if (!strcmp(argv[i], "-m"))
      a.chip = argv[++i];
    else if (!strcmp(argv[i], "-f"))
      a.clock = argv[++i];
    else if (!strcmp(argv[i], "--worker"))
      a.worker = argv[++i];
    else if (!strcmp(argv[i], "--snapshot"))
      a.snapshot = argv[++i];
    else if (!strcmp(argv[i], "--trace"))
      a.capture = argv[++i];
    else
      return usage();
  }
  if (a.capture && (!a.snapshot || !a.firmware)) return usage();
  if ((a.live && (a.snapshot || !a.firmware)) || (a.frame >= 0 && (!a.snapshot || !a.firmware)))
    return usage();
  if (create) {
    const char *blank = "{\"$circuit\":\"0.1\",\"vcc\":5,\"components\":{}}";
    FILE *f = fopen(a.path, "wbx");
    if (!f) {
      perror(a.path);
      return 1;
    }
    bool wrote = fputs(blank, f) >= 0;
    if (fclose(f) || !wrote) return 1;
  }
  if (!cs_load(&a.board, a.path, a.status)) {
    fprintf(stderr, "%s\n", a.status);
    return 1;
  }
  if (!SDL_Init(SDL_INIT_VIDEO)) {
    fprintf(stderr, "%s\n", SDL_GetError());
    return 1;
  }
  char worker[4096];
#ifdef _WIN32
  const char *exe = "protosim.exe";
#else
  const char *exe = "protosim";
#endif
  if (!a.worker) {
    const char *base = SDL_GetBasePath();
    if (!base || snprintf(worker, sizeof worker, "%s%s", base, exe) >= (int)sizeof worker) return 1;
    a.worker = worker;
  }
  a.window = SDL_CreateWindow("Protosim circuit simulator", 1250, 820,
                              SDL_WINDOW_RESIZABLE | (a.snapshot ? SDL_WINDOW_HIDDEN : 0));
  if (!a.window) {
    fprintf(stderr, "%s\n", SDL_GetError());
    return 1;
  }
  SDL_SetWindowMinimumSize(a.window, 1024, 760);
  view_init();
  a.selected = a.board.count ? 0 : -1;
  for (int j = 0; j < a.board.count; j++) {
    cs_kind k = a.board.parts[j].kind;
    if (k >= NTC || cs_pixel(k)) {
      a.palette_page = 1;
      a.selected = j;
      break;
    }
  }
  if (a.board.screen) a.palette_page = 1;
  for (int j = 0; j < a.board.device_count; j++)
    if (a.board.devices[j].kind == CS_SD_SPI) {
      a.palette_page = 1;
      if (a.selected < 0 || !a.board.parts[a.selected].lights) {
        a.selected = -1;
        a.device = j + 1;
      }
      break;
    }
  a.probes[0] = a.board.nets > 2 ? 2 : 1;
  a.probes[1] = a.board.nets > 3 ? 3 : 0;
  a.needs_frame = true;
  strcpy(a.status, "Edit mode");
  if (a.firmware) session_start(&a);
  if (a.console && a.live) SDL_StartTextInput(a.window);
  int result = 0;
  uint64_t rendered = 0;
  while (!a.quit) {
    session_poll(&a);
    if (a.snapshot) {
      if (!a.run.process) {
        if (a.frame >= 0) {
          a.cursor = a.frame;
          a.elapsed = a.frame * 8;
        }
        if (a.run.failed || !view_frame(&a, a.snapshot)) {
          fprintf(stderr, "Snapshot failed. %s\n", a.status);
          result = 1;
        }
        break;
      }
      SDL_Delay(1);
      continue;
    }
    uint64_t now = SDL_GetTicks();
    if (!a.run.process || now - rendered >= 16) view_animate(&a, now);
    if (a.needs_frame && (!a.run.process || a.run.paused || now - rendered >= 16)) {
      rendered = now;
      if (!view_frame(&a, NULL)) {
        result = 1;
        break;
      }
      a.needs_frame = false;
    }
    SDL_Event e;
    if (SDL_WaitEventTimeout(&e, a.run.process && !a.run.paused        ? (a.live ? 3 : 1)
                                 : a.replay && !a.freeze && !a.console ? 16
                                                                       : 150)) {
      do {
        view_event(&a, &e);
      } while (SDL_PollEvent(&e));
    }
  }
  session_stop(&a);
  for (int i = 0; i < a.undo_count; i++)
    free(a.undo[i]);
  cs_free(&a.board);
  view_end();
  SDL_DestroyWindow(a.window);
  SDL_Quit();
  return result;
}
