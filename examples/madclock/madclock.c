/* A polarised clock coil receives alternating short pulses.
 * Speed changes the gap, never the pulse width or polarity history. */
#include "../circuits/lab.h"
int main(void) {
  lab_init();
  DDRB = 3;
  uint8_t tick = 0;
  for (;;) {
    uint8_t gap = 3 + (measure(0) >> 6);
    PORTB = (tick & 1) ? 2 : 1;
    _delay_ms(2);
    PORTB = 0;
    say("tick ");
    line(++tick);
    if (tick == 60) tick = 0;
    while (gap--)
      _delay_ms(1);
  }
}
