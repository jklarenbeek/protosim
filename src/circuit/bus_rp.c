#include "bus.h"
#include "i2c.h"
#include "spi.h"

bool cs_rp_device(cs_peer *p) {
  cs_device *d = p->device;
  if (d->kind == CS_SPI_LOOP) {
    spi_attach_device(d->port, cs_spi_transfer, NULL, p);
    return true;
  }
  return i2c_attach_device(d->port, d->address, cs_memory_write, cs_memory_read, cs_memory_start,
                           cs_memory_start, p) == 0;
}
