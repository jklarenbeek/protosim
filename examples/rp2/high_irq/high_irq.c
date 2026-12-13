/* Pico 2: UART0 is IRQ 33. Exercise it without a timer interrupt to
   disguise a lost high pending bit, then refill the real UART FIFO. */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/irq.h"
#include "hardware/structs/nvic.h"
#include "hardware/sync.h"

#define BIT(irq) (1u << ((irq) & 31))
#define VECTOR(irq) (16u + (irq))
#define LOW TIMER0_IRQ_1       /* same bit as UART0 in the other bank */
#define HIGH UART0_IRQ
#define LAST SPARE_IRQ_5       /* IRQ 51, vector 67 */

static volatile unsigned trace, bad_state, nest, sent, refills;
static const uint8_t burst[] =
    "0123456789abcdef0123456789abcdef"
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ012345"
    "abcdefghijklmnopqrstuvwxyz6789\r\n";

static unsigned ipsr(void) {
  unsigned value;
  __asm__ volatile ("mrs %0, ipsr" : "=r"(value));
  return value;
}

static void settle(void) {
  __dsb();
  __isb();
}

static void record(unsigned irq) {
  trace = (trace << 8) | ipsr();
  if (!(nvic_hw->iabr[irq / 32] & BIT(irq)) ||
      (nvic_hw->ispr[irq / 32] & BIT(irq))) bad_state = 1;
}

static void low_irq(void) { record(LOW); }
static void last_irq(void) { record(LAST); }

static void uart_irq(void) {
  if (sent) {
    refills++;
    while (sent < sizeof(burst) - 1 && uart_is_writable(uart0))
      uart_get_hw(uart0)->dr = burst[sent++];
    if (sent == sizeof(burst) - 1) uart_get_hw(uart0)->imsc = 0;
    return;
  }
  record(HIGH);
  if (nest) {
    nvic_hw->ispr[0] = BIT(LOW);
    settle();
    /* Returning from a nested low-bank handler must preserve IABR1. */
    record(HIGH);
  }
}

static bool idle(void) {
  return !bad_state && !ipsr() &&
         !(nvic_hw->iabr[0] | nvic_hw->iabr[1] | nvic_hw->ispr[0] | nvic_hw->ispr[1]);
}

static bool pair(unsigned first, unsigned second) {
  trace = 0;
  uint32_t saved = save_and_disable_interrupts();
  nvic_hw->ispr[1] = BIT(HIGH);
  nvic_hw->ispr[0] = BIT(LOW);
  restore_interrupts(saved);
  settle();
  return trace == ((VECTOR(first) << 8) | VECTOR(second)) && idle();
}

static unsigned basepri(void) {
  unsigned value;
  __asm__ volatile ("mrs %0, basepri" : "=r"(value));
  return value;
}

static void raise_mask(unsigned value) {
  __asm__ volatile ("msr basepri_max, %0" : : "r"(value) : "memory");
  settle();
}

static const char *check_masks(void) {
  trace = 0;
  __asm__ volatile ("msr faultmask, %0" : : "r"(1u) : "memory");
  nvic_hw->ispr[1] = BIT(HIGH);
  settle();
  if (trace || !(nvic_hw->ispr[1] & BIT(HIGH))) return "FAIL FAULTMASK";
  __asm__ volatile ("msr faultmask, %0" : : "r"(0u) : "memory");
  settle();
  if (trace != VECTOR(HIGH) || !idle()) return "FAIL FAULTMASK release";

  /* The RP2350 implements four priority bits. A more urgent IRQ may
     still run without unmasking UART0 on entry or exception return. */
  trace = 0;
  irq_set_priority(HIGH, 0x90);
  __asm__ volatile ("msr basepri, %0" : : "r"(0xbfu) : "memory");
  settle();
  if (basepri() != 0xb0) return "FAIL priority bits";
  raise_mask(0x90);
  raise_mask(0);
  raise_mask(0xa0);
  if (basepri() != 0x90) return "FAIL BASEPRI_MAX";
  nvic_hw->ispr[1] = BIT(HIGH);
  settle();
  if (trace || !(nvic_hw->ispr[1] & BIT(HIGH))) return "FAIL BASEPRI";
  nvic_hw->ispr[0] = BIT(LOW);
  settle();
  if (trace != VECTOR(LOW) || !(nvic_hw->ispr[1] & BIT(HIGH))) return "FAIL masked return";
  __asm__ volatile ("msr basepri, %0" : : "r"(0u) : "memory");
  settle();
  if (trace != ((VECTOR(LOW) << 8) | VECTOR(HIGH)) || !idle()) return "FAIL BASEPRI release";
  irq_set_priority(HIGH, 0x80);
  return NULL;
}

static const char *check(void) {
  uint32_t saved = save_and_disable_interrupts();
  nvic_hw->icer[0] = nvic_hw->icer[1] = ~0u;
  nvic_hw->icpr[0] = nvic_hw->icpr[1] = ~0u;
  irq_set_exclusive_handler(LOW, low_irq);
  irq_set_exclusive_handler(HIGH, uart_irq);
  irq_set_exclusive_handler(LAST, last_irq);
  irq_set_priority(HIGH, 0x80);
  irq_set_priority(LOW, 0x80);
  nvic_hw->iser[0] = BIT(LOW);
  restore_interrupts(saved);

  nvic_hw->ispr[1] = BIT(HIGH);
  settle();
  if (trace || !(nvic_hw->ispr[1] & BIT(HIGH))) return "FAIL disabled";
  saved = save_and_disable_interrupts();
  nvic_hw->iser[1] = BIT(HIGH) | BIT(LAST);
  settle();
  if (trace || !(nvic_hw->ispr[1] & BIT(HIGH))) return "FAIL PRIMASK";
  restore_interrupts(saved);
  settle();
  if (trace != VECTOR(HIGH)) return "FAIL IRQ 33 alone";
  if (!idle()) return "FAIL active or pending";
  const char *failure = check_masks();
  if (failure) return failure;

  trace = 0;
  nvic_hw->ispr[1] = BIT(LAST);
  settle();
  if (trace != VECTOR(LAST) || !idle()) return "FAIL IRQ 51";

  /* Equal priority selects the lower IRQ, then tail-chains to UART0. */
  if (!pair(LOW, HIGH)) return "FAIL tie";
  irq_set_priority(LOW, 0xc0);
  if (!pair(HIGH, LOW)) return "FAIL priority";

  irq_set_priority(LOW, 0x40);
  trace = 0;
  nest = 1;
  nvic_hw->ispr[1] = BIT(HIGH);
  settle();
  nest = 0;
  if (trace != ((VECTOR(HIGH) << 16) | (VECTOR(LOW) << 8) | VECTOR(HIGH)) ||
      !idle()) return "FAIL nested IRQ";

  /* Seed one FIFO. The remaining 64 bytes must come from the ISR. */
  uart_write_blocking(uart0, burst, 32);
  sent = 32;
  uart_get_hw(uart0)->imsc = UART_UARTIMSC_TXIM_BITS;
  uint32_t start = time_us_32();
  while (sent < sizeof(burst) - 1 && time_us_32() - start < 15000) tight_loop_contents();
  uart_tx_wait_blocking(uart0);
  if (sent != sizeof(burst) - 1 || refills < 2) return "FAIL FIFO refill";
  return "high IRQ ok";
}

int main(void) {
  stdio_init_all();
  puts(check());
  for (;;) __wfi();
}
