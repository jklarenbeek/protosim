/* Controller-level devices. Keep each peer's state independent of the host
 * adapter and retain external memory across a microcontroller reset. */
#include "bus.h"
#include "sim.h"
#include "stimulus.h"
#include <string.h>

static cs_peer peers[CS_DEVICES];
static int count;
static struct {
  uint8_t bytes[64];
  unsigned read, used;
  bool overflow;
} uart;

static bool echo_enabled;
void cs_bus_tx(uint8_t byte) {
  if (!echo_enabled) return;
  if (uart.used == sizeof uart.bytes) {
    uart.overflow = true;
    return;
  }
  uart.bytes[(uart.read + uart.used++) % sizeof uart.bytes] = byte;
}

void cs_memory_start(void *context) {
  cs_peer *p = context;
  p->expect_index = true;
}

int cs_memory_write(void *context, uint8_t byte) {
  cs_peer *p = context;
  if (p->expect_index) {
    p->cursor = byte;
    p->expect_index = false;
  } else
    p->device->data[p->cursor++] = byte;
  return 0;
}

uint8_t cs_memory_read(void *context) {
  cs_peer *p = context;
  return p->device->data[p->cursor++];
}

uint8_t cs_spi_transfer(void *context, uint8_t byte) {
  cs_peer *p = context;
  return byte ^ p->device->mask;
}

bool cs_bus_step(char *error) {
  if (uart.overflow) {
    snprintf(error, CS_ERROR, "UART echo queue overflow");
    return false;
  }
  if (uart.used && sim->uart_send(0, uart.bytes[uart.read])) {
    uart.read = (uart.read + 1) % sizeof uart.bytes;
    uart.used--;
  }
  return true;
}

static void reset_devices(void) {
  memset(&uart, 0, sizeof uart);
  for (int i = 0; i < count; i++) {
    cs_peer *p = &peers[i];
    p->selected = false;
    cs_memory_start(p);
#ifdef PROTOSIM_BRAMBLE
    /* Bramble removes attached peripherals on a chip reset. */
    if (sim == &sim_backend_bramble && p->device->kind != CS_UART_ECHO) cs_rp_device(p);
#endif
  }
}

bool cs_bus_attach(cs_board *b, char *error) {
  for (int i = 0; i < b->device_count; i++) {
    cs_device *d = b->devices + i;
    cs_peer *p = peers + i;
    p->device = d;
    cs_memory_start(p);
    bool ok;
    if (d->kind == CS_UART_ECHO) {
      ok = !stimulus_has_soft_uart();
      if (ok && sim == &sim_backend_avr) ok = cs_avr_device(p);
      if (ok) echo_enabled = true;
    } else {
#ifdef PROTOSIM_BRAMBLE
      if (sim == &sim_backend_bramble)
        ok = cs_rp_device(p);
      else
#endif
        ok = cs_avr_device(p);
    }
    if (!ok) {
      snprintf(error, CS_ERROR, "%s: device unavailable on this target or port", d->id);
      return false;
    }
  }
  count = b->device_count;
  if (count) sim->on_reset(reset_devices);
  return true;
}
