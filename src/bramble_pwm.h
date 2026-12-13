#ifndef PROTOSIM_BRAMBLE_PWM_H
#define PROTOSIM_BRAMBLE_PWM_H

#include <stdint.h>

uint64_t bramble_now(void);
extern uint64_t sim_pwm_next;
void sim_pwm_reset(void);
void sim_pwm_advance(uint64_t now);
uint32_t sim_pwm_read32(uint32_t offset);
void sim_pwm_write32(uint32_t offset, uint32_t val);

#endif
