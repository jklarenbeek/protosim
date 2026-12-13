#ifndef PROTOSIM_CIRCUIT_H
#define PROTOSIM_CIRCUIT_H
#include <stdbool.h>
#include <stdint.h>
#include "yyjson.h"

#define CS_PARTS 96
#define CS_NETS 64
#define CS_NAME 32
#define CS_DEVICES 8
#define CS_ERROR 256
#define CS_GND 0
#define CS_VCC 1

typedef enum {
  OUTPUT,
  INPUT_PIN,
  DRAIN,
  ADC_PIN,
  LED,
  SWITCH,
  PULLUP,
  PULLDOWN,
  SOURCE,
  TX_BIT,
  CLOCK_SOURCE,
  RESISTOR,
  CAPACITOR,
  INDUCTOR,
  LAMP,
  CS_KINDS
} cs_kind;

typedef struct {
  char id[CS_NAME], pin[CS_NAME];
  cs_kind kind;
  int a, b, channel, x, y;
  double value;
} cs_part;

typedef enum { CS_UART_ECHO, CS_SPI_LOOP, CS_I2C_MEMORY } cs_bus_kind;
typedef struct {
  char id[CS_NAME];
  cs_bus_kind kind;
  uint8_t port, address, mask, data[256];
} cs_device;

typedef struct {
  /* All strings belong to the immutable JSON document. */
  const char *target, *question, *observe, *send;
  unsigned ms, hz, baud, delay_ms;
  bool soft;
} cs_lesson;

typedef struct {
  yyjson_doc *doc;
  cs_lesson lesson;
  cs_part parts[CS_PARTS];
  cs_device devices[CS_DEVICES];
  int device_count;
  char net[CS_NETS][CS_NAME];
  int count, nets;
  double vcc;
  unsigned tick_us;
} cs_board;

extern const char *const cs_kinds[];
bool cs_load(cs_board *board, const char *path, char *error);
bool cs_parse(cs_board *board, const char *json, size_t size, char *error);
void cs_free(cs_board *board);
bool cs_save(const cs_board *board, const char *path, char *error);
int cs_check(int argc, char **argv);
#endif
