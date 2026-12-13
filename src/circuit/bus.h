#ifndef PROTOSIM_CIRCUIT_BUS_H
#define PROTOSIM_CIRCUIT_BUS_H
#include "circuit.h"
#include <stdio.h>

typedef struct {
  cs_device *device;
  void *reply;
  uint8_t cursor, phase;
  bool expect_index, selected;
} cs_peer;

void cs_i2c_start(void *context);
int cs_i2c_write(void *context, uint8_t byte);
uint8_t cs_i2c_read(void *context);
uint8_t cs_spi_transfer(void *context, uint8_t byte);
bool cs_avr_device(cs_peer *peer);
bool cs_rp_device(cs_peer *peer);
bool cs_bus_attach(cs_board *board, char *error);
void cs_bus_tx(uint8_t byte);
void cs_bus_close(void);
void cs_card_trace(const char *id, bool write, uint32_t sector, const uint8_t *bytes);
bool cs_bus_step(char *error);
void cs_oled_start(void);
void cs_oled_write(uint8_t b);
void cs_oled_trace(FILE *file, bool interactive, uint64_t now, const char *id);
#endif
