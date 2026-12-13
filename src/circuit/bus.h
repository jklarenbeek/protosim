#ifndef PROTOSIM_CIRCUIT_BUS_H
#define PROTOSIM_CIRCUIT_BUS_H
#include "circuit.h"

typedef struct {
  cs_device *device;
  void *reply;
  uint8_t cursor;
  bool expect_index, selected;
} cs_peer;

void cs_memory_start(void *context);
int cs_memory_write(void *context, uint8_t byte);
uint8_t cs_memory_read(void *context);
uint8_t cs_spi_transfer(void *context, uint8_t byte);
bool cs_avr_device(cs_peer *peer);
bool cs_rp_device(cs_peer *peer);
bool cs_bus_attach(cs_board *board, char *error);
void cs_bus_tx(uint8_t byte);
bool cs_bus_step(char *error);
#endif
