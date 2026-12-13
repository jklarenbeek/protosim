/* Learn wheel enables for a four-eye light-avoiding robot. The teaching
 * rule is used only during training. Inference reads the actual ADC pins. */
#include "../circuits/lab.h"
#define INPUTS 4
#define HIDDEN 8
#define OUTPUTS 2
#define PATTERNS 16
static void example(uint8_t i, uint8_t *input, uint8_t *target) {
  *input = i;
  uint8_t left = (i & 1) + ((i >> 1) & 1), right = ((i >> 2) & 1) + ((i >> 3) & 1);
  // One driven wheel turns away from light on that side.
  *target = left > right ? 1 : right > left ? 2 : left ? 0 : 3;
}
#include "../circuits/net.h"
int main(void) {
  lab_init();
  DDRB = 7;
  if (!train(NULL)) {
    say("training limit\r\n");
    idle();
  }
  uint8_t correct = 0;
  for (uint8_t i = 0; i < PATTERNS; i++) {
    uint8_t mask, wheels;
    example(i, &mask, &wheels);
    if (infer(mask) == wheels) correct++;
  }
  say("patterns ");
  line(correct);
  uint8_t last = 255;
  for (;;) {
    uint8_t light = 0;
    for (uint8_t eye = 0; eye < 4; eye++)
      if (measure(eye) > 511) light |= _BV(eye);
    uint8_t wheels = infer(light);
    PORTB = 4 | wheels;
    if (last != light) {
      number(light);
      if (wheels == 1)
        say(" right\r\n");
      else if (wheels == 2)
        say(" left\r\n");
      else if (wheels == 3)
        say(" forward\r\n");
      else
        say(" stop\r\n");
      last = light;
    }
    _delay_ms(4);
  }
}
