/* SDHC SPI byte protocol. A transfer is committed only after the data
 * token, all 512 bytes and both CRC bytes have crossed the bus. */
#include "sdcard.h"
#include <string.h>

static uint8_t crc7(const uint8_t *p, unsigned n) {
  uint8_t crc = 0;
  while (n--) {
    crc ^= *p++;
    for (int i = 0; i < 8; i++)
      crc = (crc << 1) ^ ((crc & 128) ? 0x12 : 0);
  }
  return crc | 1;
}

static uint16_t crc16(const uint8_t *p, unsigned n) {
  uint16_t crc = 0;
  while (n--) {
    crc ^= (uint16_t)*p++ << 8;
    for (int i = 0; i < 8; i++)
      crc = (crc << 1) ^ ((crc & 0x8000) ? 0x1021 : 0);
  }
  return crc;
}

void cs_sd_release(cs_sd *s) {
  s->state = SD_COMMAND;
  s->multi = false;
  s->pos = s->head = s->queued = 0;
}

static void reply(cs_sd *s, uint8_t value) { s->response[s->queued++] = value; }

static void packet(cs_sd *s, unsigned size) {
  uint16_t crc = crc16(s->packet, size);
  s->packet[size] = crc >> 8;
  s->packet[size + 1] = (uint8_t)crc;
  s->size = size + 2;
  s->pos = 0;
  s->state = SD_READ_TOKEN;
}

static void block(cs_sd *s) {
  if (s->sector >= SD_SECTORS) {
    s->state = SD_COMMAND;
    reply(s, 8); // data error token, out of range
    return;
  }
  cs_sd_read(&s->media, s->sector, s->packet);
  packet(s, SD_BYTES);
}

static void command(cs_sd *s) {
  uint8_t cmd = s->cmd[0] & 63;
  uint32_t arg = 0;
  for (int i = 1; i <= 4; i++)
    arg = arg << 8 | s->cmd[i];
  bool app = s->app;
  s->app = false;
  cs_sd_release(s);
  uint8_t idle = !s->ready;
  if (cmd == 12) reply(s, 0xff); // stuff byte
  if (!(s->cmd[5] & 1) || ((s->crc || cmd == 0 || cmd == 8) && crc7(s->cmd, 5) != s->cmd[5])) {
    reply(s, idle | 8);
    return;
  }
  if (cmd == 0) {
    s->ready = s->crc = false;
    s->status = 0;
    reply(s, 1);
  } else if (cmd == 55) {
    s->app = true;
    reply(s, idle);
  } else if (app && cmd == 41) {
    if (arg & (1u << 30)) s->ready = true;
    reply(s, !s->ready);
  } else if (cmd == 58 || cmd == 8) {
    reply(s, idle);
    uint32_t result = cmd == 8 ? arg & 0xfff : (s->ready ? 0xc0ff8000u : 0x00ff8000u);
    for (int i = 3; i >= 0; i--)
      reply(s, (uint8_t)(result >> (8 * i)));
  } else if (cmd == 59) {
    s->crc = arg & 1;
    reply(s, idle);
  } else if (!s->ready) {
    reply(s, 1);
  } else if (cmd == 9 || cmd == 10) {
    // CSD v2, 4 GiB, 512-byte read/write blocks. Synthetic CID.
    uint8_t csd[16] = {0x40, 0x0e, 0, 0x32, 0x5b, 0x59, 0, 0, 0x1f, 0xff, 0x7f, 0x80, 0x0a, 0x40, 0, 0};
    uint8_t cid[16] = {0x01, 'P', 'S', 'S', 'I', 'M', 'S', 'D', 0x10, 0, 0, 0, 1, 1, 0xa1, 0};
    if (s->read_only) csd[14] = 0x10;
    memcpy(s->packet, cmd == 9 ? csd : cid, 15);
    s->packet[15] = crc7(s->packet, 15);
    reply(s, 0);
    packet(s, 16);
  } else if (cmd == 13) {
    reply(s, 0);
    reply(s, s->status);
    s->status = 0;
    if (app) {
      memset(s->packet, 0, 64);
      packet(s, 64);
    }
  } else if (cmd == 12 || (app && cmd == 23))
    reply(s, 0);
  else if (cmd == 16)
    reply(s, arg == SD_BYTES ? 0 : 0x40);
  else if (cmd == 17 || cmd == 18 || cmd == 24 || cmd == 25) {
    if (arg >= SD_SECTORS) {
      reply(s, 0x20);
      return;
    }
    s->sector = arg;
    s->multi = cmd == 18 || cmd == 25;
    reply(s, 0);
    if (cmd <= 18)
      block(s);
    else
      s->state = SD_WRITE_TOKEN;
  } else
    reply(s, 4);
}

uint8_t cs_sd_byte(cs_sd *s, uint8_t b) {
  if (s->head < s->queued) return s->response[s->head++];
  if (s->busy) {
    s->busy--;
    return 0;
  }
  switch (s->state) {
  case SD_READ_TOKEN:
    if (s->multi && b == 0x4c) { // CMD12 between blocks
      cs_sd_release(s);
      s->cmd[s->pos++] = b;
      break;
    }
    s->state = SD_READ_DATA;
    return 0xfe;
  case SD_READ_DATA: {
    uint8_t v = s->packet[s->pos++];
    if (s->pos == s->size) {
      if (s->size == SD_BYTES + 2 && s->event) s->event(s->id, false, s->sector, s->packet);
      s->pos = s->head = s->queued = 0;
      s->state = SD_COMMAND;
      if (s->multi) {
        s->sector++;
        block(s);
      }
    }
    return v;
  }
  case SD_WRITE_TOKEN:
    if (s->multi && b == 0xfd)
      cs_sd_release(s);
    else if (b == (s->multi ? 0xfc : 0xfe)) {
      s->pos = 0;
      s->state = SD_WRITE_DATA;
    }
    break;
  case SD_WRITE_DATA:
    s->packet[s->pos++] = b;
    if (s->pos == SD_BYTES + 2) {
      uint16_t received = ((uint16_t)s->packet[SD_BYTES] << 8) | b;
      s->pos = s->head = s->queued = 0;
      if (s->crc && received != crc16(s->packet, SD_BYTES))
        reply(s, 0x0b);
      else if (s->read_only || !cs_sd_write(&s->media, s->sector, s->packet)) {
        s->status = s->read_only ? 0x20 : 0x04;
        reply(s, 0x0d);
      } else {
        if (s->event) s->event(s->id, true, s->sector, s->packet);
        s->sector++;
        reply(s, 5);
        s->busy = 2;
      }
      s->state = s->multi ? SD_WRITE_TOKEN : SD_COMMAND;
    }
    break;
  case SD_COMMAND:
    if (!s->pos && (b & 0xc0) != 0x40) break;
    s->cmd[s->pos++] = b;
    if (s->pos == 6) command(s);
    break;
  }
  return 0xff;
}
