/* SPI card and synthetic medium share no file system or MCU dependencies. */
#ifndef PROTOSIM_SDCARD_H
#define PROTOSIM_SDCARD_H
#include <stdint.h>
#include <stdbool.h>

#define SD_SECTORS (8u * 1024 * 1024)
#define SD_BYTES 512
#ifndef CS_SD_BLOCKS
#define CS_SD_BLOCKS 128
#endif
typedef struct {
  const char *text;
  unsigned used;
  uint32_t lba[CS_SD_BLOCKS];
  uint8_t bytes[CS_SD_BLOCKS][SD_BYTES];
} cs_sd_media;
void cs_sd_read(const cs_sd_media *m, uint32_t lba, uint8_t *data);
bool cs_sd_write(cs_sd_media *m, uint32_t lba, const uint8_t *data);

typedef void (*cs_sd_event)(const char *id, bool write, uint32_t lba, const uint8_t *data);
typedef struct {
  cs_sd_media media;
  const char *id;
  cs_sd_event event;
  bool ready, app, crc, read_only, multi;
  uint8_t cmd[6], response[6], packet[SD_BYTES + 2], status;
  unsigned pos, queued, head, size, busy;
  uint32_t sector;
  enum { SD_COMMAND, SD_READ_TOKEN, SD_READ_DATA, SD_WRITE_TOKEN, SD_WRITE_DATA } state;
} cs_sd;
void cs_sd_release(cs_sd *s);
uint8_t cs_sd_byte(cs_sd *s, uint8_t byte);
#endif
