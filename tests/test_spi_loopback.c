#include <assert.h>
#include <stdio.h>
#include "bramble_spi.h"

int membus_rp2350_mode, membus_rv_delegate;
static unsigned interrupts;
void nvic_signal_irq(uint32_t irq) { (void)irq; ++interrupts; }

typedef struct { int active, edges, bytes; } probe_t;
static void select_device(void *ctx, int active) {
  probe_t *p = ctx;
  assert(active != p->active);
  p->active = active;
  ++p->edges;
}

static uint8_t exchange(void *ctx, uint8_t data) {
  probe_t *p = ctx;
  assert(p->active);
  ++p->bytes;
  return data ^ 0xff;
}

static void check_controller(int i, int rp2350) {
  probe_t probe = {0};
  spi_init();
  spi_write32(i, SPI_SSPCR0, 7);
  spi_write32(i, SPI_SSPCR1, SPI_CR1_SSE);
  spi_write32(i, SPI_SSPDR, 0x96);
  assert(spi_read32(i, SPI_SSPDR) == 0xff);
  spi_attach_device(i, exchange, select_device, &probe);
  spi_write32(i, SPI_SSPCR1, SPI_CR1_SSE | 1);
  for (unsigned bits = 4; bits <= 16; ++bits) {
    spi_write32(i, SPI_SSPCR0, bits - 1);
    spi_write32(i, SPI_SSPDR, 0xfa96);
    spi_write32(i, SPI_SSPDR, 0x5353);
    assert(spi_read32(i, SPI_SSPSR) & SPI_SSPSR_RNE);
    assert(spi_read32(i, SPI_SSPDR) == (0xfa96 & ((1u << bits) - 1)));
    assert(spi_read32(i, SPI_SSPDR) == (0x5353 & ((1u << bits) - 1)));
    assert(!(spi_read32(i, SPI_SSPSR) & SPI_SSPSR_RNE));
  }
  assert(!probe.edges && !probe.bytes);

  /* Cancel with one unread response. Only reset the addressed port. */
  spi_write32(i, SPI_SSPDR, 0xcafe);
  unsigned first = rp2350 ? 18 : 16;
  sim_spi_reset(1u << (first + (1 - i)), rp2350);
  assert(spi_read32(i, SPI_SSPSR) & SPI_SSPSR_RNE);
  spi_write32(i, SPI_SSPIMSC, SPI_INT_TX);
  assert(interrupts == 1);
  interrupts = 0;
  sim_spi_reset(1u << (first + i), rp2350);
  assert(!interrupts && !spi_read32(i, SPI_SSPIMSC));
  assert(!(spi_read32(i, SPI_SSPSR) & SPI_SSPSR_RNE));
  assert(!spi_read32(i, SPI_SSPCR1));
  spi_write32(i, SPI_SSPCR0, 7);
  spi_write32(i, SPI_SSPCR1, SPI_CR1_SSE);
  spi_write32(i, SPI_SSPDR, 0x96);
  assert(spi_read32(i, SPI_SSPDR) == 0x69);
  assert(probe.edges == 2 && !probe.active && probe.bytes == 1);
}

int main(void) {
  for (int chip = 0; chip < 2; ++chip)
    for (int i = 0; i < 2; ++i) check_controller(i, chip);
  puts("PASS SPI0/SPI1 loopback, FIFO reset, idle and external transfers");
  return 0;
}
