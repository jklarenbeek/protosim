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
  WS2812B,
  SK6812,
  RESISTOR,
  CAPACITOR,
  INDUCTOR,
  LAMP,
  NTC,
  DIODE,
  SCHOTTKY,
  ZENER,
  NPN,
  PNP,
  NMOS,
  PMOS,
  SCHMITT,
  RGB_LED,
  RGBW_LED,
  CS_KINDS
} cs_kind;

typedef struct {
  char id[CS_NAME], pin[CS_NAME];
  cs_kind kind;
  int a, b, channel, x, y;
  double value;
  int control, die[4], pixel, first, lights;
  bool closed, anode, grbw, neopixel;
} cs_part;

#define CS_PIXELS 16
#define CS_LIGHTS 288
#define CS_OLED_BYTES 1024
#define CS_CARD_TEXT "Hello from Protosim!\r\n"
static inline bool cs_rgb(cs_kind k) { return k == RGB_LED || k == RGBW_LED; }
static inline bool cs_pixel(cs_kind k) { return k == WS2812B || k == SK6812; }
static inline bool cs_three(cs_kind k) { return k >= NPN && k <= SCHMITT; }
static inline int cs_pins(cs_kind k) {
  return cs_rgb(k) ? (k == RGB_LED ? 4 : 5) : cs_three(k) ? 3 : (k == SWITCH || k >= RESISTOR) ? 2 : 1;
}
static inline int cs_net(const cs_part *c, int j) {
  if (!j) return c->a;
  if (cs_rgb(c->kind)) return c->die[j - 1];
  return j == 1 ? c->b : c->control;
}
static inline const char *cs_key(cs_kind k, int j) {
  static const char *const keys[] = {"a", "red", "green", "blue", "white"};
  return cs_rgb(k) ? keys[j] : !j ? "a" : j == 1 ? "b" : "control";
}
static inline double cs_default(cs_kind k) {
  switch (k) {
  case DIODE:
    return .62;
  case SCHOTTKY:
    return .25;
  case ZENER:
    return 3.3;
  case NPN:
  case PNP:
    return 100;
  case NMOS:
    return 1.75;
  case PMOS:
    return .7;
  case RGB_LED:
  case RGBW_LED:
    return 220;
  case SCHMITT:
    return 2.4;
  case NTC:
    return 25;
  default:
    return 0;
  }
}
typedef enum { CS_UART_ECHO, CS_SPI_LOOP, CS_I2C_MEMORY, CS_SSD1306, CS_TMP102, CS_SD_SPI } cs_bus_kind;
static inline bool cs_spi(cs_bus_kind k) { return k == CS_SPI_LOOP || k == CS_SD_SPI; }
typedef struct {
  char id[CS_NAME];
  cs_bus_kind kind;
  uint8_t port, address, mask, data[256];
  double temperature;
  const char *cs, *text;
  bool inserted, read_only;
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
  int device_count, pixels, lights, screen; // screen is the one-based OLED device index, or zero
  char net[CS_NETS][CS_NAME];
  int count, nets;
  double vcc;
  unsigned tick_us;
  bool trace_edges;
} cs_board;

extern const char *const cs_kinds[];
bool cs_load(cs_board *board, const char *path, char *error);
bool cs_parse(cs_board *board, const char *json, size_t size, char *error);
void cs_free(cs_board *board);
bool cs_save(const cs_board *board, const char *path, char *error);
int cs_check(int argc, char **argv);
#endif
