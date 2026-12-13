/* Shared by the CPU, special-register and NVIC build copies. */
#ifndef PROTOSIM_BRAMBLE_IRQS_H
#define PROTOSIM_BRAMBLE_IRQS_H

#include "emulator.h"

/* Mask on register writes so arbitration and readback use the same bits. */
#define SIM_IRQ_PRIORITY_MASK (membus_rp2350_mode ? 0xf0u : 0xc0u)

extern uint8_t sim_basepri[NUM_CORES];
/* TIMER1 and the second PWM wrap line have no RP2040 identifier to translate. */
void sim_nvic_signal_vector(uint32_t irq);

/* BASEPRI_MAX can only tighten the mask. Lower numbers have higher
   priority and a zero threshold disables masking. */
static inline void sim_write_basepri(uint32_t value, int raise_only) {
  if (!membus_rp2350_mode) return;
  uint8_t *current = &sim_basepri[get_active_core()];
  uint8_t next = value & SIM_IRQ_PRIORITY_MASK;
  if (!raise_only || (next && (!*current || next < *current))) *current = next;
}

/* Apply the same preemption rule on dispatch, late arrival and return.
   Leave pending bits intact until the CPU actually takes the exception. */
static inline uint8_t sim_irq_limit(int core, uint8_t priority) {
  uint8_t mask = sim_basepri[core];
  return mask && mask < priority ? mask : priority;
}

#endif
