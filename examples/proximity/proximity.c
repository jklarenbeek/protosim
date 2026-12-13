/* Compare an exposed RC pad against a shielded reference. Take both
 * timestamps in the same charge cycle to reject common-mode drift. */
#include "../circuits/lab.h"
static int crossing(void) {
  PORTB &= ~_BV(PB0);
  _delay_us(700);
  TCNT1 = 0;
  PORTB |= _BV(PB0);
  uint16_t pad = 0, ref = 0;
  while (TCNT1 < 1000 && (!pad || !ref)) {
    uint8_t pins = PIND;
    uint16_t t = TCNT1;
    if (!pad && (pins & _BV(PD2))) pad = t;
    if (!ref && (pins & _BV(PD3))) ref = t;
  }
  return pad && ref ? (int)pad - ref : -1000;
}
int main(void) {
  lab_init();
  DDRB = _BV(PB0) | _BV(PB5);
  TCCR1B = _BV(CS11);
  int filtered = 0;
  bool lit = false;
  for (;;) {
    int delta = crossing();
    if (delta == -1000) {
      PORTB &= ~_BV(PB5);
      say("sensor timeout\r\n");
      idle();
    }
    filtered += (delta - filtered) / 3;
    bool near = filtered > (lit ? 14 : 32);
    if (near != lit) {
      PORTB ^= _BV(PB5);
      lit = near;
      if (lit)
        say("present ");
      else
        say("clear ");
      line(filtered);
    }
  }
}
