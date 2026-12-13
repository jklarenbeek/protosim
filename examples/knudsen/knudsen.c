/* Thermal transpiration. The RC represents thermal inertia. For an ideal
 * free molecular pore, no-flow pressure ratio = sqrt(T_hot / T_cold).
 * A finite response time and leakage reduce the available pressure. */
#include "../circuits/lab.h"
#include <math.h>

#ifndef AREA_CM2
#define AREA_CM2 10
#endif
int main(void) {
  lab_init();
  DDRB = 3;
  float pressure = 0;
  bool lifted = false;
  int peak = 0;
  for (uint8_t tick = 0; tick < 200; tick++) {
    float hot = 293 + measure(0) * (80.0f / 1023);
    float cold = 293 + measure(1) * (80.0f / 1023);
    int load = (uint32_t)measure(2) * 1500 / 1023;
    float target = 101325 * (sqrtf(hot / cold) - 1);
    pressure += (target - pressure) * .16f - pressure * .02f;
    if (pressure > peak) peak = pressure;
    // Force = pressure in Pa times piston area in square metres.
    float grams = pressure * AREA_CM2 / 98.1f;
    bool up = grams > load;
    PORTB = (up ? 1 : 0) | (pressure < 0 ? 2 : 0);
    if (up != lifted) {
      if (up)
        say("lift at Pa ");
      else
        say("release at Pa ");
      line(pressure);
      lifted = up;
    }
    _delay_ms(1);
  }
  say("peak Pa ");
  line(peak);
  idle();
}
