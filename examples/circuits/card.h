/* Shared SPI lesson for the two simulated expansion boards. The caller
 * provides select_card(), transfer(), fast_spi() and put_serial().
 * Use one sector of RAM. Only write the synthetic card with our demo CID,
 * partition and file. This is a simulator exercise, not a filesystem driver. */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static uint8_t sector[512];

static void message(const char *text) {
  while (*text)
    put_serial(*text++);
}
static uint8_t next_byte(void) { return transfer(0xff); }
static void end_command(void) {
  select_card(false);
  next_byte();
}
static uint8_t command(uint8_t cmd, uint32_t arg) {
  end_command();
  select_card(true);
  next_byte();
  transfer(0x40 | cmd);
  for (int i = 3; i >= 0; i--)
    transfer((uint8_t)(arg >> (i * 8)));
  transfer(cmd == 0 ? 0x95 : cmd == 8 ? 0x87 : 0xff);
  for (int i = 0; i < 10; i++) {
    uint8_t r = next_byte();
    if (!(r & 128)) return r;
  }
  return 0xff;
}
static bool receive(unsigned count) {
  for (unsigned j = 0; j < 128; j++) {
    if (next_byte() != 0xfe) continue;
    for (unsigned i = 0; i < count; i++)
      sector[i] = next_byte();
    next_byte();
    next_byte();
    end_command();
    return true;
  }
  return false;
}
static bool read_block(uint32_t lba) { return !command(17, lba) && receive(sizeof sector); }
static bool write_block(uint32_t lba) {
  if (command(24, lba)) return false;
  next_byte();
  transfer(0xfe);
  for (unsigned i = 0; i < sizeof sector; i++)
    transfer(sector[i]);
  next_byte();
  next_byte();
  if ((next_byte() & 31) != 5) return false;
  for (unsigned j = 0; j < 256; j++) {
    if (next_byte() == 0xff) {
      end_command();
      return true;
    }
  }
  return false;
}
static uint32_t get32(unsigned pos) {
  uint32_t v = 0;
  for (int i = 3; i >= 0; --i)
    v = (v << 8) | sector[pos + i];
  return v;
}

static bool load_card(void) {
  select_card(false);
  for (int i = 0; i < 10; i++)
    next_byte();
  if (command(0, 0) != 1 || command(8, 0x1aa) != 1) return false;
  next_byte();
  next_byte();
  if (next_byte() != 1 || next_byte() != 0xaa) return false;
  for (int i = 0; i < 32; i++) {
    if (command(55, 0) != 1) return false;
    if (!command(41, 0x40000000UL)) break;
  }
  if (command(58, 0) || (next_byte() & 0xc0) != 0xc0) return false;
  next_byte();
  next_byte();
  next_byte();
  end_command();
  fast_spi();
  if (command(10, 0) || !receive(16) || memcmp(sector + 1, "PSSIMSD", 7)) return false;
  if (!read_block(0) || sector[450] != 12) return false;
  uint32_t boot = get32(454);
  if (boot != 2048 || !read_block(boot) || memcmp(sector + 82, "FAT32   ", 8)) return false;
  uint8_t cluster_size = sector[13];
  uint32_t root = boot + (get32(14) & 0xffff) + sector[16] * get32(36);
  if (root != 18464 || cluster_size != 8 || !read_block(root)) return false;
  if (memcmp(sector + 32, "DEMO    TXT", 11) || (get32(58) & 0xffff) != 3) return false;
  unsigned size = (unsigned)get32(60);
  uint32_t file = root + cluster_size;
  if (size > sizeof sector || !read_block(file)) return false;
  message("DEMO.TXT ");
  for (unsigned i = 0; i < size; i++)
    put_serial(sector[i]);
  message("\r\n");
  // The last ASCII digit is the play counter. Read back the committed data.
  if (size && sector[size - 1] >= '0' && sector[size - 1] <= '9') {
    uint8_t counter = sector[size - 1] == '9' ? '0' : sector[size - 1] + 1;
    sector[size - 1] = counter;
    if (!write_block(file)) {
      end_command();
      message("SD write rejected\r\n");
    } else {
      if (!read_block(file) || sector[size - 1] != counter) return false;
      message("SD verified ");
      put_serial(counter);
      message("\r\n");
    }
  }
  return true;
}
