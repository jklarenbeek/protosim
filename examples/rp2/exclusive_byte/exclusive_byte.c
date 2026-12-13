/* Pico 2 byte spinlocks. Force the two cores to reserve the same byte
   before either commits, independent of the simulator's core skew. */
#include <stdio.h>
#include "hardware/irq.h"
#include "hardware/sync.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"

static volatile union {
  uint32_t word;
  uint16_t half[2];
  uint8_t byte[4];
} cell = {.word = 0xa57e005a};

#define LOCK (&cell.byte[1])
static volatile unsigned request, reply, status, interrupts;
static volatile uint8_t other __attribute__((aligned(128)));

static inline unsigned reserve(void) {
  unsigned v;
  __asm__ volatile ("ldaexb %0, [%1]" : "=&r"(v) : "r"(LOCK) : "memory");
  return v;
}

static inline unsigned attempt(unsigned v) {
  unsigned result;
  __asm__ volatile ("strexb r8, %1, [%2]\nmov %0, r8"
                    : "=r"(result) : "r"(v), "r"(LOCK) : "r8", "memory");
  return result;
}

enum { CLAIM = 1, RELEASE, BYTE, HALF, WORD, UNRELATED, HOLD };

static void peer(void) {
  for (unsigned n = CLAIM; n <= HOLD; n++) {
    while (request != n) tight_loop_contents();
    __dmb();
    if (n == CLAIM) {
      status = reserve() == 0 ? attempt(1) : 2;
    } else if (n == RELEASE) {
      __asm__ volatile ("stlb %0, [%1]" : : "r"(0), "r"(LOCK) : "memory");
    } else if (n == BYTE) {
      *LOCK = 0; /* Even writing the same value invalidates the reservation. */
    } else if (n == HALF) {
      cell.half[0] = 0x005a;
    } else if (n == WORD) {
      cell.word = 0xa57e005a;
    } else if (n == UNRELATED) {
      /* LDAB reads without reserving. The failed store must leave
         core 0's reservation intact, as must the write to other. */
      unsigned v;
      __asm__ volatile ("ldab %0, [%1]" : "=&r"(v) : "r"(LOCK) : "memory");
      status = v == 0 ? attempt(9) : 2;
      other = 1;
    } else {
      reserve(); /* leave a live reservation across core 1 reset */
    }
    __dmb();
    reply = n;
  }
  for (;;) tight_loop_contents();
}

static void ask(unsigned n) {
  __dmb();
  request = n;
  while (reply != n) tight_loop_contents();
  __dmb();
}

static void restarted(void) {
  status = attempt(9);
  __dmb();
  reply = HOLD + 1;
  for (;;) __wfi();
}

static void handler(void) { interrupts++; }

static const char *check(void) {
  multicore_launch_core1(peer);
  if (reserve()) return "FAIL initial byte";
  ask(CLAIM);
  if (status || *LOCK != 1) return "FAIL first store";
  if (attempt(2) != 1 || *LOCK != 1) return "FAIL stale store";
  if (attempt(3) != 1 || *LOCK != 1) return "FAIL missing reservation";
  if (reserve() != 1 || attempt(4) || *LOCK != 4) return "FAIL retry";
  if (attempt(5) != 1 || *LOCK != 4) return "FAIL repeated store";

  for (unsigned n = RELEASE; n <= WORD; n++) {
    reserve();
    ask(n);
    if (attempt(6) != 1 || cell.word != 0xa57e005a) return "FAIL overlapping store";
  }
  reserve();
  ask(UNRELATED);
  if (status != 1 || other != 1 || attempt(7) || cell.word != 0xa57e075a)
    return "FAIL unrelated store";

  reserve();
  __asm__ volatile ("clrex" ::: "memory");
  if (attempt(8) != 1 || *LOCK != 7) return "FAIL CLREX";

  /* A skipped store must leave both the status and the reservation alone. */
  unsigned old, skipped, committed;
  __asm__ volatile (
      "ldrexb %0, [%3]\n"
      "movs %1, #19\n"
      "cmp %0, %0\n"
      "it ne\n"
      "strexbne %1, %4, [%3]\n"
      "stlexb %2, %4, [%3]"
      : "=&r"(old), "=&r"(skipped), "=&r"(committed)
      : "r"(LOCK), "r"(8) : "cc", "memory");
  if (old != 7 || skipped != 19 || committed || *LOCK != 8) return "FAIL conditional store";

  irq_set_exclusive_handler(SPARE_IRQ_5, handler);
  irq_set_enabled(SPARE_IRQ_5, true);
  reserve();
  irq_set_pending(SPARE_IRQ_5);
  __dsb();
  __isb();
  if (interrupts != 1 || attempt(9) != 1 || *LOCK != 8) return "FAIL exception";

  ask(HOLD);
  multicore_reset_core1();
  multicore_launch_core1(restarted);
  while (reply != HOLD + 1) tight_loop_contents();
  __dmb();
  if (status != 1 || cell.word != 0xa57e085a) return "FAIL reset";
  return "exclusive byte ok";
}

int main(void) {
  stdio_init_all();
  puts(check());
  for (;;) __wfi();
}
