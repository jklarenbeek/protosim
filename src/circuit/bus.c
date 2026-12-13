/* Controller-level devices. Keep each peer's state independent of the host
 * adapter and retain external memory across a microcontroller reset. */
#include "bus.h"
#include "sim.h"
#include "stimulus.h"
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include "sdcard.h"

static cs_peer peers[CS_DEVICES];
static int count;
#ifdef CS_SD
static struct {
  sim_pin_t pin;
  cs_sd *card;
} slots[CS_DEVICES];
static void select_edge(void *ctx, int high) {
  if (high) cs_sd_release(ctx);
}
#endif
void cs_bus_close(void) {
#ifdef CS_SD
  for (int i = 0; i < CS_DEVICES; i++) {
    free(slots[i].card);
    slots[i].card = NULL;
  }
#endif
}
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

void cs_i2c_start(void *context) {
  cs_peer *p = context;
  p->expect_index = true;
  p->phase = 0;
  if (p->device->kind == CS_SSD1306) cs_oled_start();
}

int cs_i2c_write(void *context, uint8_t byte) {
  cs_peer *p = context;
  if (p->device->kind == CS_SSD1306) {
    cs_oled_write(byte);
    return 0;
  }
  if (p->device->kind == CS_TMP102) {
    if (p->expect_index) {
      p->cursor = byte & 3;
      p->expect_index = false;
    } else if (p->cursor && p->phase < 2) {
      uint8_t *reg = p->device->data + 2 * p->cursor;
      // Preserve resolution and reserved bits on configuration writes.
      if (p->cursor == 1) byte = p->phase ? ((byte & 0xd0) | 0x20) : ((byte & 0x1f) | 0x60);
      reg[p->phase++] = byte;
    }
    return 0;
  }
  if (p->expect_index) {
    p->cursor = byte;
    p->expect_index = false;
  } else
    p->device->data[p->cursor++] = byte;
  return 0;
}

uint8_t cs_i2c_read(void *context) {
  cs_peer *p = context;
  cs_device *d = p->device;
  if (d->kind == CS_SSD1306) return 0xff;
  if (d->kind == CS_TMP102) {
    int i = p->phase++ & 1;
    if (p->cursor) return d->data[p->cursor * 2 + i];
    bool extended = d->data[3] & 0x10;
    uint16_t code = (uint16_t)(lround(d->temperature * 16) * (extended ? 8 : 16)) | (extended ? 1 : 0);
    return i ? (uint8_t)code : code >> 8;
  }
  return p->device->data[p->cursor++];
}

uint8_t cs_spi_transfer(void *context, uint8_t byte) {
  cs_peer *p = context;
#ifdef CS_SD
  if (p->device->kind == CS_SD_SPI) {
    int index = (int)(p - peers);
    cs_sd *card = slots[index].card;
    if (!card) return 0xff;
    if (sim->output(slots[index].pin) != 0) {
      cs_sd_release(card);
      return 0xff;
    }
    return cs_sd_byte(card, byte);
  }
#endif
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
#ifdef CS_SD
    if (slots[i].card) cs_sd_release(slots[i].card);
#endif
    cs_i2c_start(p);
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
    if (d->kind == CS_SD_SPI) {
#ifdef CS_SD
      const char *end;
      sim_pin_t *pin = &slots[i].pin;
      if (sim->pin(d->cs, pin, &end) < 0 || *end || !sim->has_pin(*pin)) {
        snprintf(error, CS_ERROR, "%s: unavailable SD chip select %s", d->id, d->cs);
        return false;
      }
      if (d->inserted) {
        cs_sd *card = slots[i].card = calloc(1, sizeof *card);
        if (!card) {
          snprintf(error, CS_ERROR, "%s: cannot allocate SD card", d->id);
          return false;
        }
        card->id = d->id;
        card->event = cs_card_trace;
        card->media.text = d->text;
        card->read_only = d->read_only;
        sim->watch(*pin, select_edge, card);
      }
#else
      snprintf(error, CS_ERROR, "%s: SD card requires SD=1", d->id);
      return false;
#endif
    }
    if (d->kind == CS_TMP102) {
      // Configuration, low and high limits at power-up.
      memcpy(d->data + 2, (uint8_t[]){0x60, 0xa0, 0x4b, 0, 0x50, 0}, 6);
    }
    cs_i2c_start(p);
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
