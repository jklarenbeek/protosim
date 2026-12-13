/* RP2350 Arm. GCC can use SMULBB for products of narrow table indices. */
#include <stdio.h>
#include "pico/stdlib.h"

static const char *check_multiply(void) {
  unsigned product, control;
  __asm__ volatile ("movs r4, #8\n"
                    "movs r5, #7\n"
                    "mul %0, r5, r4\n"
                    "smulbb %1, r5, r4\n"
                    : "=r"(control), "=r"(product) : : "r4", "r5", "cc");
  if (control != 56 || product != 56) return "FAIL multiply";

  /* Distinct halfwords exercise both signs and the -32768 boundary. */
  const uint32_t x = 0xfffd8000u, y = 0x7ffffff9u;
  int32_t bb, bt, tb, tt;
  __asm__ volatile ("smulbb %0, %4, %5\n"
                    "smulbt %1, %4, %5\n"
                    "smultb %2, %4, %5\n"
                    "smultt %3, %4, %5\n"
                    : "=&r"(bb), "=&r"(bt), "=&r"(tb), "=r"(tt) : "r"(x), "r"(y));
  if (bb != -32768 * -7 || bt != -32768 * 32767 ||
      tb != -3 * -7 || tt != -3 * 32767) return "FAIL signed halves";

  /* Overwrite a high source register. The product is nonzero, but Z
     must stay set so the second instruction is skipped. */
  __asm__ volatile ("mov r8, %1\n"
                    "mov r9, %2\n"
                    "cmp r8, r8\n"
                    "ite eq\n"
                    "smulbbeq r9, r8, r9\n"
                    "smulbbne r9, r8, r8\n"
                    "mov %0, r9\n"
                    : "=r"(product) : "r"(x), "r"(y) : "r8", "r9", "cc");
  if (product != 229376) return "FAIL conditional multiply";
  return "halfword multiply ok";
}

int main(void) {
  stdio_init_all();
  puts(check_multiply());
  for (;;) tight_loop_contents();
}
