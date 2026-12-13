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

#if F_CPU != 16000000UL
#error The SK6812 transmitter needs 16 MHz
#endif
static uint8_t pixels[144][4];

// 20 clocks per bit. A zero is high for 5 clocks and a one for 10.
// PB0 is the only bit that changes. This example has no interrupts.
static void show(void) {
  const uint8_t *src = &pixels[0][0];
  uint16_t left = sizeof pixels;
  uint8_t lo = PORTB & ~_BV(PB0), hi = lo | _BV(PB0), byte;
  __asm__ volatile("ld %[b], %a[p]+\n\t"
                   "1:\n\t"
                   ".rept 7\n\t"
                   "out %[port], %[hi]\n\t"
                   "nop\n\tnop\n\tnop\n\t"
                   "sbrs %[b], 7\n\t"
                   "out %[port], %[lo]\n\t"
                   "lsl %[b]\n\tnop\n\tnop\n\tnop\n\t"
                   "out %[port], %[lo]\n\t"
                   ".rept 9\n\tnop\n\t.endr\n\t"
                   ".endr\n\t"
                   "out %[port], %[hi]\n\t"
                   "nop\n\tnop\n\tnop\n\t"
                   "sbrs %[b], 7\n\t"
                   "out %[port], %[lo]\n\t"
                   "nop\n\tnop\n\tnop\n\tnop\n\t"
                   "out %[port], %[lo]\n\t"
                   "sbiw %[n],1\n\tbreq 2f\n\t"
                   "ld %[b], %a[p]+\n\tnop\n\tnop\n\trjmp 1b\n\t"
                   "2:"
                   : [p] "+&e"(src), [n] "+&w"(left), [b] "=&r"(byte)
                   : [port] "I"(_SFR_IO_ADDR(PORTB)), [hi] "r"(hi), [lo] "r"(lo)
                   : "cc", "memory");
  _delay_us(100);
}

static uint8_t hex(uint8_t b) {
  if (b >= '0' && b <= '9') return b - '0';
  if (b >= 'a' && b <= 'f') return b - 'a' + 10;
  if (b >= 'A' && b <= 'F') return b - 'A' + 10;
  return 255;
}

static void marquee(void) {
  uint8_t palette[4][4];
  for (int j = 0; j < 4; j++) {
    for (int k = 0; k < 4; k++) {
      int pos = j * 9 + 2 * k;
      uint8_t a = hex(sector[pos]), b = hex(sector[pos + 1]);
      if (a > 15 || b > 15) {
        message("Use four RRGGBBWW words\r\n");
        return;
      }
      palette[j][k < 2 ? 1 - k : k] = (a << 4) | b; // on-wire GRBW
    }
  }
  for (uint8_t step = 0;; step = (step + 4) % 48) {
    for (uint8_t i = 0; i < 144; i++) {
      uint8_t offset = (i + 48 - step) % 48;
      for (uint8_t k = 0; k < 4; k++)
        pixels[i][k] = (uint16_t)palette[offset / 12][k] * (offset % 12 + 5) / 16;
    }
    show();
    _delay_ms(3);
  }
}

int main(void) {
  UBRR0 = 8;
  UCSR0B = _BV(TXEN0);
  select_card(false);
  DDRD |= _BV(PD4);
  DDRB |= _BV(PB0) | _BV(PB2) | _BV(PB3) | _BV(PB5);
  SPCR = _BV(SPE) | _BV(MSTR) | _BV(SPR1);
  if (load_card())
    marquee();
  else
    message("SD unavailable\r\n");
  for (;;) {
  }
}
