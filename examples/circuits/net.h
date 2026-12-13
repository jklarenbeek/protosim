/* One hidden layer with clipped-linear activation. 64 represents 1.0.
 * INPUTS, HIDDEN, OUTPUTS and PATTERNS define the static memory footprint.
 * The application supplies example(index,&input_mask,&target_mask).
 * Train on the MCU. No pre-trained weights or floating point required. */
#ifndef LAB_NET_H
#define LAB_NET_H
#include "lab.h"
#if INPUTS < 1 || INPUTS > 8 || OUTPUTS < 1 || OUTPUTS > 8 || HIDDEN < 1 || HIDDEN > 16 || PATTERNS < 1 ||   \
    PATTERNS > 32
#error Invalid dimensions for the small network
#endif
#ifndef EPOCHS
#define EPOCHS 64
#endif
#if EPOCHS < 1 || EPOCHS > 255
#error EPOCHS must be 1..255
#endif

static int16_t hidden[HIDDEN][INPUTS + 1], output[OUTPUTS][HIDDEN + 1];
static int16_t z[HIDDEN], predicted[OUTPUTS], x[INPUTS];
static uint16_t seed = 139;
static uint8_t draw(void) {
  seed = (uint16_t)(seed * 109u + 89u);
  return seed >> 8;
}

static int16_t dot(const int16_t *row, const int16_t *values, uint8_t count) {
  int32_t sum = 0;
  for (uint8_t j = 0; j < count; j++)
    sum += (int32_t)row[j + 1] * values[j];
  sum = row[0] + sum / 64;
  return sum < -64 ? -64 : sum > 64 ? 64 : sum;
}
static uint8_t infer(uint8_t mask) {
  for (uint8_t j = 0; j < INPUTS; j++)
    x[j] = (mask & _BV(j)) ? 64 : -64;
  for (uint8_t j = 0; j < HIDDEN; j++)
    z[j] = dot(hidden[j], x, INPUTS);
  uint8_t result = 0;
  for (uint8_t j = 0; j < OUTPUTS; j++) {
    predicted[j] = dot(output[j], z, HIDDEN);
    if (predicted[j] > 0) result |= _BV(j);
  }
  return result;
}
static void update(int16_t *row, int16_t delta, const int16_t *values, uint8_t count) {
  // Learning rate 1/8. Saturate weights to keep every accumulator bounded.
  for (uint8_t k = 0; k <= count; k++) {
    int32_t next = row[k] + (int32_t)delta * (k ? values[k - 1] : 64) / 512;
    row[k] = next > 512 ? 512 : next < -512 ? -512 : next;
  }
}
static void teach(uint8_t target) {
  int16_t error[OUTPUTS];
  for (uint8_t k = 0; k < OUTPUTS; k++)
    error[k] = ((target & _BV(k)) ? 64 : -64) - predicted[k];
  // Propagate the original output weights before updating any of them.
  for (uint8_t j = 0; j < HIDDEN; j++) {
    if (abs(z[j]) == 64) continue;
    int32_t back = 0;
    for (uint8_t k = 0; k < OUTPUTS; k++)
      back += (int32_t)error[k] * output[k][j + 1];
    update(hidden[j], back / 64, x, INPUTS);
  }
  for (uint8_t k = 0; k < OUTPUTS; k++)
    update(output[k], error[k], z, HIDDEN);
}
static bool train(void (*progress)(uint8_t, uint8_t)) {
  for (uint8_t j = 0; j < HIDDEN; j++)
    for (uint8_t k = 0; k <= INPUTS; k++)
      hidden[j][k] = (draw() & 31) - 16;
  for (uint8_t j = 0; j < OUTPUTS; j++)
    for (uint8_t k = 0; k <= HIDDEN; k++)
      output[j][k] = (draw() & 31) - 16;
  uint8_t order[PATTERNS], input, target;
  for (uint8_t epoch = 0; epoch < EPOCHS; epoch++) {
    for (uint8_t i = 0; i < PATTERNS; i++)
      order[i] = i;
    for (uint8_t i = PATTERNS - 1; i; i--) {
      uint8_t j = draw() % (i + 1), temp = order[i];
      order[i] = order[j];
      order[j] = temp;
    }
    for (uint8_t i = 0; i < PATTERNS; i++) {
      example(order[i], &input, &target);
      infer(input);
      teach(target);
    }
    uint8_t worst = 0;
    for (uint8_t i = 0; i < PATTERNS; i++) {
      example(i, &input, &target);
      infer(input);
      for (uint8_t j = 0; j < OUTPUTS; j++) {
        int e = abs(((target & _BV(j)) ? 64 : -64) - predicted[j]);
        if (e > worst) worst = e;
      }
    }
    if (progress) progress(epoch + 1, worst);
    if (worst < 24) return true;
  }
  return false;
}
#endif
