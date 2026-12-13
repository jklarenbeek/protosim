/* XIAO RP2040 expansion base. D2 is GPIO28, D8/D9/D10 use SPI0. */
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/sync.h"
#include "hardware/watchdog.h"
#include "hardware/uart.h"

#define CS 28
static void select_card(bool on) { gpio_put(CS, !on); }
static uint8_t transfer(uint8_t byte) {
  uint8_t in;
  spi_write_read_blocking(spi0, &byte, &in, 1);
  return in;
}
static void fast_spi(void) { spi_set_baudrate(spi0, 4000000); }
static void put_serial(char c) { uart_putc_raw(uart0, c); }
#include "../../circuits/card.h"

int main(void) {
  stdio_init_all();
  gpio_init(CS);
  select_card(false);
  gpio_set_dir(CS, GPIO_OUT);
  spi_init(spi0, 250000);
  for (int i = 2; i <= 4; i++)
    gpio_set_function(i, GPIO_FUNC_SPI);
  if (!load_card()) message("SD unavailable\r\n");
  uart_tx_wait_blocking(uart0);
  if (!watchdog_caused_reboot()) {
    watchdog_enable(18, true);
    for (;;)
      tight_loop_contents();
  }
  for (;;)
    __wfi();
}
