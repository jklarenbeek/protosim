#ifndef IHEX_LOADER_H
#define IHEX_LOADER_H

#include <stdint.h>

typedef struct {
  uint32_t first, end; /* Lowest load address and exclusive high bound. */
  uint64_t bytes;      /* Payload bytes, excluding holes. */
} flash_span_t;

/* Load into a fresh simulator or overlay an existing application. Only
   validated data records write bytes. Discard the simulator on failure. */
int protosim_read_ihex(const char *fname, uint8_t *flash, uint32_t capacity, flash_span_t *span);

#endif /* IHEX_LOADER_H */
