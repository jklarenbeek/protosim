/* ATmega328P probe for bus.circuit.json. Test all three external peers. */
#include <avr/io.h>

static void send(uint8_t byte) {
  while (!(UCSR0A & _BV(UDRE0))) {
  }
  UDR0 = byte;
}

static void twi(uint8_t extra) {
  TWCR = _BV(TWINT) | _BV(TWEN) | extra;
  while (!(TWCR & _BV(TWINT))) {
  }
}

static void address(uint8_t rw) {
  twi(_BV(TWSTA));
  TWDR = 0xa0 | rw;
  twi(0);
}

static uint8_t read_at(uint8_t index) {
  address(0);
  TWDR = index;
  twi(0);
  address(1);
  twi(0);
  uint8_t value = TWDR;
  TWCR = _BV(TWINT) | _BV(TWEN) | _BV(TWSTO);
  return value;
}

int main(void) {
  UBRR0 = 8;
  UCSR0B = _BV(TXEN0) | _BV(RXEN0);
  send('U');
  while (!(UCSR0A & _BV(RXC0))) {
  }
  if (UDR0 != 'U') return 1;
  DDRB |= _BV(PB2) | _BV(PB3) | _BV(PB5);
  SPCR = _BV(SPE) | _BV(MSTR);
  SPDR = 0x96;
  while (!(SPSR & _BV(SPIF))) {
  }
  if (SPDR != 0x69) return 1;
  send('S');
  TWBR = 72;
  if (read_at(1) != 34) return 1;
  address(0);
  TWDR = 1;
  twi(0);
  TWDR = 0x5a;
  twi(0);
  TWCR = _BV(TWINT) | _BV(TWEN) | _BV(TWSTO);
  if (read_at(1) != 0x5a) return 1;
  send('I');
  for (;;) {
  }
}
