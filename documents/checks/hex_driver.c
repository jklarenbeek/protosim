#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "ihex_loader.h"
int main(int argc, char **argv) {
  static uint8_t flash[256 * 1024]; /* ATmega2560 */
  for (int i = 1; i < argc; i++) {
    memset(flash, 0xff, sizeof(flash));
    flash_span_t span;
    int rc = protosim_read_ihex(argv[i], flash, sizeof(flash), &span);
    uint32_t base = rc ? 0 : span.first, size = rc ? 0 : span.end - base;
    printf("%-13s -> return=%d base=0x%x size=%u", argv[i], rc, base, size);
    if (size) printf(" first=0x%02x last=0x%02x", flash[base], flash[span.end - 1]);
    printf("\n");
  }
  return 0;
}
