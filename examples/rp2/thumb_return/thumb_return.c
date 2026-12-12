/* RP2350 Arm: pin the Thumb-2 return sequence emitted by GCC for small
   functions that spill a single register. A bad PC bit also misaligns
   the next instruction fetch, so the UART verdict never arrives. */
#include <stdio.h>
#include "pico/stdlib.h"

__attribute__((naked, noinline)) static unsigned increment(unsigned value) {
  __asm__ volatile ("push {lr}\n"
                    "adds r0, #1\n"
                    "ldr.w pc, [sp], #4\n");
}

int main(void) {
  stdio_init_all();
  volatile unsigned input = 41;
  printf("thumb return %u\n", increment(input));
  for (;;) tight_loop_contents();
}
