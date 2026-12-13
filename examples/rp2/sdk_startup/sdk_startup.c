/* Pico 2, default Pico SDK clock tree, UART0 and alarm pool. A prompt
   alone can appear even when the SDK skipped most of its initializers. */
#include <stdio.h>
#include "pico/stdlib.h"
#include "hardware/clocks.h"
#include "hardware/irq.h"
#include "hardware/structs/pll.h"
#include "hardware/structs/scb.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"

static volatile unsigned hits;
static volatile uint32_t fired;

static void alarm0(void) {
  fired = time_us_32();
  timer0_hw->intr = 1u;
  hits++;
}

/* Exercise the transfers used by the SDK even if a different compiler
   allocates different registers. The first VLDR starts at 2 mod 4. */
static bool transfers(void) {
  uint32_t words[6];
  __asm__ volatile (
      ".balign 4\n"
      "nop\n"
      "vldr d2, 1f\n"
      "vldr d3, 2f\n"
      "vpush {d2-d3}\n"
      "vpop {s11-s14}\n"
      "vstr s11, [%0, #16]\n"
      "vstr s14, [%0, #20]\n"
      "vpush {s11-s14}\n"
      "vpop {d0-d1}\n"
      "vstr d0, [%0]\n"
      "vstr d1, [%0, #8]\n"
      "b 3f\n"
      ".balign 4\n"
      "1: .word 11, 22\n"
      "2: .word 33, 44\n"
      "3:\n"
      : : "r"(words) : "d0", "d1", "d2", "d3", "s11", "s12", "s13", "s14", "memory");
  if (words[0] != 11 || words[1] != 22 || words[2] != 33 || words[3] != 44 ||
      words[4] != 11 || words[5] != 44) return false;

  volatile uint32_t lock[2] = {0x11223300, 0x44556677};
  unsigned status;
  __asm__ volatile ("ldaexb r8, [%1]\n"
                    "strexb r8, %2, [%1]\n"
                    "mov %0, r8\n"
                    : "=r"(status) : "r"(lock), "r"(1) : "r8", "memory");
  return status == 0 && lock[0] == 0x11223301 && lock[1] == 0x44556677;
}

static const char *check_startup(void) {
  if (scb_hw->vtor < SRAM_BASE || scb_hw->vtor >= SRAM_END) return "FAIL RAM vectors";
  if (clock_get_hz(clk_ref) != 12000000 || clock_get_hz(clk_sys) != 150000000 ||
      clock_get_hz(clk_peri) != 150000000 || clocks_hw->clk[clk_sys].selected != 2 ||
      !(pll_usb_hw->cs & PLL_CS_LOCK_BITS) || !pll_usb_hw->fbdiv_int ||
      clocks_hw->clk[clk_usb].selected != 1 || clocks_hw->clk[clk_adc].div != (1u << 16) ||
      !(clocks_hw->clk[clk_usb].ctrl & CLOCKS_CLK_USB_CTRL_ENABLE_BITS) ||
      !(clocks_hw->clk[clk_adc].ctrl & CLOCKS_CLK_ADC_CTRL_ENABLE_BITS))
    return "FAIL clocks";
  if (uart_get_hw(uart0)->ibrd != 81 || uart_get_hw(uart0)->fbrd != 24)
    return "FAIL UART divisor";
  if (!transfers()) return "FAIL alarm transfers";

  /* 23 ten-bit frames at 115200 baud take 1997 us. Wait for the wire,
     since filling the transmit FIFO takes only a few instructions. */
  static const uint8_t frames[] = "UART 115200 baud test\r\n";
  uint32_t start = time_us_32();
  uart_write_blocking(uart0, frames, sizeof(frames) - 1);
  uart_tx_wait_blocking(uart0);
  uint32_t elapsed = time_us_32() - start;
  if (elapsed < 1980 || elapsed > 2020) return "FAIL UART timing";

  /* Keep the SDK's default alarm enabled while claiming alarm 0. */
  irq_set_exclusive_handler(TIMER0_IRQ_0, alarm0);
  irq_set_enabled(TIMER0_IRQ_0, true);
  uint32_t enabled = timer0_hw->inte;
  hw_set_bits(&timer0_hw->inte, 1u);
  if (!enabled || timer0_hw->inte != (enabled | 1u)) return "FAIL enable alias";
  start = time_us_32();
  timer0_hw->alarm[0] = start + 2000;
  while (time_us_32() - start < 2500) tight_loop_contents();
  if (hits != 1 || fired - start < 2000 || fired - start > 2020 ||
      (timer0_hw->ints & 1u)) return "FAIL timer IRQ";
  hw_clear_bits(&timer0_hw->inte, 1u);
  if (timer0_hw->inte != enabled) return "FAIL clear alias";
  hw_xor_bits(&timer0_hw->inte, 1u);
  if (timer0_hw->inte != (enabled | 1u)) return "FAIL XOR alias";
  hw_xor_bits(&timer0_hw->inte, 1u);
  if (timer0_hw->inte != enabled) return "FAIL XOR restore";

  start = time_us_32();
  sleep_ms(2);
  elapsed = time_us_32() - start;
  if (elapsed < 2000 || elapsed > 2050 || hits != 1 || timer0_hw->intf)
    return "FAIL alarm pool";
  return NULL;
}

int main(void) {
  stdio_init_all();
  const char *failure = check_startup();
  if (failure) puts(failure);
  else if (watchdog_caused_reboot()) {
    if (timer1_hw->pause || timer1_hw->armed || timer1_hw->inte) puts("FAIL TIMER1 reset");
    else puts("sdk startup ok");
  } else {
    /* No TIMER1 settings or pending alarms should survive the watchdog. */
    timer1_hw->pause = 1u;
    timer1_hw->alarm[2] = timer1_hw->timerawl + 1u;
    timer1_hw->inte = 4u;
    watchdog_enable(1, true);
  }
  for (;;) __wfi();
}
