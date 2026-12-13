/* Time-scaled swept-frequency sensing. Measure the AC voltage across
 * the shunt, ignoring the first millisecond of each new frequency. */
#include "../circuits/lab.h"

static uint16_t response(uint16_t hz) {
  uint16_t half = 8000000UL / hz, next = half;
  uint16_t low = 1023, high = 0;
  TCNT1 = 0;
  while (TCNT1 < 56000) {
    uint16_t now = TCNT1;
    if (now >= next) {
      PINB = _BV(PB1);
      next += half;
    }
    if (!(ADCSRA & _BV(ADSC))) {
      uint16_t sample = ADC;
      ADCSRA |= _BV(ADSC);
      if (now >= 16000) {
        if (sample < low) low = sample;
        if (sample > high) high = sample;
      }
    }
  }
  PORTB &= ~_BV(PB1);
  return high - low;
}
int main(void) {
  lab_init();
  TCCR1B = _BV(CS10);
  DDRB = _BV(PB1) | _BV(PB5);
  ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS0);
  measure(0);
  uint16_t peaks[15], best = 0;
  for (uint8_t i = 0; i < 15; ++i) {
    peaks[i] = response(1100 + i * 150);
    if (peaks[i] > peaks[best]) best = i;
  }
  if (best < 6) PORTB |= _BV(PB5);
  say("Hz   span\r\n");
  for (uint8_t i = 0; i < 15; ++i) {
    number(1100 + 150 * i);
    out(' ');
    line(peaks[i]);
  }
  say("peak Hz ");
  line(1100 + best * 150);
  idle();
}
