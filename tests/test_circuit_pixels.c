/* Independent timing probe. A 16 MHz transmitter issues 20-cycle cells. */
#include "worker.h"
#include <assert.h>
#include <string.h>

void test_pixel_timing(void) {
  cs_state s = {0};
  s.board.count = 1;
  s.board.vcc = 5;
  cs_part *c = &s.board.parts[0];
  *c = (cs_part){.id = "D", .kind = SK6812, .lights = 1, .a = 2};
  for (unsigned test = 0; test < 4; test++) {
    FILE *f = fopen("build/circuit/editor-pulse.jsonl", "w+b");
    assert(f);
    unsigned high = test == 0 ? 10 : test == 3 ? 16 : 13;
    c->neopixel = test >= 2;
    uint64_t cycle = 3000 * test + 100;
    for (int i = 0; i < 32; i++, cycle += 20) {
      s.voltage[2] = 5;
      cs_pixels(&s, cycle, 16000000, f, false);
      s.voltage[2] = 0;
      cs_pixels(&s, cycle + (i < 24 ? 5 : high), 16000000, f, false);
    }
    cs_pixels(&s, cycle + 1300, 16000000, f, false);
    rewind(f);
    char line[128];
    if (test == 0 || test == 2) {
      assert(fgets(line, sizeof line, f));
      assert(strstr(line, "\"D\",0,0,0,255]"));
    } else
      assert(fgetc(f) == EOF);
    fclose(f);
  }
  puts("PASS strict and NeoPixel one-bit windows");
}
