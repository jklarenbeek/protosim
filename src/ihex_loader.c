#include "ihex_loader.h"
#include <stdio.h>
#include <string.h>

static int nibble(int c) {
  /* One-based, so missing entries (including EOF cast to 0xff) decode to -1. */
  static const unsigned char values[256] = {
    ['0'] = 1, 2, 3, 4, 5, 6, 7, 8, 9, 10,
    ['A'] = 11, 12, 13, 14, 15, 16,
    ['a'] = 11, 12, 13, 14, 15, 16
  };
  return values[(uint8_t)c] - 1;
}

/* Read in blocks to avoid a locked stdio call per digit, including on MinGW. */
typedef struct {
  FILE *fp;
  size_t next, len;
  uint8_t block[1024];
} reader_t;

static int next_byte(reader_t *r) {
  if (r->next == r->len) {
    r->len = fread(r->block, 1, sizeof(r->block), r->fp);
    r->next = 0;
    if (!r->len) return EOF;
  }
  return r->block[r->next++];
}

/* Read in binary mode. An embedded NUL must not hide a suffix, even on
   Windows. Accept LF, CRLF and a final line without a newline. */
static const char *read_records(FILE *fp, uint8_t *flash, uint32_t capacity,
                                flash_span_t *span, unsigned *line) {
  reader_t reader = {.fp = fp};
  uint32_t base = 0;
  int eof = 0;
  for (;;) {
    int c = next_byte(&reader);
    if (c == EOF) break;
    ++*line;
    if (c == '\r') {
      if (next_byte(&reader) != '\n') return "expected LF after CR";
      continue;
    }
    if (c == '\n') continue;
    if (eof) return "record after EOF";
    if (c != ':') return "expected ':'";

    uint8_t record[4 + 255 + 1]; /* count, address, type, data, checksum */
    unsigned n = 0;
    uint8_t sum = 0;
    while ((c = next_byte(&reader)) != EOF && c != '\n' && c != '\r') {
      if (n == sizeof(record)) return "record too long";
      int hi = nibble(c), lo = nibble(next_byte(&reader));
      if (hi < 0 || lo < 0) return "invalid hex digit or incomplete byte";
      record[n] = (uint8_t)((hi << 4) | lo);
      sum += record[n++];
    }
    if (c == '\r' && next_byte(&reader) != '\n') return "expected LF after CR";
    if (n < 5 || n != 5u + record[0]) return "wrong record length";
    if (sum) return "bad checksum";

    unsigned len = record[0], type = record[3];
    uint32_t offset = ((uint32_t)record[1] << 8) | record[2];
    const uint8_t *data = record + 4;
    if (type && offset) return "nonzero address on control record";
    switch (type) {
      case 0: {
        /* The largest base is 0xffff0000 and offset is at most 0xffff.
           Check length by subtraction before forming the exclusive end. */
        uint32_t addr = base + offset;
        if (addr >= capacity || len > capacity - addr) return "data outside flash";
        if (!len) break;
        memcpy(flash + addr, data, len);
        if (addr < span->first) span->first = addr;
        if (addr + len > span->end) span->end = addr + len;
        span->bytes += len;
        break;
      }
      case 1:
        if (len) return "invalid EOF record";
        eof = 1;
        break;
      case 2:
      case 4:
        if (len != 2) return "invalid extended address";
        base = (((uint32_t)data[0] << 8) | data[1]) << (type == 2 ? 4 : 16);
        break;
      case 3:
      case 5:
        /* Start segment/linear addresses do not select an AVR reset vector. */
        if (len != 4) return "invalid start address";
        break;
      default:
        return "unknown record type";
    }
  }
  if (ferror(fp)) return "read error";
  if (!eof) return "missing EOF record";
  if (!span->bytes) return "no flash data";
  return NULL;
}

int protosim_read_ihex(const char *fname, uint8_t *flash, uint32_t capacity, flash_span_t *span) {
  FILE *fp = fopen(fname, "rb");
  if (!fp) {
    perror(fname);
    return -1;
  }
  *span = (flash_span_t){.first = capacity};
  unsigned line = 0;
  const char *error = read_records(fp, flash, capacity, span, &line);
  fclose(fp);
  if (error) {
    fprintf(stderr, "ERROR: HEX %s:%u: %s\n", fname, line, error);
    return -1;
  }
  return 0;
}
