/* Receive 16 bytes with UART interrupts masked, then echo them three
   times using the same interrupt line for RX and TX at 9600 baud. */
#include "pico/stdlib.h"
#include "hardware/irq.h"
#include "hardware/sync.h"

static uint8_t reply[16];
static volatile uint32_t started;
static volatile unsigned entries, received, refills, sent;
static volatile bool failed;

static void uart_irq(void) {
  uart_hw_t *hw = uart_get_hw(uart0);
  uint32_t status = hw->mis;
  /* Allow one latched request after each refill, plus the RX interrupt. */
  if (++entries > 5) {
    hw->imsc = 0;
    failed = true;
    return;
  }
  if (entries == 1 && !(status & UART_UARTMIS_RXMIS_BITS)) failed = true;
  if (status & UART_UARTMIS_RXMIS_BITS) {
    if (!(hw->fr & UART_UARTFR_TXFF_BITS)) failed = true;
    while (received < sizeof(reply) && uart_is_readable(uart0))
      reply[received++] = hw->dr;
  }
  /* As in Protoduino, acknowledge TX on every visit, even during RX
     with a full TX FIFO. This must not generate another request. */
  hw->icr = UART_UARTICR_TXIC_BITS;
  if (!(status & UART_UARTMIS_TXMIS_BITS)) return;

  /* A quarter-full trigger leaves eight bytes. The other 24 frames
     take 25 ms on the wire between refills. */
  uint32_t elapsed = time_us_32() - started;
  uint32_t due = ++refills * 25000u;
  if (elapsed < due - 250 || elapsed > due + 250 || received != sizeof(reply))
    failed = true;
  while (sent < 3 * sizeof(reply) && uart_is_writable(uart0))
    hw->dr = reply[sent++ % sizeof(reply)];
  if (sent == 3 * sizeof(reply)) hw->imsc = 0;
}

int main(void) {
  uart_init(uart0, 9600);
  uart_hw_t *hw = uart_get_hw(uart0);
  hw->ifls = (hw->ifls & ~UART_UARTIFLS_TXIFLSEL_BITS) | 1u;
  irq_set_exclusive_handler(UART0_IRQ, uart_irq);
  irq_set_enabled(UART0_IRQ, true);
  sleep_ms(19);

  static const uint8_t seed[] = "0123456789abcdef0123456789abcdef";
  started = time_us_32();
  uart_write_blocking(uart0, seed, sizeof(seed) - 1);
  /* Enabling TX alone must leave the IRQ quiet. Enabling RX on the
     same line must immediately deliver the waiting input. */
  hw->imsc = UART_UARTIMSC_TXIM_BITS;
  hw->imsc |= UART_UARTIMSC_RXIM_BITS;
  sleep_ms(90);
  hw->imsc = 0;
  bool ok = !failed && refills == 2 && sent == 3 * sizeof(reply) &&
            !(hw->fr & UART_UARTFR_BUSY_BITS);
  uart_puts(uart0, ok ? "ok" : "FAIL");
  for (;;) __wfi();
}
