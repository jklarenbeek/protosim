/* The Pico SDK links a zero-filled stack reservation into scratch Y.
   Load the same unmodified ELFs as the integration tests, before boot. */
#include <assert.h>
#include <string.h>
#include "devtools.h" /* Includes emulator.h relative to its own directory. */

cpu_state_t cpu;
int detected_arch;
uint32_t emu_flash_size = FLASH_SIZE_MAX;
void emu_flash_size_set(uint32_t size) { emu_flash_size = size; }

static void check(const char *file, size_t extent) {
  const size_t stack = extent - 4096;
  memset(cpu.ram, 0xa5, sizeof(cpu.ram));
  cpu.r[0] = 0x12345678;
  assert(load_elf(file));
  assert(cpu.ram[stack - 1] == 0xa5);
  for (size_t i = 0; i < 2048; ++i) assert(cpu.ram[stack + i] == 0);
  assert(cpu.ram[stack + 2048] == 0xa5);
  assert(cpu.ram[sizeof(cpu.ram) - 4096] == (extent == RAM_SIZE ? 0xa5 : 0));
  assert(cpu.r[0] == 0x12345678);
}

int main(void) {
  _Static_assert(RAM_SIZE == 264 * 1024, "keep the RP2040 map");
  _Static_assert(sizeof(cpu.ram) == 520 * 1024, "reserve the full RP2350 SRAM");
  check("examples/rp2/out/rp2040/uart_echo.elf", RAM_SIZE);
  check("examples/rp2/out/rp2350/uart_echo.elf", RAM_SIZE_RP2350);
  puts("PASS RP2040 and RP2350 ELF stack reservations");
  return 0;
}
