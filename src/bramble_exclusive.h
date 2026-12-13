/* RP2350 byte reservations shared by the decoder, CPU and SRAM bus. */
#ifndef PROTOSIM_BRAMBLE_EXCLUSIVE_H
#define PROTOSIM_BRAMBLE_EXCLUSIVE_H

#include <stdint.h>

uint32_t sim_sram_address(uint32_t addr);
void sim_exclusive_clear(int core);
void sim_exclusive_write(uint32_t addr, unsigned width);

#endif
