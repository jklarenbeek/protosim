/* Read MPR121 electrode status on a preconfigured controller. The
 * schematic supplies just the two registers. The console adds live keys. */
#include "../circuits/lab.h"
static void step(uint8_t flags) {
  TWCR = _BV(TWINT) | _BV(TWEN) | flags;
  while (!(TWCR & _BV(TWINT))) {
  }
}
static void address(uint8_t rw) {
  step(_BV(TWSTA));
  TWDR = (0x5a << 1) | rw;
  step(0);
}
static uint16_t keys(void) {
  address(0);
  TWDR = 0;
  step(0);
  address(1);
  step(_BV(TWEA));
  uint16_t bits = TWDR;
  step(0);
  bits |= (uint16_t)(TWDR & 15) << 8;
  TWCR = _BV(TWINT) | _BV(TWEN) | _BV(TWSTO);
  return bits;
}
int main(void) {
  lab_init();
  TWBR = 12;
  DDRD |= 0xfc;
  DDRB = 63;
  uint16_t previous = 0xffff, injected = 0;
  for (;;) {
    if (UCSR0A & _BV(RXC0)) {
      char k = UDR0;
      if (k >= 'a' && k <= 'l') injected ^= 1U << (k - 'a');
      if (k == ' ') injected = 0;
    }
    uint16_t mask = keys() ^ injected;
    if (previous != mask) {
      PORTD = (uint8_t)(mask << 2);
      PORTB = mask >> 6;
      say("pads ");
      for (uint8_t i = 0; i < 12; ++i)
        if (mask & (1U << i)) out('A' + i);
      say("\r\n");
      previous = mask;
    }
  }
}
