/* Change a running slice, stop it high, return one pin to SIO and reset
 * the peripheral. Watch GP10, its mirror GP26 and GP11. */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"
#include "hardware/resets.h"
#include "hardware/structs/io_bank0.h"
#include "hardware/structs/sio.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"

enum { SLICE = 5 };

#if PICO_RP2350
static volatile unsigned wraps;
static void wrap1(void) {
  pwm_clear_irq(11);
  ++wraps;
}
#endif

static const char *probe(void) {
  gpio_init(11);
  gpio_set_dir(11, GPIO_OUT);
  gpio_put(11, false);
  gpio_set_function(10, GPIO_FUNC_PWM);
  gpio_set_function(11, GPIO_FUNC_PWM);
  gpio_set_function(26, GPIO_FUNC_PWM);
  pwm_config cfg = pwm_get_default_config();
  pwm_config_set_clkdiv_int(&cfg, clock_get_hz(clk_sys) / 1000000);
  pwm_config_set_wrap(&cfg, 999);
  pwm_init(SLICE, &cfg, false);
  pwm_set_both_levels(SLICE, 750, 250);
  pwm_set_mask_enabled(1u << SLICE);
  busy_wait_us_32(300);
  if (!gpio_get(10) || !gpio_get(26) || gpio_get(11)) return "FAIL polarity";

  // Both writes take effect together at the next wrap.
  pwm_set_both_levels(SLICE, 150, 550);
  pwm_set_wrap(SLICE, 799);
  busy_wait_us_32(100);
  if (!gpio_get(10) || gpio_get(11)) return "FAIL early update";
  busy_wait_us_32(900);
  if (gpio_get(10) || gpio_get(26) || !gpio_get(11)) return "FAIL buffered update";
  pwm_set_enabled(SLICE, false);
  uint16_t stopped = pwm_get_counter(SLICE);
  sleep_us(1000);
  if (pwm_hw->en || pwm_get_counter(SLICE) != stopped || !gpio_get(11)) return "FAIL freeze";
  gpio_set_function(11, GPIO_FUNC_SIO);
  if (gpio_get(11)) return "FAIL mux";

  pwm_set_enabled(SLICE, true);
  if (pwm_hw->en != (1u << SLICE)) return "FAIL enable";
  busy_wait_us_32(550);
  if (!gpio_get(10) || gpio_get(11)) return "FAIL resume";
  reset_unreset_block_num_wait_blocking(RESET_PWM);
  if (pwm_hw->en || pwm_hw->intr || pwm_get_counter(SLICE) || gpio_get(10)) return "FAIL reset";
  sleep_us(1000);
  if (pwm_hw->intr || gpio_get(26)) return "FAIL stale wrap";

#if PICO_RP2350
  // The RP2350B high bank repeats channel 11B at GP39 and GP47.
  io_bank0_hw->io[39].ctrl = GPIO_FUNC_PWM;
  io_bank0_hw->io[47].ctrl = GPIO_FUNC_PWM;
  pwm_init(11, &cfg, false);
  pwm_set_both_levels(11, 0, 500);
  pwm_set_irq1_enabled(11, true);
  irq_set_exclusive_handler(PWM_IRQ_WRAP_1, wrap1);
  irq_set_enabled(PWM_IRQ_WRAP_1, true);
  pwm_set_enabled(11, true);
  sleep_us(2100);
  if (wraps != 2 || (sio_hw->gpio_hi_in & 0x8080) != 0x8080 || gpio_get(7)) return "FAIL high IRQ";
  reset_unreset_block_num_wait_blocking(RESET_PWM);
#endif
  // Reset the whole chip while GP12 is high during the second pulse.
  gpio_set_function(12, GPIO_FUNC_PWM);
  pwm_init(6, &cfg, false);
  pwm_set_both_levels(6, 500, 0);
  pwm_set_counter(6, 100);
  pwm_set_enabled(6, true);
  watchdog_enable(1, true);
  return NULL;
}

int main(void) {
  stdio_init_all();
  if (watchdog_caused_reboot()) {
    gpio_set_function(12, GPIO_FUNC_PWM);
    sleep_us(1100);
    puts(pwm_hw->en || pwm_hw->intr || gpio_get(12) ? "FAIL reboot" : "pwm control ok");
  } else {
    const char *failure = probe();
    if (failure) puts(failure);
  }
  for (;;) __wfi();
}
