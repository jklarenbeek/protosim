/* Decode a simulated seven-segment instrument. A fault can extinguish
 * any one segment. Show the observed shape and the learned prediction. */
#include "../circuits/segments.h"
#include "../circuits/screen.h"

static void character(uint8_t x, uint8_t bits) {
  // a,b,c,d,e,f,g = top, upper right, lower right, base, left pair, middle.
  for (uint8_t p = 1; p < 7; p++) {
    oled_page(p, x);
    for (uint8_t col = 0; col < 30; col++) {
      uint8_t b = 0;
      if (col >= 3 && col < 27) {
        if (p == 1 && (bits & 1)) b |= 15;
        if (p == 6 && (bits & 8)) b |= 240;
        if (bits & 64) b |= p == 3 ? 192 : p == 4 ? 3 : 0;
      }
      if (col < 3 && (bits & (p < 4 ? 32 : 16))) b = 255;
      if (col >= 27 && (bits & (p < 4 ? 2 : 4))) b = 255;
      oled_byte(b);
    }
    oled_end();
  }
}
int main(void) {
  lab_init();
  oled_init();
  DDRB = 15;
  if (!train(NULL)) {
    say("training limit\r\n");
    idle();
  }
  uint8_t broken = measure(0) >> 7;
  uint8_t correct = 0;
  say("sample mask result\r\n");
  for (uint8_t i = 0; i < 10; i++) {
    uint8_t mask = pgm_read_byte(digits + i);
    if (broken) mask &= ~_BV(broken - 1);
    uint8_t value = infer(mask);
    PORTB = value;
    character(16, mask);
    character(82, value < 10 ? pgm_read_byte(digits + value) : 64);
    number(i);
    out(' ');
    number(mask);
    out(' ');
    line(value);
    if (value == i) correct++;
    _delay_ms(12);
  }
  say("correct ");
  line(correct);
  idle();
}
