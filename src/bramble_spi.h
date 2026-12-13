#ifndef PROTOSIM_BRAMBLE_SPI_H
#define PROTOSIM_BRAMBLE_SPI_H

#include "spi.h"

/* A peripheral reset discards pending RX data from a cancelled transfer.
   The external device stays attached to the same controller. */
static inline void sim_spi_reset(uint32_t asserted, int rp2350) {
  unsigned first = rp2350 ? 18 : 16;
  for (int i = 0; i < 2; ++i) {
    if (!(asserted & (1u << (first + i)))) continue;
    spi_state[i].imsc = 0; /* Disabling must not raise a FIFO interrupt. */
    spi_write32(i, SPI_SSPCR1, 0);
    spi_state[i] = (spi_state_t){ .device = spi_state[i].device };
  }
}

#endif
