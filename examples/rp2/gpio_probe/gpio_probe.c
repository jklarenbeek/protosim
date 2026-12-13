/* Exercise SIO latches and IO_BANK0 edge status without a timer or ISR.
 * On RP2350, supply --pin-pull GP39:1 and watch GP47 as well as GP15.
 * Access the extra RP2350B lines directly even in a Pico 2 SDK build.
 */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/structs/io_bank0.h"
#include "hardware/structs/sio.h"
#include "hardware/sync.h"

static const char *probe(void) {
  const uint32_t pin = 1u << 15, neighbour = 1u << 25;
  gpio_init(15);
  gpio_init(25);
  sio_hw->gpio_out = neighbour;
  sio_hw->gpio_oe = pin;
  if (sio_hw->gpio_out != neighbour || sio_hw->gpio_oe != pin || gpio_get(25)) return "FAIL latch";

  // GP15 occupies the last nibble of INTR1. Mask, unmask and acknowledge
  // its latched edge without enabling the IRQ in the NVIC.
  io_rw_32 *enable = &io_bank0_hw->proc0_irq_ctrl.inte[1];
  const uint32_t rise = (uint32_t)GPIO_IRQ_EDGE_RISE << 28;
  hw_set_bits(enable, rise);
  sio_hw->gpio_set = pin;
  if (!gpio_get(15) || gpio_get_irq_event_mask(15) != GPIO_IRQ_EDGE_RISE) return "FAIL rise";
  hw_clear_bits(enable, rise);
  if (gpio_get_irq_event_mask(15)) return "FAIL mask";
  hw_xor_bits(enable, rise);
  if (gpio_get_irq_event_mask(15) != GPIO_IRQ_EDGE_RISE) return "FAIL unmask";
  gpio_acknowledge_irq(15, GPIO_IRQ_EDGE_RISE | GPIO_IRQ_LEVEL_HIGH);
  if (gpio_get_irq_event_mask(15) || (io_bank0_hw->intr[1] >> 28) != GPIO_IRQ_LEVEL_HIGH)
    return "FAIL acknowledge";
  hw_clear_bits(enable, rise);

  sio_hw->gpio_clr = pin;
  if (gpio_get(15) || sio_hw->gpio_out != neighbour) return "FAIL clear";
  sio_hw->gpio_togl = pin;
  sio_hw->gpio_oe_clr = pin;
  if (gpio_get(15) || sio_hw->gpio_out != (pin | neighbour)) return "FAIL release";
  sio_hw->gpio_oe_set = pin;
  if (!gpio_get(15)) return "FAIL enable";
  sio_hw->gpio_oe_togl = pin;
  if (gpio_get(15) || sio_hw->gpio_oe) return "FAIL toggle";
  if ((io_bank0_hw->intr[1] >> 28) != (GPIO_IRQ_LEVEL_LOW | GPIO_IRQ_EDGE_RISE | GPIO_IRQ_EDGE_FALL))
    return "FAIL latched edges";

#if PICO_RP2350
  // GP39 and GP47 share bit positions with GP7 and GP15 in the low word.
  if ((io_bank0_hw->io[47].ctrl & 31u) != GPIO_FUNC_NULL) return "FAIL high reset";
  io_bank0_hw->io[47].ctrl = GPIO_FUNC_SIO;
  if (!(sio_hw->gpio_hi_in & (1u << 7)) || gpio_get(7)) return "FAIL high input";
  sio_hw->gpio_hi_oe_set = pin;
  sio_hw->gpio_hi_set = pin;
  if (!(sio_hw->gpio_hi_in & pin) || !(io_bank0_hw->intr[5] & rise) || gpio_get(15))
    return "FAIL high output";
  sio_hw->gpio_hi_togl = pin;
  if ((sio_hw->gpio_hi_in & pin) || sio_hw->gpio_out != (pin | neighbour))
    return "FAIL bank isolation";
#if PICO_USE_GPIO_COPROCESSOR
  // Mix CP0 and memory-mapped accesses. Use the same bit position in
  // both words to catch swapped operands and unwanted cross-bank writes.
  const uint32_t mask = 1u << 3;
  const uint64_t both = ((uint64_t)mask << 32) | mask;
  gpio_init(3);
  io_bank0_hw->io[35].ctrl = GPIO_FUNC_SIO;
  gpioc_hilo_out_put(0);
  gpioc_hilo_oe_put(both);
  if (gpioc_hilo_oe_get() != both || sio_hw->gpio_oe != mask || sio_hw->gpio_hi_oe != mask)
    return "FAIL paired enable";
  gpioc_bit_out_put(35, true);
  gpioc_bit_out_set(3);
  gpioc_bit_out_xor2(35, false);
  if (!(io_bank0_hw->intr[0] & (GPIO_IRQ_EDGE_RISE << 12))) return "FAIL CP0 edge";
  if (gpioc_hilo_out_get() != both || gpio_get_all64() != (both | (1ull << 39)))
    return "FAIL paired read";
  gpioc_index_out_clr(1, mask);
  gpioc_bit_oe_clr2(3, true);
  if (gpioc_lo_out_get() != mask || gpioc_hi_out_get() || gpioc_lo_oe_get() ||
      gpioc_hi_oe_get() != mask || gpio_get_all() || gpioc_hi_in_get() != (1u << 7))
    return "FAIL indexed clear";
  gpioc_hi_out_xor(mask);
  gpioc_lo_oe_set(mask);
  gpioc_hilo_out_xor(both);
  if (sio_hw->gpio_out || sio_hw->gpio_hi_out || gpioc_hilo_oe_get() != both)
    return "FAIL masked write";
#endif
#endif
  return "gpio ok";
}

int main(void) {
  stdio_init_all();
  puts(probe());
  for (;;) __wfi();
}
