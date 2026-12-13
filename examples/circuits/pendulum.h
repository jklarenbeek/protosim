/* Discrete teaching plant. Units are millidegrees and seconds, dt=10 ms.
 * The controller sees gyro and accelerometer readings, never true velocity.
 * With no drive the angle grows. A positive motor acceleration counters it. */
#ifndef LAB_PENDULUM_H
#define LAB_PENDULUM_H
#include "lab.h"
#include "screen.h"

#ifndef KI
#define KI 12
#endif
#ifndef KD
#define KD 17
#endif
static int32_t clamp(int32_t value, int32_t limit) {
  return value > limit ? limit : value < -limit ? -limit : value;
}
// Integrated accelerometer/gyro estimate with anti-windup PID.
typedef struct {
  int32_t estimate, integral;
} controller;
static int32_t control(controller *c, int32_t gyro, int32_t accel, int kp, int32_t cap) {
  c->estimate += gyro / 100;
  c->estimate += (accel - c->estimate) / 8;
  int32_t demand = kp * c->estimate + KD * gyro + KI * c->integral;
  int32_t drive = clamp(demand, cap);
  if (drive == demand) c->integral = clamp(c->integral + c->estimate / 100, 2500);
  return drive;
}
static void plot(uint8_t x, int32_t angle) {
  uint8_t y = 32 - clamp(angle / 600, 31);
  oled_page(y / 8, x);
  oled_byte(_BV(y % 8));
  oled_end();
}
static bool simulate(int tilt, int kp, int32_t cap, bool visible) {
  int32_t angle = (int32_t)tilt * 1000, rate = 0;
  controller pid = {angle, 0};
  uint8_t saturated = 0;
  for (uint8_t tick = 0; tick < 128; tick++) {
    if (tick == 64) rate += 22000; // bump at 640 ms
    int32_t gyro = (rate / 125) * 125, accel = (angle / 50) * 50;
    int32_t drive = control(&pid, gyro, accel, kp, cap);
    if (labs(drive) == cap) ++saturated;
    rate += (36 * angle - drive) / 100;
    angle += rate / 100;
    if (visible) {
      // PB0/PB1 represent opposite directions of a common wheel drive.
      uint8_t width = (labs(drive) * 64) / cap;
      for (uint8_t i = 0; i < 64; i++) {
        PORTB = i < width ? (drive > 0 ? 1 : 2) : 0;
        _delay_us(24);
      }
      PORTB = 0;
      plot(tick, angle);
    }
    if (labs(angle) > 25000) break;
  }
  bool stable = labs(angle) < 1000 && labs(rate) < 4000;
  if (visible) {
    say("tilt ");
    number(tilt);
    say(" saturated ");
    line(saturated);
    if (stable)
      say("balanced ");
    else
      say("fell ");
    say("mdeg ");
    line((int)angle);
    PORTB = stable ? 4 : 8;
  }
  return stable;
}
static void startup(void) {
  lab_init();
  DDRB = 15;
  oled_init();
  for (uint8_t x = 0; x < 128; x += 4)
    plot(x, 0);
}
#endif
