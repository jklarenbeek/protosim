/* Tune the proportional gain against a repeatable inertial disturbance. */
#include "../circuits/pendulum.h"
int main(void) {
  startup();
  int tilt = (measure(0) * 15 + 511) / 1023;
  int kp = (uint32_t)measure(1) * 200 / 1023;
  say("Kp ");
  line(kp);
  simulate(tilt, kp, 1000000L, true);
  idle();
}
