/* Watch the worst output error shrink. Each interval is one shuffled
 * pass through all ten digits and a fresh evaluation of all predictions. */
#include "../circuits/segments.h"
#include "../circuits/screen.h"

static void report(uint8_t epoch, uint8_t worst) {
  number(epoch);
  out(' ');
  line(worst);
  PORTB = (worst >> 2) & 0x3e;
  for (uint8_t p = 0; p < 8; p++) {
    oled_page(p, (epoch - 1) * 2);
    int h = worst / 2 - (7 - p) * 8;
    uint8_t bar = h >= 8 ? 255 : h > 0 ? (uint8_t)(255u << (8 - h)) : 0;
    oled_byte(bar);
    oled_end();
  }
}
int main(void) {
  lab_init();
  oled_init();
  DDRB = 63;
  say("epoch / max error\r\n");
  if (!train(report)) {
    say("training limit\r\n");
    idle();
  }
  for (uint8_t i = 0; i < 10; i++)
    if (infer(pgm_read_byte(digits + i)) != i) {
      say("mismatch\r\n");
      idle();
    }
  say("learned 10/10\r\n");
  PORTB = 1;
  idle();
}
