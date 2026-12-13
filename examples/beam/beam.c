/* Only a voltmeter. None of the motors or switches depend on this MCU. */
#include "../circuits/lab.h"

int main(void) {
  lab_init();
  say("High impedance probes A0 A1 (mV)\r\n");
  for (;;) {
    for (uint8_t channel = 0; channel < 2; ++channel) {
      number((uint32_t)measure(channel) * 5000 / 1023);
      out(' ');
    }
    say("\r\n");
    _delay_ms(4);
  }
}
