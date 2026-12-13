/* PWM on the Arm cores. Bramble owns the register file. Keep the active
   TOP and compare values here until the next wrap loads the buffered ones.
   The run loop visits only compare edges and wraps, even during sleep. */
#include <string.h>
#include "emulator.h"
#include "nvic.h"
#include "pwm.h"
#include "bramble_gpio.h"
#include "bramble_irqs.h"
#include "bramble_pwm.h"

enum { PH_RET = 1u << 6, PH_ADV = 1u << 7 };

typedef struct {
  uint32_t cc;
  uint16_t top;
  uint16_t fraction : 15; /* remaining sixteenths of a system clock */
  uint16_t falling : 1;
} slice_clock_t;

static slice_clock_t clocks[PWM_NUM_SLICES];
static uint64_t last;
static unsigned asserted;
uint64_t sim_pwm_next = UINT64_MAX;

void sim_pwm_reset(void) {
  pwm_init();
  memset(clocks, 0, sizeof(clocks));
  sim_pwm_next = UINT64_MAX;
  asserted = 0;
  last = 0;
  sim_gpio_drive_pwm(0);
}

static void signal_wraps(void) {
  unsigned lines = !!((pwm_state.intr & pwm_state.inte[0]) | pwm_state.intf[0]);
  if (membus_rp2350_mode && ((pwm_state.intr & pwm_state.inte[1]) | pwm_state.intf[1]))
    lines |= 2;
  unsigned rising = lines & ~asserted;
  asserted = lines;
  if (rising & 1) nvic_signal_irq(IRQ_PWM_IRQ_WRAP);
  if (rising & 2) sim_nvic_signal_vector(RP2350_IRQ_PWM_WRAP_1);
}

static void latch(unsigned i) {
  clocks[i].cc = pwm_state.slice[i].cc;
  clocks[i].top = pwm_state.slice[i].top;
  if (pwm_state.slice[i].ctr > clocks[i].top) clocks[i].falling = 0;
}

/* In phase-correct mode a period traverses 0..TOP..1. Using one forward
   position avoids a separate event on every change of direction. */
static uint32_t period(const pwm_slice_t *s, const slice_clock_t *c) {
  if (s->ctr > c->top) return 65536; /* CTR written above TOP */
  return (s->csr & PWM_CSR_PH_CORRECT) && c->top ? 2u * c->top : c->top + 1u;
}

static void advance_slice(unsigned i, uint64_t elapsed, uint64_t *outputs) {
  pwm_slice_t *s = &pwm_state.slice[i];
  slice_clock_t *c = &clocks[i];
  if (s->csr & (3u << PWM_CSR_DIVMODE_SHIFT)) return; /* external B input modes */

  uint32_t div = s->div;
  if (div < 16) div += 256 * 16;
  uint64_t units = elapsed * 16 + c->fraction;
  uint64_t ticks = units / div;
  c->fraction = units % div;
  /* The SDK polls the self-clearing phase commands. Retard consumes
     the next divided clock, even if neither output would change. */
  if (s->csr & PH_ADV) {
    ++ticks;
    s->csr &= ~PH_ADV;
  }
  if ((s->csr & PH_RET) && ticks) {
    --ticks;
    s->csr &= ~PH_RET;
  }
  uint32_t length = period(s, c);
  uint32_t pos = c->falling ? length - s->ctr : s->ctr;
  if (ticks >= length - pos) {
    ticks -= length - pos;
    pwm_state.intr |= 1u << i;
    latch(i);
    s->ctr = 0;
    length = period(s, c);
    pos = ticks < length ? ticks : ticks % length;
  } else {
    pos += ticks;
  }
  c->falling = (s->csr & PWM_CSR_PH_CORRECT) && pos > c->top && s->ctr <= c->top;
  s->ctr = c->falling ? length - pos : pos;

  /* The low bank repeats slices 0..7 at GP16. RP2350 additionally
     repeats slices 8..11 at GP40. A is the low halfword on even pins. */
  uint64_t pins = i < 8 ? UINT64_C(0x10001) << (2 * i)
                        : UINT64_C(0x101) << (32 + 2 * (i - 8));
  uint32_t next = s->csr & PH_RET ? pos + 1 : length;
  for (unsigned ch = 0; ch < 2; ++ch, pins <<= 1) {
    uint32_t level = (c->cc >> (16 * ch)) & 0xffff;
    if ((s->ctr < level) ^ ((s->csr >> (2 + ch)) & 1)) *outputs |= pins;
    else *outputs &= ~pins;
    if (level && level <= c->top) {
      if (pos < level && level < next) next = level;
      if (s->csr & PWM_CSR_PH_CORRECT) {
        uint32_t reverse = length - level + 1;
        if (pos < reverse && reverse < next) next = reverse;
      }
    }
  }
  uint64_t due = last + ((next - pos) * div - c->fraction + 15) / 16;
  if (due < sim_pwm_next) sim_pwm_next = due;
}

void sim_pwm_advance(uint64_t now) {
  uint64_t elapsed = now - last;
  last = now;
  sim_pwm_next = UINT64_MAX;
  uint64_t outputs = sim_gpio_pwm_out;
  for (uint32_t mask = pwm_state.en; mask; mask &= mask - 1)
    advance_slice(__builtin_ctz(mask), elapsed, &outputs);
  if (outputs != sim_gpio_pwm_out) sim_gpio_drive_pwm(outputs);
  signal_wraps();
}

static uint32_t enable_offset(void) {
  return membus_rp2350_mode ? PWM2350_G_EN : PWM2040_G_EN;
}

uint32_t sim_pwm_read32(uint32_t offset) {
  if (!membus_rp2350_mode && offset > PWM2040_G_INTS) return 0;
  if (pwm_state.en && (offset >= enable_offset() || offset % 0x14 == PWM_CH_CTR))
    sim_pwm_advance(bramble_now());
  return pwm_read32(offset);
}

void sim_pwm_write32(uint32_t offset, uint32_t val) {
  if (!membus_rp2350_mode && offset > PWM2040_G_INTS) return;
  uint64_t now = bramble_now();
  if (pwm_state.en && now != last) sim_pwm_advance(now);
  uint32_t old = pwm_state.en;
  pwm_write32(offset, val);
  if (offset < enable_offset()) {
    unsigned i = offset / 0x14;
    pwm_slice_t *s = &pwm_state.slice[i];
    switch (offset % 0x14) {
    case PWM_CH_CSR:
      /* EN and the individual CSR enable bits are aliases in both directions. */
      if (s->csr & PWM_CSR_EN) pwm_state.en |= 1u << i;
      else pwm_state.en &= ~(1u << i);
      if (!(s->csr & PWM_CSR_PH_CORRECT)) clocks[i].falling = 0;
      if ((s->csr & (PWM_CSR_EN | PH_ADV)) == PH_ADV) {
        /* A stopped slice can still be clocked by hand. */
        uint64_t outputs = sim_gpio_pwm_out;
        latch(i);
        advance_slice(i, 0, &outputs);
        sim_gpio_drive_pwm(outputs);
      }
      break;
    case PWM_CH_DIV: clocks[i].fraction = 0; break;
    case PWM_CH_CTR: clocks[i].falling = 0; break;
    }
  }
  /* Disable freezes the output and counter. A new enable loads any
     settings written while stopped, including the initial configuration. */
  for (uint32_t mask = pwm_state.en & ~old; mask; mask &= mask - 1)
    latch(__builtin_ctz(mask));
  last = now;
  sim_pwm_advance(now);
}
