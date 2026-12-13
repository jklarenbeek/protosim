/* Temperature controls the on-time of a coil through PB1.
 * Each cycle includes a 104 us ADC conversion and 32 duty slots. */
#include <avr/io.h>
#include <util/delay.h>

int main(void) {
  DDRB |= _BV(PB1);
  ADMUX = _BV(REFS0);
  ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
  for (;;) {
    ADCSRA |= _BV(ADSC);
    while (ADCSRA & _BV(ADSC)) {}
    uint8_t duty = ADC >> 5;
    for (uint8_t slot = 0; slot < 32; ++slot) {
      if (slot < duty) PORTB |= _BV(PB1);
      else PORTB &= ~_BV(PB1);
      _delay_us(30);
    }
  }
}
