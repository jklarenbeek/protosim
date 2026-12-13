/* SPI0, I2C0 and UART0 on both Pico targets. */
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "hardware/i2c.h"
#include "hardware/uart.h"
#include "hardware/sync.h"

static int read_at(uint8_t index) {
  uint8_t data;
  if (i2c_write_blocking(i2c0, 0x50, &index, 1, true) != 1 ||
      i2c_read_blocking(i2c0, 0x50, &data, 1, false) != 1)
    return -1;
  return data;
}

int main(void) {
  stdio_init_all();
  uart_putc_raw(uart0, 'U');
  if (uart_getc(uart0) != 'U') return 1;
  spi_init(spi0, 1000000);
  uint8_t out = 0x96, in;
  if (spi_write_read_blocking(spi0, &out, &in, 1) != 1 || in != 0x69) return 1;
  uart_putc_raw(uart0, 'S');
  uart_tx_wait_blocking(uart0);
  i2c_init(i2c0, 100000);
  if (read_at(1) != 34) return 1;
  uint8_t pair[] = {1, 0x5a};
  if (i2c_write_blocking(i2c0, 0x50, pair, 2, false) != 2 || read_at(1) != 0x5a) return 1;
  uart_putc_raw(uart0, 'I');
  for (;;)
    __wfi();
}
