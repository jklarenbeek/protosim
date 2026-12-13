/* Keep the same firmware for ordinary stepping and --warp. Compare the
   wake times as well as which core or timer raised each interrupt. */
#include <stdio.h>
#include "hardware/exception.h"
#include "hardware/irq.h"
#include "hardware/structs/systick.h"
#include "hardware/sync.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

#if PICO_RP2350
static volatile uint32_t order, first, second, sibling;

static void alarm0(void) {
  timer0_hw->intr = 1u;
  second = time_us_32();
  order = order * 10 + 2;
}

static void alarm1(void) {
  timer1_hw->intr = 1u;
  first = timer1_hw->timerawl;
  order = order * 10 + 1;
}

static void same_deadline(void) {
  timer1_hw->intr = 2u;
  sibling++;
}

static bool alarms(void) {
  irq_set_exclusive_handler(TIMER0_IRQ_0, alarm0);
  irq_set_exclusive_handler(TIMER1_IRQ_0, alarm1);
  irq_set_exclusive_handler(TIMER1_IRQ_1, same_deadline);
  irq_set_enabled(TIMER0_IRQ_0, true);
  irq_set_enabled(TIMER1_IRQ_0, true);
  irq_set_enabled(TIMER1_IRQ_1, true);
  hw_set_bits(&timer0_hw->inte, 1u);
  timer1_hw->inte = 3u;

  /* The earlier alarm belongs to TIMER1 and crosses its low-word wrap.
     TIMER0 has an unrelated origin and can still end a failed test. */
  timer1_hw->timelw = 0xffffff80u;
  timer1_hw->timehw = 0;
  uint32_t start = time_us_32();
  timer0_hw->alarm[0] = start + 900;
  timer1_hw->alarm[0] = 0xffffff80u + 370u;
  timer1_hw->alarm[1] = 0xffffff80u + 370u;
  /* Include an awake interval in TIMER1's countdown. */
  while (time_us_32() - start < 80) tight_loop_contents();
  uint32_t awake = timer1_hw->timerawl - 0xffffff80u;
  while (time_us_32() - start < 900) __wfi();
  uint32_t elapsed = first - 0xffffff80u;
  printf("alarms %u %u %u\n", (unsigned)order, (unsigned)elapsed, (unsigned)(second - start));
  return awake >= 79 && awake <= 81 && order == 12 && sibling == 1 &&
         elapsed >= 370 && elapsed <= 375 && !timer1_hw->intr &&
         second - start >= 900 && second - start <= 905;
}
#endif

static volatile uint32_t ready, start, wake[2];

static void tick(void) {
  systick_hw->csr = 0;
  wake[get_core_num()] = time_us_32() - start;
  __sev();
}

static void arm_tick(uint32_t reload) {
  systick_hw->rvr = reload;
  systick_hw->cvr = 0;
  systick_hw->csr = 7; /* processor clock, interrupt, enable */
}

static void peer(void) {
  ready = 1;
  while (!start) tight_loop_contents();
  arm_tick(19000);
  for (;;) __wfi();
}

int main(void) {
  stdio_init_all();
#if PICO_RP2350
  if (!alarms()) {
    puts("FAIL alarms");
    for (;;) __wfi();
  }
  /* An armed alarm on a paused counter cannot wake either core or
     limit a sleep jump to the next microsecond. */
  timer1_hw->pause = 1;
  uint32_t stopped = timer1_hw->timerawl;
  timer1_hw->alarm[0] = stopped + 1;
#endif
  exception_set_exclusive_handler(SYSTICK_EXCEPTION, tick);
  multicore_launch_core1(peer);
  while (!ready) tight_loop_contents();
  start = time_us_32();
  arm_tick(24000);
  while (!wake[0] || !wake[1]) __wfe();
#if PICO_RP2350
  if (timer1_hw->timerawl != stopped || timer1_hw->armed != 1) puts("FAIL pause");
#endif
  printf("ticks %u %u\n", (unsigned)wake[0], (unsigned)wake[1]);
  for (;;) __wfi();
}
