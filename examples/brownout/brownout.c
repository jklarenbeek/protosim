/* Re-run the same experiment at different initial angles and torque limits. */
#include "../circuits/pendulum.h"
int main(void) {
  startup();
  int32_t cap = 100000L + (int32_t)measure(0) * 900000L / 1023;
  say("available deg/s^2 ");
  line(cap / 1000);
  for (int tilt = 2; tilt <= 12; tilt += 2) {
    number(tilt);
    if (simulate(tilt, 120, cap, false))
      say(" caught\r\n");
    else
      say(" dropped\r\n");
  }
  simulate(8, 120, cap, true);
  idle();
}
