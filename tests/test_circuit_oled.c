/* Replay display commands not exercised by the weather station.
 * Capture the same delta packets a headless client receives. */
#include "bus.h"
#include <assert.h>
#include <string.h>

static void send(const uint8_t *data, size_t n) {
  cs_oled_start();
  while (n--)
    cs_oled_write(*data++);
}
#define SEND(...) send((uint8_t[]){__VA_ARGS__}, sizeof(uint8_t[]){__VA_ARGS__})

static uint8_t frame[CS_OLED_BYTES];
static void update(void) {
  FILE *fp = fopen("build/circuit/editor-oled.jsonl", "w+b");
  assert(fp);
  cs_oled_trace(fp, false, 10, "panel");
  rewind(fp);
  char line[2200], payload[CS_OLED_BYTES * 2 + 1];
  if (fgets(line, sizeof line, fp)) {
    unsigned index;
    assert(sscanf(line, "{\"$oled\":[10,\"panel\",%u,\"%2048[0-9a-f]", &index, payload) == 2);
    size_t n = strlen(payload);
    assert(n % 2 == 0 && index + n / 2 <= CS_OLED_BYTES);
    for (size_t j = 0; j < n; j += 2) {
      unsigned value;
      assert(sscanf(payload + j, "%2x", &value) == 1);
      frame[index++] = value;
    }
  }
  fclose(fp);
}
void test_oled(void) {
  // Address the last column on page 2 and wrap to the start of the same page.
  SEND(0, 0xb2, 0x17, 0x0f);
  SEND(0x40, 1, 2);
  update();
  assert(!frame[383]);
  SEND(0, 0xaf);
  update();
  assert(frame[383] == 1 && frame[256] == 2);
  SEND(0, 0xa1, 0xc8);
  update();
  assert(frame[640] == 128 && frame[767] == 64);
  // Co=1 switches from command to command between control bytes.
  SEND(0x80, 0xa0, 0x80, 0xc0, 0, 0x20, 1, 0x21, 3, 4, 0x22, 1, 2);
  SEND(0x40, 4, 8, 16, 32);
  update();
  assert(frame[131] == 4 && frame[259] == 8 && frame[132] == 16 && frame[260] == 32);
  SEND(0, 0xa7);
  update();
  assert(frame[131] == 251 && frame[0] == 255);
  SEND(0, 0xa6, 0xa5);
  update();
  assert(frame[131] == 255);
  SEND(0, 0xae);
  update();
  for (size_t i = 0; i < sizeof frame; i++)
    assert(!frame[i]);
  puts("PASS OLED addressing, remap, inversion, override and blanking");
}
