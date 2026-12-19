/*
    backend_bramble.c
    The Bramble backend: the RP2040 (Cortex-M0+) and the RP2350 (Cortex-M33),
    from UF2 or ELF, on the emulator in libraries/bramble.

    Bramble is an application: its parts are linked in here without its
    main(), and this file is the run loop around them. What it adds:
      - the shared options of protosim (pins, ADC, UART files, run time)
      - time that keeps going on across a watchdog reboot
      - the watchdog counting on the Arm cores (Bramble ticks it only for
        RISC-V)
      - --warp: while every core sleeps, time jumps to the next thing that
        can wake one, instead of one cycle a step
      - the share of time asleep
    The RISC-V cores of the RP2350 are not served yet.
 */

#include <stdint.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "emulator.h"
#include "bramble_gpio.h"
#include "bramble_timers.h"
#include "uart.h"
#include "adc.h"
#include "nvic.h"
#include "bramble_irqs.h"
#include "clocks.h"
#include "rom.h"
#include "spi.h"
#include "i2c.h"
#include "bramble_pwm.h"
#include "dma.h"
#include "pio.h"
#include "usb.h"
#include "devtools.h"
#include "rp2350_arm/m33_cpu.h"
#include "rp2350_rv/picobin.h"

#include "sim.h"
#include "pty_line.h"
#include "protosim_plugin.h"
#include "version.h"

/* the shared options and services, from the driver or the plugin loader */
static const protosim_host_t *host;

/* ═══════════════════════════════════════════════════════════════
   Options
   ═══════════════════════════════════════════════════════════════ */

static const char *chip = NULL; /* rp2040 | rp2350; NULL: by the file */
static int skew[2] = {1, 1};    /* steps of core 0 and of core 1 in turn */
static uint32_t mhz = 0;        /* 0: 125 on the RP2040, 150 on the RP2350 */
static int is_m33 = 0;
uint8_t sim_basepri[NUM_CORES];
static int headless = 1;

static int bramble_probe(const char *path) {
  size_t n = strlen(path);
  if (n > 4 && !strcmp(path + n - 4, ".uf2")) return 1;
  FILE *fp = fopen(path, "rb");
  if (!fp) return 0;
  unsigned char h[20] = {0};
  size_t got = fread(h, 1, sizeof(h), fp);
  fclose(fp);
  if (got != sizeof(h)) return 0;
  /* UF2: "UF2\n" and its second magic */
  if (h[0] == 'U' && h[1] == 'F' && h[2] == '2' && h[3] == '\n') return 1;
  /* an ELF file for Arm (40) */
  return h[0] == 0x7f && h[1] == 'E' && h[2] == 'L' && h[3] == 'F' && h[18] == 40 && h[19] == 0;
}

static int bramble_arg(int *ip, int argc, char **argv) {
  int i = *ip;
  const char *a = argv[i];
  if (!strcmp(a, "-m") && i + 1 < argc) {
    chip = argv[++i];
    if (strcmp(chip, "rp2040") && strcmp(chip, "rp2350")) {
      fprintf(stderr, "ERROR: -m %s: Bramble runs rp2040 and rp2350 (Arm cores)\n", chip);
      return -1;
    }
  } else if (!strcmp(a, "--core-skew") && i + 1 < argc) {
    if (sscanf(argv[++i], "%d:%d", &skew[0], &skew[1]) != 2 || skew[0] < 1 || skew[1] < 1 || skew[0] > 1000 || skew[1] > 1000) {
      fprintf(stderr, "ERROR: --core-skew %s: <steps of core 0>:<steps of core 1>, 1 to 1000\n", argv[i]);
      return -1;
    }
  } else if (!strcmp(a, "-f") && i + 1 < argc) {
    uint32_t hz = (uint32_t)strtoul(argv[++i], NULL, 10);
    if (hz < 1000000 || hz % 1000000) {
      fprintf(stderr, "ERROR: -f %s: Bramble counts whole MHz\n", argv[i]);
      return -1;
    }
    mhz = hz / 1000000;
  } else {
    return 0;
  }
  *ip = i;
  return 1;
}

static int bramble_supports(const char *option) {
  /* no supply measurement, and UARTs in place of a line on two pins */
#ifndef _WIN32
  if (!strcmp(option, "--wait-tcp")) return 0;
#endif
  return strcmp(option, "--soft-uart") && strcmp(option, "--vcc");
}

/* ═══════════════════════════════════════════════════════════════
   Time
   ═══════════════════════════════════════════════════════════════ */

static sim_cycles_t base_cycles; /* before the last reboot */

static sim_cycles_t local_cycles(void) {
  return timer_state.time_us * timing_config.cycles_per_us + timing_config.cycle_accumulator;
}

static uint32_t bramble_hz(void) { return timing_config.cycles_per_us * 1000000u; }
sim_cycles_t bramble_now(void) { return base_cycles + local_cycles(); }

/* the timers of the shared options: a function and a parameter, as simavr
   knows them; registering a pair again moves it */
typedef struct {
  sim_cycles_t due;
  sim_timer_fn fn;
  void *param;
  int on;
} timer_t_;

#define MAX_TIMERS 128
static timer_t_ timers[MAX_TIMERS];
static int n_timers;
static sim_cycles_t next_due = UINT64_MAX;

static void recompute_next(void) {
  next_due = UINT64_MAX;
  for (int i = 0; i < n_timers; i++)
    if (timers[i].on && timers[i].due < next_due) next_due = timers[i].due;
}

static void bramble_timer(sim_cycles_t in, sim_timer_fn fn, void *param) {
  timer_t_ *t = NULL;
  for (int i = 0; i < n_timers && !t; i++)
    if (timers[i].fn == fn && timers[i].param == param) t = &timers[i];
  for (int i = 0; i < n_timers && !t; i++)
    if (!timers[i].on) t = &timers[i];
  if (!t) {
    if (n_timers == MAX_TIMERS) {
      fprintf(stderr, "ERROR: too many timers\n");
      exit(1);
    }
    t = &timers[n_timers++];
  }
  t->fn = fn;
  t->param = param;
  t->due = bramble_now() + (in ? in : 1);
  t->on = 1;
  if (t->due < next_due) next_due = t->due;
}

static void run_timers(void) {
  sim_cycles_t now = bramble_now();
  while (next_due <= now) {
    timer_t_ *t = NULL;
    for (int i = 0; i < n_timers; i++)
      if (timers[i].on && timers[i].due <= now && (!t || timers[i].due < t->due)) t = &timers[i];
    if (!t) break;
    t->on = 0;
    sim_timer_fn fn = t->fn;
    void *param = t->param;
    sim_cycles_t next = fn(t->due, param);
    if (next) {
      /* the callback may have registered itself again meanwhile */
      int again = 0;
      for (int i = 0; i < n_timers; i++)
        if (timers[i].on && timers[i].fn == fn && timers[i].param == param) again = 1;
      if (!again) {
        t->fn = fn;
        t->param = param;
        t->due = next > now ? next : now + 1;
        t->on = 1;
      }
    }
    recompute_next();
  }
}

#define MAX_RESET_HOOKS 8
static void (*reset_hooks[MAX_RESET_HOOKS])(void);
static int n_reset_hooks;

static void bramble_on_reset(void (*hook)(void)) {
  if (n_reset_hooks < MAX_RESET_HOOKS) reset_hooks[n_reset_hooks++] = hook;
}

/* ═══════════════════════════════════════════════════════════════
   Pins: GP0 to GP29 (GP47 on an RP2350B)
   ═══════════════════════════════════════════════════════════════ */

static int bramble_pin(const char *s, sim_pin_t *pin, const char **end) {
  const char *p = s;
  if ((p[0] == 'G' || p[0] == 'g') && (p[1] == 'P' || p[1] == 'p')) p += 2;
  if (*p < '0' || *p > '9') return -1;
  char *e;
  long n = strtol(p, &e, 10);
  if (n < 0 || n >= NUM_GPIO_PINS) return -1;
  pin->port = 0;
  pin->bit = (int)n;
  if (end) *end = e;
  return 0;
}

static int bramble_has_pin(sim_pin_t pin) { return pin.bit >= 0 && pin.bit < gpio_num_user_pins(); }

static const char *bramble_pin_name(sim_pin_t pin) {
  static char name[8];
  snprintf(name, sizeof(name), "GP%d", pin.bit);
  return name;
}

static void bramble_drive(sim_pin_t pin, int level) { gpio_set_input_pin((uint8_t)pin.bit, (uint8_t)level); }

static int bramble_output(sim_pin_t pin) {
  uint64_t enabled = ((uint64_t)gpio_hi_oe << 32) | gpio_state.gpio_oe | sim_gpio_pwm_mask;
  return ((enabled >> pin.bit) & 1) ? (int)((sim_gpio_levels() >> pin.bit) & 1) : -1;
}

/* an input reads the pull while nothing drives it: on Bramble the input
   level stands apart from the output */
static void bramble_pull(sim_pin_t pin, int level) { gpio_set_input_pin((uint8_t)pin.bit, (uint8_t)level); }

typedef struct {
  int bit;
  void (*fn)(void *param, int level);
  void *param;
} pin_watch_t;

#define MAX_WATCHES 32
static pin_watch_t watches[MAX_WATCHES];
static int n_watches;
static uint64_t watched_mask, last_levels;

static void bramble_watch(sim_pin_t pin, void (*fn)(void *param, int level), void *param) {
  if (n_watches == MAX_WATCHES) {
    fprintf(stderr, "ERROR: too many pin watches (maximum %d)\n", MAX_WATCHES);
    exit(1);
  }
  watches[n_watches++] = (pin_watch_t){pin.bit, fn, param};
  watched_mask |= 1ull << pin.bit;
}

static void check_watches(void) {
  uint64_t now = sim_gpio_levels() & watched_mask;
  uint64_t changed = now ^ last_levels;
  if (!changed) return;
  last_levels = now;
  for (int i = 0; i < n_watches; i++)
    if (changed & (1ull << watches[i].bit)) watches[i].fn(watches[i].param, (int)((now >> watches[i].bit) & 1));
}

/* ═══════════════════════════════════════════════════════════════
   ADC: inputs 0 to 3 on GP26 to GP29, 4 the temperature sensor;
   12 bits of a 3.3 V reference
   ═══════════════════════════════════════════════════════════════ */

static int bramble_analog(int channel, uint32_t mv) {
  if (channel == SIM_ANALOG_TEMP) channel = 4;
  if (channel < 0 || channel >= ADC_NUM_CHANNELS) return -1;
  uint32_t value = mv * 4096u / 3300u;
  adc_set_channel_value((uint8_t)channel, (uint16_t)(value > 4095 ? 4095 : value));
  return 0;
}

/* ═══════════════════════════════════════════════════════════════
   UARTs
   ═══════════════════════════════════════════════════════════════ */

static void (*listeners[2])(uint8_t byte);
static int pty_uart = -1;

/* Bramble's UART functions, renamed when uart.c is built for protosim */
void bramble_uart_write32_hw(int uart_num, uint32_t offset, uint32_t val);
uint32_t bramble_uart_read32_hw(int uart_num, uint32_t offset);

/* Use the SDK's default clk_peri for each chip. -f changes the number
   of simulated core cycles per second, independently of the UART. */
static sim_cycles_t uart_bit_cycles(const uart_state_t *u) {
  uint32_t div64 = (u->ibrd << 6) | (u->fbrd & 0x3F);
  uint32_t peri_hz = is_m33 ? 150000000u : 125000000u;
  return div64 ? (sim_cycles_t)div64 * 16 / 64 * bramble_hz() / peri_hz : 13020;
}

/* The transmit FIFO of a PL011, 32 bytes, sent one frame (10 bits) after
   the other at the baud rate. Bramble sends a byte the moment it is
   written, so that its FIFO was always empty: the full flag never came,
   and a program that refills the FIFO in its transmit interrupt never had
   to (BR21). Here a byte leaves when its frame is over; TXFF, TXFE and BUSY
   follow, and the transmit interrupt is raised when the FIFO drains to its
   trigger level. For the UARTs whose bytes go to a file or the PTY. */
#define TX_FIFO 32
static struct {
  uint8_t byte[TX_FIFO];
  int head, count;
  sim_cycles_t next; /* when the frame on the line is over */
} tx_fifo[2];

static int tx_modelled(int n) { return n >= 0 && n < 2 && (listeners[n] || pty_uart == n); }

/* the transmit interrupt holds while the FIFO is at or below its level */
static int tx_level(const uart_state_t *u) {
  static const int level[8] = {4, 8, 16, 24, 28, 16, 16, 16};
  return level[u->ifls & 7];
}

static void tx_update_irq(int n) {
  uart_state_t *u = &uart_state[n];
  if (tx_fifo[n].count <= tx_level(u)) {
    u->ris |= UART_INT_TX;
    if (u->imsc & UART_INT_TX) nvic_signal_irq(n == 0 ? IRQ_UART0_IRQ : IRQ_UART1_IRQ);
  } else {
    u->ris &= ~UART_INT_TX;
  }
}

static void tx_send(int n) {
  uint8_t b = tx_fifo[n].byte[tx_fifo[n].head];
  tx_fifo[n].head = (tx_fifo[n].head + 1) % TX_FIFO;
  tx_fifo[n].count--;
  if (listeners[n]) listeners[n](b);
  if (pty_uart == n) pty_line_write(b);
}

static void uart_transmit(void) {
  for (int n = 0; n < 2; n++) {
    if (!tx_fifo[n].count) continue;
    sim_cycles_t now = bramble_now();
    if (now < tx_fifo[n].next) continue;
    tx_send(n);
    tx_fifo[n].next = now + 10 * uart_bit_cycles(&uart_state[n]);
    tx_update_irq(n);
  }
}

/* every write to a UART register passes here */
void uart_write32(int uart_num, uint32_t offset, uint32_t val) {
  if (!tx_modelled(uart_num)) {
    bramble_uart_write32_hw(uart_num, offset, val);
    return;
  }
  if (offset == UART_DR) {
    /* a byte for the line, into the FIFO: what does not fit is lost */
    if ((uart_state[uart_num].cr & UART_CR_TXE) && tx_fifo[uart_num].count < TX_FIFO) {
      if (!tx_fifo[uart_num].count) tx_fifo[uart_num].next = bramble_now() + 10 * uart_bit_cycles(&uart_state[uart_num]);
      tx_fifo[uart_num].byte[(tx_fifo[uart_num].head + tx_fifo[uart_num].count) % TX_FIFO] = (uint8_t)val;
      tx_fifo[uart_num].count++;
    }
    tx_update_irq(uart_num);
    return;
  }
  /* Bramble's instant transmitter signals the NVIC inside each register
     write, even on TXIC. Hide only TX there so RX and timeout requests
     still reach the shared IRQ. Then apply TXIM to the paced FIFO. */
  uart_state_t *u = &uart_state[uart_num];
  uint32_t tx_mask = (offset == UART_IMSC ? val : u->imsc) & UART_INT_TX;
  u->imsc &= ~UART_INT_TX;
  if (offset == UART_IMSC) val &= ~UART_INT_TX;
  bramble_uart_write32_hw(uart_num, offset, val);
  u->imsc |= tx_mask;
  tx_update_irq(uart_num);
}

uint32_t uart_read32(int uart_num, uint32_t offset) {
  uint32_t v = bramble_uart_read32_hw(uart_num, offset);
  if (!tx_modelled(uart_num)) return v;
  if (offset == UART_FR) {
    v &= ~(UART_FR_TXFE | UART_FR_TXFF | UART_FR_BUSY);
    if (!tx_fifo[uart_num].count) v |= UART_FR_TXFE;
    else v |= UART_FR_BUSY;
    if (tx_fifo[uart_num].count == TX_FIFO) v |= UART_FR_TXFF;
  }
  return v;
}

/* Bramble's spinlock release, renamed when cpu.c is built for protosim. It
   sets the event register of both cores, which a chip does not: the Pico
   SDK sleeps by releasing a spinlock and then waiting with WFE, and that
   WFE then returned at once, so sleep_ms() never slept (BR9). The SDK sends
   its own SEV where a waiter needs one (lock_internal_spin_unlock_with_notify). */
void bramble_spinlock_release_hw(uint32_t lock_num);

void spinlock_release(uint32_t lock_num) {
  if (lock_num < SPINLOCK_SIZE) spinlocks[lock_num] = 0;
}

static int bramble_uart_send(int uart, uint8_t byte) {
  if (uart < 0 || uart > 1) return 1;
  uart_state_t *u = &uart_state[uart];
  /* a UART that is off, or full, takes it later: Bramble would count an overrun */
  if (!(u->cr & UART_CR_UARTEN) || !(u->cr & UART_CR_RXE) || u->rx_count >= UART_RX_FIFO_SIZE) return 0;
  return uart_rx_push(uart, byte);
}

static void bramble_uart_listen(int uart, void (*fn)(uint8_t byte)) {
  if (uart >= 0 && uart < 2) listeners[uart] = fn;
}

/* The receive timeout of a PL011: bytes that wait in the receive FIFO below
   its trigger level for 32 bit times raise the RT interrupt. Bramble does
   not have it, so that fewer bytes than the level (8 by default) were never
   announced: a typed command did not arrive at a program that reads in its
   interrupt handler (BR20). */
static struct {
  uint32_t head;
  sim_cycles_t since;
} rx_seen[2];

static void uart_receive_timeouts(void) {
  for (int n = 0; n < 2; n++) {
    uart_state_t *u = &uart_state[n];
    if (!u->rx_count) {
      u->ris &= ~UART_INT_RT;
      rx_seen[n].head = u->rx_head;
      continue;
    }
    sim_cycles_t now = bramble_now();
    if (u->rx_head != rx_seen[n].head) {
      rx_seen[n].head = u->rx_head;
      rx_seen[n].since = now;
      continue;
    }
    if (u->ris & UART_INT_RT) continue;
    sim_cycles_t bit = uart_bit_cycles(u);
    if (now - rx_seen[n].since >= 32 * bit) {
      u->ris |= UART_INT_RT;
      if (u->imsc & UART_INT_RT) nvic_signal_irq(n == 0 ? IRQ_UART0_IRQ : IRQ_UART1_IRQ);
    }
  }
}

/* bytes from the PTY wait here until UART0 can take them */
static uint8_t pty_in[256];
static int pty_in_len;

static void poll_pty(void) {
  while (pty_in_len < (int)sizeof(pty_in) && pty_line_read(&pty_in[pty_in_len])) pty_in_len++;
  int sent = 0;
  while (sent < pty_in_len && bramble_uart_send(0, pty_in[sent])) sent++;
  if (sent) {
    memmove(pty_in, pty_in + sent, pty_in_len - sent);
    pty_in_len -= sent;
  }
}

/* ═══════════════════════════════════════════════════════════════
   Starting
   ═══════════════════════════════════════════════════════════════ */

/* After any reset core 1 runs the boot ROM: it drains its mailbox, pushes
   a 0 to core 0 and waits for the launch sequence. Bramble puts it there
   only after a reset of core 1 through the PSM, which the Pico SDK 2.x does
   not make before multicore_launch_core1(): core 1 never started (BR8). */
static void core1_in_bootrom(void) { sio_set_core1_reset(0); }

static void reset_m33(void) {
  m33_init_overlay();
  rom_patch_rp2350_arm();
  /* The pinned ROM's Thumb lookup at 0x700 loads the table pointer
     from 0x720. Prepend SR in the gap before its first entry. The SDK
     looks up ROM_FUNC_BOOTROM_STATE_RESET twice at startup. Bramble has no
     corresponding state, so this void function simply returns (BX LR). */
  if (rom_read32(0x720) != 0x740) {
    fprintf(stderr, "Unexpected RP2350 boot ROM lookup table\n");
    exit(1);
  }
  static const uint8_t sr[] = { 'S', 'R', 0, 0, 0x31, 0x07, 0, 0 };
  rom_image[0x730] = 0x70;
  rom_image[0x731] = 0x47;
  memcpy(rom_image + 0x738, sr, sizeof(sr));
  rom_image[0x720] = 0x38;
}

/* what Bramble's main() does before the first instruction; after a
   watchdog reset the watchdog keeps its reason and scratch registers, which
   clocks_init() clears (BR10): clocks_reset() keeps them */
static void reset_runtime_peripherals(int soft) {
  gpio_init();
  timer_init();
  nvic_init();
  memset(sim_basepri, 0, sizeof(sim_basepri));
  rom_init();
  uart_init();
  spi_init();
  i2c_init();
  sim_pwm_reset();
  dma_init();
  pio_init();
  if (soft) clocks_reset(); else clocks_init();
  adc_init();
  usb_init();
  rtc_init();
}

static void bramble_start(const char *path) {
  _Static_assert(sizeof(cpu.ram) == RAM_SIZE_RP2350, "use the shared Bramble SRAM layout");
  cpu_init();
  memset(cpu.flash, 0xFF, FLASH_SIZE_MAX);
  reset_runtime_peripherals(0);

  size_t n = strlen(path);
  int loaded = (n > 4 && !strcmp(path + n - 4, ".elf")) ? load_elf(path) : load_uf2(path);
  if (!loaded) {
    fprintf(stderr, "Cannot load %s\n", path);
    exit(1);
  }

  int arch = loader_detected_arch();
  if (arch == FW_ARCH_RV32) {
    fprintf(stderr, "ERROR: %s is for the RISC-V cores of the RP2350: not served by protosim yet\n", path);
    exit(1);
  }
  /* an ELF file says Arm, not which chip: an RP2350 image carries an
     IMAGE_DEF block in its first 4 KB, an RP2040 image does not */
  picobin_info_t pbi = picobin_scan(cpu.flash, 4096);
  is_m33 = chip ? !strcmp(chip, "rp2350") : (arch == FW_ARCH_ARM_M33 || (pbi.found && pbi.is_rp2350 && !pbi.is_riscv));
  if (!mhz) mhz = is_m33 ? 150 : 125;
  timing_config.cycles_per_us = mhz;
  timing_config.cycle_accumulator = 0;

  if (cpu_has_boot2()) cpu_set_boot2(1);
  dual_core_init();
  cpu_reset_core(CORE0);
  core1_in_bootrom();

  if (is_m33) {
    membus_rp2350_mode = 1;
    gpio_reset(); /* Image detection selected the 48-pin layout after gpio_init(). */
    clocks_reset(); /* RP2350 reset mask, PLL power and 16.16 dividers */
    reset_m33();
    /* Keep the initialized ELF segments and the instruction fetch path
       on the same storage. Only the addressable extent changes. */
    rp2350_sram_ptr = cpu.ram;
    mem_set_ram_ptr(cpu.ram, RAM_BASE, sizeof(cpu.ram));
    static rp2350_periph_state_t m33_periph;
    rp2350_periph_init(&m33_periph, 1);
    membus_rp2350_periph = &m33_periph;
  }
  printf("[BRAMBLE] %s, Cortex-%s at %u MHz: %s\n", is_m33 ? "RP2350" : "RP2040", is_m33 ? "M33" : "M0+", mhz, path);
}

static void bramble_prepare(void) { last_levels = sim_gpio_levels() & watched_mask; }

static void bramble_bridge(void) {
  headless = 0;
  if (pty_line_open('0') < 0) exit(1);
  pty_uart = 0;
}

static void bramble_launch(void) {}

/* ═══════════════════════════════════════════════════════════════
   The run
   ═══════════════════════════════════════════════════════════════ */

/* ═══════════════════════════════════════════════════════════════
   IT blocks of the Cortex-M33 (BR12)

   Bramble decodes IT and keeps its condition, but no instruction is ever
   predicated on it: every instruction of an IT block runs. Thumb-2 code is
   full of them (it cs; movcs r2, #1), and the Pico SDK went wrong in its
   first microsecond on an RP2350. The M33 is stepped here instead, with
   the ITSTATE of the architecture kept per core:
     - IT itself is taken here and not given to Bramble
     - an instruction whose condition fails is passed over
     - a 16-bit instruction in a block does not set the flags, other than
       CMP, CMN and TST (Bramble's MOVS, ADDS, ... always would)
     - an exception taken in a block keeps the state for the return
   ═══════════════════════════════════════════════════════════════ */

typedef struct {
  uint8_t state;      /* ITSTATE: firstcond and mask */
  uint8_t saved[MAX_EXCEPTION_DEPTH];
  uint32_t resume[MAX_EXCEPTION_DEPTH];
  int depth;
} it_core_t;

static it_core_t it_cores[NUM_CORES];

static int cond_passes(uint32_t xpsr, unsigned cond) {
  int n = (xpsr >> 31) & 1, z = (xpsr >> 30) & 1, c = (xpsr >> 29) & 1, v = (xpsr >> 28) & 1;
  switch (cond >> 1) {
  case 0: return (z ^ (cond & 1));
  case 1: return (c ^ (cond & 1));
  case 2: return (n ^ (cond & 1));
  case 3: return (v ^ (cond & 1));
  case 4: return ((c && !z) ^ (cond & 1));
  case 5: return ((n == v) ^ (cond & 1));
  case 6: return ((!z && n == v) ^ (cond & 1));
  default: return 1;
  }
}

static uint32_t fetch16(uint32_t pc) { return mem_read16(pc); }

static int is_32bit(uint32_t hw) { return (hw >> 11) >= 0x1D; }

/* a 16-bit instruction that sets the flags inside an IT block too */
static int sets_flags_in_it(uint32_t hw) {
  return (hw & 0xF800) == 0x2800 ||  /* CMP immediate */
         (hw & 0xFFC0) == 0x4200 ||  /* TST */
         (hw & 0xFFC0) == 0x4280 ||  /* CMP register */
         (hw & 0xFFC0) == 0x42C0 ||  /* CMN */
         (hw & 0xFF00) == 0x4500;    /* CMP high registers */
}

static void it_advance(it_core_t *it) {
  if ((it->state & 0x7) == 0) it->state = 0;
  else it->state = (uint8_t)((it->state & 0xE0) | ((it->state << 1) & 0x1F));
}

/* one instruction of core c, bound */
static void m33_step_core(int c) {
  it_core_t *it = &it_cores[c];
  cpu_bind_context_t ctx;
  if (!cpu_bind_core_context(c, &ctx)) return;

  uint32_t pc = cpu.r[15];
  /* back from an exception taken inside a block */
  if (it->depth && it->resume[it->depth - 1] == pc && cores[c].exception_depth < it->depth + 0) {
    it->depth--;
    it->state = it->saved[it->depth];
  }

  uint32_t hw = fetch16(pc);
  /* A load relative to the PC with the offset subtracted (U=0: F81F, F83F,
     F85F, F91F, F93F) is decoded by Bramble as a register offset; the
     linker's veneer "ldr.w pc, [pc, #-0]" jumped to address 0 (BR14). */
  if ((hw & 0xFE9F) == 0xF81F && (hw & 0x60) != 0x60 && (!it->state || cond_passes(cpu.xpsr, it->state >> 4))) {
    uint32_t lo = fetch16(pc + 2);
    uint32_t rt = lo >> 12, addr = ((pc + 4) & ~3u) - (lo & 0xFFF);
    unsigned size = (hw >> 5) & 3;
    int sign = (hw >> 8) & 1;
    uint32_t v = size == 2 ? mem_read32(addr) : size == 1 ? mem_read16(addr) : mem_read8(addr);
    if (sign) v = size == 1 ? (uint32_t)(int32_t)(int16_t)v : (uint32_t)(int32_t)(int8_t)v;
    if (it->state) it_advance(it);
    if (rt == 15) cpu.r[15] = v & ~1u;
    else {
      cpu.r[rt] = v;
      cpu.r[15] = pc + 4;
    }
    cpu_unbind_core_context(c, &ctx);
    return;
  }
  if ((hw & 0xFF00) == 0xBF00 && (hw & 0xF) != 0 && !it->state) {
    /* IT: the block starts with the next instruction */
    it->state = (uint8_t)(hw & 0xFF);
    cpu.r[15] = pc + 2;
    cpu_unbind_core_context(c, &ctx);
    return;
  }

  if (it->state) {
    int depth = cores[c].exception_depth;
    if (!cond_passes(cpu.xpsr, it->state >> 4)) {
      cpu.r[15] = pc + (is_32bit(hw) ? 4 : 2);
      it_advance(it);
      cpu_unbind_core_context(c, &ctx);
      return;
    }
    uint32_t flags = cpu.xpsr & 0xF0000000u;
    uint8_t state = it->state;
    cpu_step();
    if (cores[c].exception_depth > depth) {
      /* taken before the instruction: it runs after the return */
      if (it->depth < MAX_EXCEPTION_DEPTH) {
        it->saved[it->depth] = state;
        it->resume[it->depth] = pc;
        it->depth++;
      }
      it->state = 0;
    } else {
      if (!is_32bit(hw) && !sets_flags_in_it(hw)) cpu.xpsr = (cpu.xpsr & 0x0FFFFFFFu) | flags;
      it_advance(it);
    }
  } else {
    cpu_step();
  }
  /* Bramble's Thumb-2 LDR.W writes the raw word to PC. For a return
     such as ldr.w pc, [sp], #4, bit 0 selects Thumb and is not part of
     the fetch address. Leave exception-return tokens alone. */
  if ((cpu.r[15] & 1u) && cpu.r[15] < 0xff000000u &&
      (hw & 0xff70u) == 0xf850u && (fetch16(pc + 2) >> 12) == 15u)
    cpu.r[15] &= ~1u;
  cpu_unbind_core_context(c, &ctx);
}

static uint32_t steps_per_round(int c) {
  return num_active_cores > 1 ? (uint32_t)skew[c] : 1;
}

static int wake_pending(int c) {
  if (systick_states[c].pending || nvic_states[c].pendsv_pending ||
      (cores[c].is_wfe && cores[c].event_pending)) return 1;
  /* Sleeping cores usually have no external IRQ to arbitrate. */
  if (!(nvic_states[c].pending & nvic_states[c].enable)) return 0;
  int saved_core = get_active_core();
  set_active_core(c);
  uint32_t pending = nvic_get_pending_irq();
  set_active_core(saved_core);
  return pending != UINT32_MAX;
}

/* Bramble's dual_core_step(), with two changes: the M33 is stepped by
   m33_step_core(), and a core in WFI wakes on an interrupt only. Bramble
   wakes it on the event register too, which only WFE waits for: once an
   event was latched, WFI returned at once for good, and a sleeping chip was
   awake a quarter of the time (BR19). */
static void own_dual_core_step(void) {
  static int current = 0;
  for (int i = 0; i < num_active_cores; i++) {
    int c = current % num_active_cores;
    current = (current + 1) % num_active_cores;
    /* --core-skew: this core takes that many steps in a row */
    for (uint32_t k = steps_per_round(c); k > 0; k--) {
      if (cores[c].is_wfi) {
        int tick = systick_states[c].csr & 1;
        int shared = c == CORE0 && (num_active_cores == 1 || cores[CORE1].is_wfi || cores[CORE1].is_halted);
        if (tick) systick_tick_for_core(c, 1);
        if (shared && ++timing_config.cycle_accumulator == timing_config.cycles_per_us) {
          timing_config.cycle_accumulator = 0;
          sim_tick_timers(1);
        }
        if (!wake_pending(c)) {
          /* No clock or peer can change this core's wake state during
             the rest of its burst. Still visit it again next round. */
          if (!tick && !shared) break;
          continue;
        }
        cores[c].is_wfi = 0;
        if (cores[c].is_wfe) {
          cores[c].event_pending = 0;
          cores[c].is_wfe = 0;
        }
      }
      if (is_m33) m33_step_core(c);
      else {
        cpu_bind_context_t ctx;
        if (!cpu_bind_core_context(c, &ctx)) continue;
        cpu_step();
        cpu_unbind_core_context(c, &ctx);
      }
    }
  }
}

static int all_asleep(void) {
  for (int c = 0; c < num_active_cores; c++)
    if (!cores[c].is_wfi && !cores[c].is_halted) return 0;
  return 1;
}

/* Match the timers' signed low-word comparison, including wrap. A past
   target can fire on the very next microsecond. */
static sim_cycles_t alarm_limit(sim_cycles_t limit, uint32_t low, uint32_t armed, const uint32_t alarm[4]) {
  for (int i = 0; i < 4; i++) {
    if (!(armed & (1u << i))) continue;
    uint32_t us = alarm[i] - low;
    if (!us || us > INT32_MAX) return 0;
    sim_cycles_t cycles = (sim_cycles_t)us * timing_config.cycles_per_us - timing_config.cycle_accumulator;
    if (cycles < limit) limit = cycles;
  }
  return limit;
}

/* Skip only whole rounds before the first possible event. Leave the
   round containing the event to the normal loop, including core order
   and any instructions following a wake in the middle of a burst. */
static uint32_t quiet_rounds(uint32_t step) {
  if (!cores[CORE0].is_wfi || timer_state.paused) return 0;
  /* Peripherals run after the cores. A FIFO crossing its trigger on the
     last step must wake its handler before we jump to the next frame. */
  for (int c = 0; c < num_active_cores; c++)
    if (cores[c].is_wfi && (cores[c].is_halted || wake_pending(c))) return 0;

  uint32_t cpus = timing_config.cycles_per_us;
  sim_cycles_t now = bramble_now();
  sim_cycles_t limit = (sim_cycles_t)1 << 31;

  /* wake sources whose time is not known here */
  for (int b = 0; b < PIO_NUM_BLOCKS; b++)
    if (pio_state[b].ctrl & 0xF) return 0;
  if (rtc_state.inte || usb_state.dpram_touched || usb_state.sie_ctrl_written) return 0;
  if (pty_in_len) return 0;
  /* a frame on the line */
  for (int n = 0; n < 2; n++)
    if (tx_fifo[n].count) {
      if (tx_fifo[n].next <= now) return 0;
      if (tx_fifo[n].next - now < limit) limit = tx_fifo[n].next - now;
    }
  /* Do not skip the first sample after RX changes or a pending timeout. */
  for (int n = 0; n < 2; n++) {
    uart_state_t *u = &uart_state[n];
    if (u->rx_head != rx_seen[n].head || !!u->rx_count != !!(u->ris & UART_INT_RT)) return 0;
  }

  if (next_due != UINT64_MAX) {
    if (next_due <= now) return 0;
    if (next_due - now < limit) limit = next_due - now;
  }
  /* PWM continues during WFI. Even a masked wrap can change the pins. */
  if (sim_pwm_next <= now) return 0;
  if (sim_pwm_next - now < limit) limit = sim_pwm_next - now;
  if (*host->run_ms > 0) {
    sim_cycles_t end = (sim_cycles_t)(*host->run_ms * bramble_hz() / 1000.0);
    if (end <= now) return 0;
    if (end - now < limit) limit = end - now;
  }
  limit = alarm_limit(limit, (uint32_t)timer_state.time_us, timer_state.armed, timer_state.alarm);
  if (membus_rp2350_mode) {
    if (!membus_rp2350_periph) return 0;
    rp2350_timer1_state_t *t = &((rp2350_periph_state_t *)membus_rp2350_periph)->timer1;
    if (!t->paused) limit = alarm_limit(limit, (uint32_t)t->time_us, t->armed, t->alarm);
  }
  /* The watchdog ticks at whole microseconds, twice per us on RP2040.
     A PWM edge can leave us partway through the first microsecond. */
  if (clocks_state.wdog_remaining) {
    sim_cycles_t us = clocks_state.wdog_remaining;
    if (!is_m33) us = (us + 1) / 2;
    sim_cycles_t c = us * cpus - timing_config.cycle_accumulator;
    if (c < limit) limit = c;
  }
  if (!limit) return 0;
  /* Only core 0 advances shared time during sleep. Each SysTick counts
     its own core's steps. Even a masked SysTick needs a 32-bit batch. */
  uint32_t rounds = (uint32_t)((limit - 1) / steps_per_round(CORE0));
  for (int c = 0; c < num_active_cores; c++) {
    systick_state_t *st = &systick_states[c];
    if (!cores[c].is_wfi || !(st->csr & 1)) continue;
    uint32_t budget = UINT32_MAX;
    if (st->csr & 2) {
      if (!st->cvr) return 0;
      budget = st->cvr - 1;
    }
    uint32_t available = budget / steps_per_round(c);
    if (available < rounds) rounds = available;
  }
  /* Live input can arrive on the next host poll. */
  if (pty_uart >= 0 && rounds > (-step & 0x3ffu)) rounds = -step & 0x3ffu;
  return rounds;
}

static void jump(uint32_t rounds) {
  uint32_t cpus = timing_config.cycles_per_us;
  uint64_t acc = timing_config.cycle_accumulator + (uint64_t)rounds * steps_per_round(CORE0);
  uint32_t us = (uint32_t)(acc / cpus);
  timing_config.cycle_accumulator = (uint32_t)(acc % cpus);
  for (int c = 0; c < num_active_cores; c++)
    if (cores[c].is_wfi && (systick_states[c].csr & 1))
      systick_tick_for_core(c, rounds * steps_per_round(c));
  if (us) {
    sim_tick_timers(us);
    /* Charge sleep before a waking instruction can reload the watchdog. */
    clocks_watchdog_tick(us * (is_m33 ? 1u : 2u));
  }
}

static void reboot(void) {
  base_cycles += local_cycles();
  watchdog_reboot_pending = 0;
  clocks_state.wdog_ctrl &= ~(1u << 31);
  reset_runtime_peripherals(1);
  if (is_m33) {
    rp2350_periph_state_t *p = membus_rp2350_periph;
    memset(&p->timer1, 0, sizeof(p->timer1));
    memset(it_cores, 0, sizeof(it_cores));
    reset_m33();
  }
  memset(tx_fifo, 0, sizeof(tx_fifo)); /* the UARTs are reset too */
  dual_core_init();
  cpu_reset_core(CORE0);
  core1_in_bootrom();
  timing_config.cycle_accumulator = 0;
  printf("[RST] watchdog reset at %.3f ms\n", ((double)bramble_now() * 1000.0 / bramble_hz()));
  for (int i = 0; i < n_reset_hooks; i++) reset_hooks[i]();
  /* End a high pulse at reset, including in the duty accumulator. */
  if (watched_mask) check_watches();
}

static int bramble_step(uint64_t steps, sim_cycles_t *asleep) {
  /* Keep the same UART sampling phase as ordinary stepping. The public
     step limit still counts calls to the backend. */
  static uint32_t skipped;
  uint32_t step = (uint32_t)steps + skipped;
  int sleeping = all_asleep();
  sim_cycles_t before = bramble_now();

  if (sleeping && *host->warp) {
    uint32_t rounds = quiet_rounds(step);
    if (rounds) {
      jump(rounds);
      skipped += rounds;
      step += rounds;
    }
  }

  uint64_t us_before = timer_state.time_us;
  own_dual_core_step();
  pio_step();
  usb_step();

  /* Bramble counts the watchdog only on its RISC-V path (BR7). The counter
     of an RP2040 goes down by two each microsecond (erratum RP2040-E1), and
     the Pico SDK loads it with twice the time for that (BR11). */
  if (timer_state.time_us > us_before)
    clocks_watchdog_tick((uint32_t)(timer_state.time_us - us_before) * (is_m33 ? 1 : 2));

  if (sim_pwm_next != UINT64_MAX && bramble_now() >= sim_pwm_next)
    sim_pwm_advance(bramble_now());
  *asleep = sleeping ? bramble_now() - before : 0;

  if ((step & 0x3FF) == 0 && pty_uart >= 0) poll_pty();
  if ((step & 0x3F) == 0) uart_receive_timeouts();
  if (tx_fifo[0].count | tx_fifo[1].count) uart_transmit();
  if (watched_mask) check_watches();
  run_timers();

  if (watchdog_reboot_pending) reboot();

  if (semihost_exit_requested) {
    printf("[DBG] semihost exit %d\n", semihost_exit_code);
    return semihost_exit_code ? SIM_SEMIHOST_ERROR : SIM_SEMIHOST_EXIT;
  }
  if (!any_core_running()) {
    printf("[DBG] CPU DONE at PC=0x%08x after %" PRIu64 " steps\n", cores[CORE0].r[15], steps + 1);
    return SIM_DONE;
  }
  return sleeping ? SIM_SLEEPING : SIM_RUNNING;
}

static void bramble_inspect(void) {}
static void bramble_at_max_steps(void) {
  printf("[DBG] time %.3f ms\n", ((double)bramble_now() * 1000.0 / bramble_hz()));
  for (int c = 0; c < NUM_CORES; c++)
    printf("[DBG] core %d PC=0x%08x SP=0x%08x %s\n", c, cores[c].r[15], cores[c].r[13],
           cores[c].is_halted ? "halted" : cores[c].is_wfi ? "asleep" : "running");
}

static int bramble_report(void) {
  /* Only functions routed to the shared GPIO levels are observable. */
  for (int i = 0; i < n_watches; i++) {
    uint32_t func = gpio_state.pins[watches[i].bit].ctrl & 0x1F;
    if (func != GPIO_FUNC_SIO && func != GPIO_FUNC_PWM && func != GPIO_FUNC_NULL)
      printf("[PIN] GP%d is driven by function %u: Bramble does not put it on the pin, only SIO and PWM are seen\n", watches[i].bit, func);
  }
  return 0;
}

static void bramble_stop(int hl) {
  if (!headless) pty_line_close();
}

const sim_backend_t sim_backend_bramble = {
    .abi = SIM_BACKEND_ABI,
    .size = sizeof(sim_backend_t),
    .name = "bramble",
    .chips = "RP2040 and RP2350 (Arm cores), from .uf2 or .elf",
    .probe = bramble_probe,
    .arg = bramble_arg,
    .supports = bramble_supports,
    .start = bramble_start,
    .prepare = bramble_prepare,
    .bridge = bramble_bridge,
    .launch = bramble_launch,
    .step = bramble_step,
    .inspect = bramble_inspect,
    .at_max_steps = bramble_at_max_steps,
    .report = bramble_report,
    .stop = bramble_stop,
    .hz = bramble_hz,
    .now = bramble_now,
    .timer = bramble_timer,
    .on_reset = bramble_on_reset,
    .pin = bramble_pin,
    .has_pin = bramble_has_pin,
    .pin_name = bramble_pin_name,
    .drive = bramble_drive,
    .output = bramble_output,
    .pull = bramble_pull,
    .watch = bramble_watch,
    .analog = bramble_analog,
    .uart_send = bramble_uart_send,
    .uart_listen = bramble_uart_listen,
};

static const sim_backend_t *bramble_backend(const protosim_host_t *h) {
  host = h;
  return &sim_backend_bramble;
}

static const char *const bramble_targets[] = {"bramble", "rp2040", "rp2350", NULL};

const protosim_plugin_t protosim_plugin_bramble = {
    .magic = PROTOSIM_PLUGIN_MAGIC,
    .abi = PROTOSIM_PLUGIN_ABI,
    .size = sizeof(protosim_plugin_t),
    .name = "bramble",
    .revision = BRAMBLE_REVISION,
    .licence = "MIT",
    .targets = bramble_targets,
    .backend = bramble_backend,
};
