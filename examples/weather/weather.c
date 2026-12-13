/* ATmega328P. Use the hardware TWI controller on PC4/PC5. */
#include <avr/io.h>
#include "station.h"
static void step(uint8_t flags) {
  TWCR = _BV(TWINT) | _BV(TWEN) | flags;
  while (!(TWCR & _BV(TWINT))) {
  }
}
static void start(uint8_t byte) {
  step(_BV(TWSTA));
  TWDR = byte;
  step(0);
}
static void stop(void) {
  TWCR = _BV(TWINT) | _BV(TWEN) | _BV(TWSTO);
  while (TWCR & _BV(TWSTO)) {
  }
}
static void write_bus(uint8_t addr, const uint8_t *bytes, uint8_t count) {
  start(addr << 1);
  while (count--) {
    TWDR = *bytes++;
    step(0);
  }
  stop();
}
static uint16_t read_temp(void) {
  start(0x90);
  TWDR = 0;
  step(0);
  start(0x91);
  step(_BV(TWEA));
  uint16_t high = TWDR;
  step(0);
  uint8_t low = TWDR;
  stop();
  return (high << 8) | low;
}
static void put_serial(char c) {
  while (!(UCSR0A & _BV(UDRE0))) {
  }
  UDR0 = c;
}
static void light(uint8_t bits) {
  DDRB |= 7;
  PORTB = bits;
}
int main(void) {
  UBRR0 = 8;
  UCSR0B = _BV(TXEN0);
  TWBR = 12;
  weather();
  for (;;) {
  }
}
