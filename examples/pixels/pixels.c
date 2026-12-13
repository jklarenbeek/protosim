/* ATmega328P at 16 MHz. PB0 drives two GRB pixels, PB1 one RGBW pixel.
 * The three writes in each bit cell begin at cycles 0, 6 and 11. Both
 * pulse widths fit the two receivers. No interrupts during a frame. */
#include <avr/io.h>
#include <util/delay.h>

#define BIT(pin, bit) do { \
  PORTB = _BV(pin); \
  __builtin_avr_delay_cycles(5); \
  PORTB = (bit) ? _BV(pin) : 0; \
  __builtin_avr_delay_cycles(4); \
  PORTB = 0; \
  __builtin_avr_delay_cycles(8); \
} while (0)
#define BYTE(pin, n) do { \
  BIT(pin, (n)&128); BIT(pin, (n)&64); BIT(pin, (n)&32); BIT(pin, (n)&16); \
  BIT(pin, (n)&8); BIT(pin, (n)&4); BIT(pin, (n)&2); BIT(pin, (n)&1); \
} while (0)

int main(void) {
  DDRB = _BV(PB0) | _BV(PB1);
  for (;;) {
    BYTE(PB0, 24); BYTE(PB0, 255); BYTE(PB0, 0);
    BYTE(PB0, 200); BYTE(PB0, 0); BYTE(PB0, 120);
    _delay_us(100);
    BYTE(PB1, 0); BYTE(PB1, 0); BYTE(PB1, 0); BYTE(PB1, 255);
    _delay_us(700);
    BYTE(PB0, 0); BYTE(PB0, 70); BYTE(PB0, 255);
    BYTE(PB0, 184); BYTE(PB0, 255); BYTE(PB0, 0);
    _delay_us(100);
    BYTE(PB1, 230); BYTE(PB1, 0); BYTE(PB1, 112); BYTE(PB1, 24);
    _delay_us(700);
  }
}
