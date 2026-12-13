/* Arm SIO register layout and the levels shared by reads, IRQs and pin watches. */
#ifndef PROTOSIM_BRAMBLE_GPIO_H
#define PROTOSIM_BRAMBLE_GPIO_H

#include "gpio.h"

/* RP2350 interleaves each low word with a high word. Return the address
   expected by Bramble's contiguous OUT/SET/CLR/XOR and OE/SET/CLR/XOR
   decoder. Leave input, high-bank and unrelated SIO registers alone. */
static inline uint32_t sim_gpio_low_address(uint32_t offset) {
  if (offset < 0x10 || offset >= SIO_GPIO_HI_OE_XOR || (offset & 7)) return 0;
  return SIO_GPIO_OUT + ((offset - 0x10) >> 1);
}

extern uint32_t sim_gpio_hi_in;
extern uint64_t sim_gpio_pwm_mask, sim_gpio_pwm_out;
void sim_gpio_drive_pwm(uint64_t outputs);

/* Keep the SIO latch intact while the pin mux drives a PWM channel. */
static inline uint64_t sim_gpio_levels(void) {
  uint32_t low = (gpio_state.gpio_out & gpio_state.gpio_oe) | (gpio_state.gpio_in & ~gpio_state.gpio_oe);
  uint32_t high = (gpio_hi_out & gpio_hi_oe) | (sim_gpio_hi_in & ~gpio_hi_oe);
  uint64_t sio = ((uint64_t)high << 32) | low;
  return (sio & ~sim_gpio_pwm_mask) | (sim_gpio_pwm_out & sim_gpio_pwm_mask);
}

static inline uint32_t sim_gpio_hi_levels(void) {
  return (uint32_t)(sim_gpio_levels() >> 32);
}

/* INTR holds one nibble per pin. The low two bits reflect the current
   level. Both edge bits stay latched until the firmware acknowledges
   them, even if the pin changes again before the handler runs. */
static inline void sim_gpio_record_changes(uint64_t previous) {
  uint64_t levels = sim_gpio_levels();
  uint64_t changed = (previous ^ levels) & ((UINT64_C(1) << gpio_num_user_pins()) - 1);
  while (changed) {
    unsigned pin = __builtin_ctzll(changed);
    unsigned shift = (pin & 7) * 4;
    uint32_t events = ((levels >> pin) & 1) ? GPIO_INTR_LEVEL_HIGH | GPIO_INTR_EDGE_HIGH
                                            : GPIO_INTR_LEVEL_LOW | GPIO_INTR_EDGE_LOW;
    uint32_t *raw = &gpio_state.intr[pin / 8];
    *raw = (*raw & ~(3u << shift)) | (events << shift);
    changed &= changed - 1;
  }
}

#endif
