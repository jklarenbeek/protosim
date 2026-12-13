/* Share the microsecond clock between instruction execution, WFI and warp.
   The RP2350 timers have independent counts, alarms and pause bits. */
#ifndef PROTOSIM_BRAMBLE_TIMERS_H
#define PROTOSIM_BRAMBLE_TIMERS_H

#include "emulator.h"
#include "timer.h"
#include "rtc.h"
#include "rp2350_rv/rp2350_periph.h"

static inline void sim_tick_timers(uint32_t us) {
  timer_tick(us);
  rtc_tick(us);
  if (membus_rp2350_mode && membus_rp2350_periph)
    rp2350_timer1_tick((rp2350_periph_state_t *)membus_rp2350_periph, us);
}

#endif
