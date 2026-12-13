/* Compare the event-driven PWM model with a clock-by-clock reference.
   Link after make BRAMBLE=1 with src/bramble_pwm.o and build/bramble/{gpio,pwm}.o. */
#include <assert.h>
#include <stdio.h>
#include "bramble_gpio.h"
#include "bramble_pwm.h"
#include "nvic.h"
#include "pwm.h"

int gpio_trace_enabled, membus_rp2350_mode, membus_rv_delegate;
static uint64_t now;
static unsigned signals[2];
uint64_t bramble_now(void) { return now; }
void gpio_trace_record(uint8_t pin, uint8_t level) { (void)pin; (void)level; }
void nvic_signal_irq(uint32_t irq) {
  assert(irq == IRQ_PWM_IRQ_WRAP);
  ++signals[0];
}
void sim_nvic_signal_vector(uint32_t irq) {
  assert(membus_rp2350_mode && irq == RP2350_IRQ_PWM_WRAP_1);
  ++signals[1];
}

static void reset(void) {
  now = UINT64_C(0xffffffff) - 100;
  signals[0] = signals[1] = 0;
  gpio_reset();
  sim_pwm_reset();
  gpio_write32(gpio_io_bank0_base() + 4, GPIO_FUNC_PWM);
  gpio_write32(gpio_io_bank0_base() + 12, GPIO_FUNC_PWM);
}

static void check_clock(unsigned div, unsigned top, unsigned mode) {
  reset();
  unsigned intr = membus_rp2350_mode ? PWM2350_G_INTR : PWM2040_G_INTR;
  sim_pwm_write32(intr + 4, 1);
  sim_pwm_write32(PWM_CH_DIV, div);
  sim_pwm_write32(PWM_CH_TOP, top);
  sim_pwm_write32(PWM_CH_CC, (5u << 16) | 2);
  sim_pwm_write32(PWM_CH_CSR, PWM_CSR_EN | mode);
  unsigned fraction = 0, ctr = 0, wraps = 0;
  int down = 0;
  for (unsigned cycle = 0; cycle < 20000; ++cycle) {
    ++now;
    fraction += 16;
    if (fraction >= div) {
      fraction -= div;
      if (down) {
        if (!--ctr) { down = 0; ++wraps; }
      } else if (ctr == top) {
        ctr = 0;
        ++wraps;
      } else if (++ctr == top && (mode & PWM_CSR_PH_CORRECT)) {
        down = 1;
      }
    }
    if (now == sim_pwm_next) sim_pwm_advance(now);
    assert(sim_pwm_next > now);
    unsigned expected = ((ctr < 2) | ((ctr < 5) << 1)) ^ (mode >> 2);
    assert(gpio_read32(SIO_GPIO_IN) == expected);
    assert(signals[0] == wraps && signals[1] == 0);
    if (pwm_state.intr) sim_pwm_write32(intr, 1);
    if (!(cycle % 23)) assert(sim_pwm_read32(PWM_CH_CTR) == ctr);
  }
}

static void controls(void) {
  reset();
  unsigned en = membus_rp2350_mode ? PWM2350_G_EN : PWM2040_G_EN;
  sim_pwm_write32(PWM_CH_DIV, 32);
  sim_pwm_write32(PWM_CH_TOP, 4);
  sim_pwm_write32(PWM_CH_CC, 3);
  sim_pwm_write32(PWM_CH_CSR, PWM_CSR_EN | PWM_CSR_PH_CORRECT);
  now += 10;
  assert(sim_pwm_read32(PWM_CH_CTR) == 3); /* Downward leg. */
  sim_pwm_write32(en, 0);
  now += 1000;
  assert(sim_pwm_next == UINT64_MAX && sim_pwm_read32(PWM_CH_CTR) == 3);
  sim_pwm_write32(en, 1);
  now += 2;
  assert(sim_pwm_read32(PWM_CH_CTR) == 2 && gpio_read32(SIO_GPIO_IN) == 1);
  sim_pwm_write32(PWM_CH_CSR, 0x83); /* PH_ADV */
  assert(sim_pwm_read32(PWM_CH_CTR) == 1 && sim_pwm_read32(PWM_CH_CSR) == 3);
  sim_pwm_write32(PWM_CH_CSR, 0x43); /* PH_RET */
  now += 2;
  assert(sim_pwm_read32(PWM_CH_CTR) == 1 && sim_pwm_read32(PWM_CH_CSR) == 3);

  /* Forced interrupts bypass the enable mask and have independent lines. */
  sim_pwm_write32(en + 12, 1);
  assert(sim_pwm_read32(en + 16) == 1 && signals[0] == 1);
  sim_pwm_write32(PWM2350_G_IRQ1_INTF, 1);
  assert(signals[1] == (unsigned)membus_rp2350_mode && signals[0] == 1);
  sim_pwm_reset();
  assert(sim_pwm_next == UINT64_MAX && !gpio_read32(SIO_GPIO_IN));
  assert(!sim_pwm_read32(en + 16) && !sim_pwm_read32(PWM2350_G_IRQ1_INTS));
  sim_pwm_write32(PWM_CH_CC, 2);
  sim_pwm_write32(PWM_CH_CSR, 0x80);
  assert(sim_pwm_read32(PWM_CH_CTR) == 1 && gpio_read32(SIO_GPIO_IN) == 1);
  sim_pwm_write32(PWM_CH_CSR, 0x80);
  assert(sim_pwm_read32(PWM_CH_CTR) == 2 && gpio_read32(SIO_GPIO_IN) == 0);
  assert(sim_pwm_next == UINT64_MAX);
}

int main(void) {
  const unsigned div[] = {16, 17, 40, 125 * 16, 4095};
  for (int chip = 0; chip < 2; ++chip) {
    membus_rp2350_mode = chip;
    for (unsigned d = 0; d < sizeof(div) / sizeof(*div); ++d)
      for (unsigned mode = 0; mode < 16; mode += 2)
        for (unsigned top = 0; top <= 8; ++top)
          check_clock(div[d], top, mode);
    controls();
    puts(chip ? "PASS RP2350 PWM clock" : "PASS RP2040 PWM clock");
  }
}
