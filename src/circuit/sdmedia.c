/* A sparse, deterministic 4 GiB SDHC image. Synthesize the MBR, FAT32
 * volume and initial file on demand. Only modified sectors consume slots. */
#include "sdcard.h"
#include <string.h>
enum {
  PART = 2048,
  RESERVED = 32,
  FAT = PART + RESERVED,
  FAT_LEN = 8192,
  ROOT = FAT + FAT_LEN * 2,
  CLUSTER = 8,
  FILE_START = ROOT + CLUSTER
};

static void le32(uint8_t *p, uint32_t n) {
  for (int j = 0; j < 4; j++)
    p[j] = (uint8_t)(n >> (8 * j));
}

static unsigned lookup(const cs_sd_media *m, uint32_t lba) {
  unsigned i = 0;
  while (i < m->used && m->lba[i] != lba)
    ++i;
  return i;
}

bool cs_sd_write(cs_sd_media *m, uint32_t lba, const uint8_t *data) {
  unsigned i = lookup(m, lba);
  if (lba >= SD_SECTORS || i == CS_SD_BLOCKS) return false;
  if (i == m->used) m->lba[m->used++] = lba;
  memcpy(m->bytes[i], data, SD_BYTES);
  return true;
}

void cs_sd_read(const cs_sd_media *m, uint32_t lba, uint8_t *data) {
  unsigned i = lookup(m, lba);
  if (i < m->used) {
    memcpy(data, m->bytes[i], SD_BYTES);
    return;
  }
  memset(data, 0, SD_BYTES);
  const char *text = m->text ? m->text : "Hello from Protosim!\r\n";
  size_t len = strlen(text);
  if (len > SD_BYTES) len = SD_BYTES;
  if (!lba) {
    data[450] = 0x0c;
    le32(data + 454, PART);
    le32(data + 458, SD_SECTORS - PART);
  } else if (lba == PART || lba == PART + 6) {
    memcpy(data,
           "\xeb\x58\x90"
           "PROTOSIM",
           11);
    data[12] = 2; // 512 bytes
    data[13] = CLUSTER;
    data[14] = RESERVED;
    data[16] = 2;
    data[21] = 0xf8;
    data[24] = 63;
    data[26] = 255;
    le32(data + 28, PART);
    le32(data + 32, SD_SECTORS - PART);
    le32(data + 36, FAT_LEN);
    data[44] = 2; // root cluster
    data[48] = 1; // FSInfo
    data[50] = 6; // backup boot sector
    data[64] = 0x80;
    data[66] = 0x29;
    le32(data + 67, 0x50534d31);
    memcpy(data + 71, "PROTOSIM   FAT32   ", 19);
  } else if (lba == PART + 1 || lba == PART + 7) {
    le32(data, 0x41615252);
    le32(data + 484, 0x61417272);
    le32(data + 488, (SD_SECTORS - ROOT) / CLUSTER - 1 - (len != 0));
    le32(data + 492, len ? 4 : 3);
  } else if (lba == FAT || lba == FAT + FAT_LEN) {
    le32(data, 0x0ffffff8);
    for (unsigned j = 1; j <= (len ? 3 : 2); j++)
      le32(data + 4 * j, 0x0fffffff);
    return;
  } else if (lba == ROOT) {
    memcpy(data, "PROTOSIM   ", 11);
    data[11] = 8;
    memcpy(data + 32, "DEMO    TXT", 11);
    data[43] = 0x20;
    data[54] = 0;
    data[56] = 0x21; // 1980-01-01
    data[58] = len ? 3 : 0;
    le32(data + 60, (uint32_t)len);
    return;
  } else {
    if (lba == FILE_START) memcpy(data, text, len);
    return;
  }
  data[510] = 0x55;
  data[511] = 0xaa;
}
