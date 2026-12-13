/* Pico and Pico 2. I2C0 on GP4/GP5. The same renderer runs on the Uno. */
#include "pico/stdlib.h"
#include "hardware/i2c.h"
#include "hardware/uart.h"
#include "hardware/sync.h"
#include "../../weather/station.h"
static void write_bus(uint8_t addr, const uint8_t *bytes, uint8_t count) {
  i2c_write_blocking(i2c0, addr, bytes, count, false);
}
static uint16_t read_temp(void) {
  uint8_t ptr = 0, data[2] = {0};
  i2c_write_blocking(i2c0, 0x48, &ptr, 1, true);
  i2c_read_blocking(i2c0, 0x48, data, 2, false);
  return ((uint16_t)data[0] << 8) | data[1];
}
static void put_serial(char c) { uart_putc_raw(uart0, c); }
static void light(uint8_t bits) {
  gpio_init_mask(7u << 10);
  gpio_set_dir_out_masked(7u << 10);
  gpio_put_masked(7u << 10, (unsigned)bits << 10);
}
int main(void) {
  stdio_init_all();
  i2c_init(i2c0, 400000);
  gpio_set_function(4, GPIO_FUNC_I2C);
  gpio_set_function(5, GPIO_FUNC_I2C);
  weather();
  for (;;)
    __wfi();
}
