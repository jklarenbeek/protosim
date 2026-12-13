/* Keep the pinned source intact and reuse its private transfer routines.
   Dispatch here, inside cpu_step(), so interrupt entry, IT, instruction
   counting and timing all follow the normal Thumb-2 path. */
#include "thumb32.h"
#include "bramble_exclusive.h"
#define thumb32_step bramble_thumb32_step
#include "thumb32.c"
#undef thumb32_step

void sim_exclusive_clear(int core) {
  exclusive_monitor[core].valid = 0;
}

/* Protosim steps one core at a time. Completing a store and revoking
   conflicting reservations happen together before the next instruction.
   Even a store of the original value breaks a reservation. */
void sim_exclusive_write(uint32_t addr, unsigned width) {
  for (int c = 0; c < NUM_CORES; ++c) {
    if (exclusive_monitor[c].valid && exclusive_monitor[c].addr - addr < width)
      sim_exclusive_clear(c);
  }
}

/* The SDK uses LDAEXB/STREXB/STLB for its RP2350 spinlocks. Bramble's
   byte handler forces some loads to zero and always reports success.
   Match the complete byte encodings, including high status registers. */
static int byte_transfer(uint16_t upper, uint16_t lower) {
  unsigned rn = upper & 15u, rt = lower >> 12, op = lower & 0xfffu;
  if (rn == 15 || rt == 13 || rt == 15) return 0;
  uint32_t addr = cpu.r[rn];
  exclusive_monitor_t *monitor = &exclusive_monitor[get_active_core()];
  if (upper & 0x10u) {
    if (op != 0xf4f && op != 0xfcf && op != 0xf8f) return 0;
    cpu.r[rt] = mem_read8(addr);
    if (op != 0xf8f) { /* LDREXB / LDAEXB reserve, LDAB only reads */
      monitor->addr = sim_sram_address(addr);
      monitor->valid = 1;
    }
  } else if (op == 0xf8f) { /* STLB */
    mem_write8(addr, (uint8_t)cpu.r[rt]);
  } else {
    unsigned rd = lower & 15u;
    if ((op & 0xff0u) != 0xf40 && (op & 0xff0u) != 0xfc0) return 0;
    if (rd == 13 || rd == 15 || rd == rn || rd == rt) return 0;
    /* STREXB and STLEXB consume the local reservation on either result.
       Only a successful store reaches the bus and affects other cores. */
    int success = monitor->valid && monitor->addr == sim_sram_address(addr);
    monitor->valid = 0;
    if (success) mem_write8(addr, (uint8_t)cpu.r[rt]);
    cpu.r[rd] = success ? 0 : 1;
  }
  return 1;
}

/* The SDK alarm handler saves D8, then loads a 64-bit literal. S0..S31
   and D0..D15 share storage. imm8 counts 32-bit words for both forms. */
static int vfp_transfer(uint32_t pc, uint16_t upper, uint16_t lower) {
  if ((lower & 0x0e00u) != 0x0a00u) return 0; /* CP10 or CP11 */
  if ((upper & 0xff3fu) == 0xed1fu) { /* VLDR literal, either sign */
    cpu.r[15] = (pc + 4) & ~3u;
    thumb32_vfp_exec(pc, upper, lower);
  } else {
    unsigned op = upper & 0xffbfu; /* ignore D */
    if (op != 0xed2d && op != 0xecbd) return 0; /* VPUSH / VPOP */
    unsigned d = (upper >> 6) & 1u, vd = lower >> 12;
    unsigned dbl = lower & 0x100u;
    unsigned first = dbl ? 2 * (16 * d + vd) : 2 * vd + d;
    unsigned words = lower & 0xffu;
    if (!words || first + words > 32 || (dbl && (words & 1u))) return 0;
    int pop = op == 0xecbd;
    uint32_t base = pop ? cpu.r[13] : cpu.r[13] - 4 * words;
    for (unsigned i = 0; i < words; i++) {
      if (pop) vfp_regs.s[first + i] = mem_read32(base + 4 * i);
      else mem_write32(base + 4 * i, vfp_regs.s[first + i]);
    }
    cpu.r[13] = pop ? base + 4 * words : base;
  }
  cpu.r[15] = pc + 4;
  pc_updated = 1;
  return 1;
}

static int32_t signed_halfword(uint32_t value, unsigned top) {
  int32_t half = (int32_t)(top ? value >> 16 : value & 0xffffu);
  return half < 0x8000 ? half : half - 0x10000;
}

/* Pico SDK gpio_coproc.h uses CP0 on the M33. Route the transfers through
   SIO so the latches, readback and edge interrupts also work when firmware
   mixes coprocessor and memory-mapped accesses. Both words of a pair
   complete before the next core step or pin observation. */
static int m33_gpio_transfer(uint16_t upper, uint16_t lower) {
  unsigned rt = lower >> 12, rt2 = upper & 15u, reg = lower & 15u;
  unsigned read = upper & 0x10u, bank = reg & 1u, op;
  int pair = (upper & 0xffe0u) == 0xec40u; /* MCRR / MRRC */
  if ((lower & 0x0f00u) || rt == 13 || rt == 15) return 0;
  if (pair) {
    if (bank || rt2 == 13 || rt2 == 15 || (read && rt == rt2)) return 0;
    op = (lower >> 4) & 15u;
  } else { /* MCR / MRC with CRn=0 and opc2=0 */
    if ((upper & 0xff0fu) != 0xee00u || (lower & 0xf0u) != 0x10u) return 0;
    op = (upper >> 5) & 7u;
  }

  uint32_t base;
  switch (reg & ~1u) {
    case 0: base = SIO_GPIO_OUT; break;
    case 4: base = SIO_BASE_GPIO + 0x30; break; /* RP2350 OE */
    case 8:
      if (!read) return 0;
      base = SIO_GPIO_IN;
      break;
    default: return 0;
  }
  if (read) {
    if (op) return 0;
    cpu.r[rt] = mem_read32(base + bank * 4);
    if (pair) cpu.r[rt2] = mem_read32(base + 4);
    return 1;
  }

  /* CP0 orders operations as PUT, XOR, SET, CLR. SIO puts XOR last. */
  static const uint8_t offset[] = {0, 24, 8, 16};
  uint32_t value = cpu.r[rt];
  if (op < 4) {
    mem_write32(base + offset[op] + bank * 4, value);
    if (pair) mem_write32(base + offset[op] + 4, cpu.r[rt2]);
    return 1;
  }
  if (op < 8) { /* bit number, optionally followed by a one-bit value */
    if (bank || (!pair && op == 4)) return 0;
    if (value >= NUM_GPIO_PINS) return 1;
    unsigned bit = pair ? cpu.r[rt2] & 1u : 1;
    if (op == 4) op = bit ? 2 : 3;
    else if (!bit) return 1;
    bank = value >> 5;
    value = 1u << (value & 31u);
  } else { /* indexed 32-bit mask */
    if (op >= 12) return 0;
    bank = cpu.r[rt2];
    if (bank > 1) return 1;
  }
  mem_write32(base + offset[op & 3u] + bank * 4, value);
  return 1;
}

/* Three Thumb-2 register operations used by GCC and newlib. Bramble
   otherwise treats SMULxy and REV16.W as loads into PC and uses the
   flag-update bit as part of the register shift type. */
static int m33_register_op(uint16_t upper, uint16_t lower) {
  unsigned rn = upper & 15u, rm = lower & 15u, rd = (lower >> 8) & 15u;
  if (rn == 13 || rn == 15 || rm == 13 || rm == 15 || rd == 13 || rd == 15) return 0;

  if ((upper & 0xfff0u) == 0xfb10u && (lower & 0xf0c0u) == 0xf000u) {
    /* SMULxy T1. Ra=15 selects the non-accumulating form.
       Bits 5 and 4 select the top halves of Rn and Rm independently. */
    int32_t n = signed_halfword(cpu.r[rn], lower & 0x20u);
    int32_t m = signed_halfword(cpu.r[rm], lower & 0x10u);
    cpu.r[rd] = (uint32_t)(n * m);
  } else if ((upper & 0xfff0u) == 0xfa90u && (lower & 0xf0f0u) == 0xf090u && rn == rm) {
    /* REV16 T2 encodes the source twice. Swap within each halfword. */
    uint32_t m = cpu.r[rm];
    cpu.r[rd] = ((m & 0x00ff00ffu) << 8) | ((m & 0xff00ff00u) >> 8);
  } else if ((upper & 0xff80u) == 0xfa00u && (lower & 0xf0f0u) == 0xf000u) {
    /* LSL, LSR, ASR and ROR by the low byte of Rm. Only S updates NZC. */
    int carry;
    uint32_t result = t32_shift_c(cpu.r[rn], (upper >> 5) & 3u, cpu.r[rm] & 255u, &carry);
    cpu.r[rd] = result;
    if (upper & 0x10u) {
      update_nz_flags(result);
      cpu.xpsr = (cpu.xpsr & ~FLAG_C) | (carry ? FLAG_C : 0);
    }
  } else {
    return 0;
  }
  return 1;
}

int thumb32_step(uint32_t pc, uint16_t upper, uint16_t lower) {
  if (membus_rp2350_mode &&
      (((upper & 0xfe00u) == 0xfa00u && m33_register_op(upper, lower)) ||
       ((upper & 0xfc00u) == 0xec00u && m33_gpio_transfer(upper, lower)))) {
    cpu.r[15] = pc + 4;
    pc_updated = 1;
    return 1;
  }

  if (membus_rp2350_mode && (upper & 0xfe00u) == 0xec00u && vfp_transfer(pc, upper, lower))
    return 1;

  if (membus_rp2350_mode && upper == 0xf3bf && lower == 0x8f2f)
    sim_exclusive_clear(get_active_core()); /* CLREX, advance as a barrier below */

  if (membus_rp2350_mode && (upper & 0xffe0u) == 0xe8c0u && byte_transfer(upper, lower)) {
    cpu.r[15] = pc + 4;
    pc_updated = 1;
    return 1;
  }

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
