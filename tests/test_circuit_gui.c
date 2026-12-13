/* Synthetic SDL events exercise the real inspector, layout and worker pipes. */
#include "desktop.h"
#include <assert.h>

static void click(desktop *a, int x, int y) {
  SDL_Event e = {0};
  e.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
  e.button.button = SDL_BUTTON_LEFT;
  e.button.x = x;
  e.button.y = y;
  view_event(a, &e);
  e.type = SDL_EVENT_MOUSE_BUTTON_UP;
  view_event(a, &e);
}

static void pump(desktop *a, bool pause) {
  uint64_t start = SDL_GetTicks();
  while (a->run.process && !(pause && a->run.waiting)) {
    assert(SDL_GetTicks() - start < 15000);
    session_poll(a);
    SDL_Delay(1);
  }
  if (a->run.failed) fprintf(stderr, "%s\n", a->status);
  assert(!a->run.failed);
}

static void test_terminal(void) {
  terminal t;
  term_init(&t);
  const char *test = "\033[2J\033[3;4H\033[1;32mA\xc2\xb0\xe6\xb8\xa9"
                     "\033[0m\033]0;ignored\007Z\033[?25l";
  for (; *test; ++test)
    term_feed(&t, (uint8_t)*test);
  assert(t.grid[2][3].cp == 'A' && t.grid[2][3].fg == 10);
  assert(t.grid[2][4].cp == 0xb0 && t.grid[2][5].cp == 0x6e29);
  assert(t.grid[2][7].cp == 'Z' && t.grid[2][7].fg == 7 && t.hide);
  test = "\033[999;999H!\r\n\xff";
  for (; *test; ++test)
    term_feed(&t, (uint8_t)*test);
  assert(t.grid[22][79].cp == '!' && t.grid[23][0].cp == 0xfffd);
}

int main(void) {
  test_terminal();
  assert(SDL_Init(SDL_INIT_VIDEO));
  desktop a = {.path = "build/circuit/editor-test.json",
               .selected = -1,
               .add_kind = -1,
               .wire = -1,
               .zoom = 1,
               .firmware = "build/circuit/feedback.elf",
               .ms = "16",
               .cursor = -1};
#ifdef _WIN32
  a.worker = "bin\\protosim.exe";
#else
  a.worker = "bin/protosim";
#endif
  assert(cs_load(&a.board, "examples/circuits/switch.circuit.json", a.status));
  a.window = SDL_CreateWindow("Circuit editor tests", 1250, 820, SDL_WINDOW_HIDDEN);
  assert(a.window);
  view_init();
  assert(view_frame(&a, NULL));
  click(&a, 55, 229); /* LED in the palette */
  click(&a, 778, 424);
  assert(a.board.count == 5 && a.selected == 4 && a.board.parts[4].kind == LED);
  click(&a, 339, 340); /* D2 on key */
  click(&a, 843, 424);
  assert(a.board.parts[4].a == a.board.parts[2].a);
  assert(edit_move(&a, 5, 4));
  assert(!edit_set(&a, FIELD_A, "bad net"));
  assert(edit_remove(&a) && a.board.count == 4);
  assert(edit_undo(&a) && a.board.parts[4].x == 5);
  edit_save(&a);
  assert(!a.dirty && cs_load(&a.board, a.path, a.status));
  assert(a.board.count == 5 && a.board.parts[4].a == a.board.parts[2].a);
  click(&a, 940, 27);
  click(&a, 1022, 27);
  pump(&a, true);
  assert(a.run.count == 128 && a.run.waiting && a.run.paused);
  assert(at(&a.run, 0)->v[2] == 5);
  click(&a, 526, 340); /* SW1 */
  assert(a.selected == 0);
  click(&a, 1090, 250);
  assert(a.board.parts[0].value == 1);
  click(&a, 1022, 27);
  pump(&a, false);
  assert(at(&a.run, 128)->v[2] == 0);
  click(&a, 80, 560);
  assert(a.logic && view_frame(&a, NULL));
  assert(a.replay);
  double cursor = a.cursor;
  view_animate(&a, a.frame_time + 50);
  assert(a.cursor > cursor);
  click(&a, 1022, 27);
  cursor = a.cursor;
  view_animate(&a, a.frame_time + 50);
  assert(a.freeze && a.cursor == cursor);
  assert(!a.electrons);
  click(&a, 1100, 492);
  assert(a.electrons);
  session_stop(&a);
  /* The editor owns the layout and component fields. Edits must not erase
     a host's annotations or controller devices outside the palette. */
  const char *json = "{\"$circuit\":\"0.1\",\"vcc\":5,\"components\":{},"
                     "\"devices\":{\"peer\":{\"kind\":\"spi-loopback\",\"port\":0,\"xor\":15}},"
                     "\"extensions\":{\"host\":{\"revision\":17}}}";
  assert(cs_parse(&a.board, json, strlen(json), a.status));
  a.selected = -1;
  assert(edit_new(&a, CAPACITOR, 2, 4));
  assert(edit_set(&a, FIELD_VALUE, "220e-9"));
  edit_save(&a);
  assert(!a.dirty && cs_load(&a.board, a.path, a.status));
  assert(a.board.count == 1 && a.board.parts[0].value == 220e-9);
  assert(a.board.device_count == 1 && a.board.devices[0].mask == 15);
  yyjson_val *meta = yyjson_obj_get(yyjson_doc_get_root(a.board.doc), "extensions");
  assert(yyjson_get_uint(yyjson_obj_get(yyjson_obj_get(meta, "host"), "revision")) == 17);
  /* Type through SDL, wait for the real AVR to reply on its simulated
     UART, then disconnect an unbounded worker at a batch boundary. */
  a.firmware = "examples/uart_echo/uart_echo.elf";
  click(&a, 800, 26);
  assert(a.console);
  click(&a, 1150, 93);
  assert(a.live && a.run.process);
  SDL_Event e = {0};
  e.type = SDL_EVENT_TEXT_INPUT;
  e.text.text = "!Hi";
  view_event(&a, &e);
  uint64_t deadline = SDL_GetTicks() + 12000;
  while (a.run.tty.bytes < 9 && a.run.process && SDL_GetTicks() < deadline) {
    session_poll(&a);
    SDL_Delay(1);
  }
  assert(a.run.tty.grid[0][0].cp == 'R' && a.run.tty.grid[1][0].cp == 'H' && a.run.tty.grid[1][1].cp == 'i');
  assert(view_frame(&a, NULL));
  click(&a, 1150, 93);
  assert(!a.run.process && !a.live);
  printf("PASS UTF-8 terminal, live AVR keys, animated replay and pause\n");
  cs_free(&a.board);
  for (int i = 0; i < a.undo_count; i++)
    free(a.undo[i]);
  view_end();
  printf("PASS %s editor, undo, wiring, save, pause, live switch and logic analyser\n",
         SDL_GetCurrentVideoDriver());
  SDL_DestroyWindow(a.window);
  SDL_Quit();
  return 0;
}
