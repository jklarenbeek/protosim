/* Host cost of a single-pin change in the GPIO model. Link against either
   Bramble's gpio.c or the adapted build copy. Bypass instruction decoding
   and use the register layout internal to gpio_write32 on both chips. */
#include <stdio.h>
#include <time.h>
#include "gpio.h"

int gpio_trace_enabled, membus_rp2350_mode, membus_rv_delegate;
static unsigned signals;
void nvic_signal_irq(uint32_t irq) { (void)irq; ++signals; }
void gpio_trace_record(uint8_t pin, uint8_t level) { (void)pin; (void)level; }

int main(void) {
  for (int chip = 0; chip < 2; ++chip) {
    membus_rp2350_mode = chip;
    gpio_reset();
    gpio_write32(SIO_GPIO_OE_SET, 1u << 15);
    for (int trial = 0; trial < 6; ++trial) {
      clock_t start = clock();
      for (int i = 0; i < 1000000; ++i) gpio_write32(SIO_GPIO_OUT_XOR, 1u << 15);
      double ms = 1000.0 * (clock() - start) / CLOCKS_PER_SEC;
      unsigned expected = GPIO_INTR_LEVEL_LOW | GPIO_INTR_EDGE_HIGH | GPIO_INTR_EDGE_LOW;
      if (gpio_state.gpio_out || (gpio_state.intr[1] >> 28) != expected || signals) return 1;
      if (trial) printf("%s %.3f ms\n", chip ? "RP2350" : "RP2040", ms);
    }
  }
  return 0;
}
