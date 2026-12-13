/* CS20. Test SPI framing and sector boundaries without an MCU adapter. */
#include "sdcard.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static cs_sd card;
static uint8_t x(uint8_t v) { return cs_sd_byte(&card, v); }
static uint8_t read_byte(void) { return x(0xff); }
static uint8_t command(uint8_t cmd, uint32_t arg, uint8_t crc) {
  x(cmd | 0x40);
  for (int j = 3; j >= 0; j--)
    x(arg >> (8 * j));
  x(crc);
  if (cmd == 12) assert(read_byte() == 0xff);
  return read_byte();
}
static void fill(uint8_t token, uint8_t b, uint8_t response) {
  x(token);
  for (int i = 0; i < SD_BYTES; i++)
    x(b);
  x(0);
  x(0);
  assert(read_byte() == response);
  if (response == 5) {
    assert(!read_byte() && !read_byte());
    assert(read_byte() == 0xff);
  }
}
static void expect(int n, uint8_t b) {
  assert(read_byte() == 0xfe);
  for (int i = 0; i < n; i++)
    assert(read_byte() == b);
  read_byte();
  read_byte();
}

int main(void) {
  assert(command(0, 0, 0xff) == 9);
  assert(command(0, 0, 0x95) == 1);
  assert(command(8, 0x1aa, 0x87) == 1);
  assert(!read_byte() && !read_byte() && read_byte() == 1 && read_byte() == 0xaa);
  assert(command(17, 0, 1) == 1);
  assert(command(55, 0, 1) == 1);
  cs_sd_release(&card);
  assert(command(41, 0x40000000, 1) == 0);
  assert(command(58, 0, 1) == 0 && read_byte() == 0xc0);
  cs_sd_release(&card);
  assert(command(16, 123, 1) == 0x40);
  assert(command(17, SD_SECTORS, 1) == 0x20);
  assert(command(24, SD_SECTORS, 1) == 0x20);
  assert(!command(9, 0, 1) && read_byte() == 0xfe);
  uint8_t csd[16];
  for (int i = 0; i < 16; ++i)
    csd[i] = read_byte();
  assert(csd[0] == 0x40 && 1024u * (1u + (csd[8] << 8) + csd[9]) == SD_SECTORS);
  cs_sd_release(&card);
  assert(!command(25, 33, 1));
  fill(0xfc, 0xaa, 5);
  fill(0xfc, 0x55, 5);
  x(0xfd);
  assert(!command(18, 33, 1));
  expect(512, 0xaa);
  expect(512, 0x55);
  assert(!command(12, 0, 1));
  assert(!command(24, 33, 1));
  x(0xfe);
  for (int i = 0; i < 513; i++)
    x(0); // deselect before final CRC byte
  cs_sd_release(&card);
  assert(!command(17, 33, 1));
  expect(512, 0xaa);
  card.read_only = true;
  assert(!command(24, 33, 1));
  fill(0xfe, 0, 0x0d);
  assert(!command(13, 0, 1) && read_byte() == 0x20);
  card.read_only = false;
  assert(!command(59, 1, 1));
  assert(command(24, 0, 0xff) == 8);
  assert(!command(24, 0, 0x6f));
  fill(0xfe, 0xff, 0x0b); // bad data CRC
  assert(!command(24, 0, 0x6f));
  fill(0xfe, 0, 5); // CRC16 of zero-filled sector
  assert(card.media.used == 3);
  uint8_t data[512] = {42};
  for (unsigned i = 3; i < CS_SD_BLOCKS; i++)
    assert(cs_sd_write(&card.media, 1000 + i, data));
  assert(!cs_sd_write(&card.media, 20, data));
  assert(cs_sd_write(&card.media, 33, data));
  cs_sd_read(&card.media, 33, data);
  assert(data[0] == 42);
  puts("PASS SDHC commands, multi-block, atomicity, CRC and sparse storage");
}
