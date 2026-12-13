/* Seven illuminated segments a..g, least-significant bit first.
 * Output is the four-bit binary digit, least-significant bit first. */
#ifndef LAB_SEGMENTS_H
#define LAB_SEGMENTS_H
#include "lab.h"
#define INPUTS 7
#define HIDDEN 8
#define OUTPUTS 4
#define PATTERNS 10
static const uint8_t digits[] PROGMEM = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
static void example(uint8_t i, uint8_t *input, uint8_t *target) {
  *input = pgm_read_byte(digits + i);
  *target = i;
}
#include "net.h"
#endif
