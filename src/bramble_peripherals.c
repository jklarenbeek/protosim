/* The Arm memory bus calls these adapters before Bramble selects an
   RP2040 peripheral or strips the RP2350 atomic alias bits. */
#include "emulator.h"
#include "clocks.h"
#include "bramble_pwm.h"
#include "bramble_spi.h"
#include "timer.h"
#include "rp2350_rv/rp2350_memmap.h"
#include "rp2350_rv/rp2350_periph.h"

static uint32_t alias_write(uint32_t addr, uint32_t old, uint32_t val) {
  switch (addr & 0x3000u) {
  case 0x1000: return old ^ val;
  case 0x2000: return old | val;
  case 0x3000: return old & ~val;
  default: return val;
  }
}

/* Bramble checks the RP2040 map first. On RP2350 the PSM address
   belongs to CLOCKS and WATCHDOG belongs to PLL_USB. Select their
   shared models via the unambiguous addresses, preserving the alias. */
static uint32_t clock_address(uint32_t addr) {
  if (membus_rp2350_mode) {
    switch (addr & ~0x3fffu) {
    case RP2350_CLOCKS_BASE: return CLOCKS_BASE | (addr & 0x3fffu);
    case RP2350_PLL_USB_BASE: return PLL_USB_BASE | (addr & 0x3fffu);
    }
  }
  return addr;
}

/* The pinned model stops after generator 7 on RP2350. HSTX occupies
   slot 7, so USB and ADC still use slots 8 and 9 of the same arrays. */
static int extra_clock(uint32_t addr) {
  unsigned offset = addr & 0xfffu;
  return membus_rp2350_mode && (addr & ~0x3fffu) == RP2350_CLOCKS_BASE &&
         offset >= 8 * 12 && offset < 10 * 12;
}

uint32_t sim_clocks_read32(uint32_t addr) {
  if (!extra_clock(addr)) return clocks_read32(clock_address(addr));
  unsigned offset = addr & 0xfffu, gen = offset / 12;
  switch (offset % 12) {
  case CLK_CTRL_OFFSET: return clocks_state.clk_ctrl[gen];
  case CLK_DIV_OFFSET: return clocks_state.clk_div[gen];
  case CLK_SELECTED_OFFSET: return 1; /* fixed for non-glitchless clocks */
  default: return 0;
  }
}

void sim_clocks_write32(uint32_t addr, uint32_t val) {
  if (!extra_clock(addr)) {
    uint32_t old_reset = clocks_state.reset;
    clocks_write32(clock_address(addr), val);
    uint32_t pwm = membus_rp2350_mode ? 1u << 16 : 1u << 14;
    uint32_t asserted = clocks_state.reset & ~old_reset;
    if (asserted & pwm) sim_pwm_reset();
    if (asserted) sim_spi_reset(asserted, membus_rp2350_mode);
    return;
  }
  unsigned offset = addr & 0xfffu, gen = offset / 12;
  uint32_t *reg;
  switch (offset % 12) {
  case CLK_CTRL_OFFSET: reg = &clocks_state.clk_ctrl[gen]; break;
  case CLK_DIV_OFFSET: reg = &clocks_state.clk_div[gen]; break;
  default: return;
  }
  *reg = alias_write(addr, *reg, val);
}

/* TIMER0 has LOCKED and SOURCE before INTR..INTS on RP2350 (BR15).
   Map only the implemented registers into the RP2040 timer. */
static uint32_t timer0_address(uint32_t addr) {
  uint32_t offset = addr & 0xfffu;
  if (offset < 0x34) return TIMER_BASE + offset;
  if (offset >= 0x3c && offset <= 0x48) return TIMER_BASE + offset - 8;
  return 0;
}

uint32_t sim_rp2350_read32(rp2350_periph_state_t *state, uint32_t addr) {
  if ((addr & ~0x3fffu) != RP2350_TIMER0_BASE) return rp2350_periph_read32(state, addr);
  uint32_t reg = timer0_address(addr);
  return reg ? timer_read32(reg) : 0;
}

void sim_rp2350_write32(rp2350_periph_state_t *state, uint32_t addr, uint32_t val) {
  if ((addr & ~0x3fffu) != RP2350_TIMER0_BASE) {
    rp2350_periph_write32(state, addr, val);
    return;
  }
  uint32_t reg = timer0_address(addr);
  if (!reg) return;
  /* The SDK sets and clears forced alarms through aliases. Treating a
     clear as a direct write forces the IRQ again on every return.
     INTR and ARMED already take write-one-to-clear masks. */
  if (reg == TIMER_INTE || reg == TIMER_INTF)
    val = alias_write(addr, timer_read32(reg), val);
  timer_write32(reg, val);
}
