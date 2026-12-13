/* BR06 diagnostic. At the default Pico and Pico 2 clocks, GP10 and GP11
 * should have 25% and 75% duty and the counter should wrap once per ms.
 * The counter and its interrupts keep running during sleep.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"
#include "hardware/sync.h"

enum { SLICE = 5 };
static volatile unsigned wraps;

static void on_wrap(void) {
  pwm_clear_irq(SLICE);
  ++wraps;
}

int main(void) {
  stdio_init_all();
  gpio_set_function(10, GPIO_FUNC_PWM);
  gpio_set_function(11, GPIO_FUNC_PWM);
  pwm_config cfg = pwm_get_default_config();
  pwm_config_set_clkdiv_int(&cfg, clock_get_hz(clk_sys) / 1000000);
  pwm_config_set_wrap(&cfg, 999);
  pwm_init(SLICE, &cfg, false);
  pwm_set_both_levels(SLICE, 250, 750);
  pwm_clear_irq(SLICE);
  pwm_set_irq_enabled(SLICE, true);
  irq_set_exclusive_handler(PWM_DEFAULT_IRQ_NUM(), on_wrap);
  irq_set_enabled(PWM_DEFAULT_IRQ_NUM(), true);
  pwm_set_enabled(SLICE, true);
  sleep_us(5250);
  printf("wraps %u count %u\n", wraps, (unsigned)pwm_get_counter(SLICE));
  for (;;) __wfi();
}
