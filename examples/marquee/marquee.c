/* ATmega328P, 16 MHz. SD shield on SPI with D4 chip select.
 * A 144 LED/m SK6812 RGBW strip reads GRBW words from PB0 (D8). */
#include <avr/io.h>
#include <util/delay.h>
#include <stdbool.h>

static void select_card(bool on) {
  if (on)
    PORTD &= ~_BV(PD4);
  else
    PORTD |= _BV(PD4);
}
static uint8_t transfer(uint8_t byte) {
  SPDR = byte;
  while (!(SPSR & _BV(SPIF))) {
  }
  return SPDR;
}
static void fast_spi(void) { SPCR = _BV(SPE) | _BV(MSTR); }
static void put_serial(char c) {
  while (!(UCSR0A & _BV(UDRE0))) {
  }
  UDR0 = c;
}
#include "../circuits/card.h"

int main(void) {
  UBRR0 = 8;
  UCSR0B = _BV(TXEN0);
  select_card(false);
  DDRD |= _BV(PD4);
  DDRB |= _BV(PB0) | _BV(PB2) | _BV(PB3) | _BV(PB5);
  SPCR = _BV(SPE) | _BV(MSTR) | _BV(SPR1);
  if (!load_card()) message("SD unavailable\r\n");
  for (;;) {
  }
}
