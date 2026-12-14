#pragma once
#include "sim_core_config.h"
extern avr_kind_t tiny85, mega328, mega2560;
extern avr_kind_t *avr_kind[];
#ifdef AVR_KIND_DECL
avr_kind_t *avr_kind[] = {&tiny85, &mega328, &mega2560, NULL};
#endif
