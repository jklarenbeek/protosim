/* Tiny lab console and ADC for an ATmega328P at 16 MHz.
 * Each example is a standalone firmware image. No heap or interrupts. */
#ifndef LAB_H
#define LAB_H
#include <avr/io.h>
#include <avr/pgmspace.h>
#include <util/delay.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

static inline void lab_init(void) {
  UBRR0 = 8;
  UCSR0B = _BV(TXEN0) | _BV(RXEN0);
  ADCSRA = _BV(ADEN) | _BV(ADPS2) | _BV(ADPS1) | _BV(ADPS0);
}
static inline uint16_t measure(uint8_t channel) {
  ADMUX = _BV(REFS0) | channel;
  ADCSRA |= _BV(ADSC);
  while (ADCSRA & _BV(ADSC)) {
  }
  return ADC;
}
static inline void out(char c) {
  while (!(UCSR0A & _BV(UDRE0))) {
  }
  UDR0 = c;
}
static inline void ram(const char *s) {
  while (*s)
    out(*s++);
}
static inline void flash(PGM_P s) {
  char c;
  while ((c = pgm_read_byte(s++)))
    out(c);
}
#define say(s) flash(PSTR(s))
static inline void number(int n) {
  char s[7];
  ram(itoa(n, s, 10));
}
static inline void line(int n) {
  number(n);
  say("\r\n");
}
static inline void idle(void) {
  for (;;) {
  }
}
#endif
