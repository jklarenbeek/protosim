/* RP2350 Arm. Instructions from the layout and strlen paths of the
   Protoduino terminal demo. Keep the walk bounded even on a bad link. */
#include <stdio.h>
#include "pico/stdlib.h"

/* CMP starts with Z and C set. Read NZCV before the compiler can change it. */
#define CHECK_SHIFT(op, value, count, expected, nzcv) do {                  \
  uint32_t result, flags;                                                  \
  __asm__ volatile ("cmp %2, %2\n" #op ".w %0, %2, %3\n" "mrs %1, apsr"     \
                    : "=r"(result), "=r"(flags)                            \
                    : "r"((uint32_t)(value)), "r"((uint32_t)(count))       \
                    : "cc");                                              \
  if (result != (expected) || flags >> 28 != (nzcv)) return "FAIL " #op;  \
} while (0)

static const char *check_layout(void) {
  /* The root's children have indices 1, 3 and 6. Each record occupies
     28 bytes and its next sibling is at offset three. */
  static const uint8_t tree[7][28] = {[1][3] = 3, [3][3] = 6, [6][3] = 255};
  static const uint8_t next[] = {3, 6, 255};
  unsigned index = 1;
  for (unsigned i = 0; i < sizeof next; ++i) {
    __asm__ volatile ("rsb %0, %0, %0, lsl #3\n"
                      "add.w %0, %1, %0, lsl #2\n"
                      "ldrb %0, [%0, #3]\n"
                      : "+&r"(index) : "r"(tree) : "memory");
    if (index != next[i]) return "FAIL sibling";
  }

  uint32_t swapped, original;
  __asm__ volatile ("mov r8, %2\n"
                    "rev16.w r8, r8\n"
                    "mov %0, r8\n"
                    "rev16.w %1, r8\n"
                    : "=r"(swapped), "=r"(original) : "r"(0x1234abcdu) : "r8");
  if (swapped != 0x3412cdabu || original != 0x1234abcdu) return "FAIL rev16";

  /* strlen masks the byte before an unaligned one-character string. */
  CHECK_SHIFT(lsr,  0xffffffffu, 24, 0xff, 6);
  CHECK_SHIFT(lsls, 0x40000000u,  1, 0x80000000u, 8);
  CHECK_SHIFT(lsrs, 0x80000000u, 32, 0, 6);
  CHECK_SHIFT(lsrs, 0x80000000u, 33, 0, 4);
  CHECK_SHIFT(asrs, 0x80000000u, 33, 0xffffffffu, 10);
  CHECK_SHIFT(rors, 0x12345678u,  8, 0x78123456u, 0);
  CHECK_SHIFT(rors, 0x80000005u, 32, 0x80000005u, 10);
  CHECK_SHIFT(lsls, 0x1234, 256, 0x1234, 2);
  return "layout operations ok";
}

int main(void) {
  stdio_init_all();
  puts(check_layout());
  for (;;) tight_loop_contents();
}
