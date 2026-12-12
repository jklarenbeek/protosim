/* RP2350 Arm: STRD may store the same register twice. GCC uses this to
   clear adjacent fields such as the two indices of a Protoduino pipe. */
#include <stdio.h>
#include "pico/stdlib.h"

static volatile uint32_t words[162] __attribute__((aligned(8)));

static const char *check_pairs(void) {
  unsigned a, b;
  words[4] = 55;
  words[5] = 66;
  __asm__ volatile ("mov r9, %2\n"
                    "movs r1, #11\n"
                    "movs r2, #22\n"
                    "movs r4, #33\n"
                    "movs r5, #44\n"
                    "strd r1, r2, [r9]\n"
                    "strd r4, r4, [r9, #8]\n"
                    "ldrd r3, r5, [r9, #16]\n"
                    "mov %0, r3\n"
                    "mov %1, r5\n"
                    : "=r"(a), "=r"(b) : "r"(words)
                    : "r1", "r2", "r3", "r4", "r5", "r9", "cc", "memory");
  if (words[0] != 11 || words[1] != 22 || words[2] != 33 || words[3] != 33 ||
      words[4] != 55 || words[5] != 66 || a != 55 || b != 66) {
    printf("words %lu %lu %lu %lu %lu %lu, load %u %u\n",
           words[0], words[1], words[2], words[3], words[4], words[5], a, b);
    return "FAIL adjacent words";
  }

  volatile uint32_t *p = words + 4;
  __asm__ volatile ("cmp %1, %1\n"
                    "ite eq\n"
                    "strdeq %1, %1, [%0, #-8]!\n"
                    "strdne %2, %2, [%0], #8\n"
                    : "+&r"(p) : "r"(77), "r"(88) : "cc", "memory");
  if (p != words + 2 || words[1] != 22 || words[2] != 77 || words[3] != 77 ||
      words[4] != 55) return "FAIL conditional pre-index";

  __asm__ volatile ("strd %1, %1, [%0], #8"
                    : "+&r"(p) : "r"(99) : "memory");
  if (p != words + 4 || words[1] != 22 || words[2] != 99 || words[3] != 99 ||
      words[4] != 55) return "FAIL post-index";

  /* imm8 = 0x9f also occurs in the encoding of halfword acquire/release.
     Use distinct registers here to check that the offset alone is safe. */
  __asm__ volatile ("strd %1, %2, [%0, #636]"
                    : : "r"(words), "r"(111), "r"(222) : "memory");
  if (words[0] != 11 || words[158] || words[159] != 111 || words[160] != 222 ||
      words[161]) return "FAIL large store offset";
  __asm__ volatile ("ldrd %0, %1, [%2, #636]"
                    : "=r"(a), "=r"(b) : "r"(words) : "memory");
  if (a != 111 || b != 222) return "FAIL large load offset";
  return "paired stores ok";
}

int main(void) {
  stdio_init_all();
  puts(check_pairs());
  for (;;) tight_loop_contents();
}
