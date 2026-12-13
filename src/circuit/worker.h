#ifndef PROTOSIM_WORKER_H
#define PROTOSIM_WORKER_H
#include "circuit.h"
#include "sim.h"

typedef struct {
  cs_board board;
  sim_pin_t pin[CS_PARTS];
  int level[CS_PARTS], applied[CS_PARTS], root[CS_NETS];
  double voltage[CS_NETS], history[CS_PARTS], current[CS_PARTS];
  bool analog, nonlinear, triggers;
  double estimate[CS_NETS];
  char error[CS_ERROR];
} cs_state;

/* The solver has no dependency on GUI, files, wall time or MCU registers. */
bool cs_digital(cs_state *s, double seconds);
bool cs_analog(cs_state *s, double seconds);
extern bool cs_pending;
void cs_currents(cs_state *s);
void cs_pixels(cs_state *s, uint64_t now, unsigned hz, FILE *record, bool interactive);
void cs_avr_pwm_init(void);
int cs_avr_oc1b(int gpio);
const cs_lesson *cs_attached_lesson(void);
bool cs_attach(const char *file, const char *trace, bool flow);
bool cs_update(void);
bool cs_finish(void);
#endif
