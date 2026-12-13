/* simavr models the x5 high-speed Timer1 as an eight-bit normal counter.
 * Its compare interrupt clears PB4 but overflow does not restore OC1B.
 * Observe the counter here without altering the emulator or scheduling a
 * second timer. Leave unsupported modes and the plain GPIO path alone. */
#include "worker.h"
#include "sim_avr.h"
#include "avr_timer.h"
#include <string.h>

extern avr_t *avr;
static const avr_timer_t *timer;

void cs_avr_pwm_init(void) {
  timer = NULL;
  if (sim != &sim_backend_avr ||
      (strcmp(avr->mmcu, "attiny25") && strcmp(avr->mmcu, "attiny45") && strcmp(avr->mmcu, "attiny85")))
    return;
  for (const avr_io_t *io = avr->io_port; io; io = io->next) {
    if (!io->kind || strcmp(io->kind, "timer")) continue;
    const avr_timer_t *t = (const avr_timer_t *)io;
    if (t->name == '1') {
      timer = t;
      break;
    }
  }
}

int cs_avr_oc1b(int gpio) {
  /* Synchronous clock, top 255, PWM1B enabled, clear on compare.
   * These are data-space addresses on the ATtiny25/45/85 only. */
  enum { PLLCSR = 0x47, OCR1B = 0x4b, GTCCR = 0x4c, OCR1C = 0x4d, TCCR1 = 0x50 };
  if (!timer || gpio < 0 || !timer->tov_cycles || timer->tov_top != 255 || (avr->data[PLLCSR] & 4) ||
      (avr->data[GTCCR] & 0x70) != 0x60 || avr->data[OCR1C] != 255 || !(avr->data[TCCR1] & 15))
    return gpio;
  uint64_t phase = (avr->cycle - timer->tov_base) % timer->tov_cycles;
  return phase * 256 / timer->tov_cycles <= avr->data[OCR1B];
}
