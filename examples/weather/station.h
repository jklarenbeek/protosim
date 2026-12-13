/* TMP102 at 0x48 and 128 x 64 OLED at 0x3c.
 * The MCU draws each page into 128 bytes, including the thermometer.
 * No fonts, labels or temperature values are supplied by the editor. */
#include <stdint.h>
static void write_bus(uint8_t address, const uint8_t *bytes, uint8_t count);
static uint16_t read_temp(void);
static void put_serial(char c);
static void light(uint8_t bits);

static const uint8_t font[][5] = {{62, 65, 65, 65, 62}, {0, 66, 127, 64, 0},   {98, 81, 73, 73, 70},
                                  {34, 65, 73, 73, 54}, {24, 20, 18, 127, 16}, {39, 69, 69, 69, 57},
                                  {62, 73, 73, 73, 48}, {1, 113, 9, 5, 3},     {54, 73, 73, 73, 54},
                                  {6, 73, 73, 73, 62},  {8, 8, 8, 8, 8},       {0, 96, 96, 0, 0},
                                  {6, 9, 9, 6, 0},      {62, 65, 65, 65, 34},  {126, 9, 9, 9, 126},
                                  {0, 65, 127, 65, 0},  {127, 9, 25, 41, 70}};
static uint8_t buf[129];

static void glyph(int p, int left, int top, int id, int scale) {
  for (int y = 0; y < 8; y++) {
    int row = p * 8 + y - top;
    if (row < 0 || row >= 7 * scale) continue;
    for (int x = 0; x < 5 * scale; x++)
      if (font[id][x / scale] & (1 << (row / scale))) buf[left + x + 1] |= 1 << y;
  }
}
static void weather(void) {
  int temp = (int16_t)read_temp() / 16; // signed sixteenths
  int tenths = ((temp < 0 ? -temp : temp) * 10 + 8) / 16;
  char digits[6];
  int length = 0;
  if (temp < 0) digits[length++] = '-';
  if (tenths >= 1000) digits[length++] = '1';
  if (tenths >= 100) digits[length++] = '0' + (tenths / 100) % 10;
  digits[length++] = '0' + (tenths / 10) % 10;
  digits[length++] = '.';
  digits[length++] = '0' + tenths % 10;
  for (int i = 0; i < length; i++)
    put_serial(digits[i]);
  put_serial('C');
  put_serial('\r');
  put_serial('\n');
  light(temp < 0 ? 4 : temp < 20 * 16 ? 6 : temp < 28 * 16 ? 2 : 1);
  const uint8_t start[] = {0, 0xae, 0x20, 0, 0x21, 0, 127, 0x22, 0, 7, 0x8d, 0x14, 0xaf};
  write_bus(0x3c, start, sizeof start);
  for (int p = 0; p < 8; p++) {
    buf[0] = 0x40;
    for (int i = 1; i <= 128; i++)
      buf[i] = 0;
    for (int i = 0; i < 3; i++)
      glyph(p, 6 + 8 * i, 5, 14 + i, 1);
    if (p == 1)
      for (int x = 33; x < 95; x++)
        buf[x + 1] = 1;
    int x = 5;
    for (int i = 0; i < length; i++) {
      char c = digits[i];
      glyph(p, x, 23, c == '-' ? 10 : c == '.' ? 11 : c - '0', 3);
      x += c == '.' ? 12 : 18;
    }
    glyph(p, x, 22, 12, 1);
    glyph(p, x + 6, 25, 13, 2);
    // Scale -10 to 40 degrees. Tick marks are ten degrees apart.
    int level = 48 - (temp + 160) / 20;
    for (int y = 0; y < 8; y++) {
      int row = p * 8 + y;
      for (int dx = -8; dx <= 8; dx++) {
        int dy = row - 50;
        int r2 = dx * dx + dy * dy;
        if ((row >= 6 && row <= 44 && dx >= -4 && dx <= 4 &&
             (dx == -4 || dx == 4 || row == 6 || (row >= level && dx >= -2 && dx <= 2))) ||
            (r2 <= 64 && (r2 <= 25 || r2 >= 44)) || (row >= 8 && row <= 40 && !(row % 8) && dx < -5))
          buf[113 + dx] |= 1 << y;
      }
    }
    if (p == 7)
      for (int x = 5; x < 94; x++)
        buf[x + 1] = x < 5 + (temp + 160) / 9 ? 7 : 1;
    write_bus(0x3c, buf, 129);
  }
}
