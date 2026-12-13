/* 32 complete pulses per method. Compile this C file alongside an empty
 * sketch with Arduino CLI to benchmark the core's digitalWrite too. */
#ifdef ARDUINO
#include <Arduino.h>
#endif
#include "../circuits/lab.h"
#include <avr/interrupt.h>

static volatile uint8_t target = 13;
#ifndef ARDUINO
// Runtime lookup for the Uno's two digital ports. Deliberately separate
// from the optional Arduino core path, which also handles PWM and pin mode.
static __attribute__((noinline)) void runtime_write(uint8_t pin, bool high) {
  volatile uint8_t *port = pin >= 8 ? &PORTB : &PORTD;
  uint8_t mask = 1U << (pin & 7);
  uint8_t saved = SREG;
  cli();
  if (high)
    *port |= mask;
  else
    *port &= ~mask;
  SREG = saved;
}
#endif
static void bench(void) {
  lab_init();
  cli();
  DDRB |= _BV(PB5);
  TCCR1A = 0;
  TCCR1B = _BV(CS10);
  uint8_t hi = PORTB | _BV(PB5), lo = PORTB & ~_BV(PB5);
  TCNT1 = 0;
  for (uint8_t n = 0; n < 32; n++) {
#ifdef ARDUINO
    digitalWrite(target, HIGH);
    digitalWrite(target, LOW);
#else
    runtime_write(target, true);
    runtime_write(target, false);
#endif
  }
  uint16_t general = TCNT1;
  _delay_us(20);
  TCNT1 = 0;
  for (uint8_t n = 0; n < 32; n++) {
    PORTB |= _BV(PB5);
    PORTB &= ~_BV(PB5);
  }
  uint16_t bit = TCNT1;
  _delay_us(20);
  TCNT1 = 0;
  __asm__ volatile(".rept 32\n\tout %0,%1\n\tout %0,%2\n\t.endr" ::"I"(_SFR_IO_ADDR(PORTB)), "r"(hi), "r"(lo)
                   : "memory");
  uint16_t port = TCNT1;
#ifdef ARDUINO
  say("digitalWrite ");
#else
  say("runtime ");
#endif
  line(general);
  say("bit ");
  line(bit);
  say("unrolled ");
  line(port);
  idle();
}
#ifdef ARDUINO
void setup(void) { bench(); }
void loop(void) {}
#else
int main(void) { bench(); }
#endif
