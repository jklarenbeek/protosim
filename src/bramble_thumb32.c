/* Keep the pinned source intact and reuse its private transfer routine.
   Dispatch here, inside cpu_step(), so interrupt entry, IT, instruction
   counting and timing all follow the normal Thumb-2 path. */
#include "thumb32.h"
#define thumb32_step bramble_thumb32_step
#include "thumb32.c"
#undef thumb32_step

int thumb32_step(uint32_t pc, uint16_t upper, uint16_t lower) {
  /* LDRD/STRD T1: 1110 100P U1WL Rn. P or W must be set, leaving
     exclusive, acquire/release and table branch encodings to Bramble.
     Its register-list heuristic mistakes STRD Rt,Rt for STM, and its
     halfword heuristic mistakes imm8=0x9f for an acquire/release. */
  if ((upper & 0xfe40u) == 0xe840u && (upper & 0x0120u) && membus_rp2350_mode) {
    unsigned rn = upper & 15u, rt = lower >> 12, rt2 = (lower >> 8) & 15u;
    unsigned load = upper & 0x10u, writeback = upper & 0x20u;
    /* Leave literals and reserved operand combinations to the decoder. */
    if (rn != 15 && rt != 13 && rt != 15 && rt2 != 13 && rt2 != 15 &&
        (!load || rt != rt2) && (!writeback || (rn != rt && rn != rt2))) {
      cpu.r[15] = (pc + 4) & ~1u;
      pc_updated = 1;
      t32_ldrd_strd(pc, upper, lower);
      return 1;
    }
  }
  return bramble_thumb32_step(pc, upper, lower);
}
