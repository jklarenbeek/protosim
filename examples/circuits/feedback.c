/* ATmega328P at 16 MHz, ADC0 referenced to AVcc. */
#include <avr/io.h>

int main(void) {
  DDRB |= _BV(PB1);
  ADMUX = _BV(REFS0);
  ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
  for (;;) {
    ADCSRA |= _BV(ADSC);
    while (ADCSRA & _BV(ADSC)) {}
    uint16_t sample = ADC;
    if (sample < 341) PORTB |= _BV(PB1);
    if (sample > 682) PORTB &= ~_BV(PB1);
  }
}
