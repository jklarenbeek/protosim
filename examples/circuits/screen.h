/* SSD1306 over hardware TWI. A page at a time avoids a 1 KiB framebuffer. */
#ifndef LAB_SCREEN_H
#define LAB_SCREEN_H
#include <avr/io.h>
static void twi_wait(uint8_t flags) {
  TWCR = _BV(TWINT) | _BV(TWEN) | flags;
  while (!(TWCR & _BV(TWINT))) {
  }
}
static void oled_byte(uint8_t v) {
  TWDR = v;
  twi_wait(0);
}
static void oled_begin(uint8_t mode) {
  twi_wait(_BV(TWSTA));
  oled_byte(0x3c << 1);
  oled_byte(mode);
}
static void oled_end(void) {
  TWCR = _BV(TWINT) | _BV(TWEN) | _BV(TWSTO);
  while (TWCR & _BV(TWSTO)) {
  }
}
static void oled_init(void) {
  TWBR = 12;
  oled_begin(0);
  oled_byte(0x20);
  oled_byte(2);
  oled_byte(0xaf);
  oled_end();
}
static void oled_page(uint8_t page, uint8_t col) {
  oled_begin(0);
  oled_byte(0xb0 | page);
  oled_byte(col & 15);
  oled_byte(0x10 | (col >> 4));
  oled_end();
  oled_begin(0x40);
}
#endif
